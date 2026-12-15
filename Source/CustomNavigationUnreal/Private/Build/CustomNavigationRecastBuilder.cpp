// Created by Stalker7274

#include "Build/CustomNavigationRecastBuilder.h"
#include "Build/CustomNavigationSolidTopMarker.h"
#include "Build/CustomNavigationTilePortalFilter.h"
#include "Data/Struct/CustomNavigationVolumeMarkRange.h"
#include "Query/CustomNavigationDetourMesh.h"
#include "Build/CustomNavigationDetourMeshBuilder.h"
#include "Data/Struct/CustomNavigationDetourMeshInput.h"
#include "HAL/PlatformTime.h"
#include "Algo/Reverse.h"

THIRD_PARTY_INCLUDES_START
#include "Recast/Recast.h"
THIRD_PARTY_INCLUDES_END

// The vendored Recast lives in its own namespace, apart from the engine Navmesh module (see RecastThirdPartyNamespace.h).
using namespace CustomNavRecast;

namespace CustomNavigationPrivate
{
	static const FName StageHeightfield(TEXT("Heightfield"));
	static const FName StageMarkAreas(TEXT("MarkAreas"));
	static const FName StageRasterize(TEXT("Rasterize"));
	static const FName StageFilter(TEXT("Filter"));
	static const FName StageCompact(TEXT("CompactHeightfield"));
	static const FName StageErode(TEXT("Erode"));
	static const FName StageSolidVolumes(TEXT("SolidVolumes"));
	static const FName StageDistanceField(TEXT("DistanceField"));
	static const FName StageRegions(TEXT("Regions"));
	static const FName StageContours(TEXT("Contours"));
	static const FName StagePolyMesh(TEXT("PolyMesh"));
	static const FName StageDetailMesh(TEXT("DetailMesh"));
	static const FName StageConvert(TEXT("Convert"));

	/** RAII owner of one Recast object, freed with its matching rcFree* function. */
	template <typename T, void (*FreeFn)(T*)>
	struct TRecastPtr
	{
		T* Ptr = nullptr;
		explicit TRecastPtr(T* InPtr) : Ptr(InPtr) {}
		~TRecastPtr() { if (Ptr) { FreeFn(Ptr); } }
		TRecastPtr(const TRecastPtr&) = delete;
		TRecastPtr& operator=(const TRecastPtr&) = delete;
		T* operator->() const { return Ptr; }
		T& operator*() const { return *Ptr; }
		explicit operator bool() const { return Ptr != nullptr; }
		void Reset() { if (Ptr) { FreeFn(Ptr); Ptr = nullptr; } }
	};

	using FHeightfieldPtr = TRecastPtr<rcHeightfield, &rcFreeHeightField>;
	using FCompactPtr = TRecastPtr<rcCompactHeightfield, &rcFreeCompactHeightfield>;
	using FContourSetPtr = TRecastPtr<rcContourSet, &rcFreeContourSet>;
	using FPolyMeshPtr = TRecastPtr<rcPolyMesh, &rcFreePolyMesh>;
	using FDetailMeshPtr = TRecastPtr<rcPolyMeshDetail, &rcFreePolyMeshDetail>;

	/**
	 * Per-build Recast context. Routes Recast warnings/errors into the build's diagnostics.
	 * Lives on the worker stack; never shared, so no locking is needed. Recast's global log/alloc hooks are untouched.
	 */
	class FBuildContext final : public rcContext
	{
	public:
		FBuildContext(FCustomNavDiagnostics& InDiagnostics) : rcContext(true), Diagnostics(InDiagnostics)
		{
			enableTimer(false); // stage timings are measured by the builder itself
		}

		FName CurrentStage;

	protected:
		virtual void doLog(const rcLogCategory Category, const char* Msg, const int Len) override
		{
			if (Category == RC_LOG_PROGRESS || Msg == nullptr)
			{
				return;
			}
			FString Text = FString::ConstructFromPtrSize(Msg, FMath::Max(0, Len));
			Diagnostics.Add(Category == RC_LOG_ERROR ? ECustomNavDiagnosticSeverity::Error : ECustomNavDiagnosticSeverity::Warning,
			                ECustomNavDiagnosticCode::RecastLog, CurrentStage, MoveTemp(Text));
		}

		virtual void doResetLog() override {}

	private:
		FCustomNavDiagnostics& Diagnostics;
	};

	/** Measures one stage into Mesh timings and sets the context's stage for log messages. */
	struct FStageScope
	{
		FStageScope(TMap<FName, double>& InTimings, FBuildContext& InContext, FName InStage)
			: Timings(InTimings), Stage(InStage), Start(FPlatformTime::Seconds())
		{
			InContext.CurrentStage = InStage;
		}
		~FStageScope()
		{
			Timings.FindOrAdd(Stage) += (FPlatformTime::Seconds() - Start) * 1000.0;
		}
		TMap<FName, double>& Timings;
		FName Stage;
		double Start;
	};

	/** Solid prisms start one cell below the solid, so the floor it stands on is caught despite rasterization rounding. */
	static constexpr float SolidBottomPaddingCells = 1.f;

	/**
	 * Removes the walkable spans inside solid-top volumes (obstacle-only boxes) in every cell their footprint overlaps
	 * (see FCustomNavSolidTopMarker). The volume ends one cell above the top, so the top surface goes too. Returns false
	 * when the build is cancelled part way.
	 */
	[[nodiscard]] static bool MarkSolidTopVolumes(const TArray<FCustomNavSnapshotVolume>& Volumes,
		const FCustomNavCancellation* Cancellation, rcCompactHeightfield& Chf)
	{
		static constexpr float TopPaddingCells = 1.f;
		FCustomNavSolidTopMarker Marker(Chf, Cancellation);
		FCustomNavVolumeMarkRange Range;
		Range.BottomPadding = SolidBottomPaddingCells * Chf.ch;
		Range.TopOffset = TopPaddingCells * Chf.ch;
		Range.bCoverPartialCells = true;
		for (const FCustomNavSnapshotVolume& Volume : Volumes)
		{
			if (!Volume.bSolidTop)
			{
				continue;
			}
			const bool bIsMarked = Volume.HasSurfaces() ? Marker.MarkSurfaces(Volume, Range)
														: Marker.Mark(Volume, Volume.MinY - Range.BottomPadding,
															  Volume.MaxY + Range.TopOffset);
			if (!bIsMarked)
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * Removes the walkable spans inside closed solids without a solid top, by cell centre. The volume ends two cells
	 * below the top, so the top surface stays walkable. Prisms go through Recast; convex bodies are tested per column
	 * against their surfaces, so the floor under a rounded bottom stays. The snapshot already clipped every solid to the
	 * region, so the bounds are safe for Recast's float->int casts. Returns false when the build is cancelled part way.
	 */
	[[nodiscard]] static bool MarkClosedSolidVolumes(rcContext& Context,
		const TArray<FCustomNavSnapshotVolume>& Volumes, const FCustomNavCancellation* Cancellation,
		rcCompactHeightfield& Chf)
	{
		static constexpr float TopKeepCells = 2.f;
		FCustomNavSolidTopMarker Marker(Chf, Cancellation);
		FCustomNavVolumeMarkRange Range;
		Range.BottomPadding = SolidBottomPaddingCells * Chf.ch;
		Range.TopOffset = -TopKeepCells * Chf.ch;
		for (const FCustomNavSnapshotVolume& Volume : Volumes)
		{
			if (Volume.bSolidTop)
			{
				continue;
			}
			if (Volume.HasSurfaces())
			{
				if (!Marker.MarkSurfaces(Volume, Range))
				{
					return false;
				}
				continue;
			}
			const float MinY = Volume.MinY - Range.BottomPadding;
			const float MaxY = Volume.MaxY + Range.TopOffset;
			if (MaxY >= MinY)
			{
				rcMarkConvexPolyArea(
					&Context, Volume.Footprint.GetData(), Volume.NumFootprintVertices(), MinY, MaxY, RC_NULL_AREA, Chf);
			}
		}
		return true;
	}

	static double SignedAreaXY(const TArray<FVector>& Verts, const int32* Indices, int32 Count)
	{
		double Twice = 0.0;
		for (int32 i = 0; i < Count; ++i)
		{
			const FVector& A = Verts[Indices[i]];
			const FVector& B = Verts[Indices[(i + 1) % Count]];
			Twice += A.X * B.Y - B.X * A.Y;
		}
		return Twice * 0.5;
	}

	static_assert(CustomNavigation::MaxColumnSpans == RC_NOT_CONNECTED, "Recast can link neighbour layers 0..RC_NOT_CONNECTED-1 only");
	static_assert(CustomNavigation::MaxWatershedRegions == RC_BORDER_REG - 1, "Region ids with RC_BORDER_REG set are left out of the contours");

	/** Walkable span counts of a heightfield, as rcBuildCompactHeightfield will lay them out. */
	struct FWalkableSpanCounts
	{
		int64 Total = 0;
		int32 MaxInColumn = 0;
	};

	[[nodiscard]] static FWalkableSpanCounts CountWalkableSpans(const rcHeightfield& Heightfield)
	{
		FWalkableSpanCounts Counts;
		const int64 NumColumns = static_cast<int64>(Heightfield.width) * Heightfield.height;
		for (int64 Column = 0; Column < NumColumns; ++Column)
		{
			int32 InColumn = 0;
			for (const rcSpan* Span = Heightfield.spans[Column]; Span != nullptr; Span = Span->next)
			{
				if (Span->area != RC_NULL_AREA)
				{
					++InColumn;
				}
			}
			Counts.Total += InColumn;
			Counts.MaxInColumn = FMath::Max(Counts.MaxInColumn, InColumn);
		}
		return Counts;
	}

	/**
	 * rcBuildCompactHeightfield packs span offsets and neighbour layer indices into bit fields without range checks.
	 * Past these limits columns share spans, and erosion can follow the corrupted links out of the grid.
	 */
	[[nodiscard]] static bool FitsCompactHeightfield(const FWalkableSpanCounts& Counts, FCustomNavDiagnostics& Diagnostics)
	{
		if (Counts.Total > CustomNavigation::MaxCompactSpans)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::OutputTooLarge, StageCompact, FString::Printf(
				TEXT("%lld walkable spans, Recast's compact heightfield holds at most %lld; increase CellSize or split the region"),
				Counts.Total, CustomNavigation::MaxCompactSpans));
			return false;
		}
		if (Counts.MaxInColumn > CustomNavigation::MaxColumnSpans)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::OutputTooLarge, StageCompact, FString::Printf(
				TEXT("%d walkable spans stacked in one column, Recast links at most %d; split the region vertically"),
				Counts.MaxInColumn, CustomNavigation::MaxColumnSpans));
			return false;
		}
		return true;
	}

	[[nodiscard]] static bool HasOverflowedRegionIdsInCell(const rcCompactHeightfield& Chf, const int32 CellIndex)
	{
		const rcCompactCell& Cell = Chf.cells[CellIndex];
		const int32 SpanEnd = static_cast<int32>(Cell.index + Cell.count);
		for (int32 SpanIndex = static_cast<int32>(Cell.index); SpanIndex < SpanEnd; ++SpanIndex)
		{
			if ((Chf.spans[SpanIndex].reg & RC_BORDER_REG) != 0)
			{
				return true;
			}
		}
		return false;
	}

	/**
	 * Only the border strips of a tile are painted with RC_BORDER_REG, so inside the core cells a region id with that bit
	 * set can only come from running out of ids.
	 */
	[[nodiscard]] static bool HasOverflowedRegionIds(const rcCompactHeightfield& Chf, const int32 BorderCells)
	{
		for (int32 Z = BorderCells; Z < Chf.height - BorderCells; ++Z)
		{
			for (int32 X = BorderCells; X < Chf.width - BorderCells; ++X)
			{
				if (HasOverflowedRegionIdsInCell(Chf, X + Z * Chf.width))
				{
					return true;
				}
			}
		}
		return false;
	}
}

FCustomNavBuildResult FCustomNavRecastBuilder::Build(const FCustomNavBuildSnapshot& Snapshot, const FCustomNavCancellation* Cancellation)
{
	using namespace CustomNavigationPrivate;

	const double BuildStart = FPlatformTime::Seconds();
	FCustomNavBuildResult Result;
	Result.Token = Snapshot.Token;
	FCustomNavDiagnostics& Diag = Result.Diagnostics;

	TMap<FName, double> Timings;
	FBuildContext Ctx(Diag);

	auto Finish = [&](ECustomNavBuildStatus Status) -> FCustomNavBuildResult
	{
		Result.Status = Status;
		Result.TotalBuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;
		if (Status != ECustomNavBuildStatus::Success)
		{
			Result.Mesh.Reset();
			Result.DetourTileData.Empty();
		}
		return MoveTemp(Result);
	};
	auto IsCancelled = [&]() -> bool
	{
		if (Cancellation && Cancellation->IsCancelled())
		{
			Diag.Add(ECustomNavDiagnosticSeverity::Info, ECustomNavDiagnosticCode::Cancelled, Ctx.CurrentStage, TEXT("Build cancelled"));
			return true;
		}
		return false;
	};
	auto StageFailed = [&](FName Stage, const TCHAR* What) -> FCustomNavBuildResult
	{
		Diag.Error(ECustomNavDiagnosticCode::RecastStageFailed, Stage, What);
		return Finish(ECustomNavBuildStatus::BuildFailed);
	};
	auto NoWalkable = [&](FName Stage, const TCHAR* What) -> FCustomNavBuildResult
	{
		Diag.Warning(ECustomNavDiagnosticCode::NoWalkableSurface, Stage, What);
		return Finish(ECustomNavBuildStatus::NoWalkableSurface);
	};

	// Defensive: the snapshot should already be valid, but the worker must never crash on bad data.
	const FCustomNavBuildSettings& S = Snapshot.Settings;
	if (Snapshot.NumTriangles() <= 0 || Snapshot.Vertices.Num() % 3 != 0 || Snapshot.TriangleAreas.Num() != Snapshot.NumTriangles()
		|| !(S.CellSize > 0.f) || !(S.CellHeight > 0.f))
	{
		Diag.Error(ECustomNavDiagnosticCode::ChunkInvalid, StageHeightfield, TEXT("Snapshot is malformed (was it produced by BuildSnapshot?)"));
		return Finish(ECustomNavBuildStatus::InvalidInput);
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// Unit conversion to voxels (same rounding as Unreal's and Recast's samples).
	const float Cs = S.CellSize;
	const float Ch = S.CellHeight;
	const int32 WalkableHeight = FMath::CeilToInt(S.AgentHeight / Ch);
	const int32 WalkableClimb = FMath::FloorToInt(S.AgentMaxClimb / Ch);
	const int32 WalkableRadius = FMath::CeilToInt(S.AgentRadius / Cs);
	const double EdgeCells = static_cast<double>(S.MaxEdgeLength) / Cs;
	const int32 MaxEdgeLen = FMath::FloorToInt(FMath::Min(EdgeCells, static_cast<double>(MAX_int32)));
	if (WalkableRadius > CustomNavigation::MaxErosionRadiusCells)
	{
		// Validation rejects this; never let Recast narrow it to a byte and erode nothing.
		Diag.Error(ECustomNavDiagnosticCode::InvalidSettings, StageErode, FString::Printf(
			TEXT("AgentRadius is %d cells, Recast erosion supports at most %d"), WalkableRadius, CustomNavigation::MaxErosionRadiusCells));
		return Finish(ECustomNavBuildStatus::InvalidInput);
	}
	if (WalkableHeight > CustomNavigation::MaxWalkableHeightCells)
	{
		// Validation rejects this; compact spans clamp their clearance to a byte, so no two spans would ever connect.
		Diag.Error(ECustomNavDiagnosticCode::InvalidSettings, StageCompact, FString::Printf(
			TEXT("AgentHeight is %d cells, Recast compact spans store at most %d"), WalkableHeight, CustomNavigation::MaxWalkableHeightCells));
		return Finish(ECustomNavBuildStatus::InvalidInput);
	}

	const float BMin[3] = {Snapshot.RecastBoundsMin.X, Snapshot.RecastBoundsMin.Y, Snapshot.RecastBoundsMin.Z};
	const float BMax[3] = {Snapshot.RecastBoundsMax.X, Snapshot.RecastBoundsMax.Y, Snapshot.RecastBoundsMax.Z};
	int GridW = 0, GridH = 0;
	rcCalcGridSize(BMin, BMax, Cs, &GridW, &GridH);
	const int64 GridCells = static_cast<int64>(GridW) * GridH;
	if (GridW <= 0 || GridH <= 0 || GridCells > S.MaxGridCells || GridCells > CustomNavigation::MaxGridTotalCells)
	{
		Diag.Error(ECustomNavDiagnosticCode::GridTooLarge, StageHeightfield, FString::Printf(TEXT("Grid %d x %d is empty or too large"), GridW, GridH));
		return Finish(ECustomNavBuildStatus::InvalidInput);
	}
	if (GridW > CustomNavigation::MaxGridAxisCells || GridH > CustomNavigation::MaxGridAxisCells)
	{
		// Validation checks the same limit in double precision; the float bounds can still round an axis up by a cell.
		Diag.Error(ECustomNavDiagnosticCode::GridTooLarge, StageHeightfield, FString::Printf(
			TEXT("Grid %d x %d: each horizontal axis may have at most %lld cells (Recast polygon coordinates)"),
			GridW, GridH, CustomNavigation::MaxGridAxisCells));
		return Finish(ECustomNavBuildStatus::InvalidInput);
	}

	// 1. Heightfield
	FHeightfieldPtr Solid(rcAllocHeightfield());
	{
		FStageScope Scope(Timings, Ctx, StageHeightfield);
		if (!Solid)
		{
			Diag.Error(ECustomNavDiagnosticCode::AllocationFailed, StageHeightfield, TEXT("rcAllocHeightfield failed"));
			return Finish(ECustomNavBuildStatus::BuildFailed);
		}
		if (!rcCreateHeightfield(&Ctx, *Solid, GridW, GridH, BMin, BMax, Cs, Ch))
		{
			return StageFailed(StageHeightfield, TEXT("rcCreateHeightfield failed"));
		}
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 2. Areas: keep provider area ids, null out triangles steeper than the slope limit.
	TArray<uint8> Areas = Snapshot.TriangleAreas;
	{
		FStageScope Scope(Timings, Ctx, StageMarkAreas);
		rcClearUnwalkableTriangles(&Ctx, S.MaxSlopeDegrees, Snapshot.Vertices.GetData(), Snapshot.NumVertices(),
		                           Snapshot.Indices.GetData(), Snapshot.NumTriangles(), Areas.GetData());
	}

	// 3. Rasterize. Null-area triangles still rasterize and act as obstacles.
	{
		FStageScope Scope(Timings, Ctx, StageRasterize);
		if (!rcRasterizeTriangles(&Ctx, Snapshot.Vertices.GetData(), Snapshot.NumVertices(), Snapshot.Indices.GetData(), Areas.GetData(),
		                          Snapshot.NumTriangles(), *Solid, WalkableClimb))
		{
			return StageFailed(StageRasterize, TEXT("rcRasterizeTriangles failed"));
		}
	}
	Areas.Empty();
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 4. Filters
	{
		FStageScope Scope(Timings, Ctx, StageFilter);
		if (S.bFilterLowHangingObstacles)
		{
			rcFilterLowHangingWalkableObstacles(&Ctx, WalkableClimb, *Solid);
		}
		if (S.bFilterLedgeSpans)
		{
			rcFilterLedgeSpans(&Ctx, WalkableHeight, WalkableClimb, *Solid);
		}
		if (S.bFilterWalkableLowHeightSpans)
		{
			rcFilterWalkableLowHeightSpans(&Ctx, WalkableHeight, *Solid);
		}
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 5. Compact heightfield (only walkable spans survive)
	FCompactPtr Chf(rcAllocCompactHeightfield());
	{
		FStageScope Scope(Timings, Ctx, StageCompact);
		if (!Chf)
		{
			Diag.Error(ECustomNavDiagnosticCode::AllocationFailed, StageCompact, TEXT("rcAllocCompactHeightfield failed"));
			return Finish(ECustomNavBuildStatus::BuildFailed);
		}
		if (!FitsCompactHeightfield(CountWalkableSpans(*Solid), Diag))
		{
			return Finish(ECustomNavBuildStatus::InvalidInput);
		}
		if (!rcBuildCompactHeightfield(&Ctx, WalkableHeight, WalkableClimb, *Solid, *Chf))
		{
			return StageFailed(StageCompact, TEXT("rcBuildCompactHeightfield failed"));
		}
	}
	Solid.Reset();
	if (Chf->spanCount == 0)
	{
		return NoWalkable(StageCompact, TEXT("No walkable spans (no upward-facing surfaces within the slope limit, or the agent does not fit)"));
	}

	// 5b. Solids with removed tops (obstacle-only boxes): before erosion, so the agent radius is kept away from them
	bool bSolidTopsMarked = true;
	if (Snapshot.SolidVolumes.Num() > 0)
	{
		FStageScope Scope(Timings, Ctx, StageSolidVolumes);
		bSolidTopsMarked = MarkSolidTopVolumes(Snapshot.SolidVolumes, Cancellation, *Chf);
	}
	// A cancelled pass stops part way, so erosion must not run on its partly marked spans.
	if (IsCancelled() || !bSolidTopsMarked)
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 6. Erode by agent radius
	{
		FStageScope Scope(Timings, Ctx, StageErode);
		if (WalkableRadius > 0 && !rcErodeWalkableArea(&Ctx, WalkableRadius, *Chf))
		{
			return StageFailed(StageErode, TEXT("rcErodeWalkableArea failed"));
		}
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 6b. Insides of closed solids (after erosion, like Recast's convex volumes, so they do not erode the floor around them)
	if (Snapshot.SolidVolumes.Num() > 0)
	{
		FStageScope Scope(Timings, Ctx, StageSolidVolumes);
		if (!MarkClosedSolidVolumes(Ctx, Snapshot.SolidVolumes, Cancellation, *Chf))
		{
			return Finish(ECustomNavBuildStatus::Cancelled);
		}
	}

	// 7. Distance field + watershed regions
	{
		FStageScope Scope(Timings, Ctx, StageDistanceField);
		if (!rcBuildDistanceField(&Ctx, *Chf))
		{
			return StageFailed(StageDistanceField, TEXT("rcBuildDistanceField failed"));
		}
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}
	{
		FStageScope Scope(Timings, Ctx, StageRegions);
		// Tiles keep a border of padding cells out of the output, so erosion and contours see their neighbours' geometry.
		if (!rcBuildRegions(&Ctx, *Chf, Snapshot.Tile.BorderCells, S.MinRegionAreaCells, S.MergeRegionAreaCells))
		{
			return StageFailed(StageRegions, TEXT("rcBuildRegions failed"));
		}
		if (HasOverflowedRegionIds(*Chf, Snapshot.Tile.BorderCells))
		{
			// rcBuildRegions only fails at id 0xFFFF; the regions past the limit would silently be missing from the mesh.
			Diag.Error(ECustomNavDiagnosticCode::OutputTooLarge, StageRegions, FString::Printf(
				TEXT("Watershed produced more than %d regions; increase CellSize or split the region"), CustomNavigation::MaxWatershedRegions));
			return Finish(ECustomNavBuildStatus::InvalidInput);
		}
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 8. Contours
	FContourSetPtr Cset(rcAllocContourSet());
	{
		FStageScope Scope(Timings, Ctx, StageContours);
		if (!Cset)
		{
			Diag.Error(ECustomNavDiagnosticCode::AllocationFailed, StageContours, TEXT("rcAllocContourSet failed"));
			return Finish(ECustomNavBuildStatus::BuildFailed);
		}
		if (!rcBuildContours(&Ctx, *Chf, S.MaxSimplificationError, MaxEdgeLen, *Cset))
		{
			return StageFailed(StageContours, TEXT("rcBuildContours failed"));
		}
	}
	if (Cset->nconts == 0)
	{
		return NoWalkable(StageContours, TEXT("No contours: walkable area vanished after erosion or region filtering (MinRegionAreaCells / AgentRadius too large?)"));
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 9. Polygon mesh
	FPolyMeshPtr PMesh(rcAllocPolyMesh());
	{
		FStageScope Scope(Timings, Ctx, StagePolyMesh);
		if (!PMesh)
		{
			Diag.Error(ECustomNavDiagnosticCode::AllocationFailed, StagePolyMesh, TEXT("rcAllocPolyMesh failed"));
			return Finish(ECustomNavBuildStatus::BuildFailed);
		}
		if (!rcBuildPolyMesh(&Ctx, *Cset, S.MaxVertsPerPoly, *PMesh))
		{
			return StageFailed(StagePolyMesh, TEXT("rcBuildPolyMesh failed"));
		}
		if (Snapshot.Token.IsTile())
		{
			FCustomNavTilePortalFilter(*Chf, *PMesh).CloseBlockedPortals();
		}
	}
	Cset.Reset();
	if (PMesh->npolys == 0)
	{
		return NoWalkable(StagePolyMesh, TEXT("Poly mesh is empty"));
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 10. Detail mesh
	FDetailMeshPtr DMesh(nullptr);
	if (S.bBuildDetailMesh)
	{
		FStageScope Scope(Timings, Ctx, StageDetailMesh);
		DMesh.Ptr = rcAllocPolyMeshDetail();
		if (!DMesh)
		{
			Diag.Error(ECustomNavDiagnosticCode::AllocationFailed, StageDetailMesh, TEXT("rcAllocPolyMeshDetail failed"));
			return Finish(ECustomNavBuildStatus::BuildFailed);
		}
		if (!rcBuildPolyMeshDetail(&Ctx, *PMesh, *Chf, S.DetailSampleDistance, S.DetailSampleMaxError, *DMesh))
		{
			return StageFailed(StageDetailMesh, TEXT("rcBuildPolyMeshDetail failed"));
		}
	}
	Chf.Reset();
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 10b. Detour tile, built from the polygon mesh while its adjacency is still available. A tile of a tiled region
	// returns serialized data; the game thread installs it into the region's navmesh with the other tiles.
	FCustomNavDetourMeshPtr DetourMesh;
	bool bIsDetourBuilt = false;
	{
		FStageScope Scope(Timings, Ctx, FCustomNavDetourMeshBuilder::StageName);
		FCustomNavDetourMeshInput DetourInput;
		DetourInput.PolyMesh = PMesh.Ptr;
		DetourInput.DetailMesh = DMesh.Ptr;
		DetourInput.Settings = &S;
		DetourInput.Origin = Snapshot.WorldOrigin;
		if (Snapshot.Token.IsTile())
		{
			DetourInput.Tile = &Snapshot.Tile;
			DetourInput.TileCoord = Snapshot.Token.TileCoord;
			bIsDetourBuilt = FCustomNavDetourMeshBuilder::BuildTileData(DetourInput, Result.DetourTileData, Diag);
		}
		else
		{
			DetourMesh = FCustomNavDetourMeshBuilder::Build(DetourInput, Diag);
			bIsDetourBuilt = DetourMesh.IsValid();
		}
	}
	if (!bIsDetourBuilt)
	{
		return Finish(ECustomNavBuildStatus::BuildFailed);
	}
	if (IsCancelled())
	{
		return Finish(ECustomNavBuildStatus::Cancelled);
	}

	// 11. Copy into the engine-side immutable mesh (world space).
	TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh = MakeShared<FCustomNavRegionMesh, ESPMode::ThreadSafe>();
	{
		FStageScope Scope(Timings, Ctx, StageConvert);
		const rcPolyMesh& P = *PMesh;
		const FVector& Origin = Snapshot.WorldOrigin;

		Mesh->Key = Snapshot.Token.Key;
		Mesh->Revision = Snapshot.Token.DesiredRevision;
		Mesh->WorldBounds = Snapshot.WorldBounds;

		Mesh->PolyVertices.Reserve(P.nverts);
		for (int32 i = 0; i < P.nverts; ++i)
		{
			const unsigned short* V = &P.verts[i * 3];
			const FVector World = CustomNavigation::RecastToWorld(P.bmin[0] + V[0] * P.cs, P.bmin[1] + V[1] * P.ch, P.bmin[2] + V[2] * P.cs, Origin);
			Mesh->PolyVertices.Add(World);
			Mesh->MeshBounds += World;
		}

		Mesh->PolyOffsets.Reserve(P.npolys + 1);
		Mesh->PolyIndices.Reserve(P.npolys * P.nvp);
		Mesh->PolyAreas.Reserve(P.npolys);
		Mesh->PolyRegions.Reserve(P.npolys);
		Mesh->PolyOffsets.Add(0);
		for (int32 PolyIndex = 0; PolyIndex < P.npolys; ++PolyIndex)
		{
			const unsigned short* Poly = &P.polys[PolyIndex * 2 * P.nvp];
			const int32 Start = Mesh->PolyIndices.Num();
			for (int32 j = 0; j < P.nvp && Poly[j] != RC_MESH_NULL_IDX; ++j)
			{
				Mesh->PolyIndices.Add(Poly[j]);
			}
			const int32 Count = Mesh->PolyIndices.Num() - Start;
			// Normalize to counter-clockwise seen from +Z.
			if (Count >= 3 && SignedAreaXY(Mesh->PolyVertices, &Mesh->PolyIndices[Start], Count) < 0.0)
			{
				Algo::Reverse(&Mesh->PolyIndices[Start], Count);
			}
			Mesh->PolyOffsets.Add(Mesh->PolyIndices.Num());
			Mesh->PolyAreas.Add(P.areas[PolyIndex]);
			Mesh->PolyRegions.Add(P.regs[PolyIndex]);
		}

		if (DMesh)
		{
			const rcPolyMeshDetail& D = *DMesh;
			Mesh->DetailVertices.Reserve(D.nverts);
			for (int32 i = 0; i < D.nverts; ++i)
			{
				Mesh->DetailVertices.Add(CustomNavigation::RecastToWorld(D.verts[i * 3 + 0], D.verts[i * 3 + 1], D.verts[i * 3 + 2], Origin));
			}
			Mesh->DetailTriangles.Reserve(D.ntris * 3);
			Mesh->DetailTrianglePolys.Reserve(D.ntris);
			for (int32 SubMesh = 0; SubMesh < D.nmeshes; ++SubMesh)
			{
				const uint32 VertBase = D.meshes[SubMesh * 4 + 0];
				const uint32 TriBase = D.meshes[SubMesh * 4 + 2];
				const uint32 TriCount = D.meshes[SubMesh * 4 + 3];
				for (uint32 t = 0; t < TriCount; ++t)
				{
					const unsigned char* Tri = &D.tris[(TriBase + t) * 4];
					int32 A = static_cast<int32>(VertBase + Tri[0]);
					int32 B = static_cast<int32>(VertBase + Tri[1]);
					int32 C = static_cast<int32>(VertBase + Tri[2]);
					if (A >= D.nverts || B >= D.nverts || C >= D.nverts)
					{
						continue;
					}
					const FVector& VA = Mesh->DetailVertices[A];
					if (FVector::CrossProduct(Mesh->DetailVertices[B] - VA, Mesh->DetailVertices[C] - VA).Z < 0.0)
					{
						Swap(B, C);
					}
					Mesh->DetailTriangles.Add(A);
					Mesh->DetailTriangles.Add(B);
					Mesh->DetailTriangles.Add(C);
					Mesh->DetailTrianglePolys.Add(SubMesh);
				}
			}
		}
	}

	Mesh->StageTimingsMs = MoveTemp(Timings);
	Mesh->DetourMesh = MoveTemp(DetourMesh);
	Result.Mesh = MoveTemp(Mesh);
	return Finish(ECustomNavBuildStatus::Success);
}

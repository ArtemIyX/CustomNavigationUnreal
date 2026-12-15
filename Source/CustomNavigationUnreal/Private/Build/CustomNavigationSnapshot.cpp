// Created by Stalker7274

#include "Build/CustomNavigationSnapshot.h"
#include "Build/CustomNavigationSnapshotClipper.h"
#include "Build/CustomNavigationSnapshotSources.h"
#include "Build/CustomNavigationSolidPlaneIntersection.h"
#include "Data/Struct/CustomNavigationCancellation.h"

namespace CustomNavigationPrivate
{
	static const FName StageValidate(TEXT("Validate"));

	/** Recast stores span heights in 13 bits. */
	static constexpr int64 MaxHeightCells = (1 << 13) - 1;

	/** Squared length of the cross product below which a triangle counts as degenerate (area < ~0.00005 cm^2). */
	static constexpr double DegenerateCrossSizeSquared = 1e-8;

	static bool IsFiniteBox(const FBox& Box)
	{
		return Box.IsValid && !Box.Min.ContainsNaN() && !Box.Max.ContainsNaN()
			&& FMath::IsFinite(Box.Min.X) && FMath::IsFinite(Box.Min.Y) && FMath::IsFinite(Box.Min.Z)
			&& FMath::IsFinite(Box.Max.X) && FMath::IsFinite(Box.Max.Y) && FMath::IsFinite(Box.Max.Z);
	}

	static bool IsFiniteVector(const FVector& V)
	{
		return FMath::IsFinite(V.X) && FMath::IsFinite(V.Y) && FMath::IsFinite(V.Z);
	}

	static constexpr int32 MinFootprintPoints = 3;
	static constexpr int32 FloatsPerVertex = 3;
	static constexpr int32 IndicesPerTriangle = 3;
	// Each of the six clipping planes can add one vertex to a convex triangle.
	static constexpr int32 MaxClippedVerticesPerTriangle = 9;
	static constexpr int32 MaxClippedTrianglesPerTriangle = MaxClippedVerticesPerTriangle - 2;
	static constexpr int32 FootprintClipPlanes = 4;
	static constexpr int32 MaxFootprintPoints = MAX_int32 / FloatsPerVertex - FootprintClipPlanes;

	static constexpr bool CanPackSnapshot(const int64 NumVertices, const int64 NumTriangles)
	{
		constexpr int64 MaxVertices = MAX_int32 / FloatsPerVertex;
		constexpr int64 MaxTriangles = MAX_int32 / IndicesPerTriangle;
		return NumVertices >= 0 && NumVertices <= MaxVertices && NumTriangles >= 0
			&& NumTriangles <= (MaxVertices - NumVertices) / MaxClippedVerticesPerTriangle
			&& NumTriangles <= MaxTriangles / MaxClippedTrianglesPerTriangle;
	}

	static_assert(CanPackSnapshot(MAX_int32 / FloatsPerVertex, 0));
	static_assert(!CanPackSnapshot(MAX_int32 / FloatsPerVertex, 1));
	static_assert(!CanPackSnapshot(0, MAX_int64));

	static bool IsCancelled(const FCustomNavCancellation* Cancellation)
	{
		return Cancellation != nullptr && Cancellation->IsCancelled();
	}

	static ECustomNavBuildStatus CancelSnapshot(FCustomNavBuildSnapshot& Out)
	{
		Out = FCustomNavBuildSnapshot();
		return ECustomNavBuildStatus::Cancelled;
	}

	static bool IsConvexFootprint(
		const TArray<FVector2D>& Points, const FCustomNavCancellation* Cancellation, double& OutWinding)
	{
		double TotalTurn = 0.0;
		double Winding = 0.0;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (IsCancelled(Cancellation))
			{
				return false;
			}
			const FVector2D& Current = Points[Index];
			const FVector2D Incoming = (Current - Points[(Index + Points.Num() - 1) % Points.Num()]).GetSafeNormal(0.0);
			const FVector2D Outgoing = (Points[(Index + 1) % Points.Num()] - Current).GetSafeNormal(0.0);
			if (Incoming.IsZero() || Outgoing.IsZero())
			{
				return false;
			}
			const double Cross = FVector2D::CrossProduct(Incoming, Outgoing);
			const double Dot = FVector2D::DotProduct(Incoming, Outgoing);
			if (!FMath::IsFinite(Cross) || !FMath::IsFinite(Dot) || (Cross == 0.0 && Dot <= 0.0))
			{
				return false;
			}
			if (Cross != 0.0)
			{
				if (Winding != 0.0 && (Winding > 0.0) != (Cross > 0.0))
				{
					return false;
				}
				Winding = Cross;
			}
			TotalTurn += FMath::Atan2(Cross, Dot);
		}
		// A convex boundary turns exactly once, including when straight edges contain extra vertices.
		constexpr double TurnTolerance = 1.e-6;
		OutWinding = Winding > 0.0 ? 1.0 : -1.0;
		return FMath::IsNearlyEqual(FMath::Abs(TotalTurn), 2.0 * UE_DOUBLE_PI, TurnTolerance);
	}

	static bool IsValidVolume(const FCustomNavSolidVolume& Volume, const FCustomNavCancellation* Cancellation)
	{
		if (Volume.Footprint.Num() < MinFootprintPoints || Volume.Footprint.Num() > MaxFootprintPoints
			|| !FMath::IsFinite(Volume.MinZ) || !FMath::IsFinite(Volume.MaxZ) || Volume.MaxZ < Volume.MinZ)
		{
			return false;
		}
		for (const FVector2D& Point : Volume.Footprint)
		{
			if (IsCancelled(Cancellation) || !FMath::IsFinite(Point.X) || !FMath::IsFinite(Point.Y))
			{
				return false;
			}
		}
		double Winding = 0.0;
		if (!IsConvexFootprint(Volume.Footprint, Cancellation, Winding))
		{
			return false;
		}
		for (const FPlane& Plane : Volume.Planes)
		{
			if (IsCancelled(Cancellation) || !IsFiniteVector(Plane.GetNormal()) || !FMath::IsFinite(Plane.W)
				|| !Plane.GetNormal().IsNormalized())
			{
				return false;
			}
		}
		return FCustomNavSolidPlaneIntersection::IsFeasible(Volume, Winding, Cancellation);
	}
}

FString FCustomNavBuildToken::ToString() const
{
	const FString Text = FString::Printf(
		TEXT("world=%llu key=%s rev=%llu request=%llu instance=%llu origin=%llu inputs=%llu"), WorldLifetimeId,
		*Key.ToString(), DesiredRevision, RequestId, RegionInstanceId, OriginGeneration, InputGeneration);
	if (!IsTile())
	{
		return Text;
	}
	return FString::Printf(TEXT("%s tile=(%d,%d)"), *Text, TileCoord.X, TileCoord.Y);
}

SIZE_T FCustomNavBuildSnapshot::GetRetainedSize() const
{
	SIZE_T Size = sizeof(FCustomNavBuildSnapshot) + Vertices.GetAllocatedSize() + Indices.GetAllocatedSize();
	Size += TriangleAreas.GetAllocatedSize() + Sources.GetAllocatedSize() + SolidVolumes.GetAllocatedSize();
	for (const FCustomNavSnapshotVolume& Volume : SolidVolumes)
	{
		Size += Volume.Footprint.GetAllocatedSize() + Volume.UpperSurfaces.GetAllocatedSize();
		Size += Volume.LowerSurfaces.GetAllocatedSize();
	}
	return Size;
}

namespace CustomNavigation
{
	FVector3f WorldToRecast(const FVector& World, const FVector& Origin)
	{
		const FVector Local = World - Origin; // double precision before narrowing
		return FVector3f(static_cast<float>(Local.X), static_cast<float>(Local.Z), static_cast<float>(Local.Y));
	}

	FVector RecastToWorld(const FVector3f& Recast, const FVector& Origin)
	{
		return RecastToWorld(Recast.X, Recast.Y, Recast.Z, Origin);
	}

	FVector RecastToWorld(float X, float Y, float Z, const FVector& Origin)
	{
		return FVector(static_cast<double>(X), static_cast<double>(Z), static_cast<double>(Y)) + Origin;
	}

	bool ComputeGridSize(const FBox& WorldBounds, const FCustomNavBuildSettings& Settings, int64& OutWidth, int64& OutDepth, int64& OutHeightCells)
	{
		OutWidth = OutDepth = OutHeightCells = 0;
		if (!CustomNavigationPrivate::IsFiniteBox(WorldBounds) || !(Settings.CellSize > 0.f) || !(Settings.CellHeight > 0.f))
		{
			return false;
		}
		const FVector Size = WorldBounds.GetSize();
		// Same rounding as rcCalcGridSize. Check the ratios before narrowing.
		const double Width = Size.X / Settings.CellSize + 0.5;
		const double Depth = Size.Y / Settings.CellSize + 0.5;
		const double Height = FMath::CeilToDouble(Size.Z / Settings.CellHeight);
		constexpr double ExclusiveMax = static_cast<double>(MAX_int64);
		if (!(Width >= 1.0 && Width < ExclusiveMax && Depth >= 1.0 && Depth < ExclusiveMax
			  && Height >= 1.0 && Height < ExclusiveMax))
		{
			return false;
		}
		OutWidth = static_cast<int64>(Width);
		OutDepth = static_cast<int64>(Depth);
		OutHeightCells = static_cast<int64>(Height);
		return true;
	}

	bool ValidateSnapshotHeight(
		const FBox& RasterBounds, const FCustomNavBuildSettings& Settings, FCustomNavDiagnostics& Diagnostics)
	{
		using namespace CustomNavigationPrivate;
		const double Height = RasterBounds.GetSize().Z;
		if (!IsFiniteBox(RasterBounds) || Height <= 0.0 || !FMath::IsFinite(Settings.CellHeight)
			|| Settings.CellHeight <= 0.0f)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidBounds, StageValidate,
				TEXT("Raster bounds and cell height must give the snapshot a positive height"));
			return false;
		}
		const double HeightCells = FMath::CeilToDouble(Height / Settings.CellHeight);
		if (!FMath::IsFinite(HeightCells) || HeightCells > MaxHeightCells)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::GridTooLarge, StageValidate,
				FString::Printf(
					TEXT("Bounds height is %.0f cells; Recast supports at most %lld. Increase CellHeight or reduce the height."),
					HeightCells, MaxHeightCells));
			return false;
		}
		return true;
	}

	bool ValidateSettings(const FCustomNavBuildSettings& S, FCustomNavDiagnostics& Diagnostics)
	{
		using namespace CustomNavigationPrivate;
		const int32 ErrorsBefore = Diagnostics.ErrorCount;
		auto Fail = [&Diagnostics](const FString& Message)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSettings, StageValidate, Message);
		};

		if (!FMath::IsFinite(S.CellSize) || S.CellSize <= 0.f)
		{
			Fail(FString::Printf(TEXT("CellSize must be > 0 (got %f)"), S.CellSize));
		}
		if (!FMath::IsFinite(S.CellHeight) || S.CellHeight <= 0.f)
		{
			Fail(FString::Printf(TEXT("CellHeight must be > 0 (got %f)"), S.CellHeight));
		}
		if (!FMath::IsFinite(S.AgentRadius) || S.AgentRadius < 0.f)
		{
			Fail(FString::Printf(TEXT("AgentRadius must be >= 0 (got %f)"), S.AgentRadius));
		}
		if (!FMath::IsFinite(S.AgentMaxClimb) || S.AgentMaxClimb < 0.f)
		{
			Fail(FString::Printf(TEXT("AgentMaxClimb must be >= 0 (got %f)"), S.AgentMaxClimb));
		}
		if (!FMath::IsFinite(S.MaxSlopeDegrees) || S.MaxSlopeDegrees < 0.f || S.MaxSlopeDegrees > 89.f)
		{
			Fail(FString::Printf(TEXT("MaxSlopeDegrees must be in [0, 89] (got %f)"), S.MaxSlopeDegrees));
		}
		if (S.CellHeight > 0.f && (!FMath::IsFinite(S.AgentHeight) || S.AgentHeight < 3.f * S.CellHeight))
		{
			Fail(FString::Printf(TEXT("AgentHeight must be >= 3 * CellHeight (%f), got %f"), 3.f * S.CellHeight, S.AgentHeight));
		}
		if (FMath::IsFinite(S.AgentMaxClimb) && FMath::IsFinite(S.AgentHeight) && S.AgentMaxClimb >= S.AgentHeight)
		{
			Fail(FString::Printf(TEXT("AgentMaxClimb (%f) must be lower than AgentHeight (%f)"), S.AgentMaxClimb, S.AgentHeight));
		}
		if (S.CellHeight > 0.f && FMath::IsFinite(S.AgentHeight)
			&& FMath::CeilToDouble(S.AgentHeight / S.CellHeight) > CustomNavigation::MaxWalkableHeightCells)
		{
			Fail(FString::Printf(TEXT("AgentHeight / CellHeight must be at most %d cells (Recast span clearance limit), got %.0f"),
			                     CustomNavigation::MaxWalkableHeightCells, FMath::CeilToDouble(S.AgentHeight / S.CellHeight)));
		}
		if (S.CellSize > 0.f && FMath::IsFinite(S.AgentRadius) && S.AgentRadius >= 0.f
			&& FMath::CeilToDouble(S.AgentRadius / S.CellSize) > CustomNavigation::MaxErosionRadiusCells)
		{
			Fail(FString::Printf(TEXT("AgentRadius / CellSize must be at most %d cells (Recast erosion limit), got %.0f"),
			                     CustomNavigation::MaxErosionRadiusCells, FMath::CeilToDouble(S.AgentRadius / S.CellSize)));
		}
		if (S.MinRegionAreaCells < 0)
		{
			Fail(TEXT("MinRegionAreaCells must be >= 0"));
		}
		if (S.MergeRegionAreaCells < 0)
		{
			Fail(TEXT("MergeRegionAreaCells must be >= 0"));
		}
		if (!FMath::IsFinite(S.MaxEdgeLength) || S.MaxEdgeLength < 0.f)
		{
			Fail(TEXT("MaxEdgeLength must be >= 0"));
		}
		if (!FMath::IsFinite(S.MaxSimplificationError) || S.MaxSimplificationError < 0.f)
		{
			Fail(TEXT("MaxSimplificationError must be >= 0"));
		}
		if (S.MaxVertsPerPoly < 3 || S.MaxVertsPerPoly > 6)
		{
			Fail(FString::Printf(TEXT("MaxVertsPerPoly must be in [3, 6] (got %d)"), S.MaxVertsPerPoly));
		}
		if (S.bBuildDetailMesh)
		{
			if (!FMath::IsFinite(S.DetailSampleDistance) || S.DetailSampleDistance < 0.f
				|| (S.DetailSampleDistance > 0.f && S.CellSize > 0.f && S.DetailSampleDistance < 0.9f * S.CellSize))
			{
				Fail(FString::Printf(TEXT("DetailSampleDistance must be 0 or >= 0.9 * CellSize (got %f)"), S.DetailSampleDistance));
			}
			if (!FMath::IsFinite(S.DetailSampleMaxError) || S.DetailSampleMaxError < 0.f)
			{
				Fail(TEXT("DetailSampleMaxError must be >= 0"));
			}
		}
		if (S.MaxGridCells < 1)
		{
			Fail(TEXT("MaxGridCells must be >= 1"));
		}
		if (S.MaxInputVertices < 3)
		{
			Fail(TEXT("MaxInputVertices must be >= 3"));
		}
		if (S.MaxInputTriangles < 1)
		{
			Fail(TEXT("MaxInputTriangles must be >= 1"));
		}

		return Diagnostics.ErrorCount == ErrorsBefore;
	}

	ECustomNavBuildStatus BuildSnapshot(const FCustomNavBuildToken& Token,
	                                    const FBox& WorldBounds,
	                                    const FCustomNavBuildSettings& Settings,
	                                    const TArray<FCustomNavGeometryChunk>& Chunks,
	                                    FCustomNavBuildSnapshot& Out,
	                                    FCustomNavDiagnostics& Diagnostics)
	{
		FCustomNavSnapshotFrame Frame;
		Frame.Origin = WorldBounds.GetCenter();
		Frame.WorldBounds = WorldBounds;
		Frame.RasterBounds = WorldBounds;
		Frame.ClipBounds = FCustomNavSnapshotClipper::ComputeClipBounds(WorldBounds, Settings);
		return BuildSnapshot(Token, Frame, Settings, Chunks, Out, Diagnostics);
	}

	static ECustomNavBuildStatus BuildSnapshotImpl(const FCustomNavBuildToken& Token,
		const FCustomNavSnapshotFrame& Frame, const FCustomNavBuildSettings& Settings,
		const FCustomNavSnapshotSources& Chunks, FCustomNavBuildSnapshot& Out,
		FCustomNavDiagnostics& Diagnostics, const FCustomNavCancellation* Cancellation)
	{
		using namespace CustomNavigationPrivate;
		Out = FCustomNavBuildSnapshot();
		if (IsCancelled(Cancellation))
		{
			return ECustomNavBuildStatus::Cancelled;
		}
		const int32 ErrorsBefore = Diagnostics.ErrorCount;
		const FBox& WorldBounds = Frame.RasterBounds;

		// --- Bounds and settings ---
		const bool bSettingsOk = ValidateSettings(Settings, Diagnostics);

		if (!IsFiniteBox(WorldBounds))
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidBounds, StageValidate, TEXT("WorldBounds is not a valid finite box"));
		}
		else
		{
			const FVector Size = WorldBounds.GetSize();
			if (Size.X <= 0.0 || Size.Y <= 0.0 || Size.Z <= 0.0)
			{
				Diagnostics.Error(ECustomNavDiagnosticCode::InvalidBounds, StageValidate,
				                  FString::Printf(TEXT("WorldBounds must have positive size on every axis (got %s)"), *Size.ToString()));
			}
			else if (bSettingsOk && ValidateSnapshotHeight(WorldBounds, Settings, Diagnostics))
			{
				int64 Width = 0, Depth = 0, HeightCells = 0;
				if (!ComputeGridSize(WorldBounds, Settings, Width, Depth, HeightCells))
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::InvalidBounds, StageValidate, TEXT("WorldBounds is smaller than one cell"));
				}
				else if (Width > CustomNavigation::MaxGridAxisCells || Depth > CustomNavigation::MaxGridAxisCells)
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::GridTooLarge, StageValidate,
					                  FString::Printf(TEXT("Grid %lld x %lld cells: each horizontal axis may have at most %lld cells (Recast polygon coordinates); increase CellSize or split the region"),
					                                  Width, Depth, CustomNavigation::MaxGridAxisCells));
				}
				else if (Width * Depth > CustomNavigation::MaxGridTotalCells)
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::GridTooLarge, StageValidate,
					                  FString::Printf(TEXT("Grid %lld x %lld = %lld cells: Recast supports at most %lld (32-bit column index); increase CellSize or split the region"),
					                                  Width, Depth, Width * Depth, CustomNavigation::MaxGridTotalCells));
				}
				else if (Width * Depth > Settings.MaxGridCells)
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::GridTooLarge, StageValidate,
					                  FString::Printf(TEXT("Grid %lld x %lld = %lld cells exceeds MaxGridCells %lld; increase CellSize or split the region"),
					                                  Width, Depth, Width * Depth, Settings.MaxGridCells));
				}
			}
		}

		// --- Chunk structure (cheap checks first, so nothing is copied for broken input) ---
		int64 TotalVertices = 0;
		int64 TotalTriangles = 0;
		for (int32 ChunkIndex = 0; ChunkIndex < Chunks.Num(); ++ChunkIndex)
		{
			if (IsCancelled(Cancellation))
			{
				return CancelSnapshot(Out);
			}
			const FCustomNavGeometryChunk* const ChunkPtr = Chunks[ChunkIndex];
			check(ChunkPtr != nullptr);
			const FCustomNavGeometryChunk& Chunk = *ChunkPtr;
			const FString Source = Chunk.Key.ToString();
			TotalVertices += Chunk.Vertices.Num();

			if (Chunk.Indices.Num() % 3 != 0)
			{
				Diagnostics.Error(ECustomNavDiagnosticCode::BadIndexCount, StageValidate,
				                  FString::Printf(TEXT("Index count %d is not a multiple of 3"), Chunk.Indices.Num()), Source);
				continue;
			}
			const int32 NumTris = Chunk.Indices.Num() / 3;
			TotalTriangles += NumTris;

			if (Chunk.TriangleAreas.Num() != 0 && Chunk.TriangleAreas.Num() != NumTris)
			{
				Diagnostics.Error(ECustomNavDiagnosticCode::BadAreaCount, StageValidate,
				                  FString::Printf(TEXT("%d area ids for %d triangles"), Chunk.TriangleAreas.Num(), NumTris), Source);
			}
			for (int32 TriIndex = 0; TriIndex < Chunk.TriangleAreas.Num(); ++TriIndex)
			{
				if (IsCancelled(Cancellation))
				{
					return CancelSnapshot(Out);
				}
				if (Chunk.TriangleAreas[TriIndex] > CustomNavigation::Area::Max)
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::InvalidAreaId, StageValidate,
					                  FString::Printf(TEXT("Area id %d > %d"), Chunk.TriangleAreas[TriIndex], CustomNavigation::Area::Max), Source, TriIndex);
				}
			}
			for (int32 VertIndex = 0; VertIndex < Chunk.Vertices.Num(); ++VertIndex)
			{
				if (IsCancelled(Cancellation))
				{
					return CancelSnapshot(Out);
				}
				if (!IsFiniteVector(Chunk.Vertices[VertIndex]))
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::NonFiniteVertex, StageValidate,
					                  FString::Printf(TEXT("Vertex %d is not finite"), VertIndex), Source);
				}
			}
			for (int32 VolumeIndex = 0; VolumeIndex < Chunk.SolidVolumes.Num(); ++VolumeIndex)
			{
				if (IsCancelled(Cancellation))
				{
					return CancelSnapshot(Out);
				}
				if (!IsValidVolume(Chunk.SolidVolumes[VolumeIndex], Cancellation))
				{
					if (IsCancelled(Cancellation))
					{
						return CancelSnapshot(Out);
					}
					Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSolidVolume, StageValidate,
					                  FString::Printf(TEXT("Solid volume %d is malformed"), VolumeIndex), Source);
				}
			}
			for (int32 i = 0; i < Chunk.Indices.Num(); ++i)
			{
				if (IsCancelled(Cancellation))
				{
					return CancelSnapshot(Out);
				}
				const int32 Index = Chunk.Indices[i];
				if (Index < 0 || Index >= Chunk.Vertices.Num())
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::IndexOutOfRange, StageValidate,
					                  FString::Printf(TEXT("Index %d out of range [0, %d)"), Index, Chunk.Vertices.Num()), Source, i / 3);
				}
			}
		}

		if (TotalVertices > Settings.MaxInputVertices)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::TooManyVertices, StageValidate,
			                  FString::Printf(TEXT("%lld vertices exceed MaxInputVertices %d"), TotalVertices, Settings.MaxInputVertices));
		}
		if (TotalTriangles > Settings.MaxInputTriangles)
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::TooManyTriangles, StageValidate,
			                  FString::Printf(TEXT("%lld triangles exceed MaxInputTriangles %d"), TotalTriangles, Settings.MaxInputTriangles));
		}

		if (Diagnostics.ErrorCount != ErrorsBefore)
		{
			return ECustomNavBuildStatus::InvalidInput;
		}

		if (!CanPackSnapshot(TotalVertices, TotalTriangles))
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::SubmissionTooLarge, StageValidate,
				TEXT("The snapshot could exceed the packed array limit after clipping"));
			return ECustomNavBuildStatus::InvalidInput;
		}

		if (IsCancelled(Cancellation))
		{
			return CancelSnapshot(Out);
		}
		// --- Freeze ---
		Out.Token = Token;
		Out.Settings = Settings;
		Out.WorldBounds = Frame.WorldBounds;
		Out.WorldOrigin = Frame.Origin;
		Out.RecastBoundsMin = WorldToRecast(WorldBounds.Min, Out.WorldOrigin);
		Out.RecastBoundsMax = WorldToRecast(WorldBounds.Max, Out.WorldOrigin);
		// Axis swap keeps min/max order (no axis is negated), but be explicit.
		const FVector3f MinCopy = Out.RecastBoundsMin;
		Out.RecastBoundsMin = FVector3f::Min(MinCopy, Out.RecastBoundsMax);
		Out.RecastBoundsMax = FVector3f::Max(MinCopy, Out.RecastBoundsMax);

		Out.Vertices.Reserve(static_cast<int32>(TotalVertices * FloatsPerVertex));
		Out.Indices.Reserve(static_cast<int32>(TotalTriangles * IndicesPerTriangle));
		Out.TriangleAreas.Reserve(static_cast<int32>(TotalTriangles));
		Out.Sources.Reserve(Chunks.Num());

		FCustomNavSnapshotClipper Clipper(Frame.ClipBounds, Out.WorldOrigin);
		int32 DroppedDegenerate = 0;
		for (int32 ChunkIndex = 0; ChunkIndex < Chunks.Num(); ++ChunkIndex)
		{
			if (IsCancelled(Cancellation))
			{
				return CancelSnapshot(Out);
			}
			const FCustomNavGeometryChunk* const ChunkPtr = Chunks[ChunkIndex];
			const FCustomNavGeometryChunk& Chunk = *ChunkPtr;
			for (const FCustomNavSolidVolume& Volume : Chunk.SolidVolumes)
			{
				if (IsCancelled(Cancellation))
				{
					return CancelSnapshot(Out);
				}
				FCustomNavSnapshotVolume SnapshotVolume;
				if (Clipper.ToSnapshotVolume(Volume, SnapshotVolume, Cancellation))
				{
					Out.SolidVolumes.Add(MoveTemp(SnapshotVolume));
				}
			}
			const int32 NumTris = Chunk.Indices.Num() / 3;
			if (NumTris == 0)
			{
				continue;
			}
			const int32 Base = Out.NumVertices();
			for (const FVector& V : Chunk.Vertices)
			{
				if (IsCancelled(Cancellation))
				{
					return CancelSnapshot(Out);
				}
				Clipper.AppendVertex(V, Out);
			}

			int32 KeptInChunk = 0;
			for (int32 TriIndex = 0; TriIndex < NumTris; ++TriIndex)
			{
				if (IsCancelled(Cancellation))
				{
					return CancelSnapshot(Out);
				}
				const int32 IA = Chunk.Indices[TriIndex * 3 + 0];
				const int32 IB = Chunk.Indices[TriIndex * 3 + 1];
				const int32 IC = Chunk.Indices[TriIndex * 3 + 2];
				const bool bRepeated = IA == IB || IB == IC || IA == IC;
				const bool bZeroArea = !bRepeated && FVector::CrossProduct(Chunk.Vertices[IB] - Chunk.Vertices[IA], Chunk.Vertices[IC] - Chunk.Vertices[IA]).SizeSquared() < DegenerateCrossSizeSquared;
				if (bRepeated || bZeroArea)
				{
					++DroppedDegenerate;
					Diagnostics.Warning(ECustomNavDiagnosticCode::DegenerateTriangleDropped, StageValidate,
					                    bRepeated ? TEXT("Triangle repeats a vertex index") : TEXT("Triangle has zero area"),
					                    Chunk.Key.ToString(), TriIndex);
					continue;
				}
				const uint8 Area = Chunk.TriangleAreas.Num() ? Chunk.TriangleAreas[TriIndex] : CustomNavigation::Area::Walkable;
				const FVector& A = Chunk.Vertices[IA];
				const FVector& B = Chunk.Vertices[IB];
				const FVector& C = Chunk.Vertices[IC];
				if (Clipper.IsInside(A) && Clipper.IsInside(B) && Clipper.IsInside(C))
				{
					FCustomNavSnapshotClipper::AppendTriangleIndices(Base + IA, Base + IB, Base + IC, Area, Out);
					++KeptInChunk;
					continue;
				}
				KeptInChunk += Clipper.AppendClippedTriangle(A, B, C, Area, Out);
			}
			if (KeptInChunk > 0)
			{
				Out.Sources.Emplace(Chunk.Key, Chunk.Revision);
			}
		}

		if (IsCancelled(Cancellation))
		{
			return CancelSnapshot(Out);
		}
		if (Out.NumTriangles() == 0)
		{
			Diagnostics.Warning(ECustomNavDiagnosticCode::NoGeometry, StageValidate,
			                    DroppedDegenerate > 0
				                    ? FString::Printf(TEXT("No usable triangles (%d degenerate dropped)"), DroppedDegenerate)
				                    : FString(TEXT("Providers returned no triangles for the region")));
			return ECustomNavBuildStatus::NoGeometry;
		}

		return ECustomNavBuildStatus::Success;
	}

	ECustomNavBuildStatus BuildSnapshot(const FCustomNavBuildToken& Token, const FCustomNavSnapshotFrame& Frame,
		const FCustomNavBuildSettings& Settings, const TArray<FCustomNavGeometryChunk>& Chunks,
		FCustomNavBuildSnapshot& Out, FCustomNavDiagnostics& Diagnostics)
	{
		const FCustomNavSnapshotSources Sources{TConstArrayView<FCustomNavGeometryChunk>(Chunks)};
		return BuildSnapshotImpl(Token, Frame, Settings, Sources, Out, Diagnostics, nullptr);
	}

	ECustomNavBuildStatus BuildSnapshotFromSources(const FCustomNavBuildToken& Token,
		const FCustomNavSnapshotFrame& Frame, const FCustomNavBuildSettings& Settings,
		TConstArrayView<const FCustomNavGeometryChunk*> Chunks, FCustomNavBuildSnapshot& Out,
		FCustomNavDiagnostics& Diagnostics, const FCustomNavCancellation* Cancellation)
	{
		return BuildSnapshotImpl(Token, Frame, Settings, FCustomNavSnapshotSources(Chunks), Out, Diagnostics, Cancellation);
	}
}

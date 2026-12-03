// Created by Stalker7274

#include "Navigation/Internal/CustomNavigationSnapshot.h"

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

	static bool IsValidVolume(const FCustomNavSolidVolume& Volume)
	{
		if (Volume.Footprint.Num() < MinFootprintPoints || !FMath::IsFinite(Volume.MinZ) || !FMath::IsFinite(Volume.MaxZ) || Volume.MaxZ < Volume.MinZ)
		{
			return false;
		}
		for (const FVector2D& Point : Volume.Footprint)
		{
			if (!FMath::IsFinite(Point.X) || !FMath::IsFinite(Point.Y))
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * Cells of slack around the region kept when a solid is clipped; covers the padding MarkSolidVolumes adds. Applied
	 * per axis (CellSize horizontally, CellHeight vertically): one shared margin from the larger cell would still let a
	 * solid reach billions of height cells when CellSize is huge and CellHeight small.
	 */
	static constexpr double VolumeClipMarginCells = 4.0;

	/** One Sutherland-Hodgman step: keeps the part of a convex polygon with Point[Axis] <= Limit (or >= with bKeepAbove). */
	static void ClipPolygonToAxis(const TArray<FVector2D>& In, const int32 Axis, const double Limit, const bool bKeepAbove, TArray<FVector2D>& Out)
	{
		Out.Reset();
		const int32 Num = In.Num();
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FVector2D& A = In[Index];
			const FVector2D& B = In[(Index + 1) % Num];
			const double DistA = bKeepAbove ? A[Axis] - Limit : Limit - A[Axis];
			const double DistB = bKeepAbove ? B[Axis] - Limit : Limit - B[Axis];
			if (DistA >= 0.0)
			{
				Out.Add(A);
			}
			if ((DistA >= 0.0) != (DistB >= 0.0))
			{
				const double T = DistA / (DistA - DistB);
				FVector2D Cut = A + (B - A) * T;
				Cut[Axis] = Limit; // exact on the clip line
				Out.Add(Cut);
			}
		}
	}

	/**
	 * Clips a solid to the region (plus a few cells) in double precision and converts it to Recast space. Recast turns
	 * the prism bounds into grid indices with unchecked float->int casts, so a huge solid must never reach it as it is.
	 * Returns false if nothing of the solid is near the region.
	 */
	static bool ToSnapshotVolume(const FCustomNavSolidVolume& Volume, const FBox& Bounds, const FVector& Origin, const FVector& Margin,
	                             FCustomNavSnapshotVolume& Out)
	{
		const FBox Clip = Bounds.ExpandBy(Margin);
		const double MinZ = FMath::Max(Volume.MinZ, Clip.Min.Z);
		const double MaxZ = FMath::Min(Volume.MaxZ, Clip.Max.Z);
		if (MaxZ < MinZ)
		{
			return false;
		}
		TArray<FVector2D> Polygon = Volume.Footprint;
		TArray<FVector2D> Scratch;
		static constexpr int32 AxisX = 0;
		static constexpr int32 AxisY = 1;
		ClipPolygonToAxis(Polygon, AxisX, Clip.Min.X, true, Scratch);
		ClipPolygonToAxis(Scratch, AxisX, Clip.Max.X, false, Polygon);
		ClipPolygonToAxis(Polygon, AxisY, Clip.Min.Y, true, Scratch);
		ClipPolygonToAxis(Scratch, AxisY, Clip.Max.Y, false, Polygon);
		if (Polygon.Num() < MinFootprintPoints)
		{
			return false;
		}

		Out.Footprint.Reset(Polygon.Num() * 3);
		for (const FVector2D& Point : Polygon)
		{
			const FVector3f R = CustomNavigation::WorldToRecast(FVector(Point.X, Point.Y, Origin.Z), Origin);
			Out.Footprint.Add(R.X);
			Out.Footprint.Add(0.f);
			Out.Footprint.Add(R.Z);
		}
		Out.MinY = static_cast<float>(MinZ - Origin.Z);
		Out.MaxY = static_cast<float>(MaxZ - Origin.Z);
		Out.bSolidTop = Volume.bSolidTop;
		return true;
	}
}

FString FCustomNavBuildToken::ToString() const
{
	return FString::Printf(TEXT("world=%llu key=%s rev=%llu request=%llu instance=%llu origin=%llu inputs=%llu"),
	                       WorldLifetimeId, *Key.ToString(), DesiredRevision, RequestId, RegionInstanceId, OriginGeneration, InputGeneration);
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
		// Same rounding as rcCalcGridSize.
		OutWidth = static_cast<int64>(Size.X / Settings.CellSize + 0.5);
		OutDepth = static_cast<int64>(Size.Y / Settings.CellSize + 0.5);
		OutHeightCells = static_cast<int64>(FMath::CeilToDouble(Size.Z / Settings.CellHeight));
		return OutWidth > 0 && OutDepth > 0 && OutHeightCells > 0;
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
		using namespace CustomNavigationPrivate;
		Out = FCustomNavBuildSnapshot();
		const int32 ErrorsBefore = Diagnostics.ErrorCount;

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
			else if (bSettingsOk)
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
				else if (HeightCells > MaxHeightCells)
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::GridTooLarge, StageValidate,
					                  FString::Printf(TEXT("Bounds height is %lld cells, Recast supports at most %lld; increase CellHeight or reduce the height"),
					                                  HeightCells, MaxHeightCells));
				}
			}
		}

		// --- Chunk structure (cheap checks first, so nothing is copied for broken input) ---
		int64 TotalVertices = 0;
		int64 TotalTriangles = 0;
		for (const FCustomNavGeometryChunk& Chunk : Chunks)
		{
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
				if (Chunk.TriangleAreas[TriIndex] > CustomNavigation::Area::Max)
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::InvalidAreaId, StageValidate,
					                  FString::Printf(TEXT("Area id %d > %d"), Chunk.TriangleAreas[TriIndex], CustomNavigation::Area::Max), Source, TriIndex);
				}
			}
			for (int32 VertIndex = 0; VertIndex < Chunk.Vertices.Num(); ++VertIndex)
			{
				if (!IsFiniteVector(Chunk.Vertices[VertIndex]))
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::NonFiniteVertex, StageValidate,
					                  FString::Printf(TEXT("Vertex %d is not finite"), VertIndex), Source);
				}
			}
			for (int32 VolumeIndex = 0; VolumeIndex < Chunk.SolidVolumes.Num(); ++VolumeIndex)
			{
				if (!IsValidVolume(Chunk.SolidVolumes[VolumeIndex]))
				{
					Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSolidVolume, StageValidate,
					                  FString::Printf(TEXT("Solid volume %d is malformed"), VolumeIndex), Source);
				}
			}
			for (int32 i = 0; i < Chunk.Indices.Num(); ++i)
			{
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

		// --- Freeze ---
		Out.Token = Token;
		Out.Settings = Settings;
		Out.WorldBounds = WorldBounds;
		Out.WorldOrigin = WorldBounds.GetCenter();
		Out.RecastBoundsMin = WorldToRecast(WorldBounds.Min, Out.WorldOrigin);
		Out.RecastBoundsMax = WorldToRecast(WorldBounds.Max, Out.WorldOrigin);
		// Axis swap keeps min/max order (no axis is negated), but be explicit.
		const FVector3f MinCopy = Out.RecastBoundsMin;
		Out.RecastBoundsMin = FVector3f::Min(MinCopy, Out.RecastBoundsMax);
		Out.RecastBoundsMax = FVector3f::Max(MinCopy, Out.RecastBoundsMax);

		Out.Vertices.Reserve(static_cast<int32>(TotalVertices * 3));
		Out.Indices.Reserve(static_cast<int32>(TotalTriangles * 3));
		Out.TriangleAreas.Reserve(static_cast<int32>(TotalTriangles));
		Out.Sources.Reserve(Chunks.Num());

		const double HorizontalClipMargin = VolumeClipMarginCells * Settings.CellSize;
		const FVector VolumeClipMargin(HorizontalClipMargin, HorizontalClipMargin, VolumeClipMarginCells * Settings.CellHeight);
		int32 DroppedDegenerate = 0;
		for (const FCustomNavGeometryChunk& Chunk : Chunks)
		{
			for (const FCustomNavSolidVolume& Volume : Chunk.SolidVolumes)
			{
				FCustomNavSnapshotVolume SnapshotVolume;
				if (ToSnapshotVolume(Volume, Out.WorldBounds, Out.WorldOrigin, VolumeClipMargin, SnapshotVolume))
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
				const FVector3f R = WorldToRecast(V, Out.WorldOrigin);
				Out.Vertices.Add(R.X);
				Out.Vertices.Add(R.Y);
				Out.Vertices.Add(R.Z);
			}

			int32 KeptInChunk = 0;
			for (int32 TriIndex = 0; TriIndex < NumTris; ++TriIndex)
			{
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
				// Axis swap mirrors the space: (A, B, C) -> (A, C, B) keeps "up" faces up.
				Out.Indices.Add(Base + IA);
				Out.Indices.Add(Base + IC);
				Out.Indices.Add(Base + IB);
				Out.TriangleAreas.Add(Chunk.TriangleAreas.Num() ? Chunk.TriangleAreas[TriIndex] : CustomNavigation::Area::Walkable);
				++KeptInChunk;
			}
			if (KeptInChunk > 0)
			{
				Out.Sources.Emplace(Chunk.Key, Chunk.Revision);
			}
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
}

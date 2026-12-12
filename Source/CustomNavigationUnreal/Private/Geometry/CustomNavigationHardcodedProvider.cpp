// Created by Stalker7274

#include "Geometry/CustomNavigationHardcodedProvider.h"
#include "Geometry/CustomNavigationBoxGeometry.h"

namespace CustomNavigationPrivate
{
	static const FName HardcodedProviderCollectStage(TEXT("Collect"));
}

FCustomNavHardcodedGeometryProvider::FCustomNavHardcodedGeometryProvider(FName InDomain)
	: Domain(InDomain)
	, ObjectId(CityHash64(reinterpret_cast<const char*>(*InDomain.ToString()), InDomain.ToString().Len() * sizeof(TCHAR)))
{
}

uint32 FCustomNavHardcodedGeometryProvider::AddPlane(const FVector& Center, const FVector2D& HalfExtent, uint8 Area)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	FCustomNavBoxGeometry::MakePlaneTriangles(Center, HalfExtent, Vertices, Indices);
	TArray<uint8> Areas;
	if (Area != CustomNavigation::Area::Walkable)
	{
		Areas.Init(Area, Indices.Num() / 3);
	}
	return AddTriangles(MoveTemp(Vertices), MoveTemp(Indices), MoveTemp(Areas));
}

uint32 FCustomNavHardcodedGeometryProvider::AddBox(const FBox& Box, uint8 Area)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	FCustomNavBoxGeometry::MakeAxisAlignedBoxTriangles(Box, Vertices, Indices);
	TArray<uint8> Areas;
	if (Area != CustomNavigation::Area::Walkable)
	{
		Areas.Init(Area, Indices.Num() / 3);
	}
	return AddTriangles(MoveTemp(Vertices), MoveTemp(Indices), MoveTemp(Areas));
}

uint32 FCustomNavHardcodedGeometryProvider::AddTriangles(TArray<FVector> Vertices, TArray<int32> Indices, TArray<uint8> TriangleAreas)
{
	FShape& Shape = Shapes.AddDefaulted_GetRef();
	Shape.PartId = NextPartId++;
	Shape.Vertices = MoveTemp(Vertices);
	Shape.Indices = MoveTemp(Indices);
	Shape.Areas = MoveTemp(TriangleAreas);
	for (const FVector& V : Shape.Vertices)
	{
		if (!V.ContainsNaN())
		{
			Shape.Bounds += V;
		}
	}
	++Revision;
	return Shape.PartId;
}

void FCustomNavHardcodedGeometryProvider::AddDefaultTestScene(const FVector& Center, double HalfSize)
{
	const double S = HalfSize;
	const TArray<FBox> Obstacles = {
		// Tall blocks that cut holes into the floor navmesh (their tops become small separate islands).
		FBox(Center + FVector(-0.50 * S, -0.50 * S, 0.0), Center + FVector(-0.25 * S, -0.10 * S, 300.0)),
		FBox(Center + FVector(0.10 * S, 0.20 * S, 0.0), Center + FVector(0.45 * S, 0.40 * S, 300.0)),
		FBox(Center + FVector(0.30 * S, -0.60 * S, 0.0), Center + FVector(0.40 * S, -0.05 * S, 300.0)),
		// A low wide platform, higher than the default MaxClimb: its top is a separate walkable area.
		FBox(Center + FVector(-0.60 * S, 0.30 * S, 0.0), Center + FVector(-0.20 * S, 0.70 * S, 80.0)),
	};

	// Recast rasterizes surfaces, not volumes: a floor plane running under a closed box would stay walkable inside it
	// (enclosed by the box walls, with the box top as a ceiling). So the floor is built from rectangles around the
	// obstacle footprints instead of one plane.
	TArray<double> Xs = {Center.X - S, Center.X + S};
	TArray<double> Ys = {Center.Y - S, Center.Y + S};
	for (const FBox& Box : Obstacles)
	{
		Xs.Add(Box.Min.X); Xs.Add(Box.Max.X);
		Ys.Add(Box.Min.Y); Ys.Add(Box.Max.Y);
	}
	Xs.Sort(); Ys.Sort();
	TArray<FVector> FloorVertices;
	TArray<int32> FloorIndices;
	for (int32 i = 0; i + 1 < Xs.Num(); ++i)
	{
		for (int32 j = 0; j + 1 < Ys.Num(); ++j)
		{
			if (Xs[i + 1] - Xs[i] < UE_KINDA_SMALL_NUMBER || Ys[j + 1] - Ys[j] < UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const FVector2D CellCenter((Xs[i] + Xs[i + 1]) * 0.5, (Ys[j] + Ys[j + 1]) * 0.5);
			const bool bCovered = Obstacles.ContainsByPredicate([&CellCenter](const FBox& Box)
			{
				return CellCenter.X > Box.Min.X && CellCenter.X < Box.Max.X && CellCenter.Y > Box.Min.Y && CellCenter.Y < Box.Max.Y;
			});
			if (bCovered)
			{
				continue;
			}
			const int32 Base = FloorVertices.Num();
			FloorVertices.Add(FVector(Xs[i], Ys[j], Center.Z));
			FloorVertices.Add(FVector(Xs[i + 1], Ys[j], Center.Z));
			FloorVertices.Add(FVector(Xs[i + 1], Ys[j + 1], Center.Z));
			FloorVertices.Add(FVector(Xs[i], Ys[j + 1], Center.Z));
			FloorIndices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
		}
	}
	AddTriangles(MoveTemp(FloorVertices), MoveTemp(FloorIndices));

	for (const FBox& Box : Obstacles)
	{
		AddBox(Box);
	}
}

void FCustomNavHardcodedGeometryProvider::Clear()
{
	Shapes.Reset();
	++Revision;
}

void FCustomNavHardcodedGeometryProvider::ApplyWorldOriginShift(const FVector& Offset)
{
	for (FShape& Shape : Shapes)
	{
		for (FVector& V : Shape.Vertices)
		{
			V += Offset;
		}
		if (Shape.Bounds.IsValid)
		{
			Shape.Bounds = Shape.Bounds.ShiftBy(Offset);
		}
	}
	++Revision;
}

ECustomNavCollectStatus FCustomNavHardcodedGeometryProvider::CollectGeometry(const FCustomNavGeometryRequest& Request,
                                                                             FCustomNavGeometryCollector& Collector,
                                                                             FCustomNavDiagnostics& Diagnostics)
{
	if (bFailCollection)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::ProviderFailed, CustomNavigationPrivate::HardcodedProviderCollectStage,
			TEXT("Hardcoded provider was told to fail (test hook)"), GetDebugName());
		return ECustomNavCollectStatus::Failed;
	}

	for (const FShape& Shape : Shapes)
	{
		// Shapes with NaN-only vertices have invalid bounds; pass them on so validation can report them.
		if (Shape.Bounds.IsValid && Request.WorldBounds.IsValid && !Shape.Bounds.Intersect(Request.WorldBounds))
		{
			continue;
		}
		// AddChunk records its own diagnostic on failure; a malformed chunk fails the whole collection.
		if (!Collector.AddChunk(FCustomNavSourceKey(Domain, ObjectId, Shape.PartId), Revision, Shape.Vertices, Shape.Indices, Shape.Areas))
		{
			return ECustomNavCollectStatus::Failed;
		}
	}
	return ECustomNavCollectStatus::Success;
}

FString FCustomNavHardcodedGeometryProvider::GetDebugName() const
{
	return FString::Printf(TEXT("Hardcoded(%s)"), *Domain.ToString());
}

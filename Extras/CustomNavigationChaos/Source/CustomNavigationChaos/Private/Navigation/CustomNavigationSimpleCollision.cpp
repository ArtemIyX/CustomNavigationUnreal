// Created by Stalker7274

#include "Navigation/CustomNavigationSimpleCollision.h"
#include "Navigation/CustomNavigationConvexPart.h"
#include "Navigation/CustomNavigationConvexSolid.h"
#include "Navigation/CustomNavigationShapeTessellator.h"
#include "Navigation/CustomNavigationSimpleCollisionParams.h"
#include "Data/Struct/CustomNavigationStaticMeshGeometry.h"
// The Chaos shape headers behind this include call accessors deprecated in UE 5.6.
PRAGMA_DISABLE_DEPRECATION_WARNINGS
#include "PhysicsEngine/AggregateGeom.h"
#include "PhysicsEngine/BodySetup.h"
PRAGMA_ENABLE_DEPRECATION_WARNINGS

void FCustomNavSimpleCollision::BuildParts(
	const UBodySetup& BodySetup, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts)
{
	const FKAggregateGeom& AggGeom = BodySetup.AggGeom;
	OutParts.Reset();
	OutParts.Reserve(
		AggGeom.BoxElems.Num() + AggGeom.SphereElems.Num() + AggGeom.SphylElems.Num() + AggGeom.ConvexElems.Num());
	AddBoxes(AggGeom, Scale3D, OutParts);
	AddSpheres(AggGeom, Scale3D, OutParts);
	AddCapsules(AggGeom, Scale3D, OutParts);
	AddConvexes(AggGeom, Scale3D, OutParts);
}

void FCustomNavSimpleCollision::AppendParts(TConstArrayView<FCustomNavConvexPart> Parts,
	const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	OutGeometry.SolidVolumes.Reserve(OutGeometry.SolidVolumes.Num() + Parts.Num());
	for (const FCustomNavConvexPart& Part : Parts)
	{
		AppendPart(Part, Params, OutGeometry);
	}
}

uint64 FCustomNavSimpleCollision::ComputeStamp(const FKAggregateGeom& AggGeom)
{
	const FBox Box = AggGeom.CalcAABB(FTransform::Identity);
	const double Values[] = {
		static_cast<double>(AggGeom.GetElementCount()),
		Box.Min.X,
		Box.Min.Y,
		Box.Min.Z,
		Box.Max.X,
		Box.Max.Y,
		Box.Max.Z,
	};
	const uint64 OutlineStamp = CityHash64(reinterpret_cast<const char*>(Values), sizeof(Values));
	// Turning collision off on one element keeps the count and usually the outline.
	TArray<uint8> Flags;
	AppendEnabledFlags(AggGeom, Flags);
	return CityHash64WithSeed(reinterpret_cast<const char*>(Flags.GetData()), Flags.Num(), OutlineStamp);
}

int32 FCustomNavSimpleCollision::CountUnsupportedElements(const FKAggregateGeom& AggGeom)
{
	return AggGeom.TaperedCapsuleElems.Num() + AggGeom.LevelSetElems.Num() + AggGeom.SkinnedLevelSetElems.Num()
		 + AggGeom.MLLevelSetElems.Num() + AggGeom.SkinnedTriangleMeshElems.Num();
}

void FCustomNavSimpleCollision::AddBoxes(
	const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKBoxElem& Box : AggGeom.BoxElems)
	{
		if (Box.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const FKBoxElem Scaled = Box.GetFinalScaled(Scale3D, FTransform::Identity);
		FCustomNavShapeTessellator::MakeBox(FVector(Scaled.X, Scaled.Y, Scaled.Z) * HalfSize, Vertices, Indices);
		AddPart(FPart{Vertices, Indices, Scaled.GetTransform().ToMatrixWithScale()}, OutParts);
	}
}

void FCustomNavSimpleCollision::AddSpheres(
	const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKSphereElem& Sphere : AggGeom.SphereElems)
	{
		if (Sphere.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const FKSphereElem Scaled = Sphere.GetFinalScaled(Scale3D, FTransform::Identity);
		FCustomNavShapeTessellator::MakeCapsule(FMath::Abs(Scaled.Radius), 0.0, Vertices, Indices);
		AddPart(FPart{Vertices, Indices, FTranslationMatrix(Scaled.Center)}, OutParts);
	}
}

void FCustomNavSimpleCollision::AddCapsules(
	const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKSphylElem& Capsule : AggGeom.SphylElems)
	{
		if (Capsule.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const FKSphylElem Scaled = Capsule.GetFinalScaled(Scale3D, FTransform::Identity);
		const double HalfLength = HalfSize * FMath::Max(0.0, static_cast<double>(Scaled.Length));
		FCustomNavShapeTessellator::MakeCapsule(FMath::Abs(Scaled.Radius), HalfLength, Vertices, Indices);
		AddPart(FPart{Vertices, Indices, Scaled.GetTransform().ToMatrixWithScale()}, OutParts);
	}
}

void FCustomNavSimpleCollision::AddConvexes(
	const FKAggregateGeom& AggGeom, const FVector& Scale3D, TArray<FCustomNavConvexPart>& OutParts)
{
	const FScaleMatrix ScaleMatrix(Scale3D);
	for (const FKConvexElem& Convex : AggGeom.ConvexElems)
	{
		if (Convex.GetCollisionEnabled() == ECollisionEnabled::NoCollision || Convex.VertexData.Num() == 0)
		{
			continue;
		}
		// As matrices, so a rotated element under non-uniform component scale is sheared like the scaled physics body.
		const FMatrix ElementToComponent = Convex.GetTransform().ToMatrixWithScale() * ScaleMatrix;
		// Cooking fills IndexData (the engine navmesh needs it too); hulls built at runtime may lack it.
		if (Convex.IndexData.Num() > 0)
		{
			AddPart(FPart{Convex.VertexData, Convex.IndexData, ElementToComponent}, OutParts);
			continue;
		}
		const TArray<int32> Indices = Convex.GetChaosConvexIndices();
		AddPart(FPart{Convex.VertexData, Indices, ElementToComponent}, OutParts);
	}
}

void FCustomNavSimpleCollision::AddPart(const FPart& Part, TArray<FCustomNavConvexPart>& OutParts)
{
	const int32 NumVertices = Part.LocalVertices.Num();
	if (NumVertices == 0 || Part.LocalIndices.Num() == 0 || Part.LocalIndices.Num() % 3 != 0)
	{
		return;
	}
	FCustomNavConvexPart& Out = OutParts.AddDefaulted_GetRef();
	Out.Vertices.Reserve(NumVertices);
	for (const FVector& Vertex : Part.LocalVertices)
	{
		Out.Vertices.Add(Part.ElementToComponent.TransformPosition(Vertex));
	}
	Out.Indices.Reserve(Part.LocalIndices.Num());
	for (const int32 Index : Part.LocalIndices)
	{
		// An index outside the element is clamped to its range; validation would reject the whole build otherwise.
		Out.Indices.Add(FMath::Clamp(Index, 0, NumVertices - 1));
	}
	// A rotation and translation keep the winding, so the part can be oriented once here, before it is placed.
	FCustomNavConvexSolid::OrientOutward(Out.Vertices, Out.Indices);
}

void FCustomNavSimpleCollision::AppendPart(const FCustomNavConvexPart& Part,
	const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	// GetFinalScaled and the convex scale matrix have already applied the scale.
	const FTransform RigidToWorld(Params.ComponentToWorld.GetRotation(), Params.ComponentToWorld.GetTranslation());
	const int32 BaseVertex = OutGeometry.Vertices.Num();
	OutGeometry.Vertices.Reserve(BaseVertex + Part.Vertices.Num());
	for (const FVector& Vertex : Part.Vertices)
	{
		OutGeometry.Vertices.Add(RigidToWorld.TransformPosition(Vertex));
	}
	const TConstArrayView<FVector> WorldVertices(OutGeometry.Vertices.GetData() + BaseVertex, Part.Vertices.Num());
	FCustomNavSolidVolume Volume;
	const bool bIsObstacleOnly = Params.Area == CustomNavigation::Area::Null;
	if (FCustomNavConvexSolid::MakeSolidVolume(WorldVertices, Part.Indices, bIsObstacleOnly, Volume))
	{
		OutGeometry.SolidVolumes.Add(MoveTemp(Volume));
	}
	OutGeometry.Indices.Reserve(OutGeometry.Indices.Num() + Part.Indices.Num());
	for (const int32 Index : Part.Indices)
	{
		OutGeometry.Indices.Add(BaseVertex + Index);
	}
}

void FCustomNavSimpleCollision::AppendEnabledFlags(const FKAggregateGeom& AggGeom, TArray<uint8>& OutFlags)
{
	OutFlags.Reserve(AggGeom.GetElementCount());
	for (const FKBoxElem& Box : AggGeom.BoxElems)
	{
		OutFlags.Add(static_cast<uint8>(Box.GetCollisionEnabled()));
	}
	for (const FKSphereElem& Sphere : AggGeom.SphereElems)
	{
		OutFlags.Add(static_cast<uint8>(Sphere.GetCollisionEnabled()));
	}
	for (const FKSphylElem& Capsule : AggGeom.SphylElems)
	{
		OutFlags.Add(static_cast<uint8>(Capsule.GetCollisionEnabled()));
	}
	for (const FKConvexElem& Convex : AggGeom.ConvexElems)
	{
		OutFlags.Add(static_cast<uint8>(Convex.GetCollisionEnabled()));
	}
}

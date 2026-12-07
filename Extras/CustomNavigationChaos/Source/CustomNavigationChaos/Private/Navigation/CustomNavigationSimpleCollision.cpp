// Created by Stalker7274

#include "Navigation/CustomNavigationSimpleCollision.h"
#include "Navigation/CustomNavigationConvexSolid.h"
#include "Navigation/CustomNavigationShapeTessellator.h"
#include "Navigation/CustomNavigationSimpleCollisionParams.h"
#include "Navigation/CustomNavigationStaticMeshGeometry.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "PhysicsEngine/BodySetup.h"

void FCustomNavSimpleCollision::Extract(
	const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	if (!Params.BodySetup)
	{
		return;
	}
	AddBoxes(Params, OutGeometry);
	AddSpheres(Params, OutGeometry);
	AddCapsules(Params, OutGeometry);
	AddConvexes(Params, OutGeometry);
}

int32 FCustomNavSimpleCollision::CountUnsupportedElements(const FKAggregateGeom& AggGeom)
{
	return AggGeom.TaperedCapsuleElems.Num() + AggGeom.LevelSetElems.Num() + AggGeom.SkinnedLevelSetElems.Num()
		 + AggGeom.MLLevelSetElems.Num() + AggGeom.SkinnedTriangleMeshElems.Num();
}

void FCustomNavSimpleCollision::AddBoxes(
	const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	const FVector Scale3D = Params.ComponentToWorld.GetScale3D();
	const FTransform RigidToWorld = MakeRigidComponentToWorld(Params.ComponentToWorld);
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKBoxElem& Box : Params.BodySetup->AggGeom.BoxElems)
	{
		if (Box.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const FKBoxElem Scaled = Box.GetFinalScaled(Scale3D, FTransform::Identity);
		FCustomNavShapeTessellator::MakeBox(FVector(Scaled.X, Scaled.Y, Scaled.Z) * HalfSize, Vertices, Indices);
		const FPart Part{Vertices, Indices, (Scaled.GetTransform() * RigidToWorld).ToMatrixWithScale()};
		AddConvexPart(Part, Params, OutGeometry);
	}
}

void FCustomNavSimpleCollision::AddSpheres(
	const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	const FVector Scale3D = Params.ComponentToWorld.GetScale3D();
	const FTransform RigidToWorld = MakeRigidComponentToWorld(Params.ComponentToWorld);
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKSphereElem& Sphere : Params.BodySetup->AggGeom.SphereElems)
	{
		if (Sphere.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const FKSphereElem Scaled = Sphere.GetFinalScaled(Scale3D, FTransform::Identity);
		FCustomNavShapeTessellator::MakeCapsule(FMath::Abs(Scaled.Radius), 0.0, Vertices, Indices);
		const FPart Part{Vertices, Indices, (FTransform(Scaled.Center) * RigidToWorld).ToMatrixWithScale()};
		AddConvexPart(Part, Params, OutGeometry);
	}
}

void FCustomNavSimpleCollision::AddCapsules(
	const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	const FVector Scale3D = Params.ComponentToWorld.GetScale3D();
	const FTransform RigidToWorld = MakeRigidComponentToWorld(Params.ComponentToWorld);
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKSphylElem& Capsule : Params.BodySetup->AggGeom.SphylElems)
	{
		if (Capsule.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const FKSphylElem Scaled = Capsule.GetFinalScaled(Scale3D, FTransform::Identity);
		const double HalfLength = HalfSize * FMath::Max(0.0, static_cast<double>(Scaled.Length));
		FCustomNavShapeTessellator::MakeCapsule(FMath::Abs(Scaled.Radius), HalfLength, Vertices, Indices);
		const FPart Part{Vertices, Indices, (Scaled.GetTransform() * RigidToWorld).ToMatrixWithScale()};
		AddConvexPart(Part, Params, OutGeometry);
	}
}

void FCustomNavSimpleCollision::AddConvexes(
	const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	const FMatrix ComponentToWorld = Params.ComponentToWorld.ToMatrixWithScale();
	for (const FKConvexElem& Convex : Params.BodySetup->AggGeom.ConvexElems)
	{
		if (Convex.GetCollisionEnabled() == ECollisionEnabled::NoCollision || Convex.VertexData.Num() == 0)
		{
			continue;
		}
		// As matrices, so a rotated element under non-uniform component scale is sheared like the scaled physics body.
		const FMatrix ElementToWorld = Convex.GetTransform().ToMatrixWithScale() * ComponentToWorld;
		// Cooking fills IndexData (the engine navmesh needs it too); hulls built at runtime may lack it.
		if (Convex.IndexData.Num() > 0)
		{
			AddConvexPart(FPart{Convex.VertexData, Convex.IndexData, ElementToWorld}, Params, OutGeometry);
			continue;
		}
		const TArray<int32> Indices = Convex.GetChaosConvexIndices();
		AddConvexPart(FPart{Convex.VertexData, Indices, ElementToWorld}, Params, OutGeometry);
	}
}

void FCustomNavSimpleCollision::AddConvexPart(
	const FPart& Part, const FCustomNavSimpleCollisionParams& Params, FCustomNavStaticMeshGeometry& OutGeometry)
{
	const int32 NumVertices = Part.LocalVertices.Num();
	if (NumVertices == 0 || Part.LocalIndices.Num() == 0 || Part.LocalIndices.Num() % 3 != 0)
	{
		return;
	}
	TArray<FVector> Vertices;
	Vertices.Reserve(NumVertices);
	for (const FVector& Vertex : Part.LocalVertices)
	{
		Vertices.Add(Part.ElementToWorld.TransformPosition(Vertex));
	}
	TArray<int32> Indices;
	Indices.Reserve(Part.LocalIndices.Num());
	for (const int32 Index : Part.LocalIndices)
	{
		// An index outside the element is clamped to its range; validation would reject the whole build otherwise.
		Indices.Add(FMath::Clamp(Index, 0, NumVertices - 1));
	}
	FCustomNavConvexSolid::OrientOutward(Vertices, Indices);

	FCustomNavSolidVolume Volume;
	const bool bIsObstacleOnly = Params.Area == CustomNavigation::Area::Null;
	if (FCustomNavConvexSolid::MakeSolidVolume(Vertices, Indices, bIsObstacleOnly, Volume))
	{
		OutGeometry.SolidVolumes.Add(MoveTemp(Volume));
	}
	const int32 BaseVertex = OutGeometry.Vertices.Num();
	OutGeometry.Vertices.Append(Vertices);
	OutGeometry.Indices.Reserve(OutGeometry.Indices.Num() + Indices.Num());
	for (const int32 Index : Indices)
	{
		OutGeometry.Indices.Add(BaseVertex + Index);
	}
}

FTransform FCustomNavSimpleCollision::MakeRigidComponentToWorld(const FTransform& ComponentToWorld)
{
	return FTransform(ComponentToWorld.GetRotation(), ComponentToWorld.GetTranslation());
}

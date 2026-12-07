// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshCollision.h"
#include "Navigation/CustomNavigationCollisionExtractParams.h"
#include "Navigation/CustomNavigationCollisionGeometry.h"
#include "Navigation/CustomNavigationConvexSolid.h"
#include "Navigation/CustomNavigationShapeTessellator.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "PhysicsEngine/BodySetup.h"

void FCustomNavStaticMeshCollision::Extract(
	const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry)
{
	OutGeometry = FCustomNavCollisionGeometry();
	if (!Params.BodySetup)
	{
		return;
	}
	OutGeometry.NumUnsupportedElements = CountUnsupportedElements(Params.BodySetup->AggGeom);
	bool bIsFallback = false;
	if (ShouldUseComplex(Params, bIsFallback))
	{
		AddTriangleMeshes(Params, OutGeometry);
		OutGeometry.bFellBackToComplex = bIsFallback && OutGeometry.Indices.Num() > 0;
		// Complex collision replaces the simple shapes, so their unsupported kinds do not matter.
		OutGeometry.NumUnsupportedElements = 0;
		return;
	}
	AddSimpleShapes(Params, OutGeometry);
}

bool FCustomNavStaticMeshCollision::HasSupportedSimpleShapes(const FKAggregateGeom& AggGeom)
{
	return AggGeom.BoxElems.Num() > 0 || AggGeom.SphereElems.Num() > 0 || AggGeom.SphylElems.Num() > 0
		|| AggGeom.ConvexElems.Num() > 0;
}

bool FCustomNavStaticMeshCollision::ShouldUseComplex(
	const FCustomNavCollisionExtractParams& Params, bool& bOutIsFallback)
{
	bOutIsFallback = false;
	if (Params.Source == ECustomNavMeshCollisionSource::ComplexOnly)
	{
		return true;
	}
	if (Params.Source == ECustomNavMeshCollisionSource::SimpleOnly)
	{
		return false;
	}
	if (Params.BodySetup->GetCollisionTraceFlag() == CTF_UseComplexAsSimple)
	{
		return true;
	}
	bOutIsFallback = !HasSupportedSimpleShapes(Params.BodySetup->AggGeom);
	return bOutIsFallback;
}

void FCustomNavStaticMeshCollision::AddSimpleShapes(
	const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry)
{
	AddBoxes(Params, OutGeometry);
	AddSpheres(Params, OutGeometry);
	AddCapsules(Params, OutGeometry);
	AddConvexes(Params, OutGeometry);
	if (OutGeometry.Indices.Num() > 0)
	{
		OutGeometry.Kind = ECustomNavCollisionKind::Simple;
	}
}

void FCustomNavStaticMeshCollision::AddBoxes(
	const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKBoxElem& Box : Params.BodySetup->AggGeom.BoxElems)
	{
		if (Box.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		// FKBoxElem stores full sizes; a negative one would only mirror the corners, which OrientOutward handles.
		FCustomNavShapeTessellator::MakeBox(FVector(Box.X, Box.Y, Box.Z) * 0.5, Vertices, Indices);
		AddConvexPart(
			Vertices, Indices, MakeElementToWorld(Box.GetTransform(), Params.ComponentToWorld), Params, OutGeometry);
	}
}

void FCustomNavStaticMeshCollision::AddSpheres(
	const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKSphereElem& Sphere : Params.BodySetup->AggGeom.SphereElems)
	{
		if (Sphere.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		FCustomNavShapeTessellator::MakeCapsule(FMath::Abs(Sphere.Radius), 0.0, Vertices, Indices);
		AddConvexPart(
			Vertices, Indices, MakeElementToWorld(Sphere.GetTransform(), Params.ComponentToWorld), Params, OutGeometry);
	}
}

void FCustomNavStaticMeshCollision::AddCapsules(
	const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (const FKSphylElem& Capsule : Params.BodySetup->AggGeom.SphylElems)
	{
		if (Capsule.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const double HalfLength = 0.5 * FMath::Max(0.0, static_cast<double>(Capsule.Length));
		FCustomNavShapeTessellator::MakeCapsule(FMath::Abs(Capsule.Radius), HalfLength, Vertices, Indices);
		AddConvexPart(Vertices, Indices, MakeElementToWorld(Capsule.GetTransform(), Params.ComponentToWorld), Params,
			OutGeometry);
	}
}

void FCustomNavStaticMeshCollision::AddConvexes(
	const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry)
{
	for (const FKConvexElem& Convex : Params.BodySetup->AggGeom.ConvexElems)
	{
		if (Convex.GetCollisionEnabled() == ECollisionEnabled::NoCollision || Convex.VertexData.Num() == 0)
		{
			continue;
		}
		const FMatrix ElementToWorld = MakeElementToWorld(Convex.GetTransform(), Params.ComponentToWorld);
		// Cooking fills IndexData (the engine navmesh needs it too); hulls built at runtime may lack it.
		if (Convex.IndexData.Num() > 0)
		{
			AddConvexPart(Convex.VertexData, Convex.IndexData, ElementToWorld, Params, OutGeometry);
			continue;
		}
		const TArray<int32> Indices = Convex.GetChaosConvexIndices();
		AddConvexPart(Convex.VertexData, Indices, ElementToWorld, Params, OutGeometry);
	}
}

void FCustomNavStaticMeshCollision::AddConvexPart(TConstArrayView<FVector> LocalVertices,
	TConstArrayView<int32> LocalIndices, const FMatrix& ElementToWorld, const FCustomNavCollisionExtractParams& Params,
	FCustomNavCollisionGeometry& OutGeometry)
{
	if (LocalIndices.Num() == 0 || LocalIndices.Num() % 3 != 0)
	{
		return;
	}
	const int32 BaseVertex = OutGeometry.Vertices.Num();
	const int32 BaseIndex = OutGeometry.Indices.Num();
	OutGeometry.Vertices.Reserve(BaseVertex + LocalVertices.Num());
	for (const FVector& Vertex : LocalVertices)
	{
		OutGeometry.Vertices.Add(ElementToWorld.TransformPosition(Vertex));
	}
	OutGeometry.Indices.Reserve(BaseIndex + LocalIndices.Num());
	for (const int32 Index : LocalIndices)
	{
		// An index outside the element is clamped to its range; validation would reject the whole build otherwise.
		OutGeometry.Indices.Add(BaseVertex + FMath::Clamp(Index, 0, LocalVertices.Num() - 1));
	}

	const TArrayView<int32> PartIndices(OutGeometry.Indices.GetData() + BaseIndex, LocalIndices.Num());
	FCustomNavConvexSolid::OrientOutward(OutGeometry.Vertices, PartIndices);
	FCustomNavSolidVolume Volume;
	const bool bIsObstacleOnly = Params.Area == CustomNavigation::Area::Null;
	if (FCustomNavConvexSolid::MakeSolidVolume(
			OutGeometry.Vertices, PartIndices, bIsObstacleOnly, Params.MaxSlopeDegrees, Volume))
	{
		OutGeometry.SolidVolumes.Add(MoveTemp(Volume));
	}
}

void FCustomNavStaticMeshCollision::AddTriangleMeshes(
	const FCustomNavCollisionExtractParams& Params, FCustomNavCollisionGeometry& OutGeometry)
{
	for (const Chaos::FTriangleMeshImplicitObjectPtr& TriangleMesh : Params.BodySetup->TriMeshGeometries)
	{
		if (TriangleMesh.IsValid())
		{
			AddTriangleMesh(*TriangleMesh.GetReference(), Params.ComponentToWorld, OutGeometry);
		}
	}
	if (OutGeometry.Indices.Num() > 0)
	{
		OutGeometry.Kind = ECustomNavCollisionKind::Complex;
	}
}

void FCustomNavStaticMeshCollision::AddTriangleMesh(const Chaos::FTriangleMeshImplicitObject& TriangleMesh,
	const FTransform& ComponentToWorld, FCustomNavCollisionGeometry& OutGeometry)
{
	const Chaos::FTriangleMeshImplicitObject::ParticlesType& Particles = TriangleMesh.Particles();
	const int32 NumVertices = static_cast<int32>(Particles.Size());
	const int32 BaseVertex = OutGeometry.Vertices.Num();
	OutGeometry.Vertices.Reserve(BaseVertex + NumVertices);
	for (int32 Index = 0; Index < NumVertices; ++Index)
	{
		OutGeometry.Vertices.Add(ComponentToWorld.TransformPosition(FVector(Particles.GetX(Index))));
	}

	// Chaos cooking stores triangles counter-clockwise by the right-hand rule, i.e. with outward normals, which is the
	// collector's winding; a mirroring transform flips them.
	const bool bIsMirrored = ComponentToWorld.GetDeterminant() < 0.0;
	const Chaos::FTrimeshIndexBuffer& Elements = TriangleMesh.Elements();
	if (Elements.RequiresLargeIndices())
	{
		AppendTriangleIndices(Elements.GetLargeIndexBuffer(), BaseVertex, bIsMirrored, OutGeometry.Indices);
		return;
	}
	AppendTriangleIndices(Elements.GetSmallIndexBuffer(), BaseVertex, bIsMirrored, OutGeometry.Indices);
}

template <typename IndexTripleType>
void FCustomNavStaticMeshCollision::AppendTriangleIndices(
	const TArray<IndexTripleType>& Triangles, const int32 BaseVertex, const bool bIsMirrored, TArray<int32>& OutIndices)
{
	static constexpr int32 SecondCorner = 1;
	static constexpr int32 ThirdCorner = 2;
	const int32 Second = bIsMirrored ? ThirdCorner : SecondCorner;
	const int32 Third = bIsMirrored ? SecondCorner : ThirdCorner;
	OutIndices.Reserve(OutIndices.Num() + Triangles.Num() * 3);
	for (const IndexTripleType& Triangle : Triangles)
	{
		OutIndices.Add(BaseVertex + static_cast<int32>(Triangle[0]));
		OutIndices.Add(BaseVertex + static_cast<int32>(Triangle[Second]));
		OutIndices.Add(BaseVertex + static_cast<int32>(Triangle[Third]));
	}
}

int32 FCustomNavStaticMeshCollision::CountUnsupportedElements(const FKAggregateGeom& AggGeom)
{
	return AggGeom.TaperedCapsuleElems.Num() + AggGeom.LevelSetElems.Num() + AggGeom.SkinnedLevelSetElems.Num()
		 + AggGeom.MLLevelSetElems.Num() + AggGeom.SkinnedTriangleMeshElems.Num();
}

FMatrix FCustomNavStaticMeshCollision::MakeElementToWorld(
	const FTransform& ElementTransform, const FTransform& ComponentToWorld)
{
	// As matrices, so a rotated element under non-uniform component scale is sheared like the real body.
	return ElementTransform.ToMatrixWithScale() * ComponentToWorld.ToMatrixWithScale();
}

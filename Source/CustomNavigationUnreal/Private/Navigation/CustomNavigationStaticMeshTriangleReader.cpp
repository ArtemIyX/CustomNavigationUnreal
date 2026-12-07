// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshTriangleReader.h"
#include "Navigation/CustomNavigationMeshCollisionData.h"
#include "Navigation/CustomNavigationMeshTriangles.h"
#include "Engine/StaticMesh.h"
#include "Interface_CollisionDataProviderCore.h"
#include "PhysicsEngine/BodySetup.h"

bool FCustomNavStaticMeshTriangleReader::bSimulateCookedBuild = false;

ECustomNavMeshTriangleStatus FCustomNavStaticMeshTriangleReader::Read(
	UStaticMesh& Mesh, FCustomNavMeshTriangles& OutTriangles)
{
	if (IsCompiling(Mesh))
	{
		return ECustomNavMeshTriangleStatus::Compiling;
	}
	if (!IsCookedRead())
	{
		return ReadLive(Mesh, OutTriangles) ? ECustomNavMeshTriangleStatus::Success
											: ECustomNavMeshTriangleStatus::NoTriangles;
	}
	if (ReadBaked(Mesh, OutTriangles))
	{
		return ECustomNavMeshTriangleStatus::Success;
	}
	// Without CPU access the engine only logs a warning and returns nothing, so the live read is not even tried.
	if (Mesh.bAllowCPUAccess && ReadLive(Mesh, OutTriangles))
	{
		return ECustomNavMeshTriangleStatus::Success;
	}
	return ECustomNavMeshTriangleStatus::NotBaked;
}

bool FCustomNavStaticMeshTriangleReader::ReadLive(UStaticMesh& Mesh, FCustomNavMeshTriangles& OutTriangles)
{
	OutTriangles = FCustomNavMeshTriangles();
	// GetPhysicsTriMeshData asserts valid render data on the mesh it reads.
	if (!CanReadLive(Mesh))
	{
		return false;
	}
	const UBodySetup* BodySetup = Mesh.GetBodySetup();
	const bool bUseAllTriData = BodySetup && BodySetup->bMeshCollideAll;
	FTriMeshCollisionData Data;
	if (!Mesh.GetPhysicsTriMeshData(&Data, bUseAllTriData))
	{
		return false;
	}
	// Static mesh triangles face the other way; physics cooking swaps two corners when bFlipNormals is set.
	const bool bFlip = Data.bFlipNormals;
	OutTriangles.Vertices = MoveTemp(Data.Vertices);
	OutTriangles.Indices.Reserve(Data.Indices.Num() * 3);
	for (const FTriIndices& Triangle : Data.Indices)
	{
		OutTriangles.Indices.Add(Triangle.v0);
		OutTriangles.Indices.Add(bFlip ? Triangle.v2 : Triangle.v1);
		OutTriangles.Indices.Add(bFlip ? Triangle.v1 : Triangle.v2);
	}
	ComputeBounds(OutTriangles);
	return OutTriangles.Indices.Num() > 0;
}

bool FCustomNavStaticMeshTriangleReader::ReadBaked(const UStaticMesh& Mesh, FCustomNavMeshTriangles& OutTriangles)
{
	OutTriangles = FCustomNavMeshTriangles();
	const TArray<UAssetUserData*>* UserData = Mesh.GetAssetUserDataArray();
	if (!UserData)
	{
		return false;
	}
	const UCustomNavMeshCollisionData* Baked = nullptr;
	for (const UAssetUserData* Entry : *UserData)
	{
		Baked = Cast<UCustomNavMeshCollisionData>(Entry);
		if (Baked)
		{
			break;
		}
	}
	if (!Baked || Baked->Indices.Num() == 0 || Baked->Indices.Num() % 3 != 0)
	{
		return false;
	}
	const int32 NumVertices = Baked->Vertices.Num();
	for (const int32 Index : Baked->Indices)
	{
		if (Index < 0 || Index >= NumVertices)
		{
			return false;
		}
	}
	OutTriangles.Vertices = Baked->Vertices;
	OutTriangles.Indices = Baked->Indices;
	ComputeBounds(OutTriangles);
	return true;
}

bool FCustomNavStaticMeshTriangleReader::CanReadLive(const UStaticMesh& Mesh)
{
	return !IsCompiling(Mesh) && GetTriangleSourceMesh(Mesh).HasValidRenderData();
}

bool FCustomNavStaticMeshTriangleReader::IsCompiling(const UStaticMesh& Mesh)
{
	return Mesh.IsCompiling() || GetTriangleSourceMesh(Mesh).IsCompiling();
}

uint64 FCustomNavStaticMeshTriangleReader::ComputeStamp(const UStaticMesh& Mesh)
{
	const UBodySetup* BodySetup = Mesh.GetBodySetup();
	const UStaticMesh& Source = GetTriangleSourceMesh(Mesh);
	const TArray<UAssetUserData*>* UserData = Mesh.GetAssetUserDataArray();
	// Pointers stand for a rebuild: building a mesh replaces its render data.
	const uint64 Values[] = {
		BodySetup ? GetTypeHash(BodySetup->BodySetupGuid) : 0,
		static_cast<uint64>(BodySetup && BodySetup->bMeshCollideAll),
		static_cast<uint64>(static_cast<uint32>(Mesh.LODForCollision)),
		static_cast<uint64>(Mesh.bAllowCPUAccess),
		reinterpret_cast<uint64>(Mesh.GetRenderData()),
		reinterpret_cast<uint64>(&Source),
		reinterpret_cast<uint64>(Source.GetRenderData()),
		static_cast<uint64>(UserData ? UserData->Num() : 0),
		static_cast<uint64>(IsCookedRead()),
	};
	return CityHash64(reinterpret_cast<const char*>(Values), sizeof(Values));
}

void FCustomNavStaticMeshTriangleReader::SetSimulateCookedBuild(const bool bInSimulate)
{
	FCustomNavStaticMeshTriangleReader::bSimulateCookedBuild = bInSimulate;
}

bool FCustomNavStaticMeshTriangleReader::IsCookedRead()
{
#if WITH_EDITORONLY_DATA
	return FCustomNavStaticMeshTriangleReader::bSimulateCookedBuild;
#else
	return true;
#endif
}

const UStaticMesh& FCustomNavStaticMeshTriangleReader::GetTriangleSourceMesh(const UStaticMesh& Mesh)
{
#if WITH_EDITORONLY_DATA
	// GetPhysicsTriMeshData follows the override one level deep, in the editor only.
	if (Mesh.ComplexCollisionMesh && Mesh.ComplexCollisionMesh != &Mesh)
	{
		return *Mesh.ComplexCollisionMesh;
	}
#endif
	return Mesh;
}

void FCustomNavStaticMeshTriangleReader::ComputeBounds(FCustomNavMeshTriangles& InOutTriangles)
{
	InOutTriangles.Bounds = FBox(ForceInit);
	for (const FVector3f& Vertex : InOutTriangles.Vertices)
	{
		InOutTriangles.Bounds += FVector(Vertex);
	}
}

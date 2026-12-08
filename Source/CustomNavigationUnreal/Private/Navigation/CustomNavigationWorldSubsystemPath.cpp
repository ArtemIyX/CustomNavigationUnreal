// Created by Stalker7274

#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Navigation/CustomNavigationPathQuery.h"
#include "Navigation/CustomNavigationPathRequest.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/Internal/CustomNavigationDetourMesh.h"

FCustomNavPathResult UCustomNavigationWorldSubsystem::FindPath(const FCustomNavPathRequest& Request) const
{
	check(IsInGameThread());
	FCustomNavPathResult Result;
	if (!Request.IsValid())
	{
		Result.Status = ECustomNavPathStatus::InvalidInput;
		return Result;
	}
	const FCustomNavRegionMeshPtr Mesh = FindQueryableMesh(Request.Key);
	if (!Mesh.IsValid())
	{
		Result.Status = ECustomNavPathStatus::MeshUnavailable;
		return Result;
	}
	Result = PathQuery->FindPath(*Mesh->DetourMesh, Request);
	if (Result.Status != ECustomNavPathStatus::InvalidInput)
	{
		Result.Revision = Mesh->Revision;
	}
	return Result;
}

FCustomNavRegionMeshPtr UCustomNavigationWorldSubsystem::FindQueryableMesh(const FCustomNavRegionKey& Key) const
{
	if (bClosing || !PathQuery.IsValid())
	{
		return nullptr;
	}
	// Stale meshes are never searched: a route on an outdated mesh could cross geometry that has since appeared.
	FCustomNavRegionMeshPtr Mesh = GetPublishedRegion(Key, false);
	if (!Mesh.IsValid() || !Mesh->DetourMesh.IsValid())
	{
		return nullptr;
	}
	return Mesh;
}

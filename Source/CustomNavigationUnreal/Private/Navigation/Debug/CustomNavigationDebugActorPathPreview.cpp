// Created by Stalker7274

#include "Navigation/Debug/CustomNavigationDebugActor.h"
#include "Navigation/Debug/CustomNavigationDebugComponent.h"
#include "Navigation/Debug/CustomNavigationDebugPath.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"

const FColor ACustomNavigationDebugActor::PathCompleteColor(40, 220, 90);
const FColor ACustomNavigationDebugActor::PathPartialColor(255, 160, 0);
const FColor ACustomNavigationDebugActor::PathFailedColor(230, 40, 40);

void ACustomNavigationDebugActor::PreviewPath()
{
	bIsPathPreviewShown = true;
	BindToSubsystem();
	RefreshPathPreview();
}

void ACustomNavigationDebugActor::ClearPathPreview()
{
	bIsPathPreviewShown = false;
	LastPathResult = FCustomNavPathResult();
	LastPathStatus = LastPathResult.Status;
	LastPathSummary.Reset();
	DebugDraw->ClearPath();
}

void ACustomNavigationDebugActor::HandleRegionMeshInvalidated(const FCustomNavRegionKey& Key)
{
	if (Key == GetRegionKey())
	{
		RefreshPathPreview();
	}
	if (Key == RequestedKey)
	{
		RefreshPendingTiles();
	}
}

void ACustomNavigationDebugActor::RefreshPathPreview()
{
	if (!bIsPathPreviewShown)
	{
		return;
	}
	const FCustomNavPathRequest Request = MakePathPreviewRequest();
	LastPathResult = FindPreviewPath(Request);
	UpdatePathPreviewDrawing(Request);
}

void ACustomNavigationDebugActor::InvalidatePathPreviewForWorldShift(const FVector& Offset)
{
	if (!bIsPathPreviewShown)
	{
		return;
	}
	// The subsystem may still hold the old frame, and the actor's attachment parent may not have shifted yet.
	FCustomNavPathRequest Request = MakePathPreviewRequest();
	LastPathResult = FCustomNavPathResult();
	LastPathResult.Status = Request.IsValid() ? ECustomNavPathStatus::MeshUnavailable : ECustomNavPathStatus::InvalidInput;
	const TOptional<FCustomNavDebugPath>& DrawnPath = DebugDraw->GetPath();
	if (DrawnPath.IsSet() && !Request.Start.ContainsNaN() && !Request.Goal.ContainsNaN())
	{
		Request.Start = DrawnPath->RequestedStart + Offset;
		Request.Goal = DrawnPath->RequestedGoal + Offset;
	}
	UpdatePathPreviewDrawing(Request);
}

void ACustomNavigationDebugActor::UpdatePathPreviewDrawing(const FCustomNavPathRequest& Request)
{
	LastPathStatus = LastPathResult.Status;
	LastPathSummary = MakePathSummary(LastPathResult);
	DebugDraw->SetPath(MakeDebugPath(Request, LastPathResult));
}

FCustomNavPathRequest ACustomNavigationDebugActor::MakePathPreviewRequest() const
{
	const FTransform& ActorTransform = GetActorTransform();
	FCustomNavPathRequest Request;
	Request.Key = GetRegionKey();
	Request.Start = ActorTransform.TransformPosition(PathStart);
	Request.Goal = ActorTransform.TransformPosition(PathGoal);
	Request.ProjectionExtent = PathProjectionExtent;
	return Request;
}

FCustomNavPathResult ACustomNavigationDebugActor::FindPreviewPath(const FCustomNavPathRequest& Request) const
{
	const UCustomNavigationWorldSubsystem* Subsystem = UCustomNavigationWorldSubsystem::Get(GetWorld());
	if (Subsystem == nullptr)
	{
		FCustomNavPathResult Result;
		Result.Status = ECustomNavPathStatus::MeshUnavailable;
		return Result;
	}
	return Subsystem->FindPath(Request);
}

FCustomNavDebugPath ACustomNavigationDebugActor::MakeDebugPath(
	const FCustomNavPathRequest& Request, const FCustomNavPathResult& Result)
{
	FCustomNavDebugPath Path;
	Path.RequestedStart = Request.Start;
	Path.RequestedGoal = Request.Goal;
	Path.Waypoints = Result.Waypoints;
	if (Result.Status == ECustomNavPathStatus::Complete)
	{
		Path.Color = PathCompleteColor;
	}
	else if (Result.Status == ECustomNavPathStatus::Partial)
	{
		Path.Color = PathPartialColor;
	}
	else
	{
		Path.Color = PathFailedColor;
	}
	return Path;
}

FString ACustomNavigationDebugActor::MakePathSummary(const FCustomNavPathResult& Result)
{
	const FString StatusName =
		StaticEnum<ECustomNavPathStatus>()->GetNameStringByValue(static_cast<int64>(Result.Status));
	return FString::Printf(TEXT("%s | revision %llu | %d waypoints | %.0f cm"), *StatusName, Result.Revision,
		Result.Waypoints.Num(), ComputePathLength(Result.Waypoints));
}

double ACustomNavigationDebugActor::ComputePathLength(const TArray<FVector>& Waypoints)
{
	double Length = 0.0;
	for (int32 PointIndex = 1; PointIndex < Waypoints.Num(); ++PointIndex)
	{
		Length += FVector::Dist(Waypoints[PointIndex - 1], Waypoints[PointIndex]);
	}
	return Length;
}

// Created by Stalker7274

#include "Tests/CustomNavigationTileMovingObstacle.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTileMovingObstacle::FCustomNavTileMovingObstacle(const FCustomNavTileTestEnv& InEnv, const FVector& InCenter)
	: Env(InEnv)
	, Center(InCenter)
{
}

void FCustomNavTileMovingObstacle::MoveTo(const int32 Frame)
{
	const FBox OldBounds = Bounds;
	Env.GetProvider().Clear();
	Env.AddFloor(Center, FCustomNavTileTestEnv::TileSize);
	Bounds = Env.AddObstacle(GetPosition(Frame), FVector2D(HalfSize));
	// Invalid bounds are ignored, so the first move reports only the new place.
	Env.GetSubsystem().InvalidateGeometry(OldBounds);
	Env.GetSubsystem().InvalidateGeometry(Bounds);
}

FVector FCustomNavTileMovingObstacle::GetPosition(const int32 Frame) const
{
	const double Distance = FMath::Fmod(Frame * StepPerFrame, 2.0 * TravelLength);
	const double FromStart = Distance < TravelLength ? Distance : 2.0 * TravelLength - Distance;
	return Center + FVector(0.0, FromStart - TravelLength / 2.0, 0.0);
}

#endif

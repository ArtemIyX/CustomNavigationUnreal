// Created by Stalker7274

#include "Tests/CustomNavigationTileBuildListener.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTileBuildListener::FCustomNavTileBuildListener(
	UCustomNavigationWorldSubsystem& InSubsystem, const FCustomNavRegionKey& InKey)
	: Subsystem(InSubsystem)
	, Key(InKey)
{
	Handle = Subsystem.OnRegionBuildFinished.AddRaw(this, &FCustomNavTileBuildListener::OnBuildFinished);
}

FCustomNavTileBuildListener::~FCustomNavTileBuildListener()
{
	Subsystem.OnRegionBuildFinished.Remove(Handle);
}

void FCustomNavTileBuildListener::Reset()
{
	PublishedRevisions.Reset();
	NumFinished = 0;
}

void FCustomNavTileBuildListener::OnBuildFinished(
	const FCustomNavRegionKey& FinishedKey, const FCustomNavRegionStatus& Status)
{
	if (FinishedKey != Key)
	{
		return;
	}
	++NumFinished;
	if (Status.LastOutcome == ECustomNavBuildStatus::Success)
	{
		PublishedRevisions.Add(Status.PublishedRevision);
	}
}

#endif

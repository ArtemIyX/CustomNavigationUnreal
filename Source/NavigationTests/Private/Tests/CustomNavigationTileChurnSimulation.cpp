// Created by Stalker7274

#include "Tests/CustomNavigationTileChurnSimulation.h"
#include "Tests/CustomNavigationTileChurnEdit.h"
#include "Tests/CustomNavigationTileChurnReport.h"
#include "Tests/CustomNavigationTileTestClock.h"
#include "Tests/CustomNavigationTileTestEnv.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTileChurnSimulation::FCustomNavTileChurnSimulation(
	const FCustomNavTileTestEnv& InEnv, const FCustomNavRegionKey& InKey)
	: Env(InEnv)
	, Key(InKey)
	, Time(MakeShared<double>(0.0))
{
	Env.GetSubsystem().SetClockForTesting(FCustomNavTileTestClock{Time});
	Env.GetSubsystem().SetSchedulingPolicy(FCustomNavSchedulingPolicy());
}

void FCustomNavTileChurnSimulation::BeginFrame()
{
	*Time += 1.0 / FramesPerSecond;
}

void FCustomNavTileChurnSimulation::EndFrame()
{
	Env.RunJobs();
	Env.Flush();
}

FCustomNavTileChurnReport FCustomNavTileChurnSimulation::Run(const double Seconds, const FCustomNavTileChurnEdit& Edit)
{
	const UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const int32 NumFrames = CountFrames(Seconds);
	const int32 JobsBefore = Subsystem.GetLaunchedJobCount();
	FCustomNavRegionMeshPtr Latest = Subsystem.GetPublishedRegion(Key, true);
	FCustomNavTileChurnReport Report;
	int32 LatestFrame = 0;
	for (int32 Frame = 0; Frame < NumFrames; ++Frame)
	{
		BeginFrame();
		ApplyEdit(Edit, Frame);
		EndFrame();
		const FCustomNavRegionMeshPtr Mesh = Subsystem.GetPublishedRegion(Key, true);
		if (Mesh == Latest)
		{
			continue;
		}
		Report.LongestGap = FMath::Max(Report.LongestGap, (Frame - LatestFrame) / FramesPerSecond);
		++Report.NumPublished;
		Latest = Mesh;
		LatestFrame = Frame;
	}
	Report.LongestGap = FMath::Max(Report.LongestGap, (NumFrames - LatestFrame) / FramesPerSecond);
	Report.NumJobs = Subsystem.GetLaunchedJobCount() - JobsBefore;
	return Report;
}

FCustomNavTileChurnReport FCustomNavTileChurnSimulation::RunQuiet(const double Seconds)
{
	return Run(Seconds, FCustomNavTileChurnEdit());
}

bool FCustomNavTileChurnSimulation::RunUntilDiscarded(const FCustomNavTileChurnEdit& Edit, const int32 Count)
{
	const UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const int32 Target = Subsystem.GetRegionStatus(Key).DiscardedCompletions + Count;
	const int32 MaxFrames = CountFrames(MaxWaitSeconds);
	for (int32 Frame = 0; Frame < MaxFrames; ++Frame)
	{
		BeginFrame();
		ApplyEdit(Edit, Frame);
		EndFrame();
		if (Subsystem.GetRegionStatus(Key).DiscardedCompletions >= Target)
		{
			return true;
		}
	}
	return false;
}

int32 FCustomNavTileChurnSimulation::CountFrames(const double Seconds)
{
	return FMath::RoundToInt32(Seconds * FramesPerSecond);
}

void FCustomNavTileChurnSimulation::ApplyEdit(const FCustomNavTileChurnEdit& Edit, const int32 Frame) const
{
	if (Edit.FramePeriod > 0 && Frame % Edit.FramePeriod == 0)
	{
		Env.GetSubsystem().InvalidateGeometry(Edit.Bounds);
	}
}

#endif

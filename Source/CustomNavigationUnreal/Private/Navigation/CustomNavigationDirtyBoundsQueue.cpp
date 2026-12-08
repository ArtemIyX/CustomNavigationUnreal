// Created by Stalker7274

#include "Navigation/CustomNavigationDirtyBoundsQueue.h"

void FCustomNavDirtyBoundsQueue::Add(const FBox& InBounds)
{
	if (Bounds.Num() < MaxBounds)
	{
		Bounds.Add(InBounds);
		return;
	}
	FBox Merged = InBounds;
	for (const FBox& Queued : Bounds)
	{
		Merged += Queued;
	}
	Bounds.Reset();
	Bounds.Add(Merged);
}

void FCustomNavDirtyBoundsQueue::AddAll(TArray<FBox>& InOutBounds)
{
	for (const FBox& Box : InOutBounds)
	{
		Add(Box);
	}
	InOutBounds.Reset();
}

void FCustomNavDirtyBoundsQueue::MoveTo(TArray<FBox>& OutBounds)
{
	OutBounds.Append(Bounds);
	Bounds.Reset();
}

void FCustomNavDirtyBoundsQueue::ShiftBy(const FVector& Offset)
{
	for (FBox& Box : Bounds)
	{
		Box = Box.ShiftBy(Offset);
	}
}

// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Dirty bounds a component provider owes its next GatherChanges. Past MaxBounds they are merged into one box, so a
 * provider nobody polls stays bounded; a larger dirty area is always safe, it only rebuilds more.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavDirtyBoundsQueue
{
public:
	void Add(const FBox& InBounds);
	/** Adds every box and empties InOutBounds. */
	void AddAll(TArray<FBox>& InOutBounds);
	/** Appends the queued boxes to OutBounds and empties the queue. */
	void MoveTo(TArray<FBox>& OutBounds);
	void ShiftBy(const FVector& Offset);
	int32 Num() const { return Bounds.Num(); }

private:
	static constexpr int32 MaxBounds = 256;

	TArray<FBox> Bounds;
};

#pragma once

#include "CoreMinimal.h"

/** Allocation charges measured before publication. */
struct FCustomNavMeshAllocationSizes
{
	int64 RegionBytes = 0;
	int64 NativeBytes = 0;
};

// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

struct FCustomNavRegionKey;

/** Field checks shared by the requests of the spatial queries. */
class FCustomNavQueryValidation
{
public:
	[[nodiscard]] static bool IsValidKey(const FCustomNavRegionKey& Key);
	/** Every component in (0, FCustomNavPathRequest::MaxProjectionExtent]. */
	[[nodiscard]] static bool IsValidExtent(const FVector& Extent);
	[[nodiscard]] static bool IsValidCount(int32 Count, int32 Min, int32 Max);
};

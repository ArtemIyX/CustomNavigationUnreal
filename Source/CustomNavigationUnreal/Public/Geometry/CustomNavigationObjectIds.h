// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Ids of UObjects for source keys. */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavObjectIds
{
public:
	/**
	 * Object index plus serial number: unique for the whole process run, and the same for every provider that sees the
	 * object, so providers sharing a domain deduplicate it.
	 */
	[[nodiscard]] static uint64 Compute(const UObject& Object);

private:
	/** The serial number takes the upper half of an id, the object index the lower half. */
	static constexpr uint32 SerialShift = 32;
};

// Created by Stalker7274

#include "Data/Struct/CustomNavigationRuntimeConfig.h"
#include "Data/Struct/CustomNavigationReachablePolygon.h"
#include "HAL/UnrealMemory.h"

FCustomNavRuntimeConfig::FByteCount FCustomNavRuntimeConfig::EstimatePathResultBytes(const int32 MaxWaypoints)
{
	if (MaxWaypoints <= 0)
	{
		return 0;
	}
	return EstimateAllocationBytes(static_cast<SIZE_T>(MaxWaypoints) * sizeof(FVector), alignof(FVector));
}

FCustomNavRuntimeConfig::FByteCount FCustomNavRuntimeConfig::EstimateReachabilityResultBytes(const int32 MaxPolygons)
{
	if (MaxPolygons <= 0)
	{
		return 0;
	}
	const SIZE_T Bytes = static_cast<SIZE_T>(MaxPolygons) * sizeof(FCustomNavReachablePolygon);
	return EstimateAllocationBytes(Bytes, alignof(FCustomNavReachablePolygon));
}

FCustomNavRuntimeConfig::FByteCount FCustomNavRuntimeConfig::EstimateAllocationBytes(
	const SIZE_T Bytes, const uint32 Alignment)
{
	if (Bytes == 0)
	{
		return 0;
	}
	const SIZE_T Quantized = FMemory::QuantizeSize(Bytes, Alignment);
	constexpr SIZE_T ProbeBytes = 1;
	if (FMemory::QuantizeSize(ProbeBytes, Alignment) == ProbeBytes)
	{
		// Some allocators report the input size unchanged while still rounding the allocated block.
		return static_cast<FByteCount>(FMath::RoundUpToPowerOfTwo64(Bytes));
	}
	return static_cast<FByteCount>(Quantized);
}

bool FCustomNavRuntimeConfig::IsValid() const
{
	return MaxPathRequests > 0 && MaxPathResultBytes > 0 && MaxBuildRequests > 0 && MaxGeometryBytes > 0
		&& MaxRegions > 0 && MaxResidentTiles > 0 && MaxRetainedMeshBytes > 0 && NumQueryWorkers > 0
		&& NumQueryWorkers <= MaxQueryWorkers;
}

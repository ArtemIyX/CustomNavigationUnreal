// Created by Stalker7274

#include "Navigation/CustomNavigationObjectIds.h"
#include "UObject/UObjectArray.h"

uint64 FCustomNavObjectIds::Compute(const UObject& Object)
{
	const int32 ObjectIndex = GUObjectArray.ObjectToIndex(&Object);
	const int32 SerialNumber = GUObjectArray.AllocateSerialNumber(ObjectIndex);
	return (static_cast<uint64>(static_cast<uint32>(SerialNumber)) << SerialShift) | static_cast<uint32>(ObjectIndex);
}

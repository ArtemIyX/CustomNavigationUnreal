// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

/** Identifies the shapes of one body setup at one scale; the stamp changes when its simple collision is edited. */
struct FCustomNavSimplePartsKey
{
	FObjectKey BodySetup;
	uint64 Stamp = 0;
	FVector Scale3D = FVector::OneVector;

	bool operator==(const FCustomNavSimplePartsKey& Other) const
	{
		return BodySetup == Other.BodySetup && Stamp == Other.Stamp && Scale3D == Other.Scale3D;
	}

	friend uint32 GetTypeHash(const FCustomNavSimplePartsKey& Key)
	{
		return HashCombine(HashCombine(GetTypeHash(Key.BodySetup), GetTypeHash(Key.Stamp)), GetTypeHash(Key.Scale3D));
	}
};

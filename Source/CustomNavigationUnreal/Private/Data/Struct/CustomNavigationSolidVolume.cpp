// Created by Stalker7274

#include "Data/Struct/CustomNavigationSolidVolume.h"

bool FCustomNavSolidVolume::Equals(const FCustomNavSolidVolume& Other) const
{
	// Bitwise, like the triangle payload: equal means exactly the same data.
	return MinZ == Other.MinZ && MaxZ == Other.MaxZ && bSolidTop == Other.bSolidTop
		&& Footprint.Num() == Other.Footprint.Num()
		&& FMemory::Memcmp(Footprint.GetData(), Other.Footprint.GetData(), Footprint.Num() * sizeof(FVector2D)) == 0
		&& Planes.Num() == Other.Planes.Num()
		&& FMemory::Memcmp(Planes.GetData(), Other.Planes.GetData(), Planes.Num() * sizeof(FPlane)) == 0;
}

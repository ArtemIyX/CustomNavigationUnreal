// Created by Stalker7274

#include "Data/Struct/CustomNavigationGeometryChunk.h"

SIZE_T FCustomNavGeometryChunk::GetRetainedSize() const
{
	SIZE_T Size = sizeof(FCustomNavGeometryChunk) + Vertices.GetAllocatedSize() + Indices.GetAllocatedSize();
	Size += TriangleAreas.GetAllocatedSize() + SolidVolumes.GetAllocatedSize() + ProviderName.GetAllocatedSize();
	for (const FCustomNavSolidVolume& Volume : SolidVolumes)
	{
		Size += Volume.Footprint.GetAllocatedSize() + Volume.Planes.GetAllocatedSize();
	}
	return Size;
}

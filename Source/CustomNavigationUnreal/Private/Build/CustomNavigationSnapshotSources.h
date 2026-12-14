// Created for CustomNavigationUnreal

#pragma once

#include "Containers/ArrayView.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"

/** Read-only access to contiguous or borrowed geometry without allocating an adapter array. */
class FCustomNavSnapshotSources
{
public:
	explicit FCustomNavSnapshotSources(TConstArrayView<FCustomNavGeometryChunk> InContiguous)
		: Contiguous(InContiguous)
	{
	}

	explicit FCustomNavSnapshotSources(TConstArrayView<const FCustomNavGeometryChunk*> InBorrowed)
		: Borrowed(InBorrowed)
	{
	}

	[[nodiscard]] int32 Num() const { return Borrowed.IsEmpty() ? Contiguous.Num() : Borrowed.Num(); }
	[[nodiscard]] const FCustomNavGeometryChunk* operator[](int32 Index) const
	{
		return Borrowed.IsEmpty() ? &Contiguous[Index] : Borrowed[Index];
	}

private:
	TConstArrayView<FCustomNavGeometryChunk> Contiguous;
	TConstArrayView<const FCustomNavGeometryChunk*> Borrowed;
};

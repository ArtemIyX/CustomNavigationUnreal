// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Numbers the vertices a crop keeps in the order it meets them. Meant to be reused: starting a new crop undoes only what
 * the last one wrote, so a small crop of a huge mesh does not pay for all of its vertices.
 */
class FCustomNavVertexRemap
{
public:
	/** Forgets the last crop and accepts vertices below NumVertices. */
	void Start(int32 NumVertices);
	/** New index of Vertex, assigned on first use. */
	[[nodiscard]] int32 FindOrAdd(int32 Vertex);
	/** The kept vertices by their new index. */
	[[nodiscard]] TConstArrayView<int32> GetKeptVertices() const { return KeptVertices; }

private:
	/** New index by vertex; INDEX_NONE for every vertex not in KeptVertices. */
	TArray<int32> NewIndices;
	TArray<int32> KeptVertices;
};

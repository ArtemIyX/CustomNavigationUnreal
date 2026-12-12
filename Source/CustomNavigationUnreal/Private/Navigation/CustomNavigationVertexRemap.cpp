// Created by Stalker7274

#include "Navigation/CustomNavigationVertexRemap.h"

void FCustomNavVertexRemap::Start(const int32 NumVertices)
{
	for (const int32 Vertex : KeptVertices)
	{
		NewIndices[Vertex] = INDEX_NONE;
	}
	KeptVertices.Reset();
	if (NewIndices.Num() < NumVertices)
	{
		NewIndices.Init(INDEX_NONE, NumVertices);
	}
}

int32 FCustomNavVertexRemap::FindOrAdd(const int32 Vertex)
{
	int32& NewIndex = NewIndices[Vertex];
	if (NewIndex == INDEX_NONE)
	{
		NewIndex = KeptVertices.Add(Vertex);
	}
	return NewIndex;
}

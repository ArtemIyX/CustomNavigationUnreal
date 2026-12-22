// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationTileResolveStatus.h"
#include "Data/Struct/CustomNavigationTileKey.h"

/** The tile FCustomNavRuntime::ResolveTile found under a point. */
struct FCustomNavTileResolveResult
{
	ECustomNavTileResolveStatus Status = ECustomNavTileResolveStatus::None;
	/** Meaningful only when Status is Resolved. Tile requests refuse the key of any other result. */
	FCustomNavTileKey Key;

	FCustomNavTileResolveResult() { Key.Coord = FIntPoint(INDEX_NONE, INDEX_NONE); }

	[[nodiscard]] bool IsResolved() const { return Status == ECustomNavTileResolveStatus::Resolved; }
};

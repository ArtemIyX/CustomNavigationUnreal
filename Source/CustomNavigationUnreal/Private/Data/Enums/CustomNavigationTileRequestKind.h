// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** Which tile request of FCustomNavRuntime admission handles. */
enum class ECustomNavTileRequestKind : uint8
{
	Load,
	Update,
	Unload
};

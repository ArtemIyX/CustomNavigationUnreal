// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/** What a request of the shared query queue asks for. The order matches FCustomNavQueryRequest and FCustomNavQueryResult. */
enum class ECustomNavQueryKind : uint8
{
	Path,
	Projection,
	Raycast,
	Reachability
};

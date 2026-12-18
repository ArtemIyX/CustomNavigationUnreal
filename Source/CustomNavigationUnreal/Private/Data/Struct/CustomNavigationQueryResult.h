// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Data/Struct/CustomNavigationProjectionResult.h"
#include "Data/Struct/CustomNavigationRaycastResult.h"
#include "Data/Struct/CustomNavigationReachabilityResult.h"
#include "Misc/TVariant.h"

/** Result of any query the query workers run, in the order of ECustomNavQueryKind. */
using FCustomNavQueryResult =
	TVariant<FCustomNavPathResult, FCustomNavProjectionResult, FCustomNavRaycastResult, FCustomNavReachabilityResult>;

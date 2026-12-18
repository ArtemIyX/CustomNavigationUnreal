// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationProjectionRequest.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Data/Struct/CustomNavigationReachabilityRequest.h"
#include "Misc/TVariant.h"

/** Request of any query the query workers run, in the order of ECustomNavQueryKind. */
using FCustomNavQueryRequest = TVariant<FCustomNavPathRequest, FCustomNavProjectionRequest, FCustomNavRaycastRequest,
	FCustomNavReachabilityRequest>;

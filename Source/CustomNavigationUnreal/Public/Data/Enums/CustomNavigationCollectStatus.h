// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

enum class ECustomNavCollectStatus : uint8
{
	Success,
	/** The provider could not collect geometry it is responsible for. The build fails instead of silently missing geometry. */
	Failed,
};

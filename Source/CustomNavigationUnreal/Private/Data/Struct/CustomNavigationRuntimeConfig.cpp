// Created by Stalker7274

#include "Data/Struct/CustomNavigationRuntimeConfig.h"

bool FCustomNavRuntimeConfig::IsValid() const
{
	return MaxPathRequests > 0 && MaxPathResultBytes > 0 && MaxBuildRequests > 0 && MaxGeometryBytes > 0
		&& MaxRegions > 0;
}

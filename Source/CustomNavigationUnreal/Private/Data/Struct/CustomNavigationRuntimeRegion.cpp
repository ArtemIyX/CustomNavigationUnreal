// Created by Stalker7274

#include "Data/Struct/CustomNavigationRuntimeRegion.h"
#include "Build/CustomNavigationTiledRegion.h"

bool FCustomNavRuntimeRegion::IsSettled() const
{
	return BuildId == 0
		&& (Outcome.Status == ECustomNavBuildStatus::Success || FCustomNavTiledRegion::IsEmptyStatus(Outcome.Status));
}

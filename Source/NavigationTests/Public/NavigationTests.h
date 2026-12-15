#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FNavigationTestsModule : public IModuleInterface
{
public:
	void StartupModule() override;
	void ShutdownModule() override;

#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS && WITH_EDITOR
	[[nodiscard]] bool HasLiveCodingChanges() const;

private:
	void WatchLiveCoding();
	void OnModulesChanged(FName Name, EModuleChangeReason Reason);
	void OnLiveCodingPatch();

	FDelegateHandle ModuleChangeHandle;
	FDelegateHandle PatchHandle;
	bool bHasAppliedPatch = false;
#endif
};

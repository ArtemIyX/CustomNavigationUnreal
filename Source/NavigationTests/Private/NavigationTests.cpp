#include "NavigationTests.h"

#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS && WITH_EDITOR
#include "ILiveCodingModule.h"
#endif

void FNavigationTestsModule::StartupModule()
{
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS && WITH_EDITOR
	ModuleChangeHandle =
		FModuleManager::Get().OnModulesChanged().AddRaw(this, &FNavigationTestsModule::OnModulesChanged);
	WatchLiveCoding();
#endif
}

void FNavigationTestsModule::ShutdownModule()
{
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS && WITH_EDITOR
	FModuleManager::Get().OnModulesChanged().Remove(ModuleChangeHandle);
	if (ILiveCodingModule* const LiveCoding = FModuleManager::GetModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME))
	{
		LiveCoding->GetOnPatchCompleteDelegate().Remove(PatchHandle);
	}
#endif
}

#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS && WITH_EDITOR
bool FNavigationTestsModule::HasLiveCodingChanges() const
{
	const ILiveCodingModule* const LiveCoding =
		FModuleManager::GetModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME);
	return bHasAppliedPatch || (LiveCoding != nullptr && LiveCoding->IsCompiling());
}

void FNavigationTestsModule::WatchLiveCoding()
{
	if (ILiveCodingModule* const LiveCoding = FModuleManager::GetModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME))
	{
		PatchHandle = LiveCoding->GetOnPatchCompleteDelegate().AddRaw(this, &FNavigationTestsModule::OnLiveCodingPatch);
	}
}

void FNavigationTestsModule::OnModulesChanged(const FName Name, const EModuleChangeReason Reason)
{
	if (Name == FName(LIVE_CODING_MODULE_NAME) && Reason == EModuleChangeReason::ModuleLoaded)
	{
		WatchLiveCoding();
	}
}

void FNavigationTestsModule::OnLiveCodingPatch()
{
	bHasAppliedPatch = true;
}
#endif

IMPLEMENT_MODULE(FNavigationTestsModule, NavigationTests)

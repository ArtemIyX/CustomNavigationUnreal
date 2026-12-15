#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(
	FCustomNavCheckParentAutomationFiles, FAutomationTestBase*, Test, TArray<FString>, Sentinels);

bool FCustomNavCheckParentAutomationFiles::Update()
{
	for (const FString& Path : Sentinels)
	{
		Test->TestTrue(TEXT("The child preserves parent automation files"), IFileManager::Get().FileExists(*Path));
		IFileManager::Get().Delete(*Path);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavChildResultTest, "CustomNavigation.Runtime.ChildFinalResult", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavChildResultTest::RunTest(const FString& Parameters)
{
	const FString TeardownError = TEXT("Isolated navigation test teardown regression marker");
	if (FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		class FTeardown
		{
		public:
			FTeardown(FAutomationTestBase& InTest, const FString& InError)
				: Test(InTest)
				, Error(InError)
			{
			}

			~FTeardown() { Test.AddError(Error); }

		private:
			FAutomationTestBase& Test;
			const FString& Error;
		};
		const FTeardown Teardown(*this, TeardownError);
		return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
	}

	const FString Name = FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".sentinel");
	TArray<FString> Paths;
	for (const FString& Dir : {FPaths::AutomationLogDir(), FPaths::AutomationTransientDir()})
	{
		IFileManager::Get().MakeDirectory(*Dir, true);
		const FString Path = FPaths::Combine(Dir, Name);
		if (TestTrue(TEXT("Write a parent automation file"), FFileHelper::SaveStringToFile(Name, *Path)))
		{
			Paths.Add(Path);
		}
	}
	const bool bDidLaunch = Paths.Num() == 2 && FCustomNavRuntimeTestProcess::Start(*this, TeardownError);
	if (bDidLaunch)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FCustomNavCheckParentAutomationFiles(this, MoveTemp(Paths)));
		return true;
	}
	for (const FString& Path : Paths)
	{
		IFileManager::Get().Delete(*Path);
	}
	return false;
}

#endif

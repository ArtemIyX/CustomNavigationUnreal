#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Runs a deadlock-sensitive test in a child editor so its blocked game thread cannot block the test runner. */
class FCustomNavRuntimeTestProcess final : public IAutomationLatentCommand
{
public:
	FCustomNavRuntimeTestProcess(FAutomationTestBase& InTest, const FString& InExpectedError);
	~FCustomNavRuntimeTestProcess() override;

	[[nodiscard]] static bool IsChild(const FAutomationTestBase& Test);
	[[nodiscard]] static bool Start(FAutomationTestBase& Test, const FString& ExpectedError = FString());
	[[nodiscard]] static bool FinishChild(FAutomationTestBase& Test, bool bIsCompleted);

	bool Update() override final;

private:
	static constexpr double TimeoutSeconds = 180.0;
	[[nodiscard]] bool Launch();
	[[nodiscard]] FString ReadChildResult() const;
	static void AppendPluginOverrides(FString& Arguments);
	[[nodiscard]] static FString GetModuleFingerprint();
	void StopProcess();

	FAutomationTestBase& Test;
	FString ExpectedError;
	FProcHandle Process;
	FString ChildRoot;
	FString LogPath;
	FString ReportPath;
	double Deadline = 0.0;
};

#endif

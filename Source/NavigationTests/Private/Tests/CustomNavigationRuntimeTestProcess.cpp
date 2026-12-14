#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimeTestProcess::FCustomNavRuntimeTestProcess(FAutomationTestBase& InTest)
	: Test(InTest)
{
}

FCustomNavRuntimeTestProcess::~FCustomNavRuntimeTestProcess()
{
	StopProcess();
}

bool FCustomNavRuntimeTestProcess::IsChild(const FAutomationTestBase& Test)
{
	FString SelectedTest;
	return FParse::Value(FCommandLine::Get(), TEXT("CustomNavRuntimeChild="), SelectedTest)
		&& SelectedTest == Test.GetBeautifiedTestName();
}

bool FCustomNavRuntimeTestProcess::Start(FAutomationTestBase& Test)
{
	const TSharedRef<FCustomNavRuntimeTestProcess> Child = MakeShared<FCustomNavRuntimeTestProcess>(Test);
	if (!Child->Launch())
	{
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(Child);
	return true;
}

bool FCustomNavRuntimeTestProcess::FinishChild(const FAutomationTestBase& Test, bool bIsCompleted)
{
	const bool bIsPassed = bIsCompleted && !Test.HasAnyErrors();
	FPlatformMisc::RequestExitWithStatus(
		false, bIsPassed ? PassedExitCode : FailedExitCode, TEXT("CustomNavigation automation"));
	return bIsPassed;
}

bool FCustomNavRuntimeTestProcess::Launch()
{
	const FString Project = FPaths::GetProjectFilePath();
	if (Project.IsEmpty())
	{
		Test.AddError(TEXT("A project file is required for the isolated navigation test."));
		return false;
	}

	const FString LogName =
		FString::Printf(TEXT("CustomNavRuntime-%s.log"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	LogPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectLogDir(), LogName));
	const FString TestPath = Test.GetBeautifiedTestName();
	FString Arguments =
		FString::Printf(TEXT("\"%s\" -unattended -nullrhi -nosound -nosplash -nopause -NoCrashDialog -abslog=\"%s\""),
			*FPaths::ConvertRelativePathToFull(Project), *LogPath);
	Arguments.Appendf(TEXT(" -CustomNavRuntimeChild=%s -ExecCmds=\"Automation RunTests %s\""), *TestPath, *TestPath);
	AppendPluginOverrides(Arguments);
	Process = FPlatformProcess::CreateProc(
		FPlatformProcess::ExecutablePath(), *Arguments, false, true, true, nullptr, 0, nullptr, nullptr);
	Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	return Test.TestTrue(TEXT("Isolated navigation test process started"), Process.IsValid());
}

void FCustomNavRuntimeTestProcess::AppendPluginOverrides(FString& Arguments)
{
	FString Plugins;
	if (FParse::Value(FCommandLine::Get(), TEXT("EnablePlugins="), Plugins, false))
	{
		Arguments.Appendf(TEXT(" -EnablePlugins=\"%s\""), *Plugins);
	}
	if (FParse::Value(FCommandLine::Get(), TEXT("DisablePlugins="), Plugins, false))
	{
		Arguments.Appendf(TEXT(" -DisablePlugins=\"%s\""), *Plugins);
	}
}

bool FCustomNavRuntimeTestProcess::Update()
{
	if (FPlatformProcess::IsProcRunning(Process))
	{
		if (FPlatformTime::Seconds() < Deadline)
		{
			return false;
		}
		Test.AddError(FString::Printf(
			TEXT("Isolated navigation test timed out after %.0f seconds. Child log: %s"), TimeoutSeconds, *LogPath));
		StopProcess();
		return true;
	}

	int32 ExitCode = INDEX_NONE;
	const bool bHasExitCode = FPlatformProcess::GetProcReturnCode(Process, &ExitCode);
	StopProcess();
	if (!bHasExitCode || ExitCode != PassedExitCode)
	{
		Test.AddError(
			FString::Printf(TEXT("Isolated navigation test failed (exit code %d). Child log: %s"), ExitCode, *LogPath));
	}
	else if (!IFileManager::Get().Delete(*LogPath))
	{
		Test.AddInfo(FString::Printf(TEXT("Isolated navigation test log kept at %s"), *LogPath));
	}
	return true;
}

void FCustomNavRuntimeTestProcess::StopProcess()
{
	if (!Process.IsValid())
	{
		return;
	}
	if (FPlatformProcess::IsProcRunning(Process))
	{
		FPlatformProcess::TerminateProc(Process, true);
	}
	FPlatformProcess::CloseProc(Process);
	Process.Reset();
}

#endif

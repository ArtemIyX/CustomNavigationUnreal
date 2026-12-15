#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"

#if PLATFORM_WINDOWS && WITH_EDITOR
#include "ILiveCodingModule.h"
#endif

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
	FString ExpectedFingerprint;
	const bool bHasMatchingModules =
		FParse::Value(FCommandLine::Get(), TEXT("CustomNavRuntimeModules="), ExpectedFingerprint)
		&& !ExpectedFingerprint.IsEmpty() && ExpectedFingerprint == GetModuleFingerprint();
	const bool bIsPassed = bIsCompleted && !Test.HasAnyErrors() && bHasMatchingModules;
	UE_CLOG(!bHasMatchingModules, LogTemp, Error, TEXT("Isolated navigation test loaded different module binaries."));
	FString ChildResultPath;
	const bool bDidReport = FParse::Value(FCommandLine::Get(), TEXT("CustomNavRuntimeResult="), ChildResultPath, false)
						 && FFileHelper::SaveStringToFile(bIsPassed ? PassedResult : FailedResult, *ChildResultPath);
	UE_CLOG(!bDidReport, LogTemp, Error, TEXT("Could not write isolated navigation test result."));
	FPlatformMisc::RequestExit(false, TEXT("CustomNavigation automation"));
	return bIsPassed && bDidReport;
}

FString FCustomNavRuntimeTestProcess::GetModuleFingerprint()
{
	FString Fingerprint;
	for (const TCHAR* ModuleName : {TEXT("CustomNavigationUnreal"), TEXT("RecastThirdParty"), TEXT("NavigationTests")})
	{
		FModuleStatus Status;
		if (!FModuleManager::Get().QueryModule(FName(ModuleName), Status) || !Status.bIsLoaded)
		{
			return FString();
		}
		TArray<FModuleDiskInfo> DiskModules;
		FModuleManager::Get().FindModules(ModuleName, DiskModules);
		if (DiskModules.Num() != 1 || !FPaths::IsSamePath(Status.FilePath, DiskModules[0].FilePath))
		{
			return FString();
		}
		const FMD5Hash Hash = FMD5Hash::HashFile(*Status.FilePath);
		if (!Hash.IsValid())
		{
			return FString();
		}
		Fingerprint += LexToString(Hash);
	}
	return Fingerprint;
}

bool FCustomNavRuntimeTestProcess::Launch()
{
#if PLATFORM_WINDOWS && WITH_EDITOR
	const ILiveCodingModule* const LiveCoding =
		FModuleManager::GetModulePtr<ILiveCodingModule>(FName(TEXT("LiveCoding")));
	if (LiveCoding != nullptr && LiveCoding->HasStarted())
	{
		Test.AddError(TEXT("Restart the editor without Live Coding before running isolated navigation tests."));
		return false;
	}
#endif
	const FString Fingerprint = GetModuleFingerprint();
	if (Fingerprint.IsEmpty())
	{
		Test.AddError(
			TEXT("Isolated navigation tests require the loaded navigation modules to match the on-disk modules."));
		return false;
	}
	const FString Project = FPaths::GetProjectFilePath();
	if (Project.IsEmpty())
	{
		Test.AddError(TEXT("A project file is required for the isolated navigation test."));
		return false;
	}

	const FString LogName =
		FString::Printf(TEXT("CustomNavRuntime-%s.log"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	LogPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectLogDir(), LogName));
	ResultPath = FPaths::ChangeExtension(LogPath, TEXT("result"));
	const FString TestPath = Test.GetBeautifiedTestName();
	FString Arguments =
		FString::Printf(TEXT("\"%s\" -unattended -nullrhi -nosound -nosplash -nopause -NoCrashDialog -abslog=\"%s\""),
			*FPaths::ConvertRelativePathToFull(Project), *LogPath);
	Arguments.Appendf(TEXT(" -CustomNavRuntimeChild=%s -ExecCmds=\"Automation RunTests %s\""), *TestPath, *TestPath);
	Arguments.Appendf(
		TEXT(" -NoLiveCoding -CustomNavRuntimeModules=%s -CustomNavRuntimeResult=\"%s\""), *Fingerprint, *ResultPath);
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
	FString ChildResult;
	const bool bHasResult = FFileHelper::LoadFileToString(ChildResult, *ResultPath);
	if (!bHasExitCode || ExitCode != 0 || !bHasResult || ChildResult != PassedResult)
	{
		Test.AddError(FString::Printf(TEXT("Isolated navigation test failed (exit %d, result %s). Child log: %s"),
			ExitCode, bHasResult ? *ChildResult : TEXT("missing"), *LogPath));
		return true;
	}

	const bool bRemovedLog = IFileManager::Get().Delete(*LogPath);
	const bool bRemovedResult = IFileManager::Get().Delete(*ResultPath);
	if (!bRemovedLog || !bRemovedResult)
	{
		Test.AddInfo(FString::Printf(TEXT("Could not remove all isolated navigation test artifacts at %s"), *LogPath));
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

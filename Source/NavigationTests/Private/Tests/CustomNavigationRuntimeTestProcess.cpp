#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "NavigationTests.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"

#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimeTestProcess::FCustomNavRuntimeTestProcess(FAutomationTestBase& InTest, const FString& InExpectedError)
	: Test(InTest)
	, ExpectedError(InExpectedError)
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

bool FCustomNavRuntimeTestProcess::Start(FAutomationTestBase& Test, const FString& ExpectedError)
{
	const TSharedRef<FCustomNavRuntimeTestProcess> Child =
		MakeShared<FCustomNavRuntimeTestProcess>(Test, ExpectedError);
	if (!Child->Launch())
	{
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(Child);
	return true;
}

bool FCustomNavRuntimeTestProcess::FinishChild(FAutomationTestBase& Test, bool bIsCompleted)
{
	FString ExpectedFingerprint;
	const bool bHasMatchingModules =
		FParse::Value(FCommandLine::Get(), TEXT("CustomNavRuntimeModules="), ExpectedFingerprint)
		&& !ExpectedFingerprint.IsEmpty() && ExpectedFingerprint == GetModuleFingerprint();
	return Test.TestTrue(TEXT("Isolated navigation test loaded matching module binaries"), bHasMatchingModules)
		&& bIsCompleted;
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
	const FNavigationTestsModule& Module =
		FModuleManager::GetModuleChecked<FNavigationTestsModule>(TEXT("NavigationTests"));
	if (Module.HasLiveCodingChanges())
	{
		Test.AddError(TEXT("Restart the editor after Live Coding changes before running isolated navigation tests."));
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

	const FString RunId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ChildRoot =
		FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("CustomNavChildren"), RunId));
	LogPath = FPaths::Combine(ChildRoot, TEXT("Child.log"));
	ReportPath = FPaths::Combine(ChildRoot, TEXT("Report"));
	if (!IFileManager::Get().MakeDirectory(*ChildRoot, true))
	{
		Test.AddError(FString::Printf(TEXT("Could not create isolated navigation test directory %s"), *ChildRoot));
		return false;
	}
	const FString TestPath = Test.GetBeautifiedTestName();
	FString Arguments =
		FString::Printf(TEXT("\"%s\" -unattended -nullrhi -nosound -nosplash -nopause -NoCrashDialog -abslog=\"%s\""),
			*FPaths::ConvertRelativePathToFull(Project), *LogPath);
	Arguments.Appendf(TEXT(" -CustomNavRuntimeChild=%s -ExecCmds=\"Automation RunTests %s\""), *TestPath, *TestPath);
	Arguments.Appendf(TEXT(" -NoLiveCoding -CustomNavRuntimeModules=%s -UserDir=\"%s\" -ReportOutputPath=\"%s\""),
		*Fingerprint, *ChildRoot, *ReportPath);
	Arguments.Append(TEXT(" -TestExit=\"Automation Test Queue Empty\""));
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
	const FString ChildResult = ReadChildResult();
	const bool bIsExpected =
		ExpectedError.IsEmpty() ? ExitCode == 0 && ChildResult == TEXT("Success") : ChildResult == TEXT("Fail");
	if (!bHasExitCode || !bIsExpected)
	{
		Test.AddError(FString::Printf(TEXT("Isolated navigation test failed (exit %d, result %s). Child log: %s"),
			ExitCode, ChildResult.IsEmpty() ? TEXT("missing or unexpected") : *ChildResult, *LogPath));
		return true;
	}

	if (!IFileManager::Get().DeleteDirectory(*ChildRoot, false, true))
	{
		Test.AddInfo(
			FString::Printf(TEXT("Could not remove all isolated navigation test artifacts at %s"), *ChildRoot));
	}
	return true;
}

FString FCustomNavRuntimeTestProcess::ReadChildResult() const
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *FPaths::Combine(ReportPath, TEXT("index.json")))
		|| (!ExpectedError.IsEmpty() && !Json.Contains(ExpectedError, ESearchCase::CaseSensitive)))
	{
		return FString();
	}
	TSharedPtr<FJsonObject> Report;
	const TArray<TSharedPtr<FJsonValue>>* Tests = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Report) || !Report.IsValid()
		|| !Report->TryGetArrayField(TEXT("tests"), Tests) || Tests->Num() != 1)
	{
		return FString();
	}
	const TSharedPtr<FJsonObject>* Entry = nullptr;
	FString TestPath;
	FString State;
	if (!(*Tests)[0]->TryGetObject(Entry) || !Entry->IsValid()
		|| !(*Entry)->TryGetStringField(TEXT("fullTestPath"), TestPath) || TestPath != Test.GetBeautifiedTestName()
		|| !(*Entry)->TryGetStringField(TEXT("state"), State))
	{
		return FString();
	}
	return State;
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

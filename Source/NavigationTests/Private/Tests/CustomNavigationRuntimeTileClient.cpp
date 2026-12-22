// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTileClient.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTileScene.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRuntimeTileClient::FCustomNavRuntimeTileClient(FAutomationTestBase& InTest)
	: Test(InTest)
	, Center(300.0, -700.0, 50.0)
{
}

uint32 FCustomNavRuntimeTileClient::Run()
{
	FCustomNavRuntimeTestEnv Env(Test);
	if (Env.Init())
	{
		LoadAndUnload(Env);
		Report.bHasUsedGameThread = IsInGameThread() || Env.GetGate().HasUsedGameThread();
		Report.bIsFinished = true;
	}
	return 0;
}

void FCustomNavRuntimeTileClient::LoadAndUnload(const FCustomNavRuntimeTestEnv& Env)
{
	const FCustomNavRegionKey Key(TEXT("TileClient"));
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	if (!Env.SetUpStreaming(FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center)))
	{
		return;
	}
	TArray<FCustomNavRequestHandle> Loads;
	for (const FIntPoint& Coord : FCustomNavRuntimeTileScene::GetCoords())
	{
		Loads.Add(SubmitLoad(Runtime, FCustomNavRuntimeTileScene::MakeKey(Runtime,
										  FCustomNavRuntimeTileScene::MakeStreamingRegion(Key, Center), Coord)));
	}
	Report.NumSubmitted = Loads.Num();
	Report.Loads = Env.WaitForTiles(TEXT("Loads"), Loads);
	Report.NumBakes = Env.GetGate().GetBakes().Num();
	Report.bWasInputAlive = IsInputAlive();

	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	Report.PathRequest = Path.Request;
	Report.Path = Env.FindPath(TEXT("Route over the loaded tiles"), Path);
	Report.Unloads = Env.WaitForTiles(TEXT("Unloads"), SubmitUnloads(Runtime));
	Report.bWasInputReleased = Env.WaitForGeometryRelease(TEXT("Unloaded input")) && IsInputReleased();
}

FCustomNavRequestHandle FCustomNavRuntimeTileClient::SubmitLoad(
	FCustomNavRuntime& Runtime, const FCustomNavTileKey& Key)
{
	// Each tile reads the whole floor, so its seams match its neighbours.
	const FCustomNavRuntimeTileScene::FGeometry Geometry = FCustomNavRuntimeTestScene::MakeFloor(Center);
	Input.Reserve(Input.Num() + Geometry.Num());
	for (const FCustomNavGeometryChunkPtr& Chunk : Geometry)
	{
		Input.Add(Chunk);
	}
	return Runtime
		.SubmitTileLoad(FCustomNavRuntimeTileScene::MakeLoad(Key, FCustomNavRuntimeTileScene::FirstInput, Geometry))
		.Handle;
}

TArray<FCustomNavRequestHandle> FCustomNavRuntimeTileClient::SubmitUnloads(FCustomNavRuntime& Runtime) const
{
	TArray<FCustomNavRequestHandle> Unloads;
	Unloads.Reserve(Report.Loads.Num());
	for (const FCustomNavTileCompletion& Load : Report.Loads)
	{
		Unloads.Add(Runtime.SubmitTileUnload(FCustomNavRuntimeTileScene::MakeUnload(Load.Key, Load.Generation)).Handle);
	}
	return Unloads;
}

bool FCustomNavRuntimeTileClient::IsInputAlive() const
{
	for (const FWeakChunk& Chunk : Input)
	{
		if (!Chunk.IsValid())
		{
			return false;
		}
	}
	return !Input.IsEmpty();
}

bool FCustomNavRuntimeTileClient::IsInputReleased() const
{
	for (const FWeakChunk& Chunk : Input)
	{
		if (Chunk.IsValid())
		{
			return false;
		}
	}
	return true;
}

#endif

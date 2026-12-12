// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationBoxProviderFilter.h"
#include "Navigation/CustomNavigationStaticMeshProviderFilter.h"
#include "Navigation/CustomNavigationPathRequest.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "CustomNavigationDebugActor.generated.h"

struct FCustomNavDebugPath;
class UBoxComponent;
class UCustomNavigationDebugComponent;
class UCustomNavigationWorldSubsystem;
class FCustomNavHardcodedGeometryProvider;
class FCustomNavBoxGeometryProvider;
class FCustomNavStaticMeshProviderBase;
class UStaticMeshComponent;

/**
 * Drop-in test actor: defines a build volume, optionally registers a hardcoded test scene as a geometry provider,
 * requests an async build from UCustomNavigationWorldSubsystem and draws the published result.
 *
 * Editor worlds: builds when the level is loaded (or the actor is streamed in / placed) and after every move or property change.
 * PIE / game: builds on BeginPlay. The drawing follows the Navigation show flag (P in the editor).
 * Box components of the actors in BoxSourceActors (and boxes registered at runtime) are used as geometry too. With
 * bAutoDetectBoxChanges they are checked for moves, resizes and destruction while the actor ticks, also in the editor.
 * The collision of the static mesh components of the actors in MeshSourceActors (and of components registered at
 * runtime) is used the same way; bAutoDetectBoxChanges and BoxPollInterval drive their polling too.
 * Nothing else in the world is used as geometry: only providers registered with the subsystem contribute.
 */
UCLASS(hidecategories = (Input, Collision, Replication, HLOD, Physics, Networking, LevelInstance, Cooking))
class CUSTOMNAVIGATIONUNREAL_API ACustomNavigationDebugActor : public AActor
{
	GENERATED_BODY()

public:
	ACustomNavigationDebugActor();

	/**
	 * Requests a build of this actor's region (async). The drawing updates when the result is published.
	 * Also picks up added, removed, moved and resized boxes and meshes, so call it after changing them.
	 */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation")
	void BuildNavigation();

	/** Uses every box component of the actor as geometry (adds it to BoxSourceActors) and rebuilds. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Boxes")
	void RegisterBoxActor(AActor* Actor);

	/** Removes the actor from BoxSourceActors and rebuilds. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Boxes")
	void UnregisterBoxActor(AActor* Actor);

	/** Uses one box component as geometry and rebuilds. Kept as a weak reference, not saved. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Boxes")
	void RegisterBoxComponent(UBoxComponent* Box);

	/** Stops using a box registered with RegisterBoxComponent and rebuilds. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Boxes")
	void UnregisterBoxComponent(UBoxComponent* Box);

	/** Uses the collision of every static mesh component of the actor (adds it to MeshSourceActors) and rebuilds. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Meshes")
	void RegisterMeshActor(AActor* Actor);

	/** Removes the actor from MeshSourceActors and rebuilds. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Meshes")
	void UnregisterMeshActor(AActor* Actor);

	/** Uses the collision of one static mesh component and rebuilds. Kept as a weak reference, not saved. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Meshes")
	void RegisterMeshComponent(UStaticMeshComponent* Component);

	/** Stops using a component registered with RegisterMeshComponent and rebuilds. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation|Meshes")
	void UnregisterMeshComponent(UStaticMeshComponent* Component);

	/** Removes the region and the drawing. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation")
	void ClearNavigation();

	/** Region id; empty = the actor's name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	FName RegionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	FName AgentProfile = TEXT("Default");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	FCustomNavBuildSettings Settings;

	/** Registers a hardcoded floor with obstacles centred on the actor as a geometry provider. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	bool bUseHardcodedTestScene = true;

	/** Floor half size of the test scene [cm]; 0 = 90% of the build volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation", meta = (ClampMin = "0.0", EditCondition = "bUseHardcodedTestScene"))
	float TestSceneHalfSize = 0.f;

	/** Actors whose box components are navigation geometry. This actor's own build volume is never used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation|Boxes")
	TArray<TObjectPtr<AActor>> BoxSourceActors;

	/** Which boxes are used and with which area id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation|Boxes")
	FCustomNavBoxProviderFilter BoxFilter;

	/** Actors whose static mesh components contribute their collision. Instanced static meshes are not supported. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation|Meshes")
	TArray<TObjectPtr<AActor>> MeshSourceActors;

	/** Which mesh components are used, which of their collision and with which area id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation|Meshes")
	FCustomNavStaticMeshProviderFilter MeshFilter;

	/**
	 * Checks the boxes and meshes every BoxPollInterval seconds (also in the editor) and rebuilds when one moved, was resized or
	 * destroyed. Blueprint writes go through SetAutoDetectBoxChanges, so polling starts and stops at once.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetAutoDetectBoxChanges,
		Category = "Custom Navigation|Boxes")
	bool bAutoDetectBoxChanges = true;

	/** Seconds between box and mesh checks; 0 = every frame. Blueprint writes go through SetBoxPollInterval. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetBoxPollInterval,
		Category = "Custom Navigation|Boxes", meta = (ClampMin = "0.0", EditCondition = "bAutoDetectBoxChanges"))
	float BoxPollInterval = 0.2f;

	/** Starts or stops polling the boxes and meshes and tells the providers whether its changes are reported. */
	UFUNCTION(BlueprintSetter)
	void SetAutoDetectBoxChanges(bool bInAutoDetect);

	/** Changes the time between box checks; negative values count as 0. */
	UFUNCTION(BlueprintSetter)
	void SetBoxPollInterval(float InInterval);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	bool bBuildOnBeginPlay = true;

	/** Build in editor worlds automatically: on level load and after every move or property change. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation")
	bool bAutoRebuildInEditor = true;

	/** Result of the last finished build (outcome, polygon count, first error; tiled builds add tile counts and timings). */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Custom Navigation")
	FString LastBuildSummary;

	/**
	 * Searches the region's current navmesh for a route from PathStart to PathGoal and draws it: green when complete,
	 * orange when partial, only red endpoint markers when there is no route. The preview stays on and is searched again
	 * after every rebuild and every change of the actor until ClearPathPreview.
	 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Custom Navigation|Path Preview")
	void PreviewPath();

	/** Stops the path preview and removes its drawing. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Custom Navigation|Path Preview")
	void ClearPathPreview();

	/** Route start relative to the actor [cm]; drag its widget in the viewport. The default goes around a test block. */
	UPROPERTY(
		EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation|Path Preview", meta = (MakeEditWidget = true))
	FVector PathStart = FVector(-750.0, -1500.0, 50.0);

	/** Route goal relative to the actor [cm]; drag its widget in the viewport. */
	UPROPERTY(
		EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation|Path Preview", meta = (MakeEditWidget = true))
	FVector PathGoal = FVector(-750.0, 300.0, 50.0);

	/**
	 * Half size of the box searched around PathStart and PathGoal for the navmesh [cm], at most
	 * FCustomNavPathRequest::MaxProjectionExtent; larger values from Blueprint make the query InvalidInput.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation|Path Preview",
		meta = (ClampMin = "1.0", ClampMax = "100000.0"))
	FVector PathProjectionExtent = FCustomNavPathRequest::DefaultProjectionExtent;

	/** Status of the last preview query. */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Custom Navigation|Path Preview")
	ECustomNavPathStatus LastPathStatus = ECustomNavPathStatus::None;

	/** Last preview query: status, navmesh revision, waypoint count and route length. */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Custom Navigation|Path Preview")
	FString LastPathSummary;

	/** Result of the last preview query; status None when the preview is off. */
	[[nodiscard]] const FCustomNavPathResult& GetLastPathResult() const { return LastPathResult; }

	UBoxComponent* GetBuildVolume() const { return BuildVolume; }
	UCustomNavigationDebugComponent* GetDebugDrawComponent() const { return DebugDraw; }
	FCustomNavRegionKey GetRegionKey() const;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
	virtual void Destroyed() override;
	virtual void ApplyWorldOffset(const FVector& InOffset, bool bWorldShift) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UCustomNavigationWorldSubsystem* BindToSubsystem();
	void UnbindFromSubsystem();
	void RefreshTestScene(UCustomNavigationWorldSubsystem& Subsystem);
	void HandleRegionBuildFinished(const FCustomNavRegionKey& Key, const FCustomNavRegionStatus& Status);
	void HandleRegionMeshInvalidated(const FCustomNavRegionKey& Key);
	bool ShouldAutoBuildInEditor() const;
	void RefreshBoxSources(UCustomNavigationWorldSubsystem& Subsystem);
	/** Drops runtime boxes that were destroyed; the provider still reports their last bounds. */
	void CollectWantedBoxes(TSet<UBoxComponent*>& OutBoxes) const;
	void SyncBoxRegistrations(const TSet<UBoxComponent*>& WantedBoxes);
	void ReleaseBoxProvider(UCustomNavigationWorldSubsystem* Subsystem);
	void RefreshMeshSources(UCustomNavigationWorldSubsystem& Subsystem);
	void CollectWantedMeshes(TSet<UStaticMeshComponent*>& OutComponents) const;
	void SyncMeshRegistrations(const TSet<UStaticMeshComponent*>& WantedComponents);
	void ReleaseMeshProvider(UCustomNavigationWorldSubsystem* Subsystem);
	void UpdateTickInterval();
	/** Runs the preview query again if the preview is on. */
	void RefreshPathPreview();
	void InvalidatePathPreviewForWorldShift(const FVector& Offset);
	void UpdatePathPreviewDrawing(const FCustomNavPathRequest& Request);
	[[nodiscard]] FCustomNavPathRequest MakePathPreviewRequest() const;
	[[nodiscard]] FCustomNavPathResult FindPreviewPath(const FCustomNavPathRequest& Request) const;
	[[nodiscard]] static FCustomNavDebugPath MakeDebugPath(
		const FCustomNavPathRequest& Request, const FCustomNavPathResult& Result);
	[[nodiscard]] static FString MakePathSummary(const FCustomNavPathResult& Result);
	[[nodiscard]] static double ComputePathLength(const TArray<FVector>& Waypoints);
	/** Shows the region's tiles that wait for a rebuild; clears them when the actor has no region. */
	void RefreshPendingTiles();
	/** Tiled meshes: rebuilt and reused tiles, their bake time and the candidate assembly time. */
	[[nodiscard]] static FString MakeTileSummary(const FCustomNavRegionMesh& Mesh);

	static const FColor PathCompleteColor;
	static const FColor PathPartialColor;
	static const FColor PathFailedColor;

	UPROPERTY(VisibleAnywhere, Category = "Custom Navigation")
	TObjectPtr<UBoxComponent> BuildVolume;

	UPROPERTY(VisibleAnywhere, Category = "Custom Navigation")
	TObjectPtr<UCustomNavigationDebugComponent> DebugDraw;

	TWeakObjectPtr<UCustomNavigationWorldSubsystem> BoundSubsystem;
	FDelegateHandle BuildFinishedHandle;
	FDelegateHandle MeshInvalidatedHandle;
	TSharedPtr<FCustomNavHardcodedGeometryProvider> TestSceneProvider;
	FCustomNavGeometryProviderHandle TestSceneHandle;
	FBox TestSceneBounds = FBox(ForceInit);
	FVector TestSceneCenter = FVector::ZeroVector;
	double TestSceneBuiltHalfSize = -1.0;
	FCustomNavRegionKey RequestedKey;
	TSharedPtr<FCustomNavBoxGeometryProvider> BoxProvider;
	FCustomNavGeometryProviderHandle BoxProviderHandle;
	TArray<TWeakObjectPtr<UBoxComponent>> RuntimeBoxes;
	TSharedPtr<FCustomNavStaticMeshProviderBase> MeshProvider;
	FCustomNavGeometryProviderHandle MeshProviderHandle;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> RuntimeMeshes;
	FCustomNavPathResult LastPathResult;
	/** PreviewPath was called and ClearPathPreview was not; not saved. */
	uint8 bIsPathPreviewShown : 1;
};

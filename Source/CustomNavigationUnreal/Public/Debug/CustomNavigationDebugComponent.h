// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Debug/DebugDrawComponent.h"
#include "Data/CustomNavigationTypes.h"
#include "Data/Struct/CustomNavigationDebugPath.h"
#include "CustomNavigationDebugComponent.generated.h"

class FDebugRenderSceneProxy;
struct FCustomNavTileInfo;

/**
 * Draws one published FCustomNavRegionMesh: translucent filled polygons (coloured per Recast region)
 * plus polygon edges. Purely visual, it does not build anything. Feed it with SetMesh().
 *
 * The mesh is in world space, so the component's own transform is ignored.
 * Visible in editor and game views. With bAlwaysDraw = false it follows the "Navigation" show flag (P in the editor).
 */
UCLASS(ClassGroup = (Navigation), meta = (BlueprintSpawnableComponent), hidecategories = (Object, LOD, Lighting, Transform, Sockets, TextureStreaming))
class CUSTOMNAVIGATIONUNREAL_API UCustomNavigationDebugComponent : public UDebugDrawComponent
{
	GENERATED_BODY()

public:
	UCustomNavigationDebugComponent();

	/** Sets the mesh to draw (nullptr clears). The shared mesh is immutable, so it can be kept safely. */
	void SetMesh(FCustomNavRegionMeshPtr InMesh);
	const FCustomNavRegionMeshPtr& GetMesh() const { return Mesh; }

	/** Draws a route over the mesh until ClearPath, also when there is no mesh. */
	void SetPath(const FCustomNavDebugPath& InPath);
	void ClearPath();
	[[nodiscard]] const TOptional<FCustomNavDebugPath>& GetPath() const { return Path; }

	/** Tiles waiting for a rebuild (FCustomNavRegionStatus::DirtyTiles), outlined in PendingTileColor. */
	void SetPendingTiles(const TArray<FIntPoint>& InTiles);
	[[nodiscard]] const TArray<FIntPoint>& GetPendingTiles() const { return PendingTiles; }

	/** Draw regardless of the Navigation show flag. Off = toggled with P in the editor (or "show Navigation" in game), like the engine navmesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug")
	bool bAlwaysDraw = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug")
	bool bDrawFill = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug")
	bool bDrawPolygonEdges = true;

	/** Use the detail mesh (exact heights) for the fill when it exists; otherwise fan-triangulate polygons. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug")
	bool bPreferDetailMesh = true;

	/** Raises the drawing above the surface to avoid z-fighting [cm]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug", meta = (ClampMin = "0.0"))
	float DrawOffsetZ = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug", meta = (ClampMin = "0", ClampMax = "255"))
	int32 FillAlpha = 110;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug")
	FColor EdgeColor = FColor(10, 40, 70, 255);

	/** Tiled meshes: outlines each tile's core bounds, coloured by whether the last publication rebaked it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug|Tiles")
	bool bDrawTileBounds = true;

	/** Tiles baked by Recast for the drawn mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug|Tiles")
	FColor RebuiltTileColor = FColor(255, 170, 0, 255);

	/** Tiles whose cached data was reinstalled into the drawn mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug|Tiles")
	FColor ReusedTileColor = FColor(80, 200, 255, 255);

	/** Tiles whose input changed after the drawn mesh was published; they wait for a rebuild. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug|Tiles")
	FColor PendingTileColor = FColor(255, 40, 40, 255);

	/** Width of the tile outlines [cm]; pending tiles are drawn twice as wide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug|Tiles", meta = (ClampMin = "0.0"))
	float TileOutlineThickness = 4.f;

	/** Width of the route line set with SetPath [cm]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom Navigation Debug", meta = (ClampMin = "0.0"))
	float PathThickness = 6.f;

	/** Rebuilds the render proxy after changing properties at runtime. */
	UFUNCTION(BlueprintCallable, Category = "Custom Navigation Debug")
	void RefreshDrawing();

protected:
	virtual FDebugRenderSceneProxy* CreateDebugSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	/** Route height above the surface, as a multiple of DrawOffsetZ (the fill uses 1, the edges 1.5). */
	static constexpr float PathLiftScale = 3.f;
	/** Endpoint marker size [cm]. */
	static constexpr float PathMarkerSize = 40.f;
	/** Waypoint sphere radius [cm]. */
	static constexpr float PathWaypointRadius = 10.f;
	/** Dash length of the endpoint projection lines [cm]. */
	static constexpr float PathDashSize = 15.f;

	/** Pulls each outline inside its tile, so the outlines of neighbouring tiles stay apart at a seam [cm]. */
	static constexpr double TileOutlineInset = 10.0;
	static constexpr double MaxTileOutlineInsetFraction = 0.25;
	/** Pending outlines are this many times wider than the others. */
	static constexpr float PendingTileThicknessScale = 2.f;
	/** Tile outline height above the surface, as a multiple of DrawOffsetZ; below the route. */
	static constexpr double TileLiftScale = 2.0;

	void AddPathToProxy(FDebugRenderSceneProxy& Proxy) const;
	[[nodiscard]] FVector GetPathLift() const;
	[[nodiscard]] FBox GetPathBounds() const;
	void AddTilesToProxy(FDebugRenderSceneProxy& Proxy) const;
	[[nodiscard]] FBox MakeTileOutline(const FCustomNavTileInfo& Info) const;
	[[nodiscard]] bool IsTilePending(const FCustomNavTileInfo& Info) const;
	[[nodiscard]] FBox GetTileBounds() const;

	FCustomNavRegionMeshPtr Mesh;
	TOptional<FCustomNavDebugPath> Path;
	TArray<FIntPoint> PendingTiles;
};

// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationBuildSettings.generated.h"

/**
 * Settings for one region build. All distances are in Unreal units (centimeters).
 * Values are copied into the build snapshot, so changing them after a request does not affect a running build.
 * Defaults follow Unreal's default navmesh agent.
 */
USTRUCT(BlueprintType)
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavBuildSettings
{
	GENERATED_BODY()

	/** Horizontal voxel size [cm]. Smaller is more precise and slower. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxels", meta = (ClampMin = "1.0"))
	float CellSize = 19.f;

	/** Vertical voxel size [cm]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voxels", meta = (ClampMin = "1.0"))
	float CellHeight = 10.f;

	/** Agent radius [cm]. The walkable area is eroded by this amount away from walls and region edges. At most 127 cells (ceil(AgentRadius / CellSize)). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Agent", meta = (ClampMin = "0.0"))
	float AgentRadius = 34.f;

	/** Agent height [cm]. Spaces with a lower ceiling are not walkable. Must be at least 3 * CellHeight and at most 255 cells (ceil(AgentHeight / CellHeight)). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Agent", meta = (ClampMin = "0.0"))
	float AgentHeight = 144.f;

	/** Highest step the agent can climb [cm]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Agent", meta = (ClampMin = "0.0"))
	float AgentMaxClimb = 35.f;

	/** Steepest walkable slope [degrees], 0..89. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Agent", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float MaxSlopeDegrees = 44.f;

	/** Regions smaller than this many cells are removed (isolated islands). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Regions", meta = (ClampMin = "0"))
	int32 MinRegionAreaCells = 64;

	/** Regions smaller than this many cells are merged into neighbours when possible. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Regions", meta = (ClampMin = "0"))
	int32 MergeRegionAreaCells = 400;

	/** Longest allowed contour edge along the mesh border [cm]. 0 = no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Polygons", meta = (ClampMin = "0.0"))
	float MaxEdgeLength = 1200.f;

	/** How far simplified contours may deviate from the raw contour [cells]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Polygons", meta = (ClampMin = "0.0"))
	float MaxSimplificationError = 1.3f;

	/** Maximum vertices per output polygon, 3..6. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Polygons", meta = (ClampMin = "3", ClampMax = "6"))
	int32 MaxVertsPerPoly = 6;

	/** Build the detail (height) mesh. Without it the result has polygons only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detail")
	bool bBuildDetailMesh = true;

	/** Detail sampling distance [cm]. 0 disables sampling; otherwise must be >= 0.9 * CellSize. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detail", meta = (ClampMin = "0.0"))
	float DetailSampleDistance = 114.f;

	/** Maximum deviation of the detail mesh from the heightfield [cm]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detail", meta = (ClampMin = "0.0"))
	float DetailSampleMaxError = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filters")
	bool bFilterLowHangingObstacles = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filters")
	bool bFilterLedgeSpans = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filters")
	bool bFilterWalkableLowHeightSpans = true;

	/** Builds whose voxel grid (width * depth) exceeds this are rejected before any allocation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "1"))
	int64 MaxGridCells = 4096ll * 4096ll;

	/** Snapshot vertex limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "3"))
	int32 MaxInputVertices = 2000000;

	/** Snapshot triangle limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limits", meta = (ClampMin = "1"))
	int32 MaxInputTriangles = 2000000;

	/**
	 * Builds the region as a grid of square tiles that form one navmesh. A geometry change then rebakes only the tiles
	 * whose padded input overlaps it. The region must hold a whole number of tiles along X and Y.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tiles")
	bool bBuildTiles = false;

	/** Tile edge length in cells; a tile is TileSizeCells * CellSize wide on both horizontal axes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tiles",
		meta = (ClampMin = "16", ClampMax = "4096", EditCondition = "bBuildTiles"))
	int32 TileSizeCells = 128;

	bool Equals(const FCustomNavBuildSettings& Other) const;
};

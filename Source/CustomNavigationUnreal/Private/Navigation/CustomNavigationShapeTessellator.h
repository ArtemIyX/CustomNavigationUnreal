// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Closed triangle meshes of simple collision shapes in their own local frame. The winding is not guaranteed; callers
 * orient the triangles after transforming them (FCustomNavConvexSolid::OrientOutward).
 */
class FCustomNavShapeTessellator
{
public:
	/** Box centred on the origin with the given half extent: 8 corners, 12 triangles. */
	static void MakeBox(const FVector& HalfExtent, TArray<FVector>& OutVertices, TArray<int32>& OutIndices);

	/**
	 * Capsule along Z centred on the origin: two hemispheres of Radius whose centres are HalfLength above and below the
	 * origin. HalfLength = 0 gives a sphere.
	 */
	static void MakeCapsule(double Radius, double HalfLength, TArray<FVector>& OutVertices, TArray<int32>& OutIndices);

private:
	/** Segments around Z; 16 keeps a sphere within 2 % of its radius, like the engine navmesh export. */
	static constexpr int32 NumSegments = 16;
	/** Latitude rings per hemisphere, the equator included. */
	static constexpr int32 NumHemisphereRings = 4;

	static void AddRing(double RingRadius, double Z, TArray<FVector>& OutVertices);
	static void ConnectRings(int32 LowerStart, int32 UpperStart, TArray<int32>& OutIndices);
	static void AddPoleFan(int32 Pole, int32 RingStart, TArray<int32>& OutIndices);
};

// Created by Stalker7274

#include "Navigation/CustomNavigationShapeTessellator.h"

void FCustomNavShapeTessellator::MakeBox(
	const FVector& HalfExtent, TArray<FVector>& OutVertices, TArray<int32>& OutIndices)
{
	static constexpr int32 NumCorners = 8;
	static constexpr int32 NumBoxIndices = 36;
	static constexpr double SignX[NumCorners] = {-1.0, 1.0, 1.0, -1.0, -1.0, 1.0, 1.0, -1.0};
	static constexpr double SignY[NumCorners] = {-1.0, -1.0, 1.0, 1.0, -1.0, -1.0, 1.0, 1.0};
	static constexpr double SignZ[NumCorners] = {-1.0, -1.0, -1.0, -1.0, 1.0, 1.0, 1.0, 1.0};
	static constexpr int32 BoxIndices[NumBoxIndices] = {
		4, 5, 6, 4, 6, 7, 0, 2, 1, 0, 3, 2, 0, 1, 5, 0, 5, 4, 2, 3, 7, 2, 7, 6, 1, 2, 6, 1, 6, 5, 3, 0, 4, 3, 4, 7};

	OutVertices.Reset(NumCorners);
	for (int32 Corner = 0; Corner < NumCorners; ++Corner)
	{
		OutVertices.Add(FVector(SignX[Corner], SignY[Corner], SignZ[Corner]) * HalfExtent);
	}
	OutIndices.Reset(NumBoxIndices);
	OutIndices.Append(BoxIndices, NumBoxIndices);
}

void FCustomNavShapeTessellator::MakeCapsule(
	const double Radius, const double HalfLength, TArray<FVector>& OutVertices, TArray<int32>& OutIndices)
{
	static constexpr int32 NumPoles = 2;
	static constexpr int32 MaxRings = 2 * NumHemisphereRings;
	static constexpr int32 IndicesPerQuad = 6;
	// A sphere shares its equator between both hemispheres; a second copy would only add zero-area triangles.
	const bool bHasCylinder = HalfLength > 0.0;
	OutVertices.Reset(MaxRings * NumSegments + NumPoles);
	OutIndices.Reset((MaxRings + 1) * NumSegments * IndicesPerQuad);

	// Rings from the bottom up: lower hemisphere from just above its pole to its equator, then the upper one.
	int32 NumRings = 0;
	for (int32 Ring = 0; Ring < MaxRings; ++Ring)
	{
		const bool bIsUpper = Ring >= NumHemisphereRings;
		if (Ring == NumHemisphereRings && !bHasCylinder)
		{
			continue;
		}
		const int32 Step = bIsUpper ? Ring - NumHemisphereRings : NumHemisphereRings - 1 - Ring;
		const double Latitude = HALF_PI * static_cast<double>(Step) / static_cast<double>(NumHemisphereRings);
		const double Height = Radius * FMath::Sin(Latitude);
		const double Z = bIsUpper ? HalfLength + Height : -HalfLength - Height;
		AddRing(Radius * FMath::Cos(Latitude), Z, OutVertices);
		++NumRings;
	}
	for (int32 Ring = 0; Ring + 1 < NumRings; ++Ring)
	{
		ConnectRings(Ring * NumSegments, (Ring + 1) * NumSegments, OutIndices);
	}

	const int32 BottomPole = OutVertices.Add(FVector(0.0, 0.0, -HalfLength - Radius));
	const int32 TopPole = OutVertices.Add(FVector(0.0, 0.0, HalfLength + Radius));
	AddPoleFan(BottomPole, 0, OutIndices);
	AddPoleFan(TopPole, (NumRings - 1) * NumSegments, OutIndices);
}

void FCustomNavShapeTessellator::AddRing(const double RingRadius, const double Z, TArray<FVector>& OutVertices)
{
	for (int32 Segment = 0; Segment < NumSegments; ++Segment)
	{
		const double Angle = UE_DOUBLE_TWO_PI * static_cast<double>(Segment) / static_cast<double>(NumSegments);
		OutVertices.Add(FVector(RingRadius * FMath::Cos(Angle), RingRadius * FMath::Sin(Angle), Z));
	}
}

void FCustomNavShapeTessellator::ConnectRings(const int32 LowerStart, const int32 UpperStart, TArray<int32>& OutIndices)
{
	for (int32 Segment = 0; Segment < NumSegments; ++Segment)
	{
		const int32 Next = (Segment + 1) % NumSegments;
		OutIndices.Append({LowerStart + Segment, LowerStart + Next, UpperStart + Next});
		OutIndices.Append({LowerStart + Segment, UpperStart + Next, UpperStart + Segment});
	}
}

void FCustomNavShapeTessellator::AddPoleFan(const int32 Pole, const int32 RingStart, TArray<int32>& OutIndices)
{
	for (int32 Segment = 0; Segment < NumSegments; ++Segment)
	{
		OutIndices.Append({Pole, RingStart + Segment, RingStart + (Segment + 1) % NumSegments});
	}
}

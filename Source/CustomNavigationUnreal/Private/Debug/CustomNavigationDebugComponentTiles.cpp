// Created by Stalker7274

#include "Debug/CustomNavigationDebugComponent.h"
#include "Data/Struct/CustomNavigationTileInfo.h"
#include "DebugRenderSceneProxy.h"

void UCustomNavigationDebugComponent::SetPendingTiles(const TArray<FIntPoint>& InTiles)
{
	if (PendingTiles == InTiles)
	{
		return;
	}
	PendingTiles = InTiles;
	RefreshDrawing();
}

void UCustomNavigationDebugComponent::AddTilesToProxy(FDebugRenderSceneProxy& Proxy) const
{
	if (!bDrawTileBounds || !Mesh.IsValid())
	{
		return;
	}
	Proxy.Boxes.Reserve(Proxy.Boxes.Num() + Mesh->Tiles.Num());
	for (const FCustomNavTileInfo& Info : Mesh->Tiles)
	{
		const bool bIsPending = IsTilePending(Info);
		const FColor& BakeColor = Info.bRebuilt ? RebuiltTileColor : ReusedTileColor;
		const FColor& Color = bIsPending ? PendingTileColor : BakeColor;
		const float Thickness = bIsPending ? TileOutlineThickness * PendingTileThicknessScale : TileOutlineThickness;
		Proxy.Boxes.Emplace(MakeTileOutline(Info), Color, FDebugRenderSceneProxy::WireMesh, Thickness);
	}
}

FBox UCustomNavigationDebugComponent::MakeTileOutline(const FCustomNavTileInfo& Info) const
{
	// Hug the walkable surfaces instead of spanning the whole region height; a flat floor gives a flat outline.
	const FBox& Vertical = Mesh->MeshBounds.IsValid ? Mesh->MeshBounds : Info.CoreBounds;
	const double Lift = static_cast<double>(DrawOffsetZ) * TileLiftScale;
	const FVector Size = Info.CoreBounds.GetSize();
	const double InsetX = FMath::Min(TileOutlineInset, Size.X * MaxTileOutlineInsetFraction);
	const double InsetY = FMath::Min(TileOutlineInset, Size.Y * MaxTileOutlineInsetFraction);
	const FVector Min(Info.CoreBounds.Min.X + InsetX, Info.CoreBounds.Min.Y + InsetY, Vertical.Min.Z + Lift);
	const FVector Max(Info.CoreBounds.Max.X - InsetX, Info.CoreBounds.Max.Y - InsetY, Vertical.Max.Z + Lift);
	return FBox(Min, Max);
}

bool UCustomNavigationDebugComponent::IsTilePending(const FCustomNavTileInfo& Info) const
{
	return PendingTiles.Contains(Info.Coord);
}

FBox UCustomNavigationDebugComponent::GetTileBounds() const
{
	FBox TileBox(ForceInit);
	if (!bDrawTileBounds || !Mesh.IsValid())
	{
		return TileBox;
	}
	for (const FCustomNavTileInfo& Info : Mesh->Tiles)
	{
		TileBox += MakeTileOutline(Info);
	}
	return TileBox;
}

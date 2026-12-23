// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CameraTourPortrait.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "RTS_Survival/GameUI/CameraTour/W_MissionCameraTour.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"

FHudPortraitPlace FCameraTourPortrait::FindPlace(UObject* const WorldContext,
                                                 const UPlayerPortraitManager* const PortraitManager)
{
	FHudPortraitPlace Place;
	UW_Portrait* const HudPortrait = IsValid(PortraitManager) ? PortraitManager->GetHudPortraitWidget() : nullptr;
	if (not IsValid(HudPortrait))
	{
		return Place;
	}
	Place.PortraitClass = HudPortrait->GetClass();
	// The portrait is laid out while hidden between lines (Hidden, not Collapsed), so its geometry is current.
	const FGeometry& Geometry = HudPortrait->GetCachedGeometry();
	const FVector2D LocalSize(Geometry.GetLocalSize());
	if (LocalSize.X < 1.0 || LocalSize.Y < 1.0)
	{
		return Place;
	}
	FVector2D PixelTopLeft;
	FVector2D ViewportTopLeft;
	FVector2D PixelBottomRight;
	FVector2D ViewportBottomRight;
	USlateBlueprintLibrary::AbsoluteToViewport(WorldContext, FVector2D(Geometry.GetAbsolutePosition()),
	                                           PixelTopLeft, ViewportTopLeft);
	USlateBlueprintLibrary::AbsoluteToViewport(WorldContext, FVector2D(Geometry.LocalToAbsolute(LocalSize)),
	                                           PixelBottomRight, ViewportBottomRight);
	const FVector2D ViewportSize = ViewportBottomRight - ViewportTopLeft;
	if (ViewportSize.X < 1.0 || ViewportSize.Y < 1.0)
	{
		return Place;
	}
	Place.ViewportPosition = ViewportTopLeft;
	Place.ViewportSize = ViewportSize;
	Place.bHasRect = true;
	return Place;
}

void FCameraTourPortrait::Host(UW_MissionCameraTour& Tour, UPlayerPortraitManager* const PortraitManager,
                               const FHudPortraitPlace& Place)
{
	if (Place.PortraitClass == nullptr || not IsValid(PortraitManager))
	{
		return;
	}
	UW_Portrait* const PortraitCopy = Tour.AddPortraitCopy(Place.PortraitClass, Place.ViewportPosition,
	                                                       Place.ViewportSize, not Place.bHasRect);
	if (PortraitCopy == nullptr)
	{
		return;
	}
	PortraitManager->SetCinematicPortraitHost(PortraitCopy);
}

void FCameraTourPortrait::Release(const UW_MissionCameraTour& Tour, UPlayerPortraitManager* const PortraitManager)
{
	if (Tour.GetPortraitCopy() == nullptr || not IsValid(PortraitManager))
	{
		return;
	}
	PortraitManager->ClearCinematicPortraitHost(Tour.GetPortraitCopy());
}

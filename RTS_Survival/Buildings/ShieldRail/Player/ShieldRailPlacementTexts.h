// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

enum class EBuildingExpansionType : uint8;
enum class ERTSResourceType : uint8;
enum class EShieldRailBayRefusal : uint8;
enum class EShieldRailRefusal : uint8;
struct FPlacementPanelContent;

/** @brief What the placement panel tells about a plate, a building or track that is being placed. */
struct FShieldRailPlacementInfo
{
	EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(0);
	EShieldRailRefusal Refusal = static_cast<EShieldRailRefusal>(0);
	bool bIsTrack = false;
	// Track with a fixed shape: a passing bay or a siding.
	bool bIsPassing = false;
	// There is something to buy; track needs a second point first.
	bool bHasPlan = false;
	bool bIsRebuild = false;
	bool bIsIsland = false;
	// Track that is not joined to the base at either end; it is not for sale.
	bool bIsLoose = false;
	// The ground where a bucket wheel cart can dig is marked.
	bool bShowsWheelReach = false;
	// The new track is allowed, but too short for a bucket wheel cart to stop on.
	bool bHasNoWheelStop = false;
	bool bCanPay = true;
	TMap<ERTSResourceType, int32> ItemCosts;
	// Empty when it is free.
	TMap<ERTSResourceType, int32> TrackCosts;
	double TrackMetres = 0.0;
	int32 RouteIndex = 0;
	int32 RouteCount = 0;
	// Routes from the new platform to the HQ that share no track; with one, a single cut switches it off.
	int32 RoutesToHQ = 0;
};

namespace ShieldRailPlacementTexts
{
	/** @return Why something cannot be placed, short enough for the status line. */
	FText GetRefusalText(EShieldRailRefusal Refusal);
	FText GetNoRoomForCarText(int32 CarCount, int32 CarLimit);
	FText GetNoMoreCartsText(int32 CartLimit);
	FText GetNoMoreShellCartsText(int32 CartLimit);
	FText GetNoMoreWheelCartsText(int32 CartLimit);
	/** @return Why a bucket wheel cart would have nothing to do. */
	FText GetNoOreText();
	FText GetHallTakenText();
	FText GetBayRefusalText(EShieldRailBayRefusal Refusal);
	FText GetLooseTrackText();
	FText GetCostText(const TMap<ERTSResourceType, int32>& Costs);
	FText GetUnderFireText();
	FText GetPlateNeededText();
	/** @return What the panel tells about cut track, or about a platform that lost its supply through it. */
	FPlacementPanelContent MakeRepairContent(int32 Metal, bool bIsPlatform);
	FPlacementPanelContent MakeContent(const FShieldRailPlacementInfo& Info);
}

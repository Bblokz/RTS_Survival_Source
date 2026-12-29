// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlacementTexts.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTypes.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/PlacementPanelTypes.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#define LOCTEXT_NAMESPACE "ShieldRailPlacement"

namespace ShieldRailPlacementTextsPrivate
{
	void AddStatus(const FShieldRailPlacementInfo& Info, FPlacementPanelContent& OutContent)
	{
		if (Info.bIsTrack && not Info.bHasPlan)
		{
			OutContent.Status = EPlacementPanelStatus::Info;
			OutContent.StatusText = Info.bIsPassing
				                        ? LOCTEXT("StartPassing", "Point at your track")
				                        : LOCTEXT("StartTrack", "Click to set the start");
			return;
		}
		if (Info.Refusal != EShieldRailRefusal::None)
		{
			OutContent.Status = EPlacementPanelStatus::Blocked;
			OutContent.StatusText = ShieldRailPlacementTexts::GetRefusalText(Info.Refusal);
			return;
		}
		if (not Info.bCanPay)
		{
			OutContent.Status = EPlacementPanelStatus::Blocked;
			OutContent.StatusText = LOCTEXT("CannotPay", "Not enough resources");
			return;
		}
		if (Info.bIsLoose)
		{
			OutContent.Status = EPlacementPanelStatus::Info;
			OutContent.StatusText = ShieldRailPlacementTexts::GetLooseTrackText();
			return;
		}
		OutContent.Status = EPlacementPanelStatus::Ready;
		OutContent.StatusText = Info.bIsTrack
			                        ? LOCTEXT("ReadyTrack", "Ready")
			                        : Info.bIsRebuild
			                        ? LOCTEXT("Rebuild", "On the old plate")
			                        : Info.bIsIsland
			                        ? LOCTEXT("Island", "Island")
			                        : LOCTEXT("Attached", "Attached to the base");
	}

	void AddCosts(const FShieldRailPlacementInfo& Info, FPlacementPanelContent& OutContent)
	{
		const bool bIsWarning = not Info.bCanPay;
		if (not Info.bIsTrack)
		{
			OutContent.Stats.Add({Info.Type == EBuildingExpansionType::BTX_RusRailPlate
				                      ? LOCTEXT("PlateRow", "Plate")
				                      : LOCTEXT("BuildingRow", "Building"),
			                      ShieldRailPlacementTexts::GetCostText(Info.ItemCosts), bIsWarning});
		}
		if (not Info.bHasPlan || Info.bIsRebuild)
		{
			return;
		}
		OutContent.Stats.Add({
			FText::Format(LOCTEXT("TrackRow", "Track {0} m"), FText::AsNumber(FMath::RoundToInt32(Info.TrackMetres))),
			Info.TrackCosts.IsEmpty() ? LOCTEXT("Free", "Free") : ShieldRailPlacementTexts::GetCostText(Info.TrackCosts),
			bIsWarning
		});
		if (Info.bIsTrack || Info.Refusal != EShieldRailRefusal::None)
		{
			return;
		}
		if (not Info.TrackCosts.IsEmpty())
		{
			TMap<ERTSResourceType, int32> Total = Info.ItemCosts;
			for (const TPair<ERTSResourceType, int32>& Cost : Info.TrackCosts)
			{
				Total.FindOrAdd(Cost.Key) += Cost.Value;
			}
			OutContent.Stats.Add({LOCTEXT("TotalRow", "Total"), ShieldRailPlacementTexts::GetCostText(Total), bIsWarning});
		}
		constexpr int32 SafeRouteCount = 2;
		OutContent.Stats.Add({LOCTEXT("RoutesToHQRow", "Routes to HQ"), FText::AsNumber(Info.RoutesToHQ),
		                      Info.RoutesToHQ < SafeRouteCount});
		if (Info.RouteCount > 1)
		{
			OutContent.Stats.Add({LOCTEXT("RouteRow", "Route"), FText::Format(
				                      LOCTEXT("RouteOf", "{0} / {1}"), Info.RouteIndex % Info.RouteCount + 1,
				                      Info.RouteCount), false});
		}
	}

	void AddKeys(const FShieldRailPlacementInfo& Info, FPlacementPanelContent& OutContent)
	{
		const FText Primary = LOCTEXT("PrimaryKey", "LMB");
		const FText Secondary = LOCTEXT("SecondaryKey", "RMB");
		if (Info.bIsPassing)
		{
			if (Info.bHasPlan && Info.Refusal == EShieldRailRefusal::None)
			{
				OutContent.KeyHints.Add({{Primary}, LOCTEXT("BuildAction", "Build")});
			}
			OutContent.KeyHints.Add({{Secondary}, LOCTEXT("CancelAction", "Cancel")});
			if (Info.Type == EBuildingExpansionType::BTX_RusRailSiding)
			{
				OutContent.KeyHints.Add({{LOCTEXT("LeftKey", "<"), LOCTEXT("RightKey", ">")}, LOCTEXT("FlipAction", "Flip")});
			}
			return;
		}
		if (Info.bIsTrack)
		{
			OutContent.KeyHints.Add({{Primary}, LOCTEXT("PointAction", "Point, on track or twice to build")});
			OutContent.KeyHints.Add({{Secondary}, LOCTEXT("BackAction", "Back")});
			return;
		}
		if (Info.Refusal == EShieldRailRefusal::None)
		{
			OutContent.KeyHints.Add({{Primary}, LOCTEXT("BuildAction", "Build")});
		}
		OutContent.KeyHints.Add({{Secondary}, LOCTEXT("CancelAction", "Cancel")});
		OutContent.KeyHints.Add({{LOCTEXT("LeftKey", "<"), LOCTEXT("RightKey", ">")}, LOCTEXT("RotateAction", "Rotate")});
		if (Info.RouteCount > 1)
		{
			OutContent.KeyHints.Add({{LOCTEXT("RouteKey", "Tab")}, LOCTEXT("RouteAction", "Route")});
		}
	}
}

FText ShieldRailPlacementTexts::GetLooseTrackText()
{
	return LOCTEXT("LooseTrack", "Not joined to the base");
}

FText ShieldRailPlacementTexts::GetRefusalText(const EShieldRailRefusal Refusal)
{
	switch (Refusal)
	{
	case EShieldRailRefusal::None:
		return FText::GetEmpty();
	case EShieldRailRefusal::TooShort:
		return LOCTEXT("TooShort", "Too short");
	case EShieldRailRefusal::TooTight:
		return LOCTEXT("TooTight", "Bend too tight");
	case EShieldRailRefusal::TooSteep:
		return LOCTEXT("TooSteep", "Ground too steep");
	case EShieldRailRefusal::Blocked:
		return LOCTEXT("Blocked", "Something is in the way");
	case EShieldRailRefusal::TooCloseToTrack:
		return LOCTEXT("TooCloseToTrack", "Too close to track");
	case EShieldRailRefusal::CrossingTooShallow:
		return LOCTEXT("CrossingTooShallow", "Crosses track too flat");
	case EShieldRailRefusal::CrossesItself:
		return LOCTEXT("CrossesItself", "Crosses itself");
	case EShieldRailRefusal::NoRoomForJunction:
		return LOCTEXT("NoRoomForJunction", "No room for a switch");
	case EShieldRailRefusal::IslandFull:
		return LOCTEXT("IslandFull", "Island is full");
	case EShieldRailRefusal::BlocksExit:
		return LOCTEXT("BlocksExit", "Blocks the HQ exit");
	case EShieldRailRefusal::TooFarForLink:
		return LOCTEXT("TooFarForLink", "Too far from the base");
	case EShieldRailRefusal::NoStraightTrack:
		return LOCTEXT("NoStraightTrack", "Needs a longer straight");
	case EShieldRailRefusal::NoWayOutForTrain:
		return LOCTEXT("NoWayOutForTrain", "No way out for a train");
	default:
		return LOCTEXT("NoRoute", "No route to the HQ");
	}
}

FText ShieldRailPlacementTexts::GetNoRoomForCarText(const int32 CarCount, const int32 CarLimit)
{
	return FText::Format(LOCTEXT("NoRoomForCar", "Gun cars {0}/{1}: lay more track"), CarCount, CarLimit);
}

FText ShieldRailPlacementTexts::GetNoMoreCartsText(const int32 CartLimit)
{
	return FText::Format(LOCTEXT("NoMoreCarts", "No more than {0} drop-off carts"), CartLimit);
}

FText ShieldRailPlacementTexts::GetNoMoreShellCartsText(const int32 CartLimit)
{
	return FText::Format(LOCTEXT("NoMoreShellCarts", "No more than {0} shell carts"), CartLimit);
}

FText ShieldRailPlacementTexts::GetNoMoreWheelCartsText(const int32 CartLimit)
{
	return FText::Format(LOCTEXT("NoMoreWheelCarts", "No more than {0} bucket wheel carts"), CartLimit);
}

FText ShieldRailPlacementTexts::GetNoOreText()
{
	return LOCTEXT("NoOreAtTrack", "No radixite beside the track: lay track closer");
}

FText ShieldRailPlacementTexts::GetHallTakenText()
{
	return LOCTEXT("HallTaken", "Another car is still in the hall");
}

FText ShieldRailPlacementTexts::GetBayRefusalText(const EShieldRailBayRefusal Refusal)
{
	switch (Refusal)
	{
	case EShieldRailBayRefusal::AlreadyThere:
		return LOCTEXT("BayAlreadyThere", "The HQ already has one");
	case EShieldRailBayRefusal::NoHeadquarters:
		return LOCTEXT("BayNeedsHQ", "The HQ has to stand first");
	default:
		return LOCTEXT("BayNotInGame", "Not available");
	}
}

FText ShieldRailPlacementTexts::GetCostText(const TMap<ERTSResourceType, int32>& Costs)
{
	TArray<FString> Parts;
	for (const TPair<ERTSResourceType, int32>& Cost : Costs)
	{
		if (Cost.Value > 0)
		{
			Parts.Add(FString::Printf(TEXT("%d %s"), Cost.Value, *Global_GetResourceTypeDisplayString(Cost.Key)));
		}
	}
	return FText::FromString(FString::Join(Parts, TEXT(", ")));
}

FText ShieldRailPlacementTexts::GetUnderFireText()
{
	return LOCTEXT("UnderFire", "The track is still under fire");
}

FText ShieldRailPlacementTexts::GetPlateNeededText()
{
	return LOCTEXT("PlateNeeded", "Other plates get their supply over this one");
}

FPlacementPanelContent ShieldRailPlacementTexts::MakeRepairContent(const int32 Metal, const bool bIsPlatform)
{
	FPlacementPanelContent Content;
	Content.Title = bIsPlatform ? LOCTEXT("CutOffTitle", "Cut off") : LOCTEXT("CutTitle", "Cut track");
	Content.Status = EPlacementPanelStatus::Blocked;
	Content.StatusText = bIsPlatform ? LOCTEXT("NoRoute", "No route to HQ") : LOCTEXT("TrackCut", "Nothing can pass");
	Content.Stats.Add({
		bIsPlatform ? LOCTEXT("RepairRoute", "Repair route") : LOCTEXT("Repair", "Repair"),
		GetCostText({{ERTSResourceType::Resource_Metal, Metal}}), false
	});
	Content.KeyHints.Add({{LOCTEXT("PrimaryKey", "LMB")}, LOCTEXT("RepairAction", "Repair")});
	return Content;
}

FPlacementPanelContent ShieldRailPlacementTexts::MakeContent(const FShieldRailPlacementInfo& Info)
{
	using namespace ShieldRailPlacementTextsPrivate;
	FPlacementPanelContent Content;
	Content.Title = FText::FromString(Global_GetBxpDisplayString(Info.Type).ToUpper());
	AddStatus(Info, Content);
	AddCosts(Info, Content);
	if (Info.bShowsWheelReach)
	{
		Content.Stats.Add({LOCTEXT("ReachRow", "Striped ground"), LOCTEXT("ReachValue", "Bucket wheel digs here"), false});
	}
	if (Info.bHasNoWheelStop)
	{
		Content.Stats.Add({LOCTEXT("NoStopRow", "Bucket wheel"), LOCTEXT("NoStopValue", "No room to stop here"), false});
	}
	AddKeys(Info, Content);
	return Content;
}

#undef LOCTEXT_NAMESPACE

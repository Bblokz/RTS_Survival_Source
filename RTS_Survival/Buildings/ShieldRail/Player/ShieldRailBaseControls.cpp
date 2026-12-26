// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailBaseControls.h"

#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartComponent.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/PlacementPanelTypes.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/W_PlacementPanel.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "ShieldRailPlacementTexts.h"

namespace ShieldRailBaseControlsPrivate
{
	constexpr double CutReach = 600.0;
	// From the click to track that a selected gun car is sent to; farther away the click is an attack order or nothing.
	constexpr double TrackReach = 500.0;

	bool GetIsNearTrack(const AShieldRailBase& Base, const FVector& Ground)
	{
		const FShieldRailNetwork& Network = Base.GetState().GetNetwork();
		const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Ground), false);
		return Spot.GetIsValid() && FVector::Dist2D(ShieldRailTravel::GetLocation(Network, Spot), Ground) <= TrackReach;
	}
}

UShieldRailBaseControls::UShieldRailBaseControls()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.05f;
}

ACPPController* UShieldRailBaseControls::GetPlayerController() const
{
	return Cast<ACPPController>(GetOwner());
}

AShieldRailBase* UShieldRailBaseControls::FindBase() const
{
	AShieldRailBase* Base = AShieldRailBase::FindForPlayer(GetWorld(), FRTSPlayerStates::GetLocalPlayer(this));
	return IsValid(Base) && Base->GetHasHeadquarters() ? Base : nullptr;
}

UW_PlacementPanel* UShieldRailBaseControls::GetPanel() const
{
	const ACPPController* Controller = GetPlayerController();
	const ACPPConstructionPreview* Preview = IsValid(Controller) ? Controller->CPPConstructionPreviewRef : nullptr;
	return IsValid(Preview) ? Preview->GetPlacementPanel() : nullptr;
}

FShieldRailHover UShieldRailBaseControls::FindHover(const FVector& Ground) const
{
	FShieldRailHover Hover;
	const AShieldRailBase* Base = FindBase();
	if (not IsValid(Base))
	{
		return Hover;
	}
	const FShieldRailBaseState& State = Base->GetState();
	const TOptional<FShieldRailSectionId> Cut =
		State.FindCutNear(FVector2D(Ground), ShieldRailBaseControlsPrivate::CutReach);
	if (Cut.IsSet())
	{
		Hover.Repairs = {Cut.GetValue()};
		Hover.Location = State.GetSectionLocation(Cut.GetValue());
		return Hover;
	}
	const int32 RegionId = State.FindRegionAt(FVector2D(Ground));
	if (RegionId != INDEX_NONE)
	{
		Hover.Repairs = Base->GetRepairsOfRoute(RegionId);
		Hover.Location = Ground;
		Hover.RegionId = RegionId;
	}
	return Hover;
}

bool UShieldRailBaseControls::TryRepair(const FVector& Ground)
{
	const FShieldRailHover Hover = FindHover(Ground);
	ACPPController* Controller = GetPlayerController();
	if (Hover.Repairs.IsEmpty() || not IsValid(Controller))
	{
		return false;
	}
	AShieldRailBase* Base = FindBase();
	UPlayerResourceManager* Resources = Controller->GetPlayerResourceManager();
	if (not IsValid(Base) || not IsValid(Resources))
	{
		return false;
	}
	const TMap<ERTSResourceType, int32> Costs = {
		{ERTSResourceType::Resource_Metal, GetDefault<UShieldRailSettings>()->RepairMetal}
	};
	bool bHasRepaired = false;
	for (const FShieldRailSectionId& Section : Hover.Repairs)
	{
		if (not Base->GetCanRepair(Section))
		{
			continue;
		}
		const EPlayerError Error = Resources->GetCanPayForCost(Costs);
		if (Error != EPlayerError::Error_None)
		{
			Controller->DisplayErrorMessage(Error);
			return true;
		}
		if (not Resources->PayForCosts(Costs))
		{
			return true;
		}
		if (not Base->StartRepair(Section))
		{
			Resources->RefundCosts(Costs);
			continue;
		}
		bHasRepaired = true;
	}
	if (not bHasRepaired)
	{
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetUnderFireText());
	}
	return true;
}

bool UShieldRailBaseControls::TryOrderGunCars(const TArray<AActor*>& Units, const FVector& Ground) const
{
	const AShieldRailBase* Base = FindBase();
	UShieldRailTrafficComponent* Traffic = IsValid(Base) ? Base->GetTraffic() : nullptr;
	if (not IsValid(Traffic))
	{
		return false;
	}
	const bool bIsOnTrack = ShieldRailBaseControlsPrivate::GetIsNearTrack(*Base, Ground);
	bool bHasOrdered = false;
	for (const AActor* Unit : Units)
	{
		AShieldRailCar* Car = Traffic->FindCarOfTurret(Unit);
		if (not IsValid(Car))
		{
			continue;
		}
		// For a cart this is where harvesters find it from now on; it finishes its trip first.
		const bool bIsCart = Car->GetKind() == EShieldRailCarKind::Cart;
		bHasOrdered |= bIsOnTrack &&
			(bIsCart ? Base->GetCarts()->OrderStop(*Car, Ground) : Traffic->OrderCar(*Car, Ground));
	}
	return bHasOrdered;
}

bool UShieldRailBaseControls::TrySellPlate(const FVector& Ground)
{
	AShieldRailBase* Base = FindBase();
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Base) || not IsValid(Controller))
	{
		return false;
	}
	const int32 RegionId = Base->GetState().FindRegionAt(FVector2D(Ground));
	const FShieldRailPlatform* HQ = Base->GetState().FindHQ();
	const bool bIsHQ = HQ != nullptr && HQ->Region.Id == RegionId;
	const bool bIsInUse = Base->GetTenants().ContainsByPredicate([RegionId](const FShieldRailTenant& Tenant)
	{
		return Tenant.RegionId == RegionId && Tenant.Building.IsValid();
	});
	if (RegionId == INDEX_NONE || bIsHQ || bIsInUse)
	{
		return false;
	}
	if (not Base->RemoveEmptyRegion(RegionId))
	{
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetPlateNeededText());
		return true;
	}
	if (UPlayerResourceManager* Resources = Controller->GetPlayerResourceManager())
	{
		const int32 Metal = FMath::RoundToInt32(
			GetDefault<UShieldRailSettings>()->EmptyPlateMetal * RTSSellRules::RefundFraction);
		const TMap<ERTSResourceType, int32> Refund = {{ERTSResourceType::Resource_Metal, Metal}};
		Resources->RefundCosts(Refund);
	}
	return true;
}

void UShieldRailBaseControls::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ACPPController* Controller = GetPlayerController();
	const bool bIsBusy = not IsValid(Controller) || Controller->GetIsPlacingSomething() ||
		Controller->GetIsSellModeActive();
	if (bIsBusy)
	{
		// The panel now belongs to what is being placed.
		bM_IsPanelShown = false;
		return;
	}
	const AShieldRailBase* Base = FindBase();
	bool bHasGround = false;
	FVector Ground = not IsValid(Base) || Base->GetState().GetCuts().IsEmpty()
		                       ? FVector::ZeroVector
		                       : Controller->GetCursorWorldPosition(
			                       DeveloperSettings::UIUX::SightDistanceMouse, bHasGround);
#if RTS_WITH_MAP_TESTS
	if (M_MapTestCursor.IsSet())
	{
		Ground = M_MapTestCursor.GetValue();
		bHasGround = IsValid(Base);
	}
#endif
	const FShieldRailHover Hover = bHasGround ? FindHover(Ground) : FShieldRailHover();
	if (Hover.Repairs.IsEmpty())
	{
		HideHover();
		return;
	}
	ShowHover(Hover, DeltaTime);
}

void UShieldRailBaseControls::ShowHover(const FShieldRailHover& Hover, const float DeltaTime)
{
	UW_PlacementPanel* Panel = GetPanel();
	if (not IsValid(Panel))
	{
		return;
	}
	const int32 Metal = GetDefault<UShieldRailSettings>()->RepairMetal * Hover.Repairs.Num();
	constexpr double HalfSize = 300.0;
	bM_IsPanelShown = true;
	Panel->ShowPanel();
	Panel->SetContent(ShieldRailPlacementTexts::MakeRepairContent(Metal, Hover.RegionId != INDEX_NONE));
	Panel->UpdateDocking(FBox::BuildAABB(Hover.Location, FVector(HalfSize)), DeltaTime);
}

void UShieldRailBaseControls::HideHover()
{
	UW_PlacementPanel* Panel = bM_IsPanelShown ? GetPanel() : nullptr;
	bM_IsPanelShown = false;
	if (IsValid(Panel))
	{
		Panel->HidePanel();
	}
}

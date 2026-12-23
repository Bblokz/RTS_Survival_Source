// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerQuickSelectComponent.h"

#include "EngineUtils.h"
#include "IdleUnitGathering.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/SelectionHelpers/PlayerSelectionHelpers.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Scavenging/ScavengerComponent/ScavengerComponent.h"
#include "RTS_Survival/Subsystems/HotkeyProviderSubsystem/RTSHotkeyTypes.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

UPlayerQuickSelectComponent::UPlayerQuickSelectComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FName UPlayerQuickSelectComponent::GetInputActionName(const EUnitQuickSelect Type)
{
	switch (Type)
	{
	case EUnitQuickSelect::Scavengers: return RTSHotkeyTypes::SelectAllScavengersActionName;
	case EUnitQuickSelect::CombatUnits: return RTSHotkeyTypes::SelectAllCombatUnitsActionName;
	case EUnitQuickSelect::IdleHarvesters: return RTSHotkeyTypes::SelectIdleHarvestersActionName;
	case EUnitQuickSelect::IdleNomadicTrucks: return RTSHotkeyTypes::SelectIdleNomadicTrucksActionName;
	default: return NAME_None;
	}
}

void UPlayerQuickSelectComponent::GatherUnits(const EUnitQuickSelect Type, TArray<AActor*>& OutUnits) const
{
	OutUnits.Reset();
	const ACPPController* const Controller = GetOwningController();
	UWorld* const World = GetWorld();
	if (not IsValid(Controller) || not IsValid(World))
	{
		return;
	}
	// The same mask the marquee uses: in a co-op match the player may also hold units of a seat they took over.
	const uint8 ControlMask = FRTSPlayers::HasMatchRoles()
		                          ? FRTSPlayerStates::SelectionMask(Controller)
		                          : RTSPlayers::HumanPlayerBit;
	switch (Type)
	{
	case EUnitQuickSelect::Scavengers:
		GatherScavengers(ControlMask, OutUnits);
		return;
	case EUnitQuickSelect::CombatUnits:
		GatherCombatUnits(ControlMask, OutUnits);
		return;
	case EUnitQuickSelect::IdleHarvesters:
		RTSIdleUnits::GatherIdleHarvesters(World, OutUnits);
		break;
	case EUnitQuickSelect::IdleNomadicTrucks:
		RTSIdleUnits::GatherIdleNomadicTrucks(World, OutUnits);
		break;
	default:
		return;
	}
	RemoveUnselectableUnits(ControlMask, OutUnits);
}

bool UPlayerQuickSelectComponent::SelectAll(const EUnitQuickSelect Type, const bool bAddToSelection)
{
	ACPPController* const Controller = GetOwningController();
	if (not IsValid(Controller) || not Controller->GetIsValidGameUIController())
	{
		return false;
	}
	TArray<AActor*> Units;
	GatherUnits(Type, Units);

	// The controller's selection functions take a squad by one of its soldiers, like the marquee does.
	TArray<ASquadUnit*> SquadSoldiers;
	TArray<ASelectablePawnMaster*> Pawns;
	for (AActor* const Unit : Units)
	{
		if (const ASquadController* const Squad = Cast<ASquadController>(Unit))
		{
			SquadSoldiers.Add(FindSelectableSoldier(*Squad));
			continue;
		}
		if (ASelectablePawnMaster* const Pawn = Cast<ASelectablePawnMaster>(Unit))
		{
			Pawns.Add(Pawn);
		}
	}
	if (SquadSoldiers.IsEmpty() && Pawns.IsEmpty())
	{
		return false;
	}

	if (bAddToSelection && not Controller->IsInspectingAlly())
	{
		AddToSelection(*Controller, SquadSoldiers, Pawns, Units);
	}
	else
	{
		// Ends the inspection of an ally's unit too.
		Controller->Internal_MarqueeFullSelectionReset_UpdateArraysAndDecals(
			SquadSoldiers, TArray<ASelectableActorObjectsMaster*>(), Pawns);
		// Without an actor the primary selected unit speaks, as after recalling a control group.
		Controller->UpdateUIForSelectionAction(ESelectionChangeAction::UnitAdded_RebuildUIHierarchy, nullptr);
	}
	M_OnQuickSelectUsed.Broadcast(Type);
	return true;
}

void UPlayerQuickSelectComponent::AddToSelection(ACPPController& Controller, const TArray<ASquadUnit*>& SquadSoldiers,
                                                 const TArray<ASelectablePawnMaster*>& Pawns,
                                                 const TArray<AActor*>& Units)
{
	Controller.EnsureSelectionsAreRTSValid();
	const TSet<FTrainingOption> TypesBefore = FPlayerSelectionHelpers::BuildTrainingOptionSet(
		Controller.TSelectedPawnMasters, Controller.TSelectedSquadControllers, Controller.TSelectedActorsMasters);
	const ESelectionChangeAction Action =
		Controller.Internal_MarqueeAddValidUniqueUnitsToSelection_UpdateArraysAndDecals(
			SquadSoldiers, TArray<ASelectableActorObjectsMaster*>(), Pawns);

	// Shift-adding a control group lets a unit of a newly added type speak; no new type, no voice line.
	AActor* const* const NewTypeUnit = Units.FindByPredicate([&TypesBefore](const AActor* Unit)
	{
		FTrainingOption UnitId;
		return FPlayerSelectionHelpers::TryBuildUnitIDFromActor(Unit, UnitId) && not TypesBefore.Contains(UnitId);
	});
	Controller.UpdateUIForSelectionAction(Action, NewTypeUnit != nullptr ? *NewTypeUnit : nullptr);
}

ACPPController* UPlayerQuickSelectComponent::GetOwningController() const
{
	ACPPController* const Controller = Cast<ACPPController>(GetOwner());
	if (not IsValid(Controller))
	{
		RTSFunctionLibrary::ReportError(TEXT("The quick select component is not on an RTS player controller."
			"\n See UPlayerQuickSelectComponent::GetOwningController"));
	}
	return Controller;
}

void UPlayerQuickSelectComponent::GatherScavengers(const uint8 ControlMask, TArray<AActor*>& OutUnits) const
{
	for (TActorIterator<ASquadController> It(GetWorld()); It; ++It)
	{
		if (GetIsSquadSelectable(*It, ControlMask) && GetIsScavengerSquad(**It))
		{
			OutUnits.Add(*It);
		}
	}
}

void UPlayerQuickSelectComponent::GatherCombatUnits(const uint8 ControlMask, TArray<AActor*>& OutUnits) const
{
	for (TActorIterator<ASquadController> It(GetWorld()); It; ++It)
	{
		if (GetIsSquadSelectable(*It, ControlMask) && GetIsCombatSquad(**It) && not GetIsSquadInCargo(**It))
		{
			OutUnits.Add(*It);
		}
	}
	// Building expansions, bunkers and standalone turrets are no pawns, so they never show up here.
	for (TActorIterator<ASelectablePawnMaster> It(GetWorld()); It; ++It)
	{
		if (GetIsPawnSelectable(*It, ControlMask) && GetIsCombatPawn(**It))
		{
			OutUnits.Add(*It);
		}
	}
}

void UPlayerQuickSelectComponent::RemoveUnselectableUnits(const uint8 ControlMask, TArray<AActor*>& InOutUnits)
{
	InOutUnits.RemoveAll([ControlMask](AActor* Unit)
	{
		return not GetIsPawnSelectable(Cast<ASelectablePawnMaster>(Unit), ControlMask);
	});
}

ASquadUnit* UPlayerQuickSelectComponent::FindSelectableSoldier(const ASquadController& Squad)
{
	// The roster list neither copies nor reports: a squad that still loads has no soldiers yet.
	for (ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
	{
		if (not RTSFunctionLibrary::RTSIsValid(Soldier) || not Soldier->GetHasSquadController())
		{
			continue;
		}
		const USelectionComponent* const Selection = Soldier->GetSelectionComponent();
		if (IsValid(Selection) && Selection->GetCanBeSelected())
		{
			return Soldier;
		}
	}
	return nullptr;
}

bool UPlayerQuickSelectComponent::GetIsSquadSelectable(ASquadController* Squad, const uint8 ControlMask)
{
	const URTSComponent* const RTSComponent = IsValid(Squad) ? Squad->GetRTSComponent() : nullptr;
	if (not IsValid(RTSComponent) || not FRTSPlayers::IsPlayerInMask(RTSComponent->GetOwningPlayer(), ControlMask))
	{
		return false;
	}
	return RTSFunctionLibrary::RTSIsValid(Squad) && FRTSLocalFog::Allows(Squad)
		&& FindSelectableSoldier(*Squad) != nullptr;
}

bool UPlayerQuickSelectComponent::GetIsPawnSelectable(ASelectablePawnMaster* Pawn, const uint8 ControlMask)
{
	const URTSComponent* const RTSComponent = IsValid(Pawn) ? Pawn->GetRTSComponent() : nullptr;
	if (not IsValid(RTSComponent) || not FRTSPlayers::IsPlayerInMask(RTSComponent->GetOwningPlayer(), ControlMask))
	{
		return false;
	}
	const USelectionComponent* const Selection = Pawn->GetSelectionComponent();
	return IsValid(Selection) && Selection->GetCanBeSelected() && not Pawn->GetIsHidden()
		&& RTSFunctionLibrary::RTSIsValid(Pawn) && not FRTSNetRole::GetIsLingeringDeadPawn(Pawn)
		&& FRTSLocalFog::Allows(Pawn);
}

bool UPlayerQuickSelectComponent::GetIsScavengerSquad(ASquadController& Squad)
{
	// The pair the scavenge order itself needs: the ability on the card and a soldier who can carry it out.
	const bool bHasScavengerSoldier = Squad.GetSquadUnitsForNetRoster().ContainsByPredicate(
		[](const ASquadUnit* Soldier)
		{
			return IsValid(Soldier) && IsValid(Soldier->GetScavengerComponent());
		});
	return bHasScavengerSoldier && Squad.HasAbility(EAbilityID::IdScavenge);
}

bool UPlayerQuickSelectComponent::GetIsCombatSquad(ASquadController& Squad)
{
	if (GetIsScavengerSquad(Squad) || not Squad.HasAbility(EAbilityID::IdAttack))
	{
		return false;
	}
	// The crew of a team weapon fights with the gun, which is an actor of its own.
	if (Squad.IsA<ATeamWeaponController>())
	{
		return true;
	}
	return Squad.GetSquadUnitsForNetRoster().ContainsByPredicate([](const ASquadUnit* Soldier)
	{
		return IsValid(Soldier) && Soldier->GetWeaponState() != nullptr;
	});
}

bool UPlayerQuickSelectComponent::GetIsSquadInCargo(const ASquadController& Squad)
{
	const UCargoSquad* const CargoSquad = Squad.FindComponentByClass<UCargoSquad>();
	return IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
}

bool UPlayerQuickSelectComponent::GetIsCombatPawn(ASelectablePawnMaster& Pawn)
{
	// A tank that fights and can also mine is no worker, so it stays in.
	if (Pawn.IsA<ANomadicVehicle>() || UHarvester::GetIsWorker(&Pawn))
	{
		return false;
	}
	// The attack ability alone says nothing: unarmed supply trucks have the same command card as tanks.
	return Pawn.HasAbility(EAbilityID::IdAttack) && GetHasMountedWeapon(Pawn);
}

bool UPlayerQuickSelectComponent::GetHasMountedWeapon(const ASelectablePawnMaster& Pawn)
{
	if (const ATankMaster* const Tank = Cast<ATankMaster>(&Pawn))
	{
		return not FRTSWeaponHelpers::GetWeaponsMountedOnTank(Tank).IsEmpty();
	}
	const AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(&Pawn);
	if (Aircraft == nullptr)
	{
		return false;
	}
	// Looked up here because the aircraft's own getter reports an error for a plane without guns.
	UAircraftWeapon* const AircraftWeapon = Aircraft->FindComponentByClass<UAircraftWeapon>();
	const bool bHasGuns = IsValid(AircraftWeapon) && not AircraftWeapon->GetWeapons().IsEmpty();
	return bHasGuns || Aircraft->GetBombComponent() != nullptr;
}

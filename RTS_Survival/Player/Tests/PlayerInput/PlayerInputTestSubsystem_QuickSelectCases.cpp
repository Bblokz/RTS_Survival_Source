// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "GameFramework/PlayerInput.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerQuickSelect/PlayerQuickSelectComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace PlayerInputTestQuickSelectCases
{
	/** @return The key the action has in the controller's mapping context now, invalid while it has none. */
	FKey GetKeyOfAction(const ACPPController& Controller, const FName& ActionName)
	{
		const UInputMappingContext* MappingContext = Controller.GetDefaultInputMappingContext();
		if (not IsValid(MappingContext))
		{
			return FKey();
		}
		for (const FEnhancedActionKeyMapping& Mapping : MappingContext->GetMappings())
		{
			if (IsValid(Mapping.Action) && Mapping.Action->GetFName() == ActionName)
			{
				return Mapping.Key;
			}
		}
		return FKey();
	}

	void SetToIdle(AActor* Unit)
	{
		ICommands* Commands = Cast<ICommands>(Unit);
		if (Commands != nullptr)
		{
			Commands->SetUnitToIdle();
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// 37. quick_select: each type selects its units on the whole map, shift adds to the selection, an empty type
// leaves the selection alone and the scavengers' hotkey does what its button does
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_QuickSelect()
{
	using namespace PlayerInputTestPrivate;
	const ACPPController* Controller = GetController();
	UPlayerQuickSelectComponent* QuickSelect = IsValid(Controller)
		                                           ? Controller->FindComponentByClass<UPlayerQuickSelectComponent>()
		                                           : nullptr;
	if (not IsValid(QuickSelect) || not M_FirstTank.IsValid() || not M_SecondTank.IsValid())
	{
		FailCaseSetup(TEXT("the controller has no quick select component, or a player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		if (TickSquadReady())
		{
			QuickSelect_CheckEmptyTypeAndSpawn(*QuickSelect);
		}
		return;
	}
	if (M_Step == 2)
	{
		QuickSelect_CheckEachType(*QuickSelect);
		return;
	}
	if (M_Step == 3)
	{
		QuickSelect_CheckShiftAdd(*QuickSelect);
		return;
	}
	if (M_Step == 4)
	{
		QuickSelect_PressHotkey();
		return;
	}
	QuickSelect_CheckHotkey(*QuickSelect);
}

void UPlayerInputTestSubsystem::QuickSelect_CheckEmptyTypeAndSpawn(UPlayerQuickSelectComponent& QuickSelect)
{
	using namespace PlayerInputTestPrivate;
	// The map may hold a truck or harvester of its own, so the empty type is looked up.
	TArray<AActor*> Units;
	EUnitQuickSelect EmptyType = EUnitQuickSelect::IdleNomadicTrucks;
	QuickSelect.GatherUnits(EmptyType, Units);
	if (not Units.IsEmpty())
	{
		EmptyType = EUnitQuickSelect::IdleHarvesters;
		QuickSelect.GatherUnits(EmptyType, Units);
	}
	if (not Units.IsEmpty())
	{
		FailCaseSetup(TEXT("the map has both an idle truck and an idle harvester, so no type is empty"));
		return;
	}
	SelectUnit(M_FirstTank.Get());
	int32 UsedCount = 0;
	const FDelegateHandle UsedHandle = QuickSelect.OnQuickSelectUsed().AddLambda(
		[&UsedCount](const EUnitQuickSelect) { ++UsedCount; });
	const bool bReplaced = QuickSelect.SelectAll(EmptyType, false);
	const bool bAdded = QuickSelect.SelectAll(EmptyType, true);
	QuickSelect.OnQuickSelectUsed().Remove(UsedHandle);
	FString Details;
	const bool bIsUntouched = GetIsSelectionExactly({M_FirstTank.Get()}, Details);
	Check(not bReplaced && not bAdded && bIsUntouched && UsedCount == 0,
	      TEXT("quick_select_empty_type_leaves_the_selection_alone"), Details);

	FVector HarvesterSpot;
	if (PickFreeFieldSpot(SpawnClearanceCm, HarvesterSpot))
	{
		M_Harvester = SpawnTank(HarvesterPath, HarvesterSpot, HumanPlayer);
		MakeInvulnerable(M_Harvester.Get());
	}
	const FTrainingOption TruckOption(
		EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMedTankFactory));
	FString Reason = TEXT("the harvester could not be spawned on the unit field");
	if (not M_Harvester.IsValid() || not RequestCaseUnit(TruckOption, M_CaseVehicleSlot, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::QuickSelect_CheckEachType(UPlayerQuickSelectComponent& QuickSelect)
{
	using namespace PlayerInputTestPrivate;
	AActor* Truck = GetCaseActor(M_CaseVehicleSlot);
	AActor* Harvester = M_Harvester.Get();
	if (not TickCaseUnitsArrived(IsValid(Truck) && IsValid(Harvester),
	                             TEXT("the game's spawner delivered no truck, or the harvester is gone")))
	{
		return;
	}
	MakeInvulnerable(Truck);
	// An idle harvester may start harvesting on its own; it is idle for the rest of this frame.
	PlayerInputTestQuickSelectCases::SetToIdle(Truck);
	PlayerInputTestQuickSelectCases::SetToIdle(Harvester);
	AActor* Squad = M_Squad.Get();
	AActor* FirstTank = M_FirstTank.Get();
	AActor* SecondTank = M_SecondTank.Get();
	AActor* Headquarters = M_Headquarters.Get();
	QuickSelect_CheckType(QuickSelect, EUnitQuickSelect::Scavengers, {Squad},
	                      {FirstTank, SecondTank, Harvester, Truck, Headquarters});
	QuickSelect_CheckType(QuickSelect, EUnitQuickSelect::CombatUnits, {FirstTank, SecondTank},
	                      {Squad, Harvester, Truck, Headquarters});
	QuickSelect_CheckType(QuickSelect, EUnitQuickSelect::IdleHarvesters, {Harvester},
	                      {FirstTank, SecondTank, Squad, Truck, Headquarters});
	QuickSelect_CheckType(QuickSelect, EUnitQuickSelect::IdleNomadicTrucks, {Truck},
	                      {FirstTank, SecondTank, Squad, Harvester, Headquarters});
	AdvanceStep();
}

void UPlayerInputTestSubsystem::QuickSelect_CheckType(UPlayerQuickSelectComponent& QuickSelect,
                                                      const EUnitQuickSelect Type,
                                                      const TArray<AActor*>& UnitsOfType,
                                                      const TArray<AActor*>& OtherUnits)
{
	TArray<AActor*> Units;
	QuickSelect.GatherUnits(Type, Units);
	bool bAreRightUnits = true;
	for (const AActor* Unit : UnitsOfType)
	{
		bAreRightUnits &= Units.Contains(Unit);
	}
	for (const AActor* Unit : OtherUnits)
	{
		bAreRightUnits &= not Units.Contains(Unit);
	}
	EUnitQuickSelect UsedType = EUnitQuickSelect::Count;
	const FDelegateHandle UsedHandle = QuickSelect.OnQuickSelectUsed().AddLambda(
		[&UsedType](const EUnitQuickSelect Used) { UsedType = Used; });
	const bool bSelected = QuickSelect.SelectAll(Type, false);
	QuickSelect.OnQuickSelectUsed().Remove(UsedHandle);
	FString Details;
	const bool bIsSelectionRight = GetIsSelectionExactly(Units, Details);
	const FString TypeName = UPlayerQuickSelectComponent::GetInputActionName(Type).ToString();
	Check(bAreRightUnits, TEXT("quick_select_gathers_the_right_units_") + TypeName, Details);
	Check(bSelected && bIsSelectionRight && UsedType == Type, TEXT("quick_select_replaces_the_selection_") + TypeName,
	      Details);
}

void UPlayerInputTestSubsystem::QuickSelect_CheckShiftAdd(UPlayerQuickSelectComponent& QuickSelect)
{
	using namespace PlayerInputTestPrivate;
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	TArray<AActor*> Scavengers;
	TArray<AActor*> ExpectedUnits;
	QuickSelect.GatherUnits(EUnitQuickSelect::Scavengers, Scavengers);
	QuickSelect.GatherUnits(EUnitQuickSelect::CombatUnits, ExpectedUnits);
	ExpectedUnits.Append(Scavengers);
	(void)QuickSelect.SelectAll(EUnitQuickSelect::Scavengers, false);
	const bool bAdded = QuickSelect.SelectAll(EUnitQuickSelect::CombatUnits, true);
	FString Details;
	Check(bAdded && GetIsSelectionExactly(ExpectedUnits, Details), TEXT("quick_select_shift_adds_to_the_selection"),
	      Details);
	(void)QuickSelect.SelectAll(EUnitQuickSelect::Scavengers, true);
	Check(GetIsSelectionExactly(ExpectedUnits, Details), TEXT("quick_select_shift_adds_no_unit_twice"), Details);
	ClearSelection();
	AdvanceStep();
}

void UPlayerInputTestSubsystem::QuickSelect_PressHotkey()
{
	using namespace PlayerInputTestPrivate;
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	ACPPController* Controller = GetController();
	const FName ActionName = UPlayerQuickSelectComponent::GetInputActionName(EUnitQuickSelect::Scavengers);
	const FKey HotKey = PlayerInputTestQuickSelectCases::GetKeyOfAction(*Controller, ActionName);
	if (not HotKey.IsValid())
	{
		FailCaseSetup(TEXT("no key for the action in the default mapping context (run add_quick_select_actions.py): ")
			+ ActionName.ToString());
		return;
	}
	constexpr double KeyDown = 1.0;
	(void)Controller->InputKey(FInputKeyParams(HotKey, IE_Pressed, KeyDown));
	AdvanceStep();
}

void UPlayerInputTestSubsystem::QuickSelect_CheckHotkey(UPlayerQuickSelectComponent& QuickSelect)
{
	using namespace PlayerInputTestPrivate;
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	ACPPController* Controller = GetController();
	const FKey HotKey = PlayerInputTestQuickSelectCases::GetKeyOfAction(
		*Controller, UPlayerQuickSelectComponent::GetInputActionName(EUnitQuickSelect::Scavengers));
	constexpr double KeyUp = 0.0;
	(void)Controller->InputKey(FInputKeyParams(HotKey, IE_Released, KeyUp));
	TArray<AActor*> Scavengers;
	QuickSelect.GatherUnits(EUnitQuickSelect::Scavengers, Scavengers);
	FString Details;
	const bool bIsSelectionRight = GetIsSelectionExactly(Scavengers, Details);
	Check(not Scavengers.IsEmpty() && bIsSelectionRight, TEXT("quick_select_hotkey_selects_the_scavengers"),
	      Details + TEXT(" key=") + HotKey.ToString());
	FinishCase();
}

#endif

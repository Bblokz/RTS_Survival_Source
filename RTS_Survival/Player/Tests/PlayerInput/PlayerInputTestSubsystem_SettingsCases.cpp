// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/GameUI/ActionUI/SelectedUnitInfo/W_SelectedUnitInfo.h"
#include "RTS_Survival/GameUI/ActionUI/WeaponUI/AmmoButton/W_AmmoButton.h"
#include "RTS_Survival/GameUI/ActionUI/WeaponUI/W_WeaponItem.h"
#include "RTS_Survival/GameUI/BottomCenterUI/BuildingUI_ItemPanel/W_BuildingUI_ItemPanel.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/ConstructionPreview/BuildingPreviewMode/PlayerBuildingPreviewMode.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace PlayerInputTestSettingsCases
{
	/** @brief Calls what a widget's button calls when the player clicks it. */
	bool ClickWidget(UUserWidget* Widget, const TCHAR* ClickFunctionName)
	{
		UFunction* ClickFunction = IsValid(Widget) ? Widget->FindFunction(FName(ClickFunctionName)) : nullptr;
		if (ClickFunction == nullptr || ClickFunction->ParmsSize != 0)
		{
			return false;
		}
		Widget->ProcessEvent(ClickFunction, nullptr);
		return true;
	}

	UWeaponState* FindWeaponOfTank(const ATankMaster& Tank, const EWeaponName WeaponName)
	{
		const TArray<UWeaponState*> Weapons = FRTSWeaponHelpers::GetWeaponsMountedOnTank(&Tank);
		for (UWeaponState* Weapon : Weapons)
		{
			if (IsValid(Weapon) && Weapon->GetRawWeaponData().WeaponName == WeaponName)
			{
				return Weapon;
			}
		}
		return nullptr;
	}

	/** @return False when the selected unit's panel shows no weapon of that name. */
	bool ClickWeaponItem(const UObject* WorldContext, const EWeaponName WeaponName)
	{
		TArray<UUserWidget*> WeaponItems;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(const_cast<UObject*>(WorldContext), WeaponItems, UW_WeaponItem::StaticClass(), false);
		for (UUserWidget* Widget : WeaponItems)
		{
			const UW_WeaponItem* WeaponItem = Cast<UW_WeaponItem>(Widget);
			EWeaponName ShownWeapon = WeaponName;
			if (IsValid(WeaponItem) && WeaponItem->TryGetLoadedWeaponName(ShownWeapon) && ShownWeapon == WeaponName)
			{
				return ClickWidget(Widget, PlayerInputTestPrivate::WeaponItemClickFunction);
			}
		}
		return false;
	}

	/** @return False when the ammo picker has no button for that shell. */
	bool ClickAmmoButton(const UObject* WorldContext, const EWeaponShellType ShellType)
	{
		TArray<UUserWidget*> AmmoButtons;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(const_cast<UObject*>(WorldContext), AmmoButtons, UW_AmmoButton::StaticClass(), false);
		for (UUserWidget* Widget : AmmoButtons)
		{
			const UW_AmmoButton* AmmoButton = Cast<UW_AmmoButton>(Widget);
			if (IsValid(AmmoButton) && AmmoButton->GetShellType() == ShellType)
			{
				return ClickWidget(Widget, PlayerInputTestPrivate::AmmoButtonClickFunction);
			}
		}
		return false;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// 26. aggro_stance: the stance button of the selected unit's panel switches the stance of every selected unit
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_AggroStance()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (M_Step == 1)
	{
		if (TickSquadReady() && SelectSquadAndTankOrFailSetup(Tank))
		{
			AdvanceStep();
		}
		return;
	}
	if (not M_Squad.IsValid() || not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the squad or the tank is gone"));
		return;
	}
	// The panel reads the stance of the selection a moment after it changed.
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	const bool bIsSecondClick = M_Step > 2;
	AggroStance_ClickAndCheck(*Tank, bIsSecondClick);
}

bool UPlayerInputTestSubsystem::SelectSquadAndTankOrFailSetup(AActor* Tank)
{
	ACPPController* Controller = GetController();
	ASelectablePawnMaster* TankPawn = Cast<ASelectablePawnMaster>(Tank);
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Controller) || not IsValid(TankPawn) || not IsValid(Squad))
	{
		FailCaseSetup(TEXT("the squad or the tank is gone"));
		return false;
	}
	// What releasing a selection box around the squad and the tank does.
	Controller->SelectUnitsFromMarquee(GetSquadSoldiers(), TArray<ASelectableActorObjectsMaster*>(), {TankPawn});
	FString SelectionDetails;
	if (not GetIsSelectionExactly({Squad, Tank}, SelectionDetails))
	{
		FailCaseSetup(TEXT("the marquee did not select the squad and the tank: ") + SelectionDetails);
		return false;
	}
	return true;
}

void UPlayerInputTestSubsystem::AggroStance_ClickAndCheck(AActor& Tank, const bool bIsSecondClick)
{
	using namespace PlayerInputTestPrivate;
	const ATankMaster* TankMaster = Cast<ATankMaster>(&Tank);
	const ASquadController* Squad = M_Squad.Get();
	if (not IsValid(TankMaster))
	{
		FailCaseSetup(TEXT("the first tank is no tank with a stance"));
		return;
	}
	const ERTSAggroBehaviour SquadStanceBefore = Squad->GetEngagementStance();
	const ERTSAggroBehaviour TankStanceBefore = TankMaster->GetEngagementStance();
	if (not CallWidgetFunction(UW_SelectedUnitInfo::StaticClass(), AggroStanceClickFunction))
	{
		FailCaseSetup(TEXT("the selected unit's panel has no OnClickedAggroStanceButton() function"));
		return;
	}
	const ERTSAggroBehaviour SquadStance = Squad->GetEngagementStance();
	const ERTSAggroBehaviour TankStance = TankMaster->GetEngagementStance();
	// The button switches from the stance of the panel's unit, so every selected unit ends on one stance
	// and at least the panel's unit leaves the stance it had.
	const bool bIsOneStance = SquadStance == TankStance && SquadStance != ERTSAggroBehaviour::Stance_None;
	const bool bDidStanceChange = SquadStance != SquadStanceBefore || TankStance != TankStanceBefore;
	const FString Details = FString::Printf(
		TEXT("squad=%s->%s tank=%s->%s"), *UEnum::GetValueAsString(SquadStanceBefore),
		*UEnum::GetValueAsString(SquadStance), *UEnum::GetValueAsString(TankStanceBefore),
		*UEnum::GetValueAsString(TankStance));
	if (not bIsSecondClick)
	{
		Check(bIsOneStance && bDidStanceChange, TEXT("aggro_stance_button_switches_the_stance_of_squad_and_tank"),
		      Details);
		M_SettingValueBefore = static_cast<uint8>(SquadStance);
		AdvanceStep();
		return;
	}
	const bool bIsOtherStance = static_cast<uint8>(SquadStance) != M_SettingValueBefore;
	Check(bIsOneStance && bIsOtherStance, TEXT("aggro_stance_second_click_switches_the_stance_back"), Details);
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 27. target_preference: the preference button of the panel gives every selected unit the next target preference
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_TargetPreference()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (M_Step == 1)
	{
		if (TickSquadReady() && SelectSquadAndTankOrFailSetup(Tank))
		{
			AdvanceStep();
		}
		return;
	}
	if (not M_Squad.IsValid() || not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the squad or the tank is gone"));
		return;
	}
	if (GetStepRealSeconds() >= StepSettleRealSeconds)
	{
		TargetPreference_ClickAndCheck(*Tank);
	}
}

void UPlayerInputTestSubsystem::TargetPreference_ClickAndCheck(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	ATankMaster* TankMaster = Cast<ATankMaster>(&Tank);
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(TankMaster))
	{
		FailCaseSetup(TEXT("the first tank is no tank with a target preference"));
		return;
	}
	const ETargetPreference SquadPreferenceBefore = Squad->GetSquadTargetPreference();
	const ETargetPreference TankPreferenceBefore = TankMaster->GetTargetPreference();
	M_SquadTargetPreferenceBefore = static_cast<uint8>(SquadPreferenceBefore);
	M_TankTargetPreferenceBefore = static_cast<uint8>(TankPreferenceBefore);
	bM_AreTargetPreferencesChanged = true;
	if (not CallWidgetFunction(UW_SelectedUnitInfo::StaticClass(), TargetPreferenceClickFunction))
	{
		FailCaseSetup(TEXT("the selected unit's panel has no OnClickedTargetPreferenceButton() function"));
		return;
	}
	const ETargetPreference SquadPreference = Squad->GetSquadTargetPreference();
	const ETargetPreference TankPreference = TankMaster->GetTargetPreference();
	// The button never goes back to no preference, so both units end on one named preference.
	const bool bIsOnePreference = SquadPreference == TankPreference && SquadPreference != ETargetPreference::None;
	const bool bDidPreferenceChange = SquadPreference != SquadPreferenceBefore
		|| TankPreference != TankPreferenceBefore;
	Check(bIsOnePreference && bDidPreferenceChange,
	      TEXT("target_preference_button_gives_squad_and_tank_the_next_preference"),
	      FString::Printf(TEXT("squad=%s->%s tank=%s->%s"), *UEnum::GetValueAsString(SquadPreferenceBefore),
	                      *UEnum::GetValueAsString(SquadPreference), *UEnum::GetValueAsString(TankPreferenceBefore),
	                      *UEnum::GetValueAsString(TankPreference)));
	FinishCase();
}

void UPlayerInputTestSubsystem::RestoreUnitSettings()
{
	bM_AreTargetPreferencesChanged = false;
	// The button cannot go back to no preference, so the units get theirs back without it.
	ASquadController* Squad = M_Squad.Get();
	if (IsValid(Squad))
	{
		Squad->SetTargetPreference(static_cast<ETargetPreference>(M_SquadTargetPreferenceBefore));
	}
	ATankMaster* TankMaster = Cast<ATankMaster>(M_FirstTank.Get());
	if (IsValid(TankMaster))
	{
		TankMaster->SetTargetPreferenceForAllWeapons(static_cast<ETargetPreference>(M_TankTargetPreferenceBefore));
	}
}

// ---------------------------------------------------------------------------------------------------------------
// 28. shell_type: a click on a weapon of the panel and then on an ammo button loads that shell in the weapon
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_ShellType()
{
	using namespace PlayerInputTestPrivate;
	const ATankMaster* Tank = Cast<ATankMaster>(M_FirstTank.Get());
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the first tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		if (not ShellType_FindWeapon(*Tank))
		{
			// Content, not behaviour: this tank carries one shell type, so there is nothing to switch.
			LogNote(TEXT("SKIPPED ") + GetCaseName() + TEXT(": ") + FString(TEXT("the first tank has no weapon with a second shell type")));
			FinishCase();
			return;
		}
		SelectUnit(M_FirstTank.Get());
		FString SelectionDetails;
		if (not GetIsSelectionExactly({M_FirstTank.Get()}, SelectionDetails))
		{
			FailCaseSetup(TEXT("the first tank could not be selected: ") + SelectionDetails);
			return;
		}
		AdvanceStep();
		return;
	}
	// The panel lists the weapons of the selection a moment after it changed.
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	const bool bIsSecondPick = M_Step > 2;
	ShellType_PickAndCheck(*Tank, bIsSecondPick);
}

bool UPlayerInputTestSubsystem::ShellType_FindWeapon(const ATankMaster& Tank)
{
	const TArray<UWeaponState*> Weapons = FRTSWeaponHelpers::GetWeaponsMountedOnTank(&Tank);
	for (const UWeaponState* Weapon : Weapons)
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		const FWeaponData& WeaponData = Weapon->GetRawWeaponData();
		// The first shell the weapon can load besides the one it has loaded.
		const EWeaponShellType* OtherShell = WeaponData.ShellTypes.FindByPredicate(
			[&WeaponData](const EWeaponShellType ShellType) { return ShellType != WeaponData.ShellType; });
		if (OtherShell == nullptr)
		{
			continue;
		}
		M_ShellWeaponName = static_cast<uint32>(WeaponData.WeaponName);
		M_ShellTypeBefore = static_cast<uint8>(WeaponData.ShellType);
		M_ShellTypeToPick = static_cast<uint8>(*OtherShell);
		return true;
	}
	return false;
}

void UPlayerInputTestSubsystem::ShellType_PickAndCheck(const ATankMaster& Tank, const bool bIsSecondPick)
{
	using namespace PlayerInputTestPrivate;
	const EWeaponName WeaponName = static_cast<EWeaponName>(M_ShellWeaponName);
	const EWeaponShellType ShellToPick = static_cast<EWeaponShellType>(
		bIsSecondPick ? M_ShellTypeBefore : M_ShellTypeToPick);
	const UWeaponState* Weapon = PlayerInputTestSettingsCases::FindWeaponOfTank(Tank, WeaponName);
	if (not IsValid(Weapon))
	{
		FailCaseSetup(TEXT("the weapon whose shell is changed is gone"));
		return;
	}
	if (not PlayerInputTestSettingsCases::ClickWeaponItem(this, WeaponName))
	{
		FailCaseSetup(TEXT("the selected unit's panel shows no clickable item for the weapon ")
			+ UEnum::GetValueAsString(WeaponName));
		return;
	}
	if (not PlayerInputTestSettingsCases::ClickAmmoButton(this, ShellToPick))
	{
		FailCaseSetup(TEXT("the ammo picker has no clickable button for ") + UEnum::GetValueAsString(ShellToPick));
		return;
	}
	const EWeaponShellType LoadedShell = Weapon->GetRawWeaponData().ShellType;
	const FString Details = FString::Printf(
		TEXT("weapon=%s picked=%s loaded=%s"), *UEnum::GetValueAsString(WeaponName),
		*UEnum::GetValueAsString(ShellToPick), *UEnum::GetValueAsString(LoadedShell));
	if (not bIsSecondPick)
	{
		Check(LoadedShell == ShellToPick, TEXT("shell_type_ammo_button_loads_the_picked_shell"), Details);
		AdvanceStep();
		return;
	}
	Check(LoadedShell == ShellToPick, TEXT("shell_type_second_pick_loads_the_first_shell_again"), Details);
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 36. truck_buttons: the four buttons of the building panel pack up a building, cancel that, start the
// placement of a truck's building and cancel that
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_TruckButtons()
{
	using namespace PlayerInputTestPrivate;
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not IsValid(Headquarters))
	{
		FailCaseSetup(TEXT("the headquarters is gone"));
		return;
	}
	if (M_Step == 1)
	{
		if (Headquarters->GetNomadicStatus() != ENomadStatus::Building)
		{
			FailCaseSetup(TEXT("the headquarters is not a deployed building"));
			return;
		}
		SelectUnit(Headquarters);
		FString SelectionDetails;
		if (not GetIsSelectionExactly({Headquarters}, SelectionDetails))
		{
			FailCaseSetup(TEXT("the headquarters could not be selected: ") + SelectionDetails);
			return;
		}
		AdvanceStep();
		return;
	}
	if (M_Step == 3)
	{
		TruckButtons_CancelVehicleConversion(*Headquarters);
		return;
	}
	if (M_Step == 4)
	{
		TruckButtons_SelectSpawnedTruck();
		return;
	}
	// The first placement click waits for the truck to stand on the ground the spawner dropped it on.
	if (GetStepRealSeconds() < (M_Step == 5 ? UnitSettleRealSeconds : StepSettleRealSeconds))
	{
		return;
	}
	if (M_Step == 2)
	{
		TruckButtons_ConvertToVehicle(*Headquarters);
		return;
	}
	if (M_Step == 5)
	{
		TruckButtons_ConstructBuilding();
		return;
	}
	TruckButtons_CancelBuilding();
}

void UPlayerInputTestSubsystem::TruckButtons_ConvertToVehicle(ANomadicVehicle& Headquarters)
{
	using namespace PlayerInputTestPrivate;
	if (not CallWidgetFunction(UW_BuildingUI_ItemPanel::StaticClass(), ConvertToVehicleClickFunction))
	{
		FailCaseSetup(TEXT("the building panel has no OnClickedConvertToVehicleButton() function"));
		return;
	}
	FQueueCommand Command;
	FString OrderDetails;
	const bool bIssued = ReadFirstOrder(&Headquarters, EAbilityID::IdConvertToVehicle, Command, OrderDetails);
	const ENomadStatus Status = Headquarters.GetNomadicStatus();
	Check(bIssued && Status == ENomadStatus::CreatingTruck,
	      TEXT("truck_buttons_convert_button_starts_packing_up_the_building"),
	      OrderDetails + FString::Printf(TEXT(" status=%d"), static_cast<int32>(Status)));
	if (not bIssued)
	{
		FinishCase();
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::TruckButtons_CancelVehicleConversion(ANomadicVehicle& Headquarters)
{
	using namespace PlayerInputTestPrivate;
	if (not bM_DidPressCaseButton)
	{
		if (GetStepRealSeconds() < StepSettleRealSeconds)
		{
			return;
		}
		if (not CallWidgetFunction(UW_BuildingUI_ItemPanel::StaticClass(), CancelVehicleConversionClickFunction))
		{
			FailCaseSetup(TEXT("the building panel has no OnClickedCancelVehicleConversionButton() function"));
			return;
		}
		bM_DidPressCaseButton = true;
	}
	FString OrderDetails;
	const ENomadStatus Status = Headquarters.GetNomadicStatus();
	const bool bIsBuildingAgain = Status == ENomadStatus::Building
		&& GetIsUnitWithoutOrders(&Headquarters, OrderDetails);
	if (not bIsBuildingAgain && GetStepGameSeconds() < ButtonEffectTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsBuildingAgain, TEXT("truck_buttons_cancel_conversion_button_leaves_the_building_standing"),
	      OrderDetails + FString::Printf(TEXT(" status=%d"), static_cast<int32>(Status)));
	FString Reason;
	const FTrainingOption TruckOption(
		EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMedTankFactory));
	if (not RequestCaseUnit(TruckOption, M_CaseVehicleSlot, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::TruckButtons_SelectSpawnedTruck()
{
	using namespace PlayerInputTestPrivate;
	ANomadicVehicle* Truck = Cast<ANomadicVehicle>(GetCaseActor(M_CaseVehicleSlot));
	if (not TickCaseUnitsArrived(IsValid(Truck), TEXT("the game's spawner delivered no truck")))
	{
		return;
	}
	MakeInvulnerable(Truck);
	SelectUnit(Truck);
	FString SelectionDetails;
	if (Truck->GetNomadicStatus() != ENomadStatus::Truck || not GetIsSelectionExactly({Truck}, SelectionDetails))
	{
		FailCaseSetup(TEXT("the spawned truck is no selected, packed truck: ") + SelectionDetails);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::TruckButtons_ConstructBuilding()
{
	using namespace PlayerInputTestPrivate;
	bool bIsPlacementActive = false;
	if (not ReadIsNomadicPlacementActive(bIsPlacementActive) || bIsPlacementActive)
	{
		FailCaseSetup(TEXT("the controller's placement mode could not be read, or a placement already runs"));
		return;
	}
	if (not CallWidgetFunction(UW_BuildingUI_ItemPanel::StaticClass(), CreateBuildingClickFunction))
	{
		FailCaseSetup(TEXT("the building panel has no OnClickedCreateBuildingButton() function"));
		return;
	}
	(void)ReadIsNomadicPlacementActive(bIsPlacementActive);
	Check(bIsPlacementActive, TEXT("truck_buttons_create_building_button_starts_the_placement"),
	      FString::Printf(TEXT("nomadic_placement_active=%d"), bIsPlacementActive ? 1 : 0));
	if (not bIsPlacementActive)
	{
		FinishCase();
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::TruckButtons_CancelBuilding()
{
	using namespace PlayerInputTestPrivate;
	if (not CallWidgetFunction(UW_BuildingUI_ItemPanel::StaticClass(), CancelBuildingClickFunction))
	{
		FailCaseSetup(TEXT("the building panel has no OnClickedCancelBuildingButton() function"));
		return;
	}
	bool bIsPlacementActive = true;
	(void)ReadIsNomadicPlacementActive(bIsPlacementActive);
	const ANomadicVehicle* Truck = Cast<ANomadicVehicle>(GetCaseActor(M_CaseVehicleSlot));
	const bool bIsStillTruck = IsValid(Truck) && Truck->GetNomadicStatus() == ENomadStatus::Truck;
	Check(not bIsPlacementActive && bIsStillTruck, TEXT("truck_buttons_cancel_building_button_ends_the_placement"),
	      FString::Printf(TEXT("nomadic_placement_active=%d still_truck=%d"), bIsPlacementActive ? 1 : 0,
	                      bIsStillTruck ? 1 : 0));
	FinishCase();
}

bool UPlayerInputTestSubsystem::ReadIsNomadicPlacementActive(bool& bOutIsActive) const
{
	const ACPPController* Controller = GetController();
	const FProperty* ModeProperty = IsValid(Controller)
		                                ? FindFProperty<FProperty>(
			                                Controller->GetClass(), PlayerInputTestPrivate::PreviewModeProperty)
		                                : nullptr;
	if (ModeProperty == nullptr || ModeProperty->GetSize() != static_cast<int32>(sizeof(EPlayerBuildingPreviewMode)))
	{
		return false;
	}
	const EPlayerBuildingPreviewMode* Mode =
		ModeProperty->ContainerPtrToValuePtr<EPlayerBuildingPreviewMode>(Controller);
	bOutIsActive = *Mode == EPlayerBuildingPreviewMode::NomadicPreviewMode;
	return true;
}

#endif

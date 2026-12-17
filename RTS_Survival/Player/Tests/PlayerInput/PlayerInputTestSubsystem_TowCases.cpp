// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PlayerInputTestTowCases
{
	/** @return Whether the vehicle has a gun on its hook; false for a vehicle without a tow hook. */
	bool GetIsTowing(const AActor& Vehicle)
	{
		const UVehicleTowComponent* TowComponent = Vehicle.FindComponentByClass<UVehicleTowComponent>();
		return IsValid(TowComponent) && not TowComponent->IsTowFree();
	}
}

// ---------------------------------------------------------------------------------------------------------------
// 35. tow: a right click on the tow vehicle with the gun crew selected, and on the gun with the vehicle
// selected, both order the vehicle to tow the gun; the Detach button unhooks it again
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Tow()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		Tow_RequestUnits();
		return;
	}
	if (M_Step == 2)
	{
		Tow_WaitForUnits();
		return;
	}
	AActor* Vehicle = GetCaseActor(M_CaseVehicleSlot);
	AActor* Gun = Tow_GetGun();
	if (not IsValid(Vehicle) || not IsValid(Gun))
	{
		FailCaseSetup(TEXT("the tow vehicle or the gun is gone"));
		return;
	}
	if (M_Step == 6)
	{
		Tow_WaitUntilHooked(*Vehicle);
		return;
	}
	if (M_Step > 7)
	{
		Tow_CheckDetach(*Vehicle);
		return;
	}
	// The first click waits for the vehicle and the gun to stand on the ground the spawner dropped them on.
	if (GetStepRealSeconds() < (M_Step == 3 ? UnitSettleRealSeconds : StepSettleRealSeconds))
	{
		return;
	}
	if (M_Step == 3)
	{
		Tow_ClickVehicle(*Vehicle, *Gun);
		return;
	}
	if (M_Step == 4)
	{
		SelectUnit(Vehicle);
		FString SelectionDetails;
		if (not GetIsSelectionExactly({Vehicle}, SelectionDetails))
		{
			FailCaseSetup(TEXT("the tow vehicle could not be selected: ") + SelectionDetails);
			return;
		}
		AdvanceStep();
		return;
	}
	if (M_Step == 5)
	{
		Tow_ClickGun(*Vehicle, *Gun);
		return;
	}
	Tow_PressDetach(*Vehicle);
}

void UPlayerInputTestSubsystem::Tow_RequestUnits()
{
	FString Reason;
	// The team weapon map test tows this gun with this half-track.
	const FTrainingOption VehicleOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz250));
	const FTrainingOption GunOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PaK38));
	if (not RequestCaseUnit(VehicleOption, M_CaseVehicleSlot, Reason)
		|| not RequestCaseUnit(GunOption, M_CaseSquadSlot, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Tow_WaitForUnits()
{
	using namespace PlayerInputTestPrivate;
	AActor* Vehicle = GetCaseActor(M_CaseVehicleSlot);
	ASquadController* Crew = Cast<ASquadController>(GetCaseActor(M_CaseSquadSlot));
	AActor* Gun = GetCrewedGun(Crew);
	const bool bAreUnitsReady = IsValid(Vehicle) && IsValid(Gun) && GetIsCaseSquadReady(Crew);
	const FString WhatIsMissing = FString::Printf(
		TEXT("the game's spawner delivered no tow vehicle and crewed gun: vehicle=%s crew=%s gun=%s"),
		*GetNameSafe(Vehicle), *GetNameSafe(Crew), *GetNameSafe(Gun));
	if (not TickCaseUnitsArrived(bAreUnitsReady, WhatIsMissing))
	{
		return;
	}
	MakeInvulnerable(Vehicle);
	MakeInvulnerable(Gun);
	// A hooked gun is still found, and removed with the case, when its crew no longer answers for it.
	M_CaseTarget = Gun;
	M_CaseActors.Add(Gun);
	if (Vehicle->FindComponentByClass<UVehicleTowComponent>() == nullptr)
	{
		FailCaseSetup(TEXT("the spawned vehicle has no tow hook"));
		return;
	}
	if (SelectCaseSquadOrFailSetup(Crew))
	{
		AdvanceStep();
	}
}

AActor* UPlayerInputTestSubsystem::Tow_GetGun() const
{
	return M_CaseTarget.Get();
}

void UPlayerInputTestSubsystem::Tow_ClickVehicle(AActor& Vehicle, AActor& Gun)
{
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Vehicle, HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	CheckTowOrderOfVehicle(Vehicle, Gun, TEXT("tow_right_click_on_the_vehicle_with_the_crew_selected_orders_the_tow"));
	// The second half gives the same order from the other side, so the vehicle drops this one first.
	ResetInputAndUnits();
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Tow_ClickGun(AActor& Vehicle, AActor& Gun)
{
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Gun, HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	const int32 FailedChecksBefore = M_FailedChecks;
	CheckTowOrderOfVehicle(Vehicle, Gun, TEXT("tow_right_click_on_the_gun_with_the_vehicle_selected_orders_the_tow"));
	if (M_FailedChecks != FailedChecksBefore)
	{
		// Without the order there is no hook-up to wait for.
		FinishCase();
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::CheckTowOrderOfVehicle(AActor& Vehicle, const AActor& Gun, const FString& CheckName)
{
	using namespace PlayerInputTestPrivate;
	FQueueCommand Command;
	FString OrderDetails;
	// Either click gives the order to the vehicle, with the gun as its target.
	const bool bIssued = ReadFirstOrder(&Vehicle, EAbilityID::IdTowActor, Command, OrderDetails);
	const AActor* OrderTarget = bIssued ? Command.TargetActor.Get() : nullptr;
	Check(bIssued && OrderTarget == &Gun, CheckName,
	      OrderDetails + FString::Printf(TEXT(" target=%s gun=%s"), *GetNameSafe(OrderTarget), *Gun.GetName()));
}

void UPlayerInputTestSubsystem::Tow_WaitUntilHooked(AActor& Vehicle)
{
	using namespace PlayerInputTestPrivate;
	// A vehicle with a gun on its hook trades its Tow button for the Detach button.
	const bool bIsHooked = PlayerInputTestTowCases::GetIsTowing(Vehicle)
		&& GetHasAbility(&Vehicle, EAbilityID::IdDetachTow);
	if (not bIsHooked && GetStepGameSeconds() < TowHookTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsHooked, TEXT("tow_order_hooks_the_gun_to_the_vehicle"),
	      FString::Printf(TEXT("towing=%d has_detach_button=%d active=%s waited_s=%.1f"),
	                      PlayerInputTestTowCases::GetIsTowing(Vehicle) ? 1 : 0,
	                      GetHasAbility(&Vehicle, EAbilityID::IdDetachTow) ? 1 : 0,
	                      *UEnum::GetValueAsString(GetActiveCommand(&Vehicle)), GetStepGameSeconds()));
	if (not bIsHooked)
	{
		FinishCase();
		return;
	}
	// The vehicle is selected again in case the hook-up took it out of the selection.
	SelectUnit(&Vehicle);
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Tow_PressDetach(AActor& Vehicle)
{
	FString Reason;
	if (not PressActionButtonOf(&Vehicle, EAbilityID::IdDetachTow, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Tow_CheckDetach(AActor& Vehicle)
{
	using namespace PlayerInputTestPrivate;
	const bool bIsTowing = PlayerInputTestTowCases::GetIsTowing(Vehicle);
	if (bIsTowing && GetStepGameSeconds() < TowHookTimeoutGameSeconds)
	{
		return;
	}
	Check(not bIsTowing, TEXT("tow_detach_button_unhooks_the_gun"),
	      FString::Printf(TEXT("towing=%d has_tow_button=%d waited_s=%.1f"), bIsTowing ? 1 : 0,
	                      GetHasAbility(&Vehicle, EAbilityID::IdTowActor) ? 1 : 0, GetStepGameSeconds()));
	FinishCase();
}

#endif

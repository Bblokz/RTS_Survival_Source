// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/CaptureMechanic/CaptureInterface/CaptureInterface.h"
#include "RTS_Survival/CaptureMechanic/CaptureMechanicHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/MedicComponent/HealAbilityTypes.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PlayerInputTestAbilityCases
{
	/** @return Why a right click on Target gives the squad no ExpectedCommand; empty when it should give it. */
	FString GetWhySquadCannotDo(ASquadController& Squad, AActor* Target, const EAbilityID ExpectedCommand)
	{
		if (ExpectedCommand == EAbilityID::IdScavenge)
		{
			return Squad.GetIsScavenger() ? FString() : FString(TEXT("the squad is no scavenger"));
		}
		if (ExpectedCommand == EAbilityID::IdPickupItem)
		{
			return Squad.CanSquadPickupWeapon() ? FString() : FString(TEXT("the squad cannot pick up a weapon"));
		}
		const ICaptureInterface* CaptureInterface = FCaptureMechanicHelpers::GetValidCaptureInterface(Target);
		if (CaptureInterface == nullptr)
		{
			return TEXT("the spawned object cannot be captured");
		}
		const int32 SoldiersNeeded = CaptureInterface->GetCaptureUnitAmountNeeded();
		const int32 SoldiersInSquad = Squad.GetSquadUnitAmount();
		return SoldiersInSquad >= SoldiersNeeded
			       ? FString()
			       : FString::Printf(TEXT("the capture needs %d soldiers and the squad has %d"), SoldiersNeeded,
			                         SoldiersInSquad);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// 29. scavenge, 30. pickup_item and 31. capture: a right click on a world object gives the squad that order
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Scavenge()
{
	using namespace PlayerInputTestPrivate;
	TickSquadTargetCase(ScavengeObjectPath, EAbilityID::IdScavenge, SpawnClearanceCm);
}

void UPlayerInputTestSubsystem::TickCase_PickupItem()
{
	using namespace PlayerInputTestPrivate;
	TickSquadTargetCase(WeaponPickupPath, EAbilityID::IdPickupItem, SpawnClearanceCm);
}

void UPlayerInputTestSubsystem::TickCase_Capture()
{
	using namespace PlayerInputTestPrivate;
	TickSquadTargetCase(CaptureBunkerPath, EAbilityID::IdCapture, BunkerClearanceCm);
}

void UPlayerInputTestSubsystem::TickSquadTargetCase(const TCHAR* ClassPath, const EAbilityID ExpectedCommand,
                                                    const float ClearanceCm)
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (TickSquadReady())
		{
			SquadTargetCase_SpawnAndSelect(ClassPath, ExpectedCommand, ClearanceCm);
		}
		return;
	}
	AActor* Target = M_CaseTarget.Get();
	if (not M_Squad.IsValid() || not IsValid(Target))
	{
		FailCaseSetup(TEXT("the squad or the object to click is gone"));
		return;
	}
	if (M_Step > 2)
	{
		SquadTargetCase_Check(*Target, ExpectedCommand);
		return;
	}
	if (GetStepRealSeconds() < UnitSettleRealSeconds)
	{
		return;
	}
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(Target, HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::SquadTargetCase_SpawnAndSelect(const TCHAR* ClassPath,
                                                               const EAbilityID ExpectedCommand,
                                                               const float ClearanceCm)
{
	using namespace PlayerInputTestPrivate;
	M_CaseTarget = SpawnCaseActor(ClassPath, ClearanceCm, false);
	if (not M_CaseTarget.IsValid() && ClearanceCm > SpawnClearanceCm)
	{
		M_CaseTarget = SpawnCaseActor(ClassPath, SpawnClearanceCm, false);
	}
	if (not M_CaseTarget.IsValid())
	{
		FailCaseSetup(TEXT("the object to click could not be spawned on a free spot of the unit field"));
		return;
	}
	// A squad that cannot do the job gets a move order from the click by design, which is no failed order.
	const FString WhyNoOrder = PlayerInputTestAbilityCases::GetWhySquadCannotDo(
		*M_Squad.Get(), M_CaseTarget.Get(), ExpectedCommand);
	if (not WhyNoOrder.IsEmpty())
	{
		FailCaseSetup(WhyNoOrder);
		return;
	}
	if (SelectSquadOrFailSetup())
	{
		AdvanceStep();
	}
}

void UPlayerInputTestSubsystem::SquadTargetCase_Check(AActor& Target, const EAbilityID ExpectedCommand)
{
	using namespace PlayerInputTestPrivate;
	FQueueCommand Command;
	FString OrderDetails;
	bool bStarted = false;
	if (not TickOrderStarted(M_Squad.Get(), ExpectedCommand, Command, OrderDetails, bStarted))
	{
		return;
	}
	const AActor* OrderTarget = bStarted ? Command.TargetActor.Get() : nullptr;
	const bool bIsClickedObject = bStarted
		&& (GetIsActorPartOf(OrderTarget, &Target) || GetIsActorPartOf(&Target, OrderTarget));
	Check(bStarted, GetCaseName() + TEXT("_right_click_gives_the_order"), OrderDetails);
	Check(bIsClickedObject, GetCaseName() + TEXT("_order_targets_the_clicked_object"),
	      FString::Printf(TEXT("target=%s object=%s"), *GetNameSafe(OrderTarget), *Target.GetName()));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 32. grenade: the armed grenade button and a left click on ground order the throw, the cancel button ends it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Grenade()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (not IsValid(SpawnCaseActor(GrenadeSquadPath, SpawnClearanceCm, true)))
		{
			FailCaseSetup(TEXT("the grenade squad could not be spawned on a free spot of the unit field"));
			return;
		}
		M_CaseSquadSlot = M_CaseActors.Num() - 1;
		AdvanceStep();
		return;
	}
	ASquadController* Squad = Cast<ASquadController>(GetCaseActor(M_CaseSquadSlot));
	if (not IsValid(Squad))
	{
		FailCaseSetup(TEXT("the grenade squad is gone"));
		return;
	}
	if (M_Step == 2)
	{
		const bool bIsSquadReady = GetIsCaseSquadReady(Squad);
		if (TickCaseUnitsArrived(bIsSquadReady, TEXT("the grenade squad has no loaded soldiers"))
			&& SelectCaseSquadOrFailSetup(Squad))
		{
			AdvanceStep();
		}
		return;
	}
	if (M_Step == 3)
	{
		if (GetStepRealSeconds() >= StepSettleRealSeconds)
		{
			Grenade_ArmAndClick(*Squad);
		}
		return;
	}
	if (M_Step == 4)
	{
		Grenade_CheckOrder(*Squad);
		return;
	}
	if (M_Step == 5)
	{
		Grenade_PressCancel(*Squad);
		return;
	}
	Grenade_CheckCancel(*Squad);
}

void UPlayerInputTestSubsystem::Grenade_ArmAndClick(ASquadController& Squad)
{
	FString Reason;
	// The cursor goes first, as a player aims before the click; the button's hotkey then arms the grenade.
	if (not PointCursorAtFreeGround(M_OrderLocation, Reason)
		|| not PressActionButtonOf(&Squad, EAbilityID::IdThrowGrenade, Reason) || not LeftClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Grenade_CheckOrder(ASquadController& Squad)
{
	using namespace PlayerInputTestPrivate;
	FQueueCommand Command;
	FString OrderDetails;
	bool bStarted = false;
	if (not TickOrderStarted(&Squad, EAbilityID::IdThrowGrenade, Command, OrderDetails, bStarted))
	{
		return;
	}
	const float LocationError = bStarted ? FVector::Dist2D(Command.TargetLocation, M_OrderLocation) : -1.f;
	Check(bStarted, TEXT("grenade_left_click_gives_the_armed_throw_order"), OrderDetails);
	Check(bStarted && LocationError <= MoveDestinationToleranceCm, TEXT("grenade_target_is_the_clicked_ground"),
	      FString::Printf(TEXT("location_error=%.0f tolerance=%.0f"), LocationError, MoveDestinationToleranceCm));
	if (not bStarted)
	{
		FinishCase();
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Grenade_PressCancel(ASquadController& Squad)
{
	using namespace PlayerInputTestPrivate;
	// The card trades the grenade button for its cancel button once the squad starts the throw.
	if (PlayerInputTestPrivate::GetHasAbility(&Squad, EAbilityID::IdCancelThrowGrenade))
	{
		FString Reason;
		if (not PressActionButtonOf(&Squad, EAbilityID::IdCancelThrowGrenade, Reason))
		{
			FailCaseSetup(Reason);
			return;
		}
		AdvanceStep();
		return;
	}
	const bool bIsThrowRunning = PlayerInputTestPrivate::GetActiveCommand(&Squad) == EAbilityID::IdThrowGrenade;
	if (bIsThrowRunning && GetStepGameSeconds() < CancelButtonTimeoutGameSeconds)
	{
		return;
	}
	FailCaseSetup(TEXT("the squad's card showed no cancel button while its throw order ran"));
}

void UPlayerInputTestSubsystem::Grenade_CheckCancel(ASquadController& Squad)
{
	using namespace PlayerInputTestPrivate;
	const EAbilityID ActiveCommand = PlayerInputTestPrivate::GetActiveCommand(&Squad);
	const bool bHasCancelButton = PlayerInputTestPrivate::GetHasAbility(&Squad, EAbilityID::IdCancelThrowGrenade);
	const bool bIsThrowEnded = ActiveCommand != EAbilityID::IdThrowGrenade && not bHasCancelButton;
	if (not bIsThrowEnded && GetStepGameSeconds() < ButtonEffectTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsThrowEnded, TEXT("grenade_cancel_button_ends_the_throw_order"),
	      FString::Printf(TEXT("active=%s has_cancel_button=%d"), *UEnum::GetValueAsString(ActiveCommand),
	                      bHasCancelButton ? 1 : 0));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 33. heal: the armed Heal button and a left click on a hurt soldier order the heal, the same button cancels it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Heal()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (not TickSquadReady())
		{
			return;
		}
		FString Reason;
		const FTrainingOption MedicOption(
			EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Medic));
		if (not RequestCaseUnit(MedicOption, M_CaseSquadSlot, Reason))
		{
			// Content, not behaviour: this map's spawner has no medic squad.
			LogNote(TEXT("SKIPPED ") + GetCaseName() + TEXT(": ") + Reason);
			FinishCase();
			return;
		}
		AdvanceStep();
		return;
	}
	ASquadController* Medics = Cast<ASquadController>(GetCaseActor(M_CaseSquadSlot));
	if (M_Step == 2)
	{
		const bool bAreMedicsReady = GetIsCaseSquadReady(Medics);
		if (TickCaseUnitsArrived(
			bAreMedicsReady, TEXT("the game's spawner delivered no medic squad with loaded soldiers")))
		{
			Heal_PrepareAndSelect(*Medics);
		}
		return;
	}
	if (not IsValid(Medics) || not M_Squad.IsValid())
	{
		FailCaseSetup(TEXT("the medics or the squad to heal are gone"));
		return;
	}
	if (M_Step == 4)
	{
		Heal_CheckOrder(*Medics);
		return;
	}
	if (M_Step > 5)
	{
		Heal_CheckCancel(*Medics);
		return;
	}
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	if (M_Step == 3)
	{
		Heal_ArmAndClick(*Medics);
		return;
	}
	Heal_PressCancel(*Medics);
}

void UPlayerInputTestSubsystem::Heal_PrepareAndSelect(ASquadController& Medics)
{
	using namespace PlayerInputTestPrivate;
	// Medics only take a heal order for a squad with a hurt soldier.
	SetSquadSoldiersHealth(PatientHealthFraction);
	bM_AreSoldiersDamaged = true;
	if (not GetIsSquadSoldierHurt())
	{
		FailCaseSetup(TEXT("no soldier of the squad could be hurt for the medics to heal"));
		return;
	}
	if (SelectCaseSquadOrFailSetup(&Medics))
	{
		AdvanceStep();
	}
}

void UPlayerInputTestSubsystem::Heal_ArmAndClick(ASquadController& Medics)
{
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	FVector HitLocation;
	FString Reason = TEXT("the squad to heal has no soldiers");
	bool bIsCursorOnSoldier = false;
	for (const ASquadUnit* Soldier : Soldiers)
	{
		// Soldiers stand close together and one can take the click meant for another, so each is tried in turn.
		bIsCursorOnSoldier = PointCursorAtActor(Soldier, HitLocation, Reason);
		if (bIsCursorOnSoldier)
		{
			break;
		}
	}
	if (not bIsCursorOnSoldier || not PressActionButtonOf(&Medics, EAbilityID::IdHeal, Reason) || not LeftClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Heal_CheckOrder(ASquadController& Medics)
{
	FQueueCommand Command;
	FString OrderDetails;
	bool bStarted = false;
	if (not TickOrderStarted(&Medics, EAbilityID::IdHeal, Command, OrderDetails, bStarted))
	{
		return;
	}
	AActor* OrderTarget = bStarted ? Command.TargetActor.Get() : nullptr;
	// The click lands on one soldier; whichever soldier it was, the order is for him or his squad.
	const bool bIsClickedSquad = IsValid(OrderTarget)
		&& (OrderTarget == M_Squad.Get() || GetSquadSoldiers().Contains(Cast<ASquadUnit>(OrderTarget)));
	Check(bStarted, TEXT("heal_button_click_gives_the_heal_order"), OrderDetails);
	Check(bIsClickedSquad, TEXT("heal_order_targets_the_clicked_soldier"),
	      FString::Printf(TEXT("target=%s squad=%s"), *GetNameSafe(OrderTarget), *GetNameSafe(M_Squad.Get())));
	if (not bStarted)
	{
		FinishCase();
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Heal_PressCancel(ASquadController& Medics)
{
	// While the heal order runs the Heal button is its cancel button.
	const int32 HealButtonIndex = FindAbilityIndex(&Medics, EAbilityID::IdHeal);
	const TArray<FUnitAbilityEntry> Entries = Medics.GetUnitAbilityEntries();
	const bool bIsCancelButton = Entries.IsValidIndex(HealButtonIndex)
		&& Entries[HealButtonIndex].CustomType == static_cast<int32>(EHealAbilityType::HealingDisabled);
	FString Reason = TEXT("the medics' Heal button is not the cancel button while their heal order runs");
	if (not bIsCancelButton || not PressActionButtonOf(&Medics, EAbilityID::IdHeal, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Heal_CheckCancel(ASquadController& Medics)
{
	using namespace PlayerInputTestPrivate;
	const EAbilityID ActiveCommand = PlayerInputTestPrivate::GetActiveCommand(&Medics);
	const bool bIsHealEnded = ActiveCommand != EAbilityID::IdHeal;
	if (not bIsHealEnded && GetStepGameSeconds() < ButtonEffectTimeoutGameSeconds)
	{
		return;
	}
	// A soldier that is still hurt shows the order was cancelled, not finished.
	const bool bIsSoldierStillHurt = GetIsSquadSoldierHurt();
	Check(bIsHealEnded && bIsSoldierStillHurt, TEXT("heal_cancel_button_ends_the_heal_order"),
	      FString::Printf(TEXT("active=%s soldier_still_hurt=%d"), *UEnum::GetValueAsString(ActiveCommand),
	                      bIsSoldierStillHurt ? 1 : 0));
	FinishCase();
}

bool UPlayerInputTestSubsystem::GetIsSquadSoldierHurt() const
{
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	for (const ASquadUnit* Soldier : Soldiers)
	{
		const UHealthComponent* SoldierHealth = Soldier->FindComponentByClass<UHealthComponent>();
		if (IsValid(SoldierHealth) && SoldierHealth->GetCurrentHealth() < SoldierHealth->GetMaxHealth())
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------------------------
// 34. rockets: the Fire Rockets button starts the salvo at once, the Cancel button that replaces it stops it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Rockets()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		FString Reason;
		const FTrainingOption RocketTankOption(
			EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PZIV_Rockets));
		if (not RequestCaseUnit(RocketTankOption, M_CaseVehicleSlot, Reason))
		{
			FailCaseSetup(Reason);
			return;
		}
		AdvanceStep();
		return;
	}
	AActor* Tank = GetCaseActor(M_CaseVehicleSlot);
	if (M_Step == 2)
	{
		if (not TickCaseUnitsArrived(IsValid(Tank), TEXT("the game's spawner delivered no rocket tank")))
		{
			return;
		}
		MakeInvulnerable(Tank);
		SelectUnit(Tank);
		FString SelectionDetails;
		if (not GetIsSelectionExactly({Tank}, SelectionDetails))
		{
			FailCaseSetup(TEXT("the rocket tank could not be selected: ") + SelectionDetails);
			return;
		}
		AdvanceStep();
		return;
	}
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the rocket tank is gone"));
		return;
	}
	if (M_Step > 3)
	{
		Rockets_CheckCancel(*Tank);
		return;
	}
	// The tank first settles on the ground the spawner dropped it on.
	if (GetStepRealSeconds() >= UnitSettleRealSeconds)
	{
		Rockets_PressFire(*Tank);
	}
}

void UPlayerInputTestSubsystem::Rockets_PressFire(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	FString Reason;
	if (not bM_DidPressCaseButton)
	{
		if (not PressActionButtonOf(&Tank, EAbilityID::IdFireRockets, Reason))
		{
			// Content, not behaviour: the rocket button comes to the card through a technology.
			LogNote(TEXT("SKIPPED ") + GetCaseName() + TEXT(": ") + Reason);
			FinishCase();
			return;
		}
		bM_DidPressCaseButton = true;
		M_ButtonPressGameSeconds = GetStepGameSeconds();
	}
	// A tank that fires its salvo trades the Fire Rockets button for the Cancel button.
	const bool bHasCancelButton = GetHasAbility(&Tank, EAbilityID::IdCancelRocketFire);
	const float WaitedGameSeconds = GetStepGameSeconds() - M_ButtonPressGameSeconds;
	if (not bHasCancelButton && WaitedGameSeconds < ButtonEffectTimeoutGameSeconds)
	{
		return;
	}
	Check(bHasCancelButton, TEXT("rockets_fire_button_starts_the_salvo"),
	      FString::Printf(TEXT("has_cancel_button=%d active=%s waited_s=%.1f"), bHasCancelButton ? 1 : 0,
	                      *UEnum::GetValueAsString(GetActiveCommand(&Tank)), WaitedGameSeconds));
	if (not bHasCancelButton)
	{
		FinishCase();
		return;
	}
	// The cancel button is pressed while the salvo still runs.
	if (not PressActionButtonOf(&Tank, EAbilityID::IdCancelRocketFire, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Rockets_CheckCancel(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	const bool bHasCancelButton = PlayerInputTestPrivate::GetHasAbility(&Tank, EAbilityID::IdCancelRocketFire);
	if (bHasCancelButton && GetStepGameSeconds() < ButtonEffectTimeoutGameSeconds)
	{
		return;
	}
	const bool bHasFireButton = PlayerInputTestPrivate::GetHasAbility(&Tank, EAbilityID::IdFireRockets);
	const bool bIsReloading = PlayerInputTestPrivate::GetHasAbility(&Tank, EAbilityID::IdRocketsReloading);
	Check(not bHasCancelButton, TEXT("rockets_cancel_button_stops_the_salvo"),
	      FString::Printf(TEXT("has_cancel_button=%d has_fire_button=%d reloading=%d waited_s=%.1f"),
	                      bHasCancelButton ? 1 : 0, bHasFireButton ? 1 : 0, bIsReloading ? 1 : 0,
	                      GetStepGameSeconds()));
	FinishCase();
}

#endif

// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

// ---------------------------------------------------------------------------------------------------------------
// The squad of the order cases
// ---------------------------------------------------------------------------------------------------------------

bool UPlayerInputTestSubsystem::TickSquadReady()
{
	using namespace PlayerInputTestPrivate;
	if (not M_Squad.IsValid())
	{
		FVector Spot;
		// The spawn helper takes any unit Blueprint; a squad controller then spawns its own soldiers.
		M_Squad = PickFreeFieldSpot(SpawnClearanceCm, Spot)
			          ? Cast<ASquadController>(SpawnTank(SquadPath, Spot, HumanPlayer))
			          : nullptr;
		M_SquadSpawnRealSeconds = GetRealSeconds();
		if (not M_Squad.IsValid())
		{
			FailCaseSetup(TEXT("the squad could not be spawned on a free spot of the unit field"));
		}
		return false;
	}
	const double SecondsSinceSpawn = GetRealSeconds() - M_SquadSpawnRealSeconds;
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	if (Soldiers.IsEmpty())
	{
		if (SecondsSinceSpawn > SquadLoadTimeoutRealSeconds)
		{
			FailCaseSetup(TEXT("the squad has no loaded soldiers"));
		}
		return false;
	}
	// Protect the fixture before it walks into fire. The later bunker case needs the full squad.
	for (const ASquadUnit* Soldier : Soldiers)
	{
		MakeInvulnerable(Soldier);
	}
	// A new squad walks to its spawn formation first; its command card is filled a frame after BeginPlay.
	return SecondsSinceSpawn >= UnitSettleRealSeconds;
}

TArray<ASquadUnit*> UPlayerInputTestSubsystem::GetSquadSoldiers() const
{
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return TArray<ASquadUnit*>();
	}
	return Squad->GetSquadUnitsChecked();
}

FVector UPlayerInputTestSubsystem::GetSquadLocation() const
{
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	if (Soldiers.IsEmpty())
	{
		return M_Squad.IsValid() ? M_Squad->GetActorLocation() : FVector::ZeroVector;
	}
	FVector LocationSum = FVector::ZeroVector;
	for (const ASquadUnit* Soldier : Soldiers)
	{
		LocationSum += Soldier->GetActorLocation();
	}
	return LocationSum / Soldiers.Num();
}

bool UPlayerInputTestSubsystem::SelectSquadOrFailSetup()
{
	ASquadController* Squad = M_Squad.Get();
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	if (Soldiers.IsEmpty())
	{
		FailCaseSetup(TEXT("the squad has no soldier to select it by"));
		return false;
	}
	// The UI's unit buttons select a squad through one of its soldiers, like a click on that soldier.
	SelectUnit(Soldiers[0]);
	FString SelectionDetails;
	if (not GetIsSelectionExactly({Squad}, SelectionDetails))
	{
		FailCaseSetup(TEXT("the squad could not be selected: ") + SelectionDetails);
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// 13. squad_move: a left click on a soldier selects his squad, a right click on open ground moves it there
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_SquadMove()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (TickSquadReady())
		{
			SquadMove_SelectByClick();
		}
		return;
	}
	if (not M_Squad.IsValid())
	{
		FailCaseSetup(TEXT("the squad is gone"));
		return;
	}
	if (M_Step == 2)
	{
		if (GetStepRealSeconds() >= StepSettleRealSeconds)
		{
			SquadMove_IssueAndCheck();
		}
		return;
	}
	const float Distance = FVector::Dist2D(GetSquadLocation(), M_OrderLocation);
	const bool bIsNearer = Distance <= M_OrderStartDistance - MoveProgressCm;
	if (not bIsNearer && GetStepGameSeconds() < MoveProgressTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsNearer, TEXT("squad_move_squad_gets_nearer_the_target"),
	      FString::Printf(TEXT("start_distance=%.0f distance=%.0f"), M_OrderStartDistance, Distance));
	FinishCase();
}

void UPlayerInputTestSubsystem::SquadMove_SelectByClick()
{
	ASquadController* Squad = M_Squad.Get();
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	FVector HitLocation;
	FString Reason = TEXT("the squad has no soldiers");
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
	if (bIsCursorOnSoldier && LeftClick())
	{
		FString SelectionDetails;
		Check(GetIsSelectionExactly({Squad}, SelectionDetails), TEXT("squad_move_click_on_a_soldier_selects_his_squad"),
		      SelectionDetails);
	}
	else
	{
		LogNote(TEXT("squad_move: no soldier could be clicked, the squad is selected through the UI instead: ")
			+ Reason);
	}
	// Leaves the squad selected whatever the click did, so the move order below always has its unit.
	if (SelectSquadOrFailSetup())
	{
		AdvanceStep();
	}
}

void UPlayerInputTestSubsystem::SquadMove_IssueAndCheck()
{
	using namespace PlayerInputTestPrivate;
	FString Reason;
	if (not PointCursorAtFreeGround(M_OrderLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	// A squad on its own goes to the positions planned around the click, so its own target is near the click.
	CheckMoveOrderOfUnit(*M_Squad.Get(), M_OrderLocation, FormationDestinationToleranceCm, TEXT("squad_move"));
	M_OrderStartDistance = FVector::Dist2D(GetSquadLocation(), M_OrderLocation);
	AdvanceStep();
}

// ---------------------------------------------------------------------------------------------------------------
// 14. squad_attack: a right click on an enemy unit orders the selected squad to attack it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_SquadAttack()
{
	if (M_Step == 1)
	{
		if (not TickSquadReady())
		{
			return;
		}
		if (not SpawnOrderCaseEnemy())
		{
			FailCaseSetup(TEXT("the enemy tank could not be spawned on a free spot of the unit field"));
			return;
		}
		if (SelectSquadOrFailSetup())
		{
			AdvanceStep();
		}
		return;
	}
	if (GetStepRealSeconds() < PlayerInputTestPrivate::UnitSettleRealSeconds)
	{
		return;
	}
	if (not M_Squad.IsValid() || not M_Enemy.IsValid())
	{
		FailCaseSetup(TEXT("the squad or the enemy tank did not survive until the click"));
		return;
	}
	SquadAttack_IssueAndCheck(*M_Enemy.Get());
}

void UPlayerInputTestSubsystem::SquadAttack_IssueAndCheck(AActor& Enemy)
{
	using namespace PlayerInputTestPrivate;
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Enemy, HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	FQueueCommand Command;
	FString OrderDetails;
	const bool bIssued = ReadFirstOrder(M_Squad.Get(), EAbilityID::IdAttack, Command, OrderDetails);
	const AActor* Target = bIssued ? Command.TargetActor.Get() : nullptr;
	Check(bIssued, TEXT("squad_attack_right_click_gives_the_attack_command"), OrderDetails);
	Check(bIssued && GetIsActorPartOf(Target, &Enemy), TEXT("squad_attack_targets_the_clicked_enemy"),
	      FString::Printf(TEXT("target=%s enemy=%s"), *GetNameSafe(Target), *Enemy.GetName()));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 17. squad_patrol: the armed Patrol button and a left click on ground give the squad a patrol to that ground
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_SquadPatrol()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (TickSquadReady() && SelectSquadOrFailSetup())
		{
			AdvanceStep();
		}
		return;
	}
	if (not M_Squad.IsValid())
	{
		FailCaseSetup(TEXT("the squad is gone"));
		return;
	}
	if (GetStepRealSeconds() >= StepSettleRealSeconds)
	{
		ArmedGroundOrder_IssueAndCheck(*M_Squad.Get(), EAbilityID::IdPatrol, FormationDestinationToleranceCm);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// 19. squad_and_tank_move: one right click moves a squad and a tank that are selected together
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_SquadAndTankMove()
{
	AActor* Tank = M_FirstTank.Get();
	ASelectablePawnMaster* TankPawn = Cast<ASelectablePawnMaster>(Tank);
	if (not IsValid(TankPawn))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step > 1)
	{
		if (GetStepRealSeconds() >= PlayerInputTestPrivate::StepSettleRealSeconds)
		{
			SquadAndTankMove_IssueAndCheck(*Tank);
		}
		return;
	}
	if (not TickSquadReady())
	{
		return;
	}
	// What releasing a selection box around the soldiers and the tank does.
	GetController()->SelectUnitsFromMarquee(GetSquadSoldiers(), TArray<ASelectableActorObjectsMaster*>(), {TankPawn});
	FString SelectionDetails;
	if (not GetIsSelectionExactly({M_Squad.Get(), Tank}, SelectionDetails))
	{
		FailCaseSetup(TEXT("the marquee did not select the squad and the tank: ") + SelectionDetails);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::SquadAndTankMove_IssueAndCheck(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	if (not M_Squad.IsValid())
	{
		FailCaseSetup(TEXT("the squad is gone"));
		return;
	}
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtFreeGround(HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	CheckMoveOrderOfUnit(*M_Squad.Get(), HitLocation, FormationDestinationToleranceCm,
	                     TEXT("squad_and_tank_move_squad"));
	CheckMoveOrderOfUnit(Tank, HitLocation, FormationDestinationToleranceCm, TEXT("squad_and_tank_move_tank"));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 21. repair: a right click, and the armed Repair button with a left click, on a damaged tank order its repair
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Repair()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_SecondTank.Get();
	UHealthComponent* TankHealth = IsValid(Tank) ? Tank->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(TankHealth))
	{
		FailCaseSetup(TEXT("the tank to repair is gone or has no health component"));
		return;
	}
	if (M_Step == 1)
	{
		if (not TickSquadReady() || not SelectSquadOrFailSetup())
		{
			return;
		}
		// Only a damaged tank takes a repair order.
		TankHealth->SetCurrentHealth(TankHealth->GetMaxHealth() * RepairTargetHealthFraction);
		bM_IsRepairTargetDamaged = true;
		AdvanceStep();
		return;
	}
	if (not M_Squad.IsValid())
	{
		FailCaseSetup(TEXT("the squad is gone"));
		return;
	}
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	if (M_Step == 2)
	{
		Repair_RightClickAndCheck(*Tank);
		return;
	}
	Repair_ButtonClickAndCheck(*Tank);
}

void UPlayerInputTestSubsystem::Repair_RightClickAndCheck(AActor& Tank)
{
	// A right click on a vehicle that tows or can be towed is a tow click; only the Repair button repairs it.
	const bool bIsTowClickTarget = IsValid(Tank.FindComponentByClass<UTowedActorComponent>())
		|| IsValid(Tank.FindComponentByClass<UVehicleTowComponent>());
	if (bIsTowClickTarget)
	{
		LogNote(TEXT("repair: the tank has a tow component, so the right click is left out"));
		AdvanceStep();
		return;
	}
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Tank, HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	CheckRepairOrderOfSquad(Tank, TEXT("repair_right_click_orders_the_repair_of_the_clicked_tank"));
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Repair_ButtonClickAndCheck(AActor& Tank)
{
	ASquadController* Squad = M_Squad.Get();
	// The right click's repair order goes first, so the check below can only see the button's order.
	Squad->SetUnitToIdle();
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Tank, HitLocation, Reason)
		|| not PressActionButtonOf(Squad, EAbilityID::IdRepair, Reason) || not LeftClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	CheckRepairOrderOfSquad(Tank, TEXT("repair_button_click_orders_the_repair_of_the_clicked_tank"));
	FinishCase();
}

void UPlayerInputTestSubsystem::CheckRepairOrderOfSquad(const AActor& Tank, const FString& CheckName)
{
	using namespace PlayerInputTestPrivate;
	FQueueCommand Command;
	FString OrderDetails;
	const bool bIssued = ReadFirstOrder(M_Squad.Get(), EAbilityID::IdRepair, Command, OrderDetails);
	const AActor* Target = bIssued ? Command.TargetActor.Get() : nullptr;
	Check(bIssued && GetIsActorPartOf(Target, &Tank), CheckName,
	      FString::Printf(TEXT("%s target=%s tank=%s"), *OrderDetails, *GetNameSafe(Target), *Tank.GetName()));
}

// ---------------------------------------------------------------------------------------------------------------
// 22. cargo: a right click on a transport boards the squad, the transport's Exit button unloads it again
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Cargo()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (TickSquadReady())
		{
			Cargo_SpawnTransport();
		}
		return;
	}
	AActor* Transport = M_Transport.Get();
	if (not IsValid(Transport) || not M_Squad.IsValid())
	{
		FailCaseSetup(TEXT("the squad or the transport is gone"));
		return;
	}
	if (M_Step == 4)
	{
		Cargo_WaitUntilBoarded(*Transport);
		return;
	}
	if (M_Step > 5)
	{
		Cargo_CheckExit(*Transport);
		return;
	}
	if (GetStepRealSeconds() < (M_Step == 2 ? UnitSettleRealSeconds : StepSettleRealSeconds))
	{
		return;
	}
	if (M_Step == 2)
	{
		if (SelectSquadOrFailSetup())
		{
			AdvanceStep();
		}
		return;
	}
	if (M_Step == 3)
	{
		Cargo_EnterAndCheck(*Transport);
		return;
	}
	Cargo_PressExit(*Transport);
}

void UPlayerInputTestSubsystem::Cargo_SpawnTransport()
{
	using namespace PlayerInputTestPrivate;
	FVector Spot;
	if (PickFreeFieldSpot(SpawnClearanceCm, Spot))
	{
		M_Transport = SpawnTank(TransportPath, Spot, HumanPlayer);
	}
	if (not M_Transport.IsValid())
	{
		FailCaseSetup(TEXT("the transport could not be spawned on a free spot of the unit field"));
		return;
	}
	MakeInvulnerable(M_Transport.Get());
	if (not IsValid(M_Transport->FindComponentByClass<UCargo>()))
	{
		FailCaseSetup(TEXT("the transport has no cargo component"));
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Cargo_EnterAndCheck(AActor& Transport)
{
	using namespace PlayerInputTestPrivate;
	const UCargo* Cargo = Transport.FindComponentByClass<UCargo>();
	FVector HitLocation;
	FString Reason = TEXT("the transport's cargo is not enabled and vacant, so a click on it is no boarding order");
	if (not IsValid(Cargo) || not Cargo->GetIsEnabledAndVacant()
		|| not PointCursorAtActor(&Transport, HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	FQueueCommand Command;
	FString OrderDetails;
	const bool bIssued = ReadFirstOrder(M_Squad.Get(), EAbilityID::IdEnterCargo, Command, OrderDetails);
	const AActor* Target = bIssued ? Command.TargetActor.Get() : nullptr;
	Check(bIssued, TEXT("cargo_right_click_gives_the_enter_cargo_command"), OrderDetails);
	Check(bIssued && Target == &Transport, TEXT("cargo_enter_targets_the_clicked_transport"),
	      FString::Printf(TEXT("target=%s transport=%s"), *GetNameSafe(Target), *Transport.GetName()));
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Cargo_WaitUntilBoarded(AActor& Transport)
{
	using namespace PlayerInputTestPrivate;
	const bool bIsInside = GetIsSquadInsideCargo();
	if (not bIsInside && GetStepGameSeconds() < CargoBoardTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsInside, TEXT("cargo_squad_boards_the_transport"),
	      FString::Printf(TEXT("squad_distance=%.0f"),
	                      FVector::Dist2D(GetSquadLocation(), Transport.GetActorLocation())));
	if (not bIsInside)
	{
		FinishCase();
		return;
	}
	// The Exit button is on the card of the transport, which gets it once the squad is seated.
	SelectUnit(&Transport);
	FString SelectionDetails;
	if (not GetIsSelectionExactly({&Transport}, SelectionDetails))
	{
		FailCaseSetup(TEXT("the transport could not be selected: ") + SelectionDetails);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Cargo_PressExit(AActor& Transport)
{
	FString Reason;
	if (not PressActionButtonOf(&Transport, EAbilityID::IdExitCargo, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Cargo_CheckExit(AActor& Transport)
{
	using namespace PlayerInputTestPrivate;
	const UCargo* Cargo = Transport.FindComponentByClass<UCargo>();
	const bool bIsSquadInside = GetIsSquadInsideCargo();
	const bool bIsCargoEmpty = IsValid(Cargo) && Cargo->GetIsEmpty();
	const bool bIsUnloaded = not bIsSquadInside && bIsCargoEmpty;
	if (not bIsUnloaded && GetStepGameSeconds() < ButtonEffectTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsUnloaded, TEXT("cargo_exit_button_unloads_the_squad"),
	      FString::Printf(TEXT("squad_inside=%d cargo_empty=%d"), bIsSquadInside ? 1 : 0, bIsCargoEmpty ? 1 : 0));
	FinishCase();
}

bool UPlayerInputTestSubsystem::GetIsSquadInsideCargo() const
{
	const UCargoSquad* CargoSquad = M_Squad.IsValid() ? M_Squad->FindComponentByClass<UCargoSquad>() : nullptr;
	return IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
}

// ---------------------------------------------------------------------------------------------------------------
// 23. switch_weapon: the Switch Weapon button orders a squad that carries second weapons to switch to them
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_SwitchWeapon()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (TickSquadReady() && SelectSquadOrFailSetup())
		{
			AdvanceStep();
		}
		return;
	}
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad))
	{
		FailCaseSetup(TEXT("the squad is gone"));
		return;
	}
	if (GetStepRealSeconds() < StepSettleRealSeconds)
	{
		return;
	}
	const bool bHasSecondWeapons = Squad->HasSquadSecondaryWeapons();
	FString Reason;
	if (not PressActionButtonOf(Squad, EAbilityID::IdSwitchWeapon, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	FQueueCommand Command;
	FString OrderDetails;
	if (bHasSecondWeapons)
	{
		Check(ReadFirstOrder(Squad, EAbilityID::IdSwitchWeapon, Command, OrderDetails),
		      TEXT("switch_weapon_button_gives_the_switch_weapon_command"), OrderDetails);
	}
	else
	{
		// The button passes over squads without second weapons.
		Check(GetIsUnitWithoutOrders(Squad, OrderDetails),
		      TEXT("switch_weapon_button_gives_no_order_without_second_weapons"), OrderDetails);
	}
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 25. retreat: the Retreat button sends the squad to the HQ and takes it out of the selection
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Retreat()
{
	if (M_Step == 1)
	{
		if (TickSquadReady() && Retreat_EnsureHeadquarters() && SelectSquadOrFailSetup())
		{
			AdvanceStep();
		}
		return;
	}
	if (not M_Squad.IsValid())
	{
		FailCaseSetup(TEXT("the squad is gone"));
		return;
	}
	if (M_Step == 2)
	{
		if (GetStepRealSeconds() >= PlayerInputTestPrivate::StepSettleRealSeconds)
		{
			Retreat_PressAndCheck();
		}
		return;
	}
	// A squad under fire holds a new order until its suppression ends; the retreat, and with it the
	// deselection, then starts a moment after the button press.
	constexpr float HeldRetreatWaitRealSeconds = 15.f;
	FString SelectionDetails;
	const bool bDeselected = GetIsSelectionExactly({}, SelectionDetails);
	if (not bDeselected && GetStepRealSeconds() < HeldRetreatWaitRealSeconds)
	{
		return;
	}
	Check(bDeselected, TEXT("retreat_takes_the_squad_out_of_the_selection"),
	      SelectionDetails + FString::Printf(TEXT(" held_for_s=%.1f"), GetStepRealSeconds()));
	FinishCase();
}

bool UPlayerInputTestSubsystem::Retreat_EnsureHeadquarters()
{
	ACPPController* Controller = GetController();
	if (IsValid(Controller->GetPlayerHq()))
	{
		return true;
	}
	if (not M_Headquarters.IsValid())
	{
		FailCaseSetup(TEXT("there is no headquarters to retreat to"));
		return false;
	}
	// The test's HQ came from the spawner, outside the start flow that hands a player's HQ to the controller.
	Controller->RegisterPlayerHQ(M_Headquarters.Get());
	LogNote(TEXT("retreat: registered the test's HQ with the controller, which knew none"));
	return true;
}

void UPlayerInputTestSubsystem::Retreat_PressAndCheck()
{
	using namespace PlayerInputTestPrivate;
	ASquadController* Squad = M_Squad.Get();
	const ANomadicVehicle* Headquarters = GetController()->GetPlayerHq();
	FString Reason;
	if (not PressActionButtonOf(Squad, EAbilityID::IdRetreat, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	FQueueCommand Command;
	FString OrderDetails;
	const bool bIssued = ReadFirstOrder(Squad, EAbilityID::IdRetreat, Command, OrderDetails);
	const float DestinationError = bIssued && IsValid(Headquarters)
		                               ? FVector::Dist2D(Command.TargetLocation, Headquarters->GetActorLocation())
		                               : -1.f;
	Check(bIssued, TEXT("retreat_button_gives_the_retreat_command"), OrderDetails);
	Check(DestinationError >= 0.f && DestinationError <= RetreatDestinationToleranceCm,
	      TEXT("retreat_destination_is_the_headquarters"),
	      FString::Printf(TEXT("destination_error=%.0f tolerance=%.0f"), DestinationError,
	                      RetreatDestinationToleranceCm));
	FString SelectionDetails;
	if (GetIsSelectionExactly({}, SelectionDetails))
	{
		Check(true, TEXT("retreat_takes_the_squad_out_of_the_selection"), SelectionDetails);
		FinishCase();
		return;
	}
	LogNote(TEXT("retreat: the squad is still selected right after the press; waiting for a held order to start"));
	AdvanceStep();
}

#endif

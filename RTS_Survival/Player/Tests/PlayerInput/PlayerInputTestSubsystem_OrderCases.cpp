// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Slate/SceneViewport.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RadiusComp/RadiusComp.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/PooledRadiusActor/PooledRadiusActor.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PlayerInputTestOrderCases
{
	float GetAttachedWeaponRange(const AActor& Unit)
	{
		TArray<AActor*> AttachedActors;
		Unit.GetAttachedActors(AttachedActors);
		for (const AActor* const Attached : AttachedActors)
		{
			const APooledRadiusActor* const Ring = Cast<APooledRadiusActor>(Attached);
			if (not IsValid(Ring) || not Ring->GetIsInUse() || Ring->GetRadiusType() != ERTSRadiusType::FUllCircle_Weaponrange)
			{
				continue;
			}
			const URadiusComp* const Radius = Ring->FindComponentByClass<URadiusComp>();
			return IsValid(Radius) ? Radius->GetRadius() : 0.f;
		}
		return 0.f;
	}

	/** @return The distance from the spot to the nearest of the unit locations. */
	float GetClearanceOfSpot(const FVector& Spot, const TArray<FVector>& UnitLocations)
	{
		float Clearance = TNumericLimits<float>::Max();
		for (const FVector& UnitLocation : UnitLocations)
		{
			Clearance = FMath::Min(Clearance, static_cast<float>(FVector::Dist2D(Spot, UnitLocation)));
		}
		return Clearance;
	}

	FString QueueText(const TArray<FQueueCommand>& QueuedCommands)
	{
		FString Text;
		for (const FQueueCommand& Command : QueuedCommands)
		{
			Text += (Text.IsEmpty() ? TEXT("") : TEXT(",")) + UEnum::GetValueAsString(Command.CommandType);
		}
		return Text.IsEmpty() ? FString(TEXT("empty")) : Text;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Shared by the order cases
// ---------------------------------------------------------------------------------------------------------------

bool PlayerInputTestPrivate::ReadFirstOrder(AActor* Unit, const EAbilityID ExpectedCommand, FQueueCommand& OutCommand,
                                            FString& OutDetails)
{
	ICommands* Commands = Cast<ICommands>(Unit);
	TArray<FQueueCommand> QueuedCommands;
	const bool bQueueRead = ReadQueuedCommands(Unit, QueuedCommands);
	const bool bHasQueuedCommand = bQueueRead && not QueuedCommands.IsEmpty();
	const EAbilityID ActiveCommand = Commands != nullptr ? Commands->GetActiveCommandID() : EAbilityID::IdNoAbility;
	const EAbilityID FirstQueued = bHasQueuedCommand ? QueuedCommands[0].CommandType : EAbilityID::IdNoAbility;
	if (bHasQueuedCommand)
	{
		OutCommand = QueuedCommands[0];
	}
	OutDetails = FString::Printf(TEXT("%s expected=%s active=%s queue_read=%d queue=%s"), *GetNameSafe(Unit),
	                             *UEnum::GetValueAsString(ExpectedCommand), *UEnum::GetValueAsString(ActiveCommand),
	                             bQueueRead ? 1 : 0, *PlayerInputTestOrderCases::QueueText(QueuedCommands));
	return ActiveCommand == ExpectedCommand && FirstQueued == ExpectedCommand;
}

void UPlayerInputTestSubsystem::TickCurrentOrderCase()
{
	switch (M_Case)
	{
	case EPlayerInputTestCase::SquadMove: TickCase_SquadMove();
		return;
	case EPlayerInputTestCase::SquadAttack: TickCase_SquadAttack();
		return;
	case EPlayerInputTestCase::AttackGround: TickCase_AttackGround();
		return;
	case EPlayerInputTestCase::ReverseMove: TickCase_ReverseMove();
		return;
	case EPlayerInputTestCase::SquadPatrol: TickCase_SquadPatrol();
		return;
	case EPlayerInputTestCase::ShiftQueueMixed: TickCase_ShiftQueueMixed();
		return;
	case EPlayerInputTestCase::SquadAndTankMove: TickCase_SquadAndTankMove();
		return;
	case EPlayerInputTestCase::Harvest: TickCase_Harvest();
		return;
	case EPlayerInputTestCase::Repair: TickCase_Repair();
		return;
	case EPlayerInputTestCase::Cargo: TickCase_Cargo();
		return;
	case EPlayerInputTestCase::SwitchWeapon: TickCase_SwitchWeapon();
		return;
	case EPlayerInputTestCase::DigInBreakCover: TickCase_DigInBreakCover();
		return;
	case EPlayerInputTestCase::Retreat: TickCase_Retreat();
		return;
	default:
		TickCurrentExtraCase();
		return;
	}
}

FString UPlayerInputTestSubsystem::GetOrderCaseName() const
{
	switch (M_Case)
	{
	case EPlayerInputTestCase::SquadMove: return TEXT("squad_move");
	case EPlayerInputTestCase::SquadAttack: return TEXT("squad_attack");
	case EPlayerInputTestCase::AttackGround: return TEXT("attack_ground");
	case EPlayerInputTestCase::ReverseMove: return TEXT("reverse_move");
	case EPlayerInputTestCase::SquadPatrol: return TEXT("squad_patrol");
	case EPlayerInputTestCase::ShiftQueueMixed: return TEXT("shift_queue_mixed");
	case EPlayerInputTestCase::SquadAndTankMove: return TEXT("squad_and_tank_move");
	case EPlayerInputTestCase::Harvest: return TEXT("harvest");
	case EPlayerInputTestCase::Repair: return TEXT("repair");
	case EPlayerInputTestCase::Cargo: return TEXT("cargo");
	case EPlayerInputTestCase::SwitchWeapon: return TEXT("switch_weapon");
	case EPlayerInputTestCase::DigInBreakCover: return TEXT("dig_in_break_cover");
	case EPlayerInputTestCase::Retreat: return TEXT("retreat");
	default: return GetExtraCaseName();
	}
}

void UPlayerInputTestSubsystem::ResetOrderUnits()
{
	// A squad that still loads its soldiers has no orders to drop yet.
	ASquadController* Squad = M_Squad.Get();
	AActor* LoadedSquad = IsValid(Squad) && Squad->GetIsSquadFullyLoadedAndInitialized() ? Squad : nullptr;
	const TArray<AActor*> OrderUnits = {LoadedSquad, M_Harvester.Get(), M_Transport.Get()};
	for (AActor* OrderUnit : OrderUnits)
	{
		ICommands* Commands = Cast<ICommands>(OrderUnit);
		if (Commands != nullptr)
		{
			Commands->SetUnitToIdle();
		}
	}
	ResetCaseUnits();
}

void UPlayerInputTestSubsystem::CleanUpOrderCaseActors()
{
	CleanUpCaseActors();
	if (bM_IsRepairTargetDamaged)
	{
		bM_IsRepairTargetDamaged = false;
		UHealthComponent* TankHealth = M_SecondTank.IsValid()
			                               ? M_SecondTank->FindComponentByClass<UHealthComponent>()
			                               : nullptr;
		if (IsValid(TankHealth))
		{
			TankHealth->SetCurrentHealth(TankHealth->GetMaxHealth());
		}
	}
	if (not M_Harvester.IsValid() && not M_Resource.IsValid() && not M_Transport.IsValid())
	{
		return;
	}
	// No unit keeps an order on an actor that is about to go.
	ResetInputAndUnits();
	if (M_Transport.IsValid())
	{
		// A squad still seated after a failed case steps out before its seats are destroyed.
		UCargo* Cargo = M_Transport->FindComponentByClass<UCargo>();
		if (IsValid(Cargo))
		{
			Cargo->ExitAllSquads();
		}
		M_Transport->Destroy();
	}
	if (M_Harvester.IsValid())
	{
		M_Harvester->Destroy();
	}
	if (M_Resource.IsValid())
	{
		M_Resource->Destroy();
	}
	M_Transport = nullptr;
	M_Harvester = nullptr;
	M_Resource = nullptr;
}

bool UPlayerInputTestSubsystem::GetIsPartOfOrderUnit(const AActor* Candidate) const
{
	using namespace PlayerInputTestPrivate;
	return GetIsActorPartOf(Candidate, M_Harvester.Get()) || GetIsActorPartOf(Candidate, M_Resource.Get())
		|| GetIsActorPartOf(Candidate, M_Transport.Get()) || GetIsPartOfCaseActor(Candidate);
}

bool UPlayerInputTestSubsystem::GetIsWorldLocationOnScreen(const FVector& WorldLocation) const
{
	using namespace PlayerInputTestPrivate;
	const ACPPController* Controller = GetController();
	UGameViewportClient* ViewportClient = GEngine != nullptr ? GEngine->GameViewport.Get() : nullptr;
	FSceneViewport* SceneViewport = IsValid(ViewportClient) ? ViewportClient->GetGameViewport() : nullptr;
	FVector2D ViewportPosition;
	if (not IsValid(Controller) || SceneViewport == nullptr
		|| not Controller->ProjectWorldLocationToScreen(WorldLocation, ViewportPosition, false))
	{
		return false;
	}
	const FIntPoint ViewportSize = SceneViewport->GetSizeXY();
	return ViewportPosition.X >= ScreenEdgeMarginPixels && ViewportPosition.Y >= ScreenEdgeMarginPixels
		&& ViewportPosition.X <= ViewportSize.X - ScreenEdgeMarginPixels
		&& ViewportPosition.Y <= ViewportSize.Y - ScreenEdgeMarginPixels;
}

void UPlayerInputTestSubsystem::CollectFreeFieldSpots(const float ClearanceCm, TArray<FVector>& OutSpots) const
{
	using namespace PlayerInputTestPrivate;
	OutSpots.Reset();
	TArray<FVector> UnitLocations;
	for (const TWeakObjectPtr<AActor>& Unit : {
		     M_FirstTank, M_SecondTank, M_Enemy, M_Harvester, M_Resource, M_Transport
	     })
	{
		if (Unit.IsValid())
		{
			UnitLocations.Add(Unit->GetActorLocation());
		}
	}
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	for (const ASquadUnit* Soldier : Soldiers)
	{
		UnitLocations.Add(Soldier->GetActorLocation());
	}
	AddCaseActorLocations(UnitLocations);
	const int32 PointsPerAxis = FieldGridCellsPerAxis + 1;
	TArray<TPair<float, FVector>> ScoredSpots;
	for (int32 PointIndex = 0; PointIndex < PointsPerAxis * PointsPerAxis; ++PointIndex)
	{
		const float AlphaX = static_cast<float>(PointIndex / PointsPerAxis) / FieldGridCellsPerAxis;
		const float AlphaY = static_cast<float>(PointIndex % PointsPerAxis) / FieldGridCellsPerAxis;
		const FVector Offset(FMath::Lerp(-FieldGridHalfExtentX, FieldGridHalfExtentX, AlphaX),
		                     FMath::Lerp(-FieldGridHalfExtentY, FieldGridHalfExtentY, AlphaY), 0.f);
		FVector Ground;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, M_UnitField + Offset, Ground)
			|| not GetIsWorldLocationOnScreen(Ground))
		{
			continue;
		}
		const float Clearance = PlayerInputTestOrderCases::GetClearanceOfSpot(Ground, UnitLocations);
		if (Clearance >= ClearanceCm)
		{
			ScoredSpots.Emplace(Clearance, Ground);
		}
	}
	ScoredSpots.Sort([](const TPair<float, FVector>& Left, const TPair<float, FVector>& Right)
	{
		return Left.Key > Right.Key;
	});
	for (const TPair<float, FVector>& ScoredSpot : ScoredSpots)
	{
		OutSpots.Add(ScoredSpot.Value);
	}
}

bool UPlayerInputTestSubsystem::PickFreeFieldSpot(const float ClearanceCm, FVector& OutSpot) const
{
	TArray<FVector> Spots;
	CollectFreeFieldSpots(ClearanceCm, Spots);
	if (Spots.IsEmpty())
	{
		return false;
	}
	OutSpot = Spots[0];
	return true;
}

bool UPlayerInputTestSubsystem::PointCursorAtFreeGround(FVector& OutHitLocation, FString& OutReason)
{
	TArray<FVector> Spots;
	CollectFreeFieldSpots(PlayerInputTestPrivate::MinOrderSpotDistanceCm, Spots);
	OutReason = TEXT("no ground spot of the unit field is on screen and clear of every test unit");
	for (const FVector& Spot : Spots)
	{
		// A hull between the camera and a spot takes the click meant for it; the next clearest spot is tried then.
		if (PointCursorAt(Spot, nullptr, OutHitLocation, OutReason))
		{
			return true;
		}
	}
	return false;
}

bool UPlayerInputTestSubsystem::PressActionButtonOf(AActor* Unit, const EAbilityID Ability, FString& OutReason) const
{
	// The unit is the only one selected, so the action buttons show its card.
	const int32 ButtonIndex = FindAbilityIndex(Unit, Ability);
	if (ButtonIndex == INDEX_NONE)
	{
		OutReason = FString::Printf(TEXT("the command card of %s has no %s"), *GetNameSafe(Unit),
		                            *UEnum::GetValueAsString(Ability));
		return false;
	}
	if (not CallControllerFunctionWithIndex(PlayerInputTestPrivate::ActionButtonShortCutFunction, ButtonIndex))
	{
		OutReason = TEXT("the controller has no OnActionButtonShortCut(int32) function");
		return false;
	}
	return true;
}

bool UPlayerInputTestSubsystem::SpawnOrderCaseEnemy()
{
	using namespace PlayerInputTestPrivate;
	FVector Spot;
	if (not PickFreeFieldSpot(SpawnClearanceCm, Spot))
	{
		return false;
	}
	M_Enemy = SpawnTank(EnemyTankPath, Spot, EnemyPlayer);
	MakeInvulnerable(M_Enemy.Get());
	return M_Enemy.IsValid();
}

// ---------------------------------------------------------------------------------------------------------------
// 15. attack_ground and 16. reverse_move: the armed button and a left click on ground give that command
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_AttackGround()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() >= StepSettleRealSeconds)
	{
		ArmedGroundOrder_IssueAndCheck(*Tank, EAbilityID::IdAttackGround, MoveDestinationToleranceCm);
	}
}

void UPlayerInputTestSubsystem::TickCase_ReverseMove()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() >= StepSettleRealSeconds)
	{
		ArmedGroundOrder_IssueAndCheck(*Tank, EAbilityID::IdReverseMove, MoveDestinationToleranceCm);
	}
}

void UPlayerInputTestSubsystem::ArmedGroundOrder_IssueAndCheck(AActor& Unit, const EAbilityID Ability,
                                                               const float ToleranceCm)
{
	using namespace PlayerInputTestPrivate;
	FVector HitLocation;
	FString Reason;
	// The cursor goes first, as a player aims before the click; the button's hotkey then arms the ability.
	if (not PointCursorAtFreeGround(HitLocation, Reason) || not PressActionButtonOf(&Unit, Ability, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	if (Ability == EAbilityID::IdAttackGround)
	{
		const float Range = PlayerInputTestOrderCases::GetAttachedWeaponRange(Unit);
		Check(Range > 0.f, TEXT("attack_ground_shows_weapon_range"), FString::Printf(TEXT("range=%.0f"), Range));
	}
	if (not LeftClick())
	{
		FailCaseSetup(TEXT("the armed ground order could not be clicked"));
		return;
	}
	if (Ability == EAbilityID::IdAttackGround)
	{
		const float Range = PlayerInputTestOrderCases::GetAttachedWeaponRange(Unit);
		Check(Range == 0.f, TEXT("attack_ground_clears_weapon_range"), FString::Printf(TEXT("range=%.0f"), Range));
	}
	FQueueCommand Command;
	FString OrderDetails;
	const bool bIssued = ReadFirstOrder(&Unit, Ability, Command, OrderDetails);
	const float LocationError = bIssued ? FVector::Dist2D(Command.TargetLocation, HitLocation) : -1.f;
	Check(bIssued, GetCaseName() + TEXT("_left_click_gives_the_armed_command"), OrderDetails);
	Check(bIssued && LocationError <= ToleranceCm, GetCaseName() + TEXT("_target_is_the_clicked_ground"),
	      FString::Printf(TEXT("location_error=%.0f tolerance=%.0f"), LocationError, ToleranceCm));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 18. shift_queue_mixed: with shift held, a right click on ground and one on an enemy queue a move, then an attack
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_ShiftQueueMixed()
{
	using namespace PlayerInputTestPrivate;
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		if (not SpawnOrderCaseEnemy())
		{
			FailCaseSetup(TEXT("the enemy tank could not be spawned on a free spot of the unit field"));
			return;
		}
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() < UnitSettleRealSeconds)
	{
		return;
	}
	if (not M_Enemy.IsValid())
	{
		FailCaseSetup(TEXT("the enemy tank did not survive until the click"));
		return;
	}
	ShiftQueueMixed_IssueAndCheck(*Tank, *M_Enemy.Get());
}

void UPlayerInputTestSubsystem::ShiftQueueMixed_IssueAndCheck(AActor& Tank, AActor& Enemy)
{
	using namespace PlayerInputTestPrivate;
	FVector GroundHit;
	FVector EnemyHit;
	FString Reason = TEXT("no bIsHoldingShift flag on the controller");
	if (not SetModifierHeld(ShiftHeldProperty, true))
	{
		FailCaseSetup(Reason);
		return;
	}
	const bool bClicked = PointCursorAtFreeGround(GroundHit, Reason) && RightClick()
		&& PointCursorAtActor(&Enemy, EnemyHit, Reason) && RightClick();
	(void)SetModifierHeld(ShiftHeldProperty, false);
	if (not bClicked)
	{
		FailCaseSetup(Reason);
		return;
	}
	TArray<FQueueCommand> QueuedCommands;
	const bool bQueueRead = ReadQueuedCommands(&Tank, QueuedCommands);
	const bool bMoveThenAttack = bQueueRead && QueuedCommands.Num() == 2
		&& QueuedCommands[0].CommandType == EAbilityID::IdMove && QueuedCommands[1].CommandType == EAbilityID::IdAttack;
	const float MoveError = bMoveThenAttack ? FVector::Dist2D(QueuedCommands[0].TargetLocation, GroundHit) : -1.f;
	const AActor* AttackTarget = bMoveThenAttack ? QueuedCommands[1].TargetActor.Get() : nullptr;
	Check(bMoveThenAttack, TEXT("shift_queue_mixed_holds_a_move_then_an_attack"),
	      FString::Printf(TEXT("queue_read=%d queue=%s"), bQueueRead ? 1 : 0,
	                      *PlayerInputTestOrderCases::QueueText(QueuedCommands)));
	Check(bMoveThenAttack && MoveError <= MoveDestinationToleranceCm && GetIsActorPartOf(AttackTarget, &Enemy),
	      TEXT("shift_queue_mixed_targets_are_the_clicked_ground_and_enemy"),
	      FString::Printf(TEXT("move_error=%.0f attack_target=%s enemy=%s"), MoveError, *GetNameSafe(AttackTarget),
	                      *Enemy.GetName()));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 20. harvest: a right click on a resource sends the selected harvester to harvest it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Harvest()
{
	using namespace PlayerInputTestPrivate;
	if (M_Step == 1)
	{
		if (not Harvest_SpawnHarvesterAndResource())
		{
			FailCaseSetup(TEXT("the harvester or its resource could not be spawned on free spots of the unit field"));
			return;
		}
		AdvanceStep();
		return;
	}
	AActor* Harvester = M_Harvester.Get();
	AActor* Resource = M_Resource.Get();
	if (not IsValid(Harvester) || not IsValid(Resource))
	{
		FailCaseSetup(TEXT("the harvester or its resource is gone"));
		return;
	}
	if (M_Step > 2)
	{
		if (GetStepRealSeconds() >= StepSettleRealSeconds)
		{
			Harvest_IssueAndCheck(*Harvester, *Resource);
		}
		return;
	}
	if (GetStepRealSeconds() < UnitSettleRealSeconds)
	{
		return;
	}
	SelectUnit(Harvester);
	FString SelectionDetails;
	if (not GetIsSelectionExactly({Harvester}, SelectionDetails))
	{
		FailCaseSetup(TEXT("the harvester could not be selected: ") + SelectionDetails);
		return;
	}
	AdvanceStep();
}

bool UPlayerInputTestSubsystem::Harvest_SpawnHarvesterAndResource()
{
	using namespace PlayerInputTestPrivate;
	FVector HarvesterSpot;
	if (not PickFreeFieldSpot(SpawnClearanceCm, HarvesterSpot))
	{
		return false;
	}
	M_Harvester = SpawnTank(HarvesterPath, HarvesterSpot, HumanPlayer);
	MakeInvulnerable(M_Harvester.Get());
	UWorld* World = GetWorld();
	UClass* ResourceClass = LoadClass<AActor>(nullptr, ResourcePath);
	// Picked with the harvester on the field, so the resource keeps clear of it as well.
	FVector ResourceSpot;
	if (not M_Harvester.IsValid() || not IsValid(World) || not IsValid(ResourceClass)
		|| not PickFreeFieldSpot(SpawnClearanceCm, ResourceSpot))
	{
		return false;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_Resource = World->SpawnActor<AActor>(ResourceClass, FTransform(FRotator::ZeroRotator, ResourceSpot),
	                                       SpawnParameters);
	return M_Resource.IsValid();
}

void UPlayerInputTestSubsystem::Harvest_IssueAndCheck(AActor& Harvester, AActor& Resource)
{
	using namespace PlayerInputTestPrivate;
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Resource, HitLocation, Reason) || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	FQueueCommand Command;
	FString OrderDetails;
	const bool bIssued = ReadFirstOrder(&Harvester, EAbilityID::IdHarvestResource, Command, OrderDetails);
	const AActor* Target = bIssued ? Command.TargetActor.Get() : nullptr;
	Check(bIssued, TEXT("harvest_right_click_gives_the_harvest_command"), OrderDetails);
	Check(bIssued && Target == &Resource, TEXT("harvest_targets_the_clicked_resource"),
	      FString::Printf(TEXT("target=%s resource=%s"), *GetNameSafe(Target), *Resource.GetName()));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 24. dig_in_break_cover: the Dig In button digs the tank in at once, the Break Cover button frees it again
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_DigInBreakCover()
{
	AActor* Tank = M_FirstTank.Get();
	if (not IsValid(Tank))
	{
		FailCaseSetup(TEXT("the player tank is gone"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Tank);
		AdvanceStep();
		return;
	}
	if (M_Step > 3)
	{
		BreakCover_Check(*Tank);
		return;
	}
	if (GetStepRealSeconds() < PlayerInputTestPrivate::StepSettleRealSeconds)
	{
		return;
	}
	if (M_Step == 2)
	{
		DigIn_PressAndCheck(*Tank);
		return;
	}
	BreakCover_Press(*Tank);
}

void UPlayerInputTestSubsystem::DigIn_PressAndCheck(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	FString Reason;
	if (not PressActionButtonOf(&Tank, EAbilityID::IdDigIn, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	FQueueCommand Command;
	FString OrderDetails;
	Check(ReadFirstOrder(&Tank, EAbilityID::IdDigIn, Command, OrderDetails),
	      TEXT("dig_in_break_cover_dig_in_button_gives_the_dig_in_command"), OrderDetails);
	// A tank that digs in trades its Dig In button for Break Cover and loses its move buttons.
	ICommands* Commands = Cast<ICommands>(&Tank);
	const bool bHasBreakCover = Commands != nullptr && Commands->HasAbility(EAbilityID::IdBreakCover);
	const bool bHasMove = Commands != nullptr && Commands->HasAbility(EAbilityID::IdMove);
	Check(bHasBreakCover && not bHasMove, TEXT("dig_in_break_cover_dig_in_button_swaps_the_card_to_break_cover"),
	      FString::Printf(TEXT("has_break_cover=%d has_move=%d"), bHasBreakCover ? 1 : 0, bHasMove ? 1 : 0));
	AdvanceStep();
}

void UPlayerInputTestSubsystem::BreakCover_Press(AActor& Tank)
{
	FString Reason;
	if (not PressActionButtonOf(&Tank, EAbilityID::IdBreakCover, Reason))
	{
		FailCaseSetup(Reason);
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::BreakCover_Check(AActor& Tank)
{
	using namespace PlayerInputTestPrivate;
	ICommands* Commands = Cast<ICommands>(&Tank);
	const bool bHasDigIn = Commands != nullptr && Commands->HasAbility(EAbilityID::IdDigIn);
	const bool bHasMove = Commands != nullptr && Commands->HasAbility(EAbilityID::IdMove);
	const bool bHasBreakCover = Commands != nullptr && Commands->HasAbility(EAbilityID::IdBreakCover);
	const bool bIsCardRestored = bHasDigIn && bHasMove && not bHasBreakCover;
	if (not bIsCardRestored && GetStepGameSeconds() < ButtonEffectTimeoutGameSeconds)
	{
		return;
	}
	Check(bIsCardRestored, TEXT("dig_in_break_cover_break_cover_button_restores_the_card"),
	      FString::Printf(TEXT("has_dig_in=%d has_move=%d has_break_cover=%d"), bHasDigIn ? 1 : 0, bHasMove ? 1 : 0,
	                      bHasBreakCover ? 1 : 0));
	FinishCase();
}

#endif

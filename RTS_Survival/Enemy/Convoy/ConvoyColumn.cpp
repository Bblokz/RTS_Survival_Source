// Copyright (C) Bas Blokzijl - All rights reserved.

// Members of AConvoy that move the column: the column reference, speeds, move orders, stuck units and the exit.

#include "Convoy.h"

#include "AIController.h"
#include "Engine/World.h"
#include "NavigationData.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyDefinition.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/GameUI/MiniMap/RouteHighlights/RTSMiniMapRouteHighlightSubsystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"

namespace ConvoyColumnConstants
{
	constexpr double SpawningTimeoutSeconds = 45.0;
	// Window around the last known route distance searched when projecting a unit onto the route.
	constexpr float ProjectionSearchWindow = 6000.f;
	constexpr float MeasuredSpeedSmoothing = 0.35f;
	constexpr float MinSampleSeconds = 0.05f;
	constexpr float SpeedFractionDeadband = 0.01f;
	constexpr float MarchSpeedDeadband = 8.f;
	// Squads never march slower than this; below it they mark time in place.
	constexpr float MinSquadMarchSpeed = 60.f;
	constexpr float EscortHoldDistance = 150.f;
	constexpr float MinEscortPace = 100.f;
	constexpr float ReturnedSlotError = 1000.f;
	constexpr float RegroupEndFraction = 0.5f;
	constexpr float MinWantedSpeedToCheckStuck = 80.f;
	constexpr int32 MaxStuckNudges = 4;
	// Seconds between attempts to add the minimap icon after a failed add (each failure is reported).
	constexpr double IconRetrySeconds = 3.0;
}

void AConvoy::TickConvoy()
{
	if (M_State == EConvoyState::Finished or not GetIsValidDefinition())
	{
		return;
	}
	const double Now = GetNow();
	UpdateWaitingSquads(Now);
	UpdateMemberSamples(Now);
	UpdateDeaths();
	if (M_State == EConvoyState::TrucksLost)
	{
		UpdateTrucksLost(Now);
		return;
	}
	if (M_Outcome != EConvoyOutcome::None)
	{
		return;
	}
	if (HandleIncompleteLaunch(Now))
	{
		return;
	}
	UpdateBehavioursAnyState(Now);
	if (M_Outcome != EConvoyOutcome::None)
	{
		return;
	}
	// A branch can outlive the main column.
	UpdateBranchMinimapIcon(Now);
	if (M_State == EConvoyState::Forming and Now - M_StateStartTime >= M_Definition->Speed.FormingSeconds)
	{
		SetState(EConvoyState::Cruise, TEXT("formed"));
	}
	UpdateCombat(Now);
	UpdateBehaviours(Now);
	if (M_Outcome != EConvoyOutcome::None)
	{
		// A behaviour event listener ended the convoy.
		return;
	}
	UpdateColumnReference();
	UpdateTruckSpeeds();
	UpdateEscortSpeeds();
	UpdateOrders(Now);
	UpdateStuck(Now);
	UpdateMinimapIcon();
	CheckForExit();
}

bool AConvoy::HandleIncompleteLaunch(const double Now)
{
	if (M_State == EConvoyState::Spawning)
	{
		if (Now - M_StateStartTime > ConvoyColumnConstants::SpawningTimeoutSeconds)
		{
			for (FConvoyMember& Member : M_Members)
			{
				Member.State = Member.State == EConvoyMemberState::Spawning ? EConvoyMemberState::Dead : Member.State;
			}
			M_PendingSpawns = 0;
			OnSpawningComplete();
		}
		return true;
	}
	// A pending truck spawn can fail after the last live truck died.
	if (M_State == EConvoyState::Forming and GetAliveTruckCount() == 0)
	{
		if (GetDestroyedTruckCount() == 0 and M_CapturedTruckCount == 0 and GetBranchDeliveredTruckCount() == 0)
		{
			// A failed launch is not a player kill.
			FinishConvoy(EConvoyOutcome::Aborted, true);
			return true;
		}
		OnLastTruckGone(TEXT("no active trucks after spawning"));
		return true;
	}
	return false;
}

void AConvoy::UpdateMemberSamples(const double Now)
{
	using namespace ConvoyColumnConstants;
	for (FConvoyMember& Member : M_Members)
	{
		if (not Member.GetIsAlive())
		{
			continue;
		}
		Member.Location = Member.Squad.IsValid() ? Member.Squad->GetSquadLocation() : Member.Actor->GetActorLocation();
		const double Elapsed = Now - Member.PreviousSampleTime;
		if (Member.PreviousSampleTime >= 0.0 and Elapsed > MinSampleSeconds)
		{
			const float Speed = FVector::Dist2D(Member.Location, Member.PreviousLocation) / Elapsed;
			Member.MeasuredSpeed = FMath::Lerp(Member.MeasuredSpeed, Speed, MeasuredSpeedSmoothing);
		}
		Member.PreviousLocation = Member.Location;
		Member.PreviousSampleTime = Now;
		// A branch truck leaves the road: project it onto the whole route so its wreck's cache lands near it.
		const float ProjectionHint = Member.GetIsOnBranch() ? -1.f : Member.RouteDistance;
		Member.RouteDistance = M_Polyline.ProjectLocation(Member.Location, ProjectionHint,
		                                                  ProjectionSearchWindow, Member.LateralOffset);
		UpdatePathState(Member);
	}
}

bool AConvoy::GetIsTruckHoldingColumn(const FConvoyMember& Member, const double Now) const
{
	if (not Member.GetIsColumnTruck())
	{
		return false;
	}
	// A truck stuck for too long is left behind as a target instead of stopping the column forever.
	const bool bStuckTooLong = Member.bIsStuck and Member.StuckSince >= 0.0
		and Now - Member.StuckSince > M_Definition->Robustness.MaxWaitForStuckTruckSeconds;
	return not bStuckTooLong;
}

void AConvoy::UpdateColumnReference()
{
	const double Now = GetNow();
	float Reference = TNumericLimits<float>::Max();
	float MostAhead = -TNumericLimits<float>::Max();
	float SpeedSum = 0.f;
	int32 HoldingCount = 0;
	for (const FConvoyMember& Member : M_Members)
	{
		if (not GetIsTruckHoldingColumn(Member, Now))
		{
			continue;
		}
		// Where this truck says the column is: its own distance minus its slot offset.
		const float Implied = Member.RouteDistance - Member.SlotAlongOffset;
		Reference = FMath::Min(Reference, Implied);
		MostAhead = FMath::Max(MostAhead, Implied);
		SpeedSum += Member.MeasuredSpeed;
		++HoldingCount;
	}
	if (HoldingCount == 0)
	{
		if (GetAliveColumnTruckCount() == 0)
		{
			// Only branch trucks are left: the escorts wait where the column was instead of driving on.
			M_MeasuredTruckSpeed = 0.f;
		}
		return;
	}
	if (M_State != EConvoyState::Forming)
	{
		M_ColumnReference = Reference;
	}
	M_MeasuredTruckSpeed = SpeedSum / HoldingCount;
	const float Stretch = MostAhead - Reference;
	const float RegroupLag = M_Definition->Speed.RegroupLagDistance;
	if (M_State == EConvoyState::Cruise and Stretch > RegroupLag)
	{
		SetState(EConvoyState::Regroup, FString::Printf(TEXT("stretch=%.0f"), Stretch));
		Broadcast(EConvoyEventType::RegroupStart, nullptr, FString::Printf(TEXT("stretch=%.0f"), Stretch));
	}
	else if (M_State == EConvoyState::Regroup and Stretch < RegroupLag * ConvoyColumnConstants::RegroupEndFraction)
	{
		Broadcast(EConvoyEventType::RegroupEnd, nullptr, FString::Printf(TEXT("stretch=%.0f"), Stretch));
		SetState(EConvoyState::Cruise, TEXT("closed up"));
	}
}

float AConvoy::GetEscortSlotError(const FConvoyMember& Member) const
{
	const float Slot = M_ColumnReference + Member.SlotAlongOffset;
	return FMath::Clamp(Slot, 0.f, M_Polyline.GetLength()) - Member.RouteDistance;
}

float AConvoy::GetEscortPaceLimit() const
{
	const FConvoySpeedSettings& Speed = M_Definition->Speed;
	float Limit = TNumericLimits<float>::Max();
	if (not Speed.bPaceWithEscorts)
	{
		return Limit;
	}
	float WorstLag = 0.f;
	for (const FConvoyMember& Escort : M_Members)
	{
		if (Escort.Role == EConvoyUnitRole::Truck or not Escort.GetIsAlive())
		{
			continue;
		}
		const float Sustainable = Escort.GetIsVehicle() ? Escort.NominalSpeed
			: FMath::Min(Escort.SquadWalkSpeed, Speed.MaxSquadMarchSpeedCms);
		// Matching a slow escort's maximum exactly would preserve its gap forever.
		const float Lag = GetEscortSlotError(Escort);
		const float RecoveryGap = FMath::Max(0.f, Lag - ConvoyColumnConstants::EscortHoldDistance);
		Limit = FMath::Min(Limit, Sustainable - Speed.SlotSpeedGain * RecoveryGap);
		WorstLag = FMath::Max(WorstLag, Lag);
	}
	// Lose speed progressively over a second regroup distance. A blocked escort cannot freeze the mission.
	const float LagBeyondRegroup = FMath::Max(0.f, WorstLag - Speed.RegroupLagDistance);
	if (LagBeyondRegroup > 0.f)
	{
		const float Pace = M_PaceSpeed * GetTruckSpeedMultiplier();
		Limit = FMath::Min(Limit, Pace * (1.f - LagBeyondRegroup / Speed.RegroupLagDistance));
	}
	return FMath::Max(ConvoyColumnConstants::MinEscortPace, Limit);
}

void AConvoy::UpdateTruckSpeeds()
{
	const FConvoySpeedSettings& Speed = M_Definition->Speed;
	const bool bHalt = GetShouldTrucksHalt(GetNow());
	// Flooring it after a spoiled stop, or a radio-boosted ambush zone; the restriction still caps at top speed.
	const float SpeedMultiplier = GetTruckSpeedMultiplier();
	const float EscortLimit = GetEscortPaceLimit();
	for (FConvoyMember& Member : M_Members)
	{
		if (not Member.GetIsColumnTruck())
		{
			continue;
		}
		const float PaceFraction = Speed.TruckSpeedFraction * SpeedMultiplier;
		const float Cap = Member.CalibratedSpeed * PaceFraction;
		const float Max = Member.CalibratedSpeed * (PaceFraction + Speed.TruckCatchUpFraction);
		// Zero for the truck that sets the column reference, negative for trucks ahead of their slot.
		const float SlotError = M_ColumnReference + Member.SlotAlongOffset - Member.RouteDistance;
		const float Wanted = bHalt ? 0.f : FMath::Clamp(Cap + Speed.SlotSpeedGain * SlotError, 0.f, Max);
		Member.WantedSpeed = GetStopLimitedSpeed(Member, FMath::Min(Wanted, EscortLimit));
		ApplyWantedSpeed(Member);
	}
}

bool AConvoy::GetIsMemberHeldInPlace(const FConvoyMember& Member) const
{
	if (Member.Role != EConvoyUnitRole::Truck)
	{
		return false;
	}
	const ASurrenderingCargoTruck* SurrenderingTruck = Cast<ASurrenderingCargoTruck>(Member.Actor.Get());
	return SurrenderingTruck != nullptr and SurrenderingTruck->GetIsHeldInPlace();
}

bool AConvoy::GetShouldTrucksHalt(const double Now) const
{
	// Forming, unloading hunters, or standing at the exit while branch trucks still drive.
	if (M_State == EConvoyState::Forming or GetIsDismountHaltActive(Now) or M_BehaviourRuntime.ExitReachedTime >= 0.0)
	{
		return true;
	}
	const bool bHaltForFight = M_State == EConvoyState::UnderAttack
		and M_Definition->Combat.TruckBehaviour == EConvoyTruckCombatBehaviour::HaltBehindEscorts;
	const bool bFloorItOverridesHalt = GetIsFloorItActive() and M_BehaviourPlan.Stop.bFloorItIgnoresHalt;
	return bHaltForFight and not bFloorItOverridesHalt;
}

void AConvoy::UpdateEscortSpeeds()
{
	for (FConvoyMember& Member : M_Members)
	{
		if (Member.Role == EConvoyUnitRole::Truck or not Member.GetIsAlive())
		{
			continue;
		}
		const float SlotError = GetEscortSlotError(Member);
		const bool bPassedSlot = Member.State == EConvoyMemberState::Engaging and SlotError < 0.f;
		if (M_Definition->Speed.bPaceWithEscorts and Member.State != EConvoyMemberState::Returning
			and (bPassedSlot or SlotError > M_Definition->Speed.RegroupLagDistance))
		{
			// A regular move gets a fighting squad home even when combat keeps cancelling its march.
			Member.State = EConvoyMemberState::Returning;
			Broadcast(EConvoyEventType::EscortReturn, &Member, TEXT("outside slot"));
		}
		Member.WantedSpeed = GetEscortWantedSpeed(Member);
		ApplyWantedSpeed(Member);
	}
}

float AConvoy::GetEscortWantedSpeed(const FConvoyMember& Member) const
{
	const FConvoySpeedSettings& Speed = M_Definition->Speed;
	const bool bIsSquad = Member.Role == EConvoyUnitRole::EscortSquad;
	const float OwnMax = bIsSquad ? Speed.MaxSquadMarchSpeedCms : Member.NominalSpeed;
	if (Member.State == EConvoyMemberState::Engaging)
	{
		// Fighting escorts are free: no convoy limit while the fight lasts.
		return OwnMax;
	}
	// The trucks' real speed is the base, so a slow or climbing truck slows the escorts as well.
	const float Base = M_State == EConvoyState::Forming ? 0.f : M_MeasuredTruckSpeed;
	const float CatchUpLimit = FMath::Max(Base, M_PaceSpeed) * Speed.EscortCatchUpSpeedFactor;
	const float SlotError = Speed.bPaceWithEscorts ? GetEscortSlotError(Member)
		: M_ColumnReference + Member.SlotAlongOffset - Member.RouteDistance;
	if (Speed.bPaceWithEscorts and SlotError < -ConvoyColumnConstants::EscortHoldDistance)
	{
		return 0.f;
	}
	const float Wanted = Base + Speed.SlotSpeedGain * SlotError;
	return FMath::Clamp(Wanted, 0.f, FMath::Min(OwnMax, CatchUpLimit));
}

void AConvoy::ApplyWantedSpeed(FConvoyMember& Member)
{
	using namespace ConvoyColumnConstants;
	if (Member.Tank.IsValid())
	{
		UpdateSpeedTrim(Member);
		const float Fraction = Member.NominalSpeed > KINDA_SMALL_NUMBER
			                       ? FMath::Clamp(Member.WantedSpeed * Member.SpeedTrim / Member.NominalSpeed, 0.f, 1.f)
			                       : 1.f;
		if (FMath::Abs(Fraction - Member.AppliedSpeedFraction) < SpeedFractionDeadband)
		{
			return;
		}
		Member.AppliedSpeedFraction = Fraction;
		Member.Tank->SetMobilityRestriction(this, Fraction, 1.f, 1.f);
		return;
	}
	if (not Member.Squad.IsValid())
	{
		return;
	}
	const float MarchSpeed = FMath::Clamp(Member.WantedSpeed, MinSquadMarchSpeed,
	                                      M_Definition->Speed.MaxSquadMarchSpeedCms);
	if (FMath::Abs(MarchSpeed - Member.AppliedMarchSpeed) < MarchSpeedDeadband)
	{
		return;
	}
	Member.AppliedMarchSpeed = MarchSpeed;
	Member.Squad->SetMarchSpeedOverride(MarchSpeed);
}

void AConvoy::UpdateSpeedTrim(FConvoyMember& Member) const
{
	// Learn only while the unit cruises: a stuck, accelerating or fighting unit says nothing about the drive train.
	constexpr float MinWantedForTrim = 150.f;
	constexpr float MinMeasuredFraction = 0.5f;
	constexpr float MinTrim = 0.7f;
	constexpr float MaxTrim = 2.f;
	constexpr float TickSeconds = 0.25f;
	const bool bCruising = (M_State == EConvoyState::Cruise or M_State == EConvoyState::Regroup)
		and Member.State == EConvoyMemberState::Station and not Member.bIsStuck
		and Member.WantedSpeed > MinWantedForTrim and Member.MeasuredSpeed > Member.WantedSpeed * MinMeasuredFraction;
	if (not bCruising)
	{
		return;
	}
	const float RelativeError = (Member.WantedSpeed - Member.MeasuredSpeed) / Member.WantedSpeed;
	Member.SpeedTrim = FMath::Clamp(
		Member.SpeedTrim + RelativeError * M_Definition->Speed.SpeedTrimGainPerSecond * TickSeconds, MinTrim, MaxTrim);
}

FVector AConvoy::GetSlotLocation(const FConvoyMember& Member) const
{
	return M_Polyline.GetOffsetPoint(M_ColumnReference + Member.SlotAlongOffset, Member.SlotLateralOffset);
}

FVector AConvoy::GetOrderTarget(const FConvoyMember& Member) const
{
	// A look-ahead around a sharp turn can send a branch truck up the main road before it reaches the fork.
	const FConvoyBranchPlan& Branch = M_BehaviourPlan.Branch;
	const bool bApproachingFork = Branch.bEnabled and Member.GetIsColumnTruck() and Member.CargoType == Branch.CargoType
		and Member.RouteDistance < Branch.ForkDistance and M_BehaviourRuntime.ExitReachedTime < 0.0;
	const float OrderLimit = bApproachingFork ? Branch.ForkDistance : M_Polyline.GetLength();
	const float Distance = FMath::Min(M_ColumnReference + Member.SlotAlongOffset + M_Definition->Speed.LookAheadDistance,
	                                  OrderLimit);
	return M_Polyline.GetOffsetPoint(Distance, Member.SlotLateralOffset);
}

void AConvoy::UpdateOrders(const double Now)
{
	if (M_State == EConvoyState::Forming)
	{
		return;
	}
	for (FConvoyMember& Member : M_Members)
	{
		if (not Member.GetIsAlive())
		{
			continue;
		}
		if (Member.State == EConvoyMemberState::Station or Member.State == EConvoyMemberState::Returning)
		{
			UpdateStationOrder(Member, Now);
		}
	}
}

bool AConvoy::TryHoldEscort(FConvoyMember& Member) const
{
	if (not M_Definition->Speed.bPaceWithEscorts or Member.Role == EConvoyUnitRole::Truck
		or Member.WantedSpeed >= ConvoyColumnConstants::MinSquadMarchSpeed)
	{
		return false;
	}
	// A zero march override restores normal speed. Cancel the outstanding look-ahead order instead.
	ICommands* Commands = Member.GetCommands();
	if (Commands != nullptr and (Member.bHasOrder or not Commands->GetIsUnitIdle()))
	{
		Member.bHasOrder = false;
		Commands->StopCommand();
	}
	return true;
}

void AConvoy::UpdateStationOrder(FConvoyMember& Member, const double Now)
{
	ICommands* Commands = Member.GetCommands();
	if (Commands == nullptr or GetIsMemberHeldInPlace(Member))
	{
		return;
	}
	const bool bPaced = M_Definition->Speed.bPaceWithEscorts;
	const float ReturnDistance = bPaced ? M_Definition->Speed.RegroupLagDistance * ConvoyColumnConstants::RegroupEndFraction
	                                   : ConvoyColumnConstants::ReturnedSlotError;
	if (Member.State == EConvoyMemberState::Returning
		and FVector::Dist2D(Member.Location, GetSlotLocation(Member)) < ReturnDistance)
	{
		Member.State = EConvoyMemberState::Station;
		Broadcast(EConvoyEventType::EscortReturn, &Member, TEXT("back on station"));
	}
	if (TryHoldEscort(Member))
	{
		return;
	}
	const URTSComponent* RTSComponent = Member.Actor->FindComponentByClass<URTSComponent>();
	const bool bSquadFighting = Member.Squad.IsValid() and IsValid(RTSComponent) and RTSComponent->GetIsUnitInCombat()
		and Commands->GetActiveCommandID() != EAbilityID::IdMarch;
	if (bSquadFighting and Member.State == EConvoyMemberState::Station)
	{
		if (bPaced and Commands->GetActiveCommandID() == EAbilityID::IdMove)
		{
			// The return move has reached formation. Do not keep walking to the old look-ahead target.
			Commands->StopCommand();
			Member.bHasOrder = false;
		}
		// The march dropped itself for the fight (existing squad behaviour); it is picked up once the fight is over.
		return;
	}
	const bool bWalkBack = bPaced and bSquadFighting and Member.State == EConvoyMemberState::Returning;
	FVector Target = bWalkBack ? GetSlotLocation(Member) : GetOrderTarget(Member);
	UConvoyRouteLibrary::ProjectToVehicleNavmesh(GetWorld(), Target, Target);
	const EAbilityID ActiveCommand = Commands->GetActiveCommandID();
	const bool bIsMarching = ActiveCommand == EAbilityID::IdMarch;
	const bool bIsMoving = ActiveCommand == EAbilityID::IdMove;
	const bool bExpectMarch = Member.Squad.IsValid() and not bWalkBack;
	const bool bLostOrder = bExpectMarch ? not bIsMarching : not bIsMoving;
	const bool bTargetMoved = FVector::Dist2D(Target, Member.LastOrderTarget) > M_Definition->Speed.ReissueDistance;
	if (Member.bHasOrder and not bLostOrder and not bTargetMoved)
	{
		return;
	}
	if (Member.Squad.IsValid() and (Member.State == EConvoyMemberState::Station or (bPaced and not bWalkBack)))
	{
		IssueSquadMarch(Member, Target, Now);
		return;
	}
	IssueMove(Member, Target, false, Now);
}

void AConvoy::IssueMove(FConvoyMember& Member, const FVector& Target, const bool bAttackMove, const double Now)
{
	ICommands* Commands = Member.GetCommands();
	if (Commands == nullptr)
	{
		return;
	}
	const FRotator Facing = M_Polyline.GetDirectionAtDistance(Member.RouteDistance).Rotation();
	const ECommandQueueError Error = bAttackMove
		                                 ? Commands->AttackMoveToLocation(Target, true, Facing)
		                                 : Commands->MoveToLocation(Target, true, Facing);
	Member.bHasOrder = Error == ECommandQueueError::NoError;
	Member.LastOrderTarget = Target;
	Member.LastOrderTime = Now;
	if (not Member.bHasOrder)
	{
		UE_LOG(LogConvoy, Verbose, TEXT("CONVOY %d member %d move refused (%d)"), M_ConvoyId, Member.MemberId,
		       static_cast<int32>(Error));
	}
}

void AConvoy::IssueSquadMarch(FConvoyMember& Member, const FVector& Target, const double Now)
{
	ICommands* Commands = Member.GetCommands();
	if (Commands == nullptr or not Member.Squad.IsValid())
	{
		return;
	}
	// A running march only moves its far end (no stop, no turn back); otherwise a fresh march order.
	bool bOrdered = Member.Squad->RedirectMarch(Target);
	if (not bOrdered)
	{
		bOrdered = Commands->MarchToLocation(Target, true) == ECommandQueueError::NoError;
		// A fresh march applies the march speed from scratch; make the convoy pace stick again.
		Member.AppliedMarchSpeed = 0.f;
		ApplyWantedSpeed(Member);
	}
	Member.bHasOrder = bOrdered;
	Member.LastOrderTarget = Target;
	Member.LastOrderTime = Now;
}

void AConvoy::UpdatePathState(FConvoyMember& Member) const
{
	const APawn* Pawn = Member.Tank.IsValid() ? Cast<APawn>(Member.Tank.Get()) : nullptr;
	if (Member.Squad.IsValid())
	{
		const TArray<ASquadUnit*> Soldiers = Member.Squad->GetSquadUnitsChecked();
		Pawn = Soldiers.IsEmpty() ? nullptr : Soldiers[0];
	}
	const AAIController* Controller = Pawn != nullptr ? Cast<AAIController>(Pawn->GetController()) : nullptr;
	const UPathFollowingComponent* PathFollowing = Controller != nullptr ? Controller->GetPathFollowingComponent() : nullptr;
	Member.bHasPartialPath = PathFollowing != nullptr and PathFollowing->GetPath().IsValid()
		and PathFollowing->GetPath()->IsPartial();
}

void AConvoy::UpdateStuck(const double Now)
{
	using namespace ConvoyColumnConstants;
	const FConvoyRobustnessSettings& Robustness = M_Definition->Robustness;
	for (FConvoyMember& Member : M_Members)
	{
		const bool bShouldMove = Member.GetIsAlive() and Member.WantedSpeed > MinWantedSpeedToCheckStuck
			and (Member.State == EConvoyMemberState::Station or Member.State == EConvoyMemberState::Returning)
			and (M_State != EConvoyState::UnderAttack
				or (M_Definition->Speed.bPaceWithEscorts and Member.State == EConvoyMemberState::Returning))
			and not GetIsMemberHeldInPlace(Member);
		if (not bShouldMove)
		{
			Member.StuckWindowStart = -1.0;
			continue;
		}
		if (Member.StuckWindowStart < 0.0)
		{
			Member.StuckWindowStart = Now;
			Member.StuckWindowLocation = Member.Location;
			continue;
		}
		const float Progress = FVector::Dist2D(Member.Location, Member.StuckWindowLocation);
		if (Member.bIsStuck and Progress >= Robustness.StuckProgressCm)
		{
			Member.bIsStuck = false;
			Member.StuckAttempts = 0;
			Member.StuckSince = -1.0;
			Broadcast(EConvoyEventType::Unstuck, &Member, FString::Printf(TEXT("progress=%.0f"), Progress));
		}
		if (Now - Member.StuckWindowStart < Robustness.StuckSeconds)
		{
			continue;
		}
		if (Progress < Robustness.StuckProgressCm)
		{
			HandleStuckMember(Member, Now);
		}
		Member.StuckWindowStart = Now;
		Member.StuckWindowLocation = Member.Location;
	}
}

void AConvoy::HandleStuckMember(FConvoyMember& Member, const double Now)
{
	const FConvoyRobustnessSettings& Robustness = M_Definition->Robustness;
	if (not Member.bIsStuck)
	{
		Member.bIsStuck = true;
		Member.StuckSince = Now;
		Broadcast(EConvoyEventType::Stuck, &Member,
		          FString::Printf(TEXT("partial=%d remaining_cm=%.0f"), Member.bHasPartialPath ? 1 : 0,
		                          M_Polyline.GetLength() - Member.RouteDistance));
	}
	// Re-path to a point nudged sideways, alternating sides and growing; never a teleport.
	Member.StuckAttempts = FMath::Min(Member.StuckAttempts + 1, ConvoyColumnConstants::MaxStuckNudges);
	const float Side = Member.StuckAttempts % 2 == 0 ? 1.f : -1.f;
	const float Along = FMath::Min(Member.RouteDistance + M_Definition->Speed.LookAheadDistance * 0.5f,
	                               M_Polyline.GetLength());
	FVector Target = M_Polyline.GetOffsetPoint(
		Along, Member.SlotLateralOffset + Side * Robustness.StuckNudgeDistance * Member.StuckAttempts);
	UConvoyRouteLibrary::ProjectToVehicleNavmesh(GetWorld(), Target, Target);
	Broadcast(EConvoyEventType::Repath, &Member, FString::Printf(TEXT("attempt=%d"), Member.StuckAttempts), Target);
	IssueMove(Member, Target, false, Now);
}

void AConvoy::UpdateBranchMinimapIcon(const double Now)
{
	if (not M_Params.bShowOnMinimap or not M_BehaviourPlan.Branch.bEnabled
		or not M_Definition->GetUsesBonusMinimap())
	{
		return;
	}
	AActor* Front = nullptr;
	float FrontDistance = -TNumericLimits<float>::Max();
	for (const FConvoyMember& Member : M_Members)
	{
		if (Member.GetIsColumnTruck() and Member.CargoType == M_BehaviourPlan.Branch.CargoType)
		{
			// Keep the full branch visible until the first truck turns, also between separated groups.
			FrontDistance = FMath::Max(FrontDistance, 0.f);
		}
		if (Member.GetIsOnBranch() and Member.GetIsAlive() and (Front == nullptr or Member.Branch.BranchDistance > FrontDistance))
		{
			FrontDistance = Member.Branch.BranchDistance;
			Front = Member.Actor.Get();
		}
	}
	if (FrontDistance < 0.f)
	{
		URTSMiniMapRouteHighlightSubsystem::RemoveConvoyHighlight(GetWorld(), M_ConvoyId, EConvoyHighlightLeg::Branch);
	}
	else if (URTSMiniMapRouteHighlightSubsystem* const Highlights =
		         UWorld::GetSubsystem<URTSMiniMapRouteHighlightSubsystem>(GetWorld()))
	{
		Highlights->UpdateConvoyFront(M_ConvoyId, FrontDistance, EConvoyHighlightLeg::Branch);
	}
	if (Now < M_NextBranchIconAttemptTime
		or (Front != nullptr and Front == M_BranchIconActor.Get() and M_BranchIconId != NAME_None))
	{
		return;
	}
	RemoveBranchMinimapIcon();
	if (Front == nullptr)
	{
		return;
	}
	M_BranchIconId = URTSBlueprintFunctionLibrary::BP_AddCustomMiniMapIconAttachedToActor(
		this, FName(*FString::Printf(TEXT("ConvoyBranch_%d"), M_ConvoyId)), M_Definition->MinimapIcon,
		Front->GetActorLocation(), Front, FRotator::ZeroRotator, false, FMinimapIconTextPayload());
	if (M_BranchIconId == NAME_None)
	{
		M_NextBranchIconAttemptTime = Now + ConvoyColumnConstants::IconRetrySeconds;
		return;
	}
	M_BranchIconActor = Front;
}

void AConvoy::UpdateMinimapIcon()
{
	if (not M_Params.bShowOnMinimap)
	{
		return;
	}
	// The mark follows the front truck; it moves to the next one when that truck dies.
	AActor* Front = nullptr;
	float FrontDistance = -TNumericLimits<float>::Max();
	for (const FConvoyMember& Member : M_Members)
	{
		if (Member.GetIsColumnTruck() and Member.RouteDistance > FrontDistance)
		{
			FrontDistance = Member.RouteDistance;
			Front = Member.Actor.Get();
		}
	}
	if (Front == nullptr)
	{
		// Detached ammo trucks have no column icon and drive a different road.
		URTSMiniMapRouteHighlightSubsystem::RemoveConvoyHighlight(GetWorld(), M_ConvoyId, EConvoyHighlightLeg::Main);
		return;
	}
	// The same truck can carry the icon for the entire drive. Advance the line even without an icon change.
	URTSMiniMapRouteHighlightSubsystem* const Highlights =
		UWorld::GetSubsystem<URTSMiniMapRouteHighlightSubsystem>(GetWorld());
	if (IsValid(Highlights))
	{
		Highlights->UpdateConvoyFront(M_ConvoyId, FrontDistance);
	}
	if (Front == M_IconActor.Get() and M_ConvoyIconId != NAME_None)
	{
		return;
	}
	const double Now = GetNow();
	if (Now < M_NextIconAttemptTime)
	{
		return;
	}
	if (M_ConvoyIconId != NAME_None)
	{
		URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, M_ConvoyIconId);
		M_ConvoyIconId = NAME_None;
	}
	// No name label: the minimap writes it centred on the icon, where it hides the truck roundel.
	FMinimapIconTextPayload Text;
	Text.bAlsoWriteText = false;
	M_ConvoyIconId = URTSBlueprintFunctionLibrary::BP_AddCustomMiniMapIconAttachedToActor(
		this, FName(*FString::Printf(TEXT("Convoy_%d"), M_ConvoyId)), M_Definition->MinimapIcon,
		Front->GetActorLocation(), Front, FRotator::ZeroRotator, false, Text);
	M_IconActor = Front;
	if (M_ConvoyIconId == NAME_None)
	{
		// Only latch on success: a failed add (no FOW manager yet, icon type without a texture) is retried.
		M_NextIconAttemptTime = Now + ConvoyColumnConstants::IconRetrySeconds;
	}
}

void AConvoy::CheckForExit()
{
	const FVector RouteEnd = M_Polyline.GetPointAtDistance(M_Polyline.GetLength());
	const double Now = GetNow();
	// Anchor the formation to the first participating slot, even if a stuck lead truck was left behind.
	float FrontSlotOffset = -TNumericLimits<float>::Max();
	float SlowestSlotReference = TNumericLimits<float>::Max();
	int32 HoldingTrucks = 0;
	for (const FConvoyMember& Member : M_Members)
	{
		if (not GetIsTruckHoldingColumn(Member, Now))
		{
			continue;
		}
		++HoldingTrucks;
		FrontSlotOffset = FMath::Max(FrontSlotOffset, Member.SlotAlongOffset);
		// A truck already inside the exit ring qualifies regardless of its projection on a bend.
		if (FVector::Dist2D(Member.Location, RouteEnd) <= M_Definition->Speed.ExitRadius)
		{
			continue;
		}
		// Use the same slowest-slot reference as UpdateColumnReference. Long columns cannot park in one ring.
		SlowestSlotReference = FMath::Min(SlowestSlotReference, Member.RouteDistance - Member.SlotAlongOffset);
	}
	const float ExitThreshold = M_Polyline.GetLength() - M_Definition->Speed.ExitRadius;
	if (HoldingTrucks == 0 or SlowestSlotReference + FrontSlotOffset < ExitThreshold)
	{
		return;
	}
	if (M_BehaviourRuntime.ExitReachedTime < 0.0)
	{
		M_BehaviourRuntime.ExitReachedTime = Now;
		Broadcast(EConvoyEventType::ReachedExit, nullptr, FString::Printf(TEXT("trucks=%d branch_trucks=%d"),
		                                                                  HoldingTrucks, GetActiveBranchTruckCount()),
		          RouteEnd);
	}
	// The convoy is done only when its branch part is done too; the column stands at the exit meanwhile.
	const bool bWaitForBranch = GetActiveBranchTruckCount() > 0
		and Now - M_BehaviourRuntime.ExitReachedTime < M_BehaviourPlan.Branch.MaxWaitAtExitSeconds;
	if (bWaitForBranch)
	{
		return;
	}
	MarkAliveTrucksEscaped();
	FinishConvoy(EConvoyOutcome::Escaped, true);
}

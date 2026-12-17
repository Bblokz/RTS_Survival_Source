// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSFireMeasureFormation.h"

#if RTS_WITH_MAP_TESTS

#include "AIController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFireMeasureFormation, Log, All);

namespace RTSFireMeasureFormationPrivate
{
	const FName SquadUnitsPropertyName(TEXT("M_TSquadUnits"));
	// A soldier whose movement ticks at a longer interval than this is throttled by the optimizer.
	constexpr float ThrottledTickIntervalSeconds = 0.15f;
	constexpr float MovingSpeedCmPerSecond = 10.f;
	// The centre of a squad that moves slower than this keeps the direction it had.
	constexpr float DirectionSpeedCmPerSecond = 30.f;
	// The end of the first soldier's path has to move this far to count as a new order.
	constexpr float RedirectDistanceCm = 100.f;
	// A goal closer to the centre than this gives no direction.
	constexpr float MinGoalDistanceCm = 50.f;
	constexpr float ErrorBinWidthCm = 1.f;

	/**
	 * @param PlaceInSquad Place of the soldier among the valid soldiers of its squad's list.
	 * @return The offset ASquadController::GeneratePaths_Assign gives the path points of that soldier, before its
	 * random scale of 0.8 to 1.2; the first soldier walks the squad's path itself.
	 */
	FVector2D GetGameTableOffset(const int32 PlaceInSquad)
	{
		constexpr float Distance = DeveloperSettings::GamePlay::Navigation::SqPathFinding_OffsetDistance;
		static const FVector2D Table[] = {
			FVector2D(Distance, 0.f), FVector2D(-Distance, 0.f), FVector2D(0.f, Distance),
			FVector2D(0.f, -Distance), FVector2D(Distance, Distance), FVector2D(-Distance, -Distance)
		};
		if (PlaceInSquad <= 0)
		{
			return FVector2D::ZeroVector;
		}
		return Table[PlaceInSquad % static_cast<int32>(UE_ARRAY_COUNT(Table))];
	}

	const UPathFollowingComponent* GetPathFollower(const APawn& Pawn)
	{
		const AAIController* AIController = Cast<AAIController>(Pawn.GetController());
		return IsValid(AIController) ? AIController->GetPathFollowingComponent() : nullptr;
	}

	/** @return Whether the pawn follows a path now; the end of that path when it does. */
	bool GetPathEnd(const APawn& Pawn, FVector2D& OutPathEnd)
	{
		const UPathFollowingComponent* Follower = GetPathFollower(Pawn);
		if (not IsValid(Follower) || Follower->GetStatus() != EPathFollowingStatus::Moving)
		{
			return false;
		}
		const FNavPathSharedPtr Path = Follower->GetPath();
		if (not Path.IsValid() || Path->GetPathPoints().Num() == 0)
		{
			return false;
		}
		const FVector PathEnd = Path->GetPathPoints().Last().Location;
		OutPathEnd = FVector2D(PathEnd.X, PathEnd.Y);
		return true;
	}

	bool GetIsOnTheGround(const ASquadUnit* Soldier)
	{
		if (not IsValid(Soldier) || Soldier->IsHidden() || Soldier->GetAttachParentActor() != nullptr)
		{
			return false;
		}
		// A soldier without a controller is dead or being carried off.
		if (not IsValid(Soldier->GetController()) || Soldier->GetIsSquadInsideCargo())
		{
			return false;
		}
		const UHealthComponent* Health = Soldier->GetHealthComponent();
		return not IsValid(Health) || Health->GetCurrentHealth() > 0.f;
	}

	float GetYawDegrees(const FVector2D& Direction)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X)));
	}

	/**
	 * @param Soldier The soldier.
	 * @param OutPathEnd The end of the path the soldier follows.
	 * @return Whether the soldier follows a path of a move its squad was ordered to make: not a step into cover,
	 * closer to a target or out of the way of another unit.
	 */
	bool GetIsOnOrderedMove(const ASquadUnit& Soldier, FVector2D& OutPathEnd)
	{
		const EAbilityID Command = Soldier.GetActiveCommand();
		const bool bIsMoveOrder = Command == EAbilityID::IdMove || Command == EAbilityID::IdPatrol
			|| Command == EAbilityID::IdMarch || Command == EAbilityID::IdRetreat;
		return bIsMoveOrder && not Soldier.GetHasCoverAssignment() && GetPathEnd(Soldier, OutPathEnd);
	}

	double Share(const double Part, const double Whole)
	{
		return Whole > 0.0 ? 100.0 * Part / Whole : 0.0;
	}
}

namespace RTSFireMeasure
{
	FFormationStats::FFormationStats()
	{
		for (RTSPathAdherence::FHistogram& Histogram : ErrorCm)
		{
			Histogram = RTSPathAdherence::FHistogram(RTSFireMeasureFormationPrivate::ErrorBinWidthCm);
		}
	}

	FFormationMeasure::FFormationMeasure()
	{
		M_SquadUnitsProperty = FindFProperty<FArrayProperty>(ASquadController::StaticClass(),
		                                                     RTSFireMeasureFormationPrivate::SquadUnitsPropertyName);
		UE_LOG(LogRTSFireMeasureFormation, Display, TEXT("RTS_FIRE_MEASURE NOTE formation squad_list_readable=%d"),
		       M_SquadUnitsProperty != nullptr ? 1 : 0);
	}

	void FFormationMeasure::ScanSquads(UWorld& World)
	{
		for (TActorIterator<ASquadController> SquadIterator(&World); SquadIterator; ++SquadIterator)
		{
			ASquadController* Squad = *SquadIterator;
			if (not IsValid(Squad) || M_KnownSquads.Contains(FObjectKey(Squad)))
			{
				continue;
			}
			M_KnownSquads.Add(FObjectKey(Squad));
			FFormationSquad& Entry = M_Squads.AddDefaulted_GetRef();
			Entry.Squad = Squad;
			Entry.bIsTeamWeapon = Squad->IsA<ATeamWeaponController>();
			++M_Stats[Entry.bIsTeamWeapon ? 1 : 0].SquadsSeen;
		}
	}

	void FFormationMeasure::Sample(const double NowSeconds, const float DeltaSeconds)
	{
		for (FFormationSquad& Squad : M_Squads)
		{
			SampleSquad(Squad, NowSeconds, DeltaSeconds);
		}
	}

	double FFormationMeasure::GetMeasuredSoldierSeconds() const
	{
		return M_Stats[0].MeasuredSoldierSeconds + M_Stats[1].MeasuredSoldierSeconds;
	}

	bool FFormationMeasure::ReadSquad(const ASquadController& Squad, FSquadSample& OutSample) const
	{
		using namespace RTSFireMeasureFormationPrivate;
		if (M_SquadUnitsProperty == nullptr || not Squad.GetIsSquadFullyLoaded())
		{
			return false;
		}
		const FObjectPropertyBase* const SoldierProperty = CastField<FObjectPropertyBase>(M_SquadUnitsProperty->Inner);
		if (SoldierProperty == nullptr)
		{
			return false;
		}
		FScriptArrayHelper SquadUnits(M_SquadUnitsProperty, M_SquadUnitsProperty->ContainerPtrToValuePtr<void>(&Squad));
		FVector2D LocationSum = FVector2D::ZeroVector;
		for (int32 SoldierIndex = 0; SoldierIndex < SquadUnits.Num(); ++SoldierIndex)
		{
			ASquadUnit* Soldier = Cast<ASquadUnit>(
				SoldierProperty->GetObjectPropertyValue(SquadUnits.GetRawPtr(SoldierIndex)));
			if (not GetIsOnTheGround(Soldier))
			{
				continue;
			}
			const FVector Location = Soldier->GetActorLocation();
			const FVector2D Location2D(Location.X, Location.Y);
			FVector2D PathEnd = FVector2D::ZeroVector;
			const bool bIsOnOrderedMove = GetIsOnOrderedMove(*Soldier, PathEnd);
			if (bIsOnOrderedMove && OutSample.Soldiers.Num() == 0)
			{
				OutSample.bHasGoal = true;
				OutSample.Goal = PathEnd;
			}
			OutSample.NumOnOrderedMove += bIsOnOrderedMove ? 1 : 0;
			OutSample.Soldiers.Add(Soldier);
			OutSample.Locations.Add(Location2D);
			LocationSum += Location2D;
		}
		if (OutSample.Soldiers.Num() == 0)
		{
			return false;
		}
		OutSample.Centre = LocationSum / static_cast<double>(OutSample.Soldiers.Num());
		return true;
	}

	void FFormationMeasure::SampleSquad(FFormationSquad& Squad, const double NowSeconds, const float DeltaSeconds)
	{
		using namespace RTSFireMeasureFormationPrivate;
		const ASquadController* SquadActor = Squad.Squad.Get();
		FSquadSample Sample;
		if (SquadActor == nullptr || not ReadSquad(*SquadActor, Sample))
		{
			Squad.bHasLastCentre = false;
			Squad.bWasOnTheMove = false;
			return;
		}
		const bool bMembersChanged = UpdateMembers(Squad, Sample);
		UpdateMoveDirection(Squad, Sample, DeltaSeconds, bMembersChanged);
		const bool bIsOnTheMove = Sample.NumOnOrderedMove > 0;
		const bool bIsRedirected = bIsOnTheMove && Squad.bWasOnTheMove && Sample.bHasGoal && Squad.bHasLastGoal
			&& FVector2D::Distance(Sample.Goal, Squad.LastGoal) > RedirectDistanceCm;
		FFormationStats& Stats = M_Stats[Squad.bIsTeamWeapon ? 1 : 0];
		if (bIsOnTheMove && not Squad.bWasOnTheMove)
		{
			Stats.SquadsMeasured += Squad.bHasOffsets ? 0 : 1;
			CaptureOffsets(Squad, Sample, EOffsetCause::MoveStart, Squad.MoveYawDegrees);
		}
		else if (bIsRedirected)
		{
			CaptureOffsets(Squad, Sample, EOffsetCause::Redirect, Squad.MoveYawDegrees);
		}
		else if (bMembersChanged && Squad.bHasOffsets)
		{
			// Nobody gave a new order: the offsets are taken in the direction the squad moves in.
			CaptureOffsets(Squad, Sample, EOffsetCause::Membership, Squad.MoveYawDegrees);
		}
		Squad.bWasOnTheMove = bIsOnTheMove;
		if (Sample.bHasGoal)
		{
			Squad.bHasLastGoal = true;
			Squad.LastGoal = Sample.Goal;
		}
		if (bIsOnTheMove)
		{
			Squad.LastOnTheMoveSeconds = NowSeconds;
		}
		if (not Squad.bHasOffsets)
		{
			return;
		}
		Stats.SquadSeconds += DeltaSeconds;
		bool bAnySoldierMoves = false;
		for (const ASquadUnit* Soldier : Sample.Soldiers)
		{
			bAnySoldierMoves = bAnySoldierMoves || Soldier->GetVelocity().SizeSquared2D() > FMath::Square(MovingSpeedCmPerSecond);
		}
		Stats.SquadMovingSeconds += bAnySoldierMoves ? DeltaSeconds : 0.f;
		const bool bIsSquadArriving = bIsOnTheMove || NowSeconds - Squad.LastOnTheMoveSeconds <= ArrivingHoldSeconds;
		for (int32 SoldierIndex = 0; SoldierIndex < Sample.Soldiers.Num(); ++SoldierIndex)
		{
			SampleSoldier(Squad, Sample, SoldierIndex, bIsSquadArriving, DeltaSeconds);
		}
	}

	bool FFormationMeasure::UpdateMembers(FFormationSquad& Squad, const FSquadSample& Sample) const
	{
		bool bIsSame = Squad.Soldiers.Num() == Sample.Soldiers.Num();
		for (int32 SoldierIndex = 0; bIsSame && SoldierIndex < Sample.Soldiers.Num(); ++SoldierIndex)
		{
			bIsSame = Squad.Soldiers[SoldierIndex].Soldier.Get() == Sample.Soldiers[SoldierIndex];
		}
		if (bIsSame)
		{
			return false;
		}
		Squad.Soldiers.Reset();
		for (ASquadUnit* Soldier : Sample.Soldiers)
		{
			Squad.Soldiers.AddDefaulted_GetRef().Soldier = Soldier;
		}
		return true;
	}

	void FFormationMeasure::CaptureOffsets(FFormationSquad& Squad, const FSquadSample& Sample, const EOffsetCause Cause,
	                                       const float FallbackYawDegrees)
	{
		using namespace RTSFireMeasureFormationPrivate;
		FFormationStats& Stats = M_Stats[Squad.bIsTeamWeapon ? 1 : 0];
		for (int32 SoldierIndex = 0; SoldierIndex < Squad.Soldiers.Num(); ++SoldierIndex)
		{
			Squad.Soldiers[SoldierIndex].OffsetFromCentre = Sample.Locations[SoldierIndex] - Sample.Centre;
			Squad.Soldiers[SoldierIndex].OffsetFromFirst = Sample.Locations[SoldierIndex] - Sample.Locations[0];
		}
		// The offsets are taken in the direction of the order when it is known, so they turn with the squad from
		// its first step on.
		const FVector2D ToGoal = Sample.Goal - Sample.Centre;
		const bool bHasGoalDirection = Cause != EOffsetCause::Membership && Sample.bHasGoal
			&& ToGoal.SizeSquared() > FMath::Square(MinGoalDistanceCm);
		Squad.OffsetYawDegrees = bHasGoalDirection ? GetYawDegrees(ToGoal) : FallbackYawDegrees;
		Squad.MoveYawDegrees = Squad.OffsetYawDegrees;
		Squad.bHasOffsets = true;
		++Stats.OffsetCaptures[static_cast<int32>(Cause)];
		Stats.OffsetsAssigned += Squad.Soldiers.Num();
	}

	void FFormationMeasure::UpdateMoveDirection(FFormationSquad& Squad, const FSquadSample& Sample,
	                                            const float DeltaSeconds, const bool bMembersChanged) const
	{
		using namespace RTSFireMeasureFormationPrivate;
		// A soldier that joins or falls moves the centre without anyone walking.
		if (Squad.bHasLastCentre && not bMembersChanged && DeltaSeconds > 0.f)
		{
			const FVector2D Step = Sample.Centre - Squad.LastCentre;
			if (Step.Size() / DeltaSeconds > DirectionSpeedCmPerSecond)
			{
				Squad.MoveYawDegrees = GetYawDegrees(Step);
			}
		}
		Squad.LastCentre = Sample.Centre;
		Squad.bHasLastCentre = true;
	}

	void FFormationMeasure::SampleSoldier(FFormationSquad& Squad, const FSquadSample& Sample, const int32 SoldierIndex,
	                                      const bool bIsSquadArriving, const float DeltaSeconds)
	{
		using namespace RTSFireMeasureFormationPrivate;
		FFormationStats& Stats = M_Stats[Squad.bIsTeamWeapon ? 1 : 0];
		FFormationSoldier& Member = Squad.Soldiers[SoldierIndex];
		const ASquadUnit& Soldier = *Sample.Soldiers[SoldierIndex];
		Stats.AllSoldierSeconds += DeltaSeconds;
		const UCharacterMovementComponent* Movement = Soldier.GetCharacterMovement();
		if (IsValid(Movement) && Movement->GetComponentTickInterval() > ThrottledTickIntervalSeconds)
		{
			// Its location comes in steps: comparing it would measure the optimizer, not the formation.
			Stats.ThrottledSoldierSeconds += DeltaSeconds;
			Member.bWasMoving = false;
			return;
		}
		const FVector2D& Location = Sample.Locations[SoldierIndex];
		const float TurnDegrees = Squad.MoveYawDegrees - Squad.OffsetYawDegrees;
		FVector2D Places[NumFormationReferences];
		Places[static_cast<int32>(EFormationReference::CentreRotated)] =
			Sample.Centre + Member.OffsetFromCentre.GetRotated(TurnDegrees);
		Places[static_cast<int32>(EFormationReference::CentreFixed)] = Sample.Centre + Member.OffsetFromCentre;
		Places[static_cast<int32>(EFormationReference::FirstSoldier)] = Sample.Locations[0] + Member.OffsetFromFirst;
		Places[static_cast<int32>(EFormationReference::FirstSoldierGameTable)] =
			Sample.Locations[0] + GetGameTableOffset(SoldierIndex);

		const ESoldierActivity Activity = GetActivity(Soldier, bIsSquadArriving);
		const int32 ActivityIndex = static_cast<int32>(Activity);
		const bool bIsMoving = Soldier.GetVelocity().SizeSquared2D() > FMath::Square(MovingSpeedCmPerSecond);
		Stats.MeasuredSoldierSeconds += DeltaSeconds;
		Stats.ActivitySeconds[ActivityIndex] += DeltaSeconds;
		Stats.MovingSoldierSeconds += bIsMoving ? DeltaSeconds : 0.f;
		Stats.OnTheMoveSoldierSeconds += bIsSquadArriving ? DeltaSeconds : 0.f;
		for (int32 ReferenceIndex = 0; ReferenceIndex < NumFormationReferences; ++ReferenceIndex)
		{
			const float ErrorCm = static_cast<float>(FVector2D::Distance(Location, Places[ReferenceIndex]));
			// The distances are those of squads on the move: a squad that stands would fill them with its rest.
			for (int32 LimitIndex = 0; bIsSquadArriving && LimitIndex < NumFormationLimits; ++LimitIndex)
			{
				Stats.WithinSeconds[ReferenceIndex][LimitIndex] += ErrorCm <= FormationLimitsCm[LimitIndex] ? DeltaSeconds : 0.f;
			}
			if (bIsSquadArriving)
			{
				Stats.ErrorCm[ReferenceIndex].Add(ErrorCm, DeltaSeconds);
			}
			const bool bIsInFormation = ErrorCm <= FormationLimitsCm[InFormationLimitIndex];
			if (bIsInFormation)
			{
				Stats.InFormationActivitySeconds[ReferenceIndex][ActivityIndex] += DeltaSeconds;
				continue;
			}
			Stats.MovingOutOfFormationSeconds[ReferenceIndex] += bIsMoving ? DeltaSeconds : 0.f;
			Stats.RestsOutOfFormation[ReferenceIndex] += (Member.bWasMoving && not bIsMoving) ? 1 : 0;
		}
		Member.bWasMoving = bIsMoving;
	}

	ESoldierActivity FFormationMeasure::GetActivity(const ASquadUnit& Soldier, const bool bIsSquadArriving) const
	{
		using namespace RTSFireMeasureFormationPrivate;
		if (Soldier.GetHasCoverAssignment())
		{
			return ESoldierActivity::Cover;
		}
		if (Soldier.GetIsUnitInCombat())
		{
			return ESoldierActivity::Combat;
		}
		if (not bIsSquadArriving)
		{
			return ESoldierActivity::Standing;
		}
		FVector2D PathEnd = FVector2D::ZeroVector;
		if (not GetPathEnd(Soldier, PathEnd))
		{
			return ESoldierActivity::Arriving;
		}
		const FVector Location = Soldier.GetActorLocation();
		const bool bIsNearPathEnd = FVector2D::Distance(FVector2D(Location.X, Location.Y), PathEnd) <= ArrivingDistanceCm;
		return bIsNearPathEnd ? ESoldierActivity::Arriving : ESoldierActivity::Marching;
	}

	void FFormationMeasure::LogStats(const bool bIsFinal, const double ElapsedSeconds) const
	{
		LogGroup(TEXT("infantry_squad"), M_Stats[0], bIsFinal, ElapsedSeconds);
		LogGroup(TEXT("team_weapon_crew"), M_Stats[1], bIsFinal, ElapsedSeconds);
	}

	void FFormationMeasure::LogGroup(const TCHAR* GroupName, const FFormationStats& Stats, const bool bIsFinal,
	                                 const double ElapsedSeconds) const
	{
		using namespace RTSFireMeasureFormationPrivate;
		static const TCHAR* const ReferenceNames[NumFormationReferences] = {
			TEXT("centre_plus_start_offset_rotated"), TEXT("centre_plus_start_offset"),
			TEXT("first_soldier_plus_start_offset"), TEXT("first_soldier_plus_game_table_offset")
		};
		const double Measured = Stats.MeasuredSoldierSeconds;
		const double OnTheMove = Stats.OnTheMoveSoldierSeconds;
		const double PerElapsed = ElapsedSeconds > 0.0 ? 1.0 / ElapsedSeconds : 0.0;
		const int64 Captures = Stats.OffsetCaptures[0] + Stats.OffsetCaptures[1] + Stats.OffsetCaptures[2];
		UE_LOG(LogRTSFireMeasureFormation, Display,
		       TEXT("RTS_FIRE_MEASURE FORMATION group=%s final=%d seconds=%.1f squads_seen=%d squads_measured=%d")
		       TEXT(" squad_seconds=%.1f squad_moving_seconds=%.1f soldier_seconds=%.1f throttled_skipped_pct=%.1f")
		       TEXT(" measured_soldier_seconds=%.1f on_the_move_soldier_seconds=%.1f moving_soldier_seconds=%.1f")
		       TEXT(" activity_pct:marching=%.1f arriving=%.1f combat=%.1f cover=%.1f standing=%.1f")
		       TEXT(" offset_captures=%lld of_which:move_start=%lld redirect=%lld membership=%lld")
		       TEXT(" captures_per_squad_minute=%.2f offsets_assigned=%lld"),
		       GroupName, bIsFinal ? 1 : 0, ElapsedSeconds, Stats.SquadsSeen, Stats.SquadsMeasured, Stats.SquadSeconds,
		       Stats.SquadMovingSeconds, Stats.AllSoldierSeconds,
		       Share(Stats.ThrottledSoldierSeconds, Stats.AllSoldierSeconds), Measured, OnTheMove,
		       Stats.MovingSoldierSeconds,
		       Share(Stats.ActivitySeconds[0], Measured), Share(Stats.ActivitySeconds[1], Measured),
		       Share(Stats.ActivitySeconds[2], Measured), Share(Stats.ActivitySeconds[3], Measured),
		       Share(Stats.ActivitySeconds[4], Measured), Captures, Stats.OffsetCaptures[0], Stats.OffsetCaptures[1],
		       Stats.OffsetCaptures[2], Stats.SquadSeconds > 0.0 ? 60.0 * static_cast<double>(Captures) / Stats.SquadSeconds : 0.0,
		       Stats.OffsetsAssigned);

		const double IndividualBytes = MovingEntityBytesPerSecond * Stats.MovingSoldierSeconds;
		for (int32 ReferenceIndex = 0; ReferenceIndex < NumFormationReferences; ++ReferenceIndex)
		{
			const RTSPathAdherence::FHistogram& Error = Stats.ErrorCm[ReferenceIndex];
			const double* InFormation = Stats.InFormationActivitySeconds[ReferenceIndex];
			// The game's own table needs no message when the offsets change.
			const bool bSendsOffsets = ReferenceIndex != static_cast<int32>(EFormationReference::FirstSoldierGameTable);
			const double SquadStreamBytes = MovingEntityBytesPerSecond * Stats.SquadMovingSeconds;
			const double SoldierStreamBytes = MovingEntityBytesPerSecond * Stats.MovingOutOfFormationSeconds[ReferenceIndex]
				+ static_cast<double>(SingleKeyframeBytes * Stats.RestsOutOfFormation[ReferenceIndex]);
			const double OffsetBytes = bSendsOffsets ? static_cast<double>(OffsetReassignmentBytes * Stats.OffsetsAssigned) : 0.0;
			const double FormationBytes = SquadStreamBytes + SoldierStreamBytes + OffsetBytes;
			UE_LOG(LogRTSFireMeasureFormation, Display,
			       TEXT("RTS_FIRE_MEASURE FORMATION_REF group=%s reference=%s final=%d seconds=%.1f")
			       TEXT(" on_the_move:error_cm_p50=%.0f p95=%.0f max=%.0f within_25cm_pct=%.1f within_50cm_pct=%.1f within_100cm_pct=%.1f")
			       TEXT(" in_formation_pct_of_activity:marching=%.1f arriving=%.1f combat=%.1f cover=%.1f standing=%.1f")
			       TEXT(" moving_out_of_formation_soldier_seconds=%.1f rests_out_of_formation=%lld")
			       TEXT(" formation_bytes_per_s=%.1f of_which:squad_streams=%.1f soldier_streams=%.1f offsets=%.1f")
			       TEXT(" every_soldier_alone_bytes_per_s=%.1f formation_pct_of_alone=%.1f")
			       TEXT(" assumptions=one_stream_of_%d_bytes_per_s_per_moving_squad_or_soldier,")
			       TEXT("a_soldier_has_its_own_stream_while_it_moves_further_than_%.0f_cm_from_its_place,")
			       TEXT("one_keyframe_of_%d_bytes_when_it_stops_there,%d_bytes_per_soldier_offset"),
			       GroupName, ReferenceNames[ReferenceIndex], bIsFinal ? 1 : 0, ElapsedSeconds,
			       Error.GetPercentile(0.5f), Error.GetPercentile(0.95f), Error.GetMax(),
			       Share(Stats.WithinSeconds[ReferenceIndex][0], OnTheMove),
			       Share(Stats.WithinSeconds[ReferenceIndex][1], OnTheMove),
			       Share(Stats.WithinSeconds[ReferenceIndex][2], OnTheMove),
			       Share(InFormation[0], Stats.ActivitySeconds[0]), Share(InFormation[1], Stats.ActivitySeconds[1]),
			       Share(InFormation[2], Stats.ActivitySeconds[2]), Share(InFormation[3], Stats.ActivitySeconds[3]),
			       Share(InFormation[4], Stats.ActivitySeconds[4]), Stats.MovingOutOfFormationSeconds[ReferenceIndex],
			       Stats.RestsOutOfFormation[ReferenceIndex], FormationBytes * PerElapsed, SquadStreamBytes * PerElapsed,
			       SoldierStreamBytes * PerElapsed, OffsetBytes * PerElapsed, IndividualBytes * PerElapsed,
			       Share(FormationBytes, IndividualBytes), MovingEntityBytesPerSecond,
			       FormationLimitsCm[InFormationLimitIndex], SingleKeyframeBytes, OffsetReassignmentBytes);
		}
	}
}

#endif // RTS_WITH_MAP_TESTS

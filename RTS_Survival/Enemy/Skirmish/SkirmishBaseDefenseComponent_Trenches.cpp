// Trench manning of USkirmishBaseDefenseComponent: squads near a threatened base take free spots of the side's own
// trenches that face the attacker within weapon range, trench guns first, and hold there for the hold period.

#include "SkirmishBaseDefenseComponent.h"

// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "SkirmishEnemyController.h"
#include "SkirmishTrenchSpots.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverCombatScoring.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace SkirmishTrenchDefensePrivate
{
	// A squad walks at most this far to its trench spot; further spots belong to squads on that side of the base.
	constexpr double MaximumWalkToTrench = 9000.0;
	// A squad still on its way in is not judged by the spots its soldiers hold: they reserve them as they arrive.
	constexpr double WalkInGraceSeconds = 40.0;
	// Spots for fewer than this share of the squad send the rest into the open next to the trench: attack-move instead.
	constexpr double MinimumShareOfSquadInSpots = 0.5;
	// A holder keeps its spot while the attacker stays this much beyond its weapon range, so it does not leave
	// and come back every time the attacker steps in and out of range.
	constexpr double KeepRangeSlack = 1.2;

	/** Counts of the spot filters in the order they run: shows in the log where the spots of a run were lost. */
	struct FSkirmishTrenchSpotFilterCounts
	{
		int32 Candidates = 0;
		int32 Own = 0;
		int32 Free = 0;
		int32 Facing = 0;
		int32 InRange = 0;
		// Trench gun operator slots among the own spots, the free ones, and the free ones that face the threat.
		int32 OwnGuns = 0;
		int32 FreeGuns = 0;
		int32 FacingGuns = 0;
	};

	URTSCoverFinderWorldSubsystem* GetCoverSubsystem(const UObject& WorldContext)
	{
		const UWorld* const World = WorldContext.GetWorld();
		return IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	}

	float GetSoldierWeaponRange(const ASquadUnit& Soldier)
	{
		const AInfantryWeaponMaster* const Weapon = Soldier.GetInfantryWeapon();
		return IsValid(Weapon) ? Weapon->GetMaxWeaponRange() : 0.f;
	}

	TArray<ASquadUnit*> GetLivingSoldiers(ASquadController& Squad)
	{
		TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
		Soldiers.RemoveAll([](ASquadUnit* Soldier)
		{
			return not RTSFunctionLibrary::RTSIsValid(Soldier);
		});
		return Soldiers;
	}

	/** @return True for a point of a trench, or of a trench gun, that belongs to the player. */
	bool GetIsOwnTrenchPoint(const URTSCoverFinderWorldSubsystem& CoverSubsystem, const FRTSCoverPoint& Point,
		const int32 Player)
	{
		if (Point.CoverType != ERTSCoverType::TrenchStandUp && not Point.bIsEmplacementOperatorSlot)
		{
			return false;
		}
		if (const ARTSTrenchModification* const Emplacement = Point.Emplacement.Get())
		{
			return Emplacement->GetOwningPlayerOfPosition() == Player;
		}
		const ARTSFieldTrench* const Trench = Cast<ARTSFieldTrench>(CoverSubsystem.ResolveBlockingProvider(Point));
		return IsValid(Trench) && Trench->GetOwningPlayer() == Player;
	}

	/** @return True when the trench lies between the point and the threat: the soldier fires over it at the attacker. */
	bool GetIsFacingThreat(const FRTSCoverPoint& Point, const FVector& ThreatLocation,
		const FRTSCombatCoverSettings& Settings)
	{
		if (FVector::DistSquared2D(Point.Location, ThreatLocation) <= KINDA_SMALL_NUMBER)
		{
			return false;
		}
		return FMath::Abs(FRTSCombatCoverScoring::GetYawToLocationDegrees(Point, ThreatLocation))
			<= Settings.ProtectedHalfAngleDegrees;
	}

	bool GetIsPointFreeForSquad(const URTSCoverFinderWorldSubsystem& CoverSubsystem, const FRTSCoverPoint& Point,
		const ASquadController& Squad, const TSet<int64>& ClaimedPoints)
	{
		if (ClaimedPoints.Contains(Point.PointId))
		{
			return false;
		}
		const ASquadUnit* const Owner = CoverSubsystem.GetCoverReservationOwner(Point.PointId);
		const ARTSTrenchModification* const Emplacement = Point.Emplacement.Get();
		const bool bEmplacementTakenByOther = IsValid(Emplacement) && Emplacement->GetIsManned() && not IsValid(Owner);
		// The squad's own soldiers may keep the points they already hold.
		return not bEmplacementTakenByOther && (not IsValid(Owner) || Owner->GetSquadControllerChecked().Get() == &Squad);
	}

	/**
	 * @return The free spots of the player's own trenches that face the threat within SearchRadius of it, trench guns
	 * nobody mans first, then the nearest to the squad.
	 */
	TArray<FSkirmishTrenchSpot> GatherTrenchSpots(const URTSCoverFinderWorldSubsystem& CoverSubsystem, const ASquadController& Squad,
		const FVector& SquadLocation, const FVector& ThreatLocation, const float SearchRadius, const int32 Player,
		const TSet<int64>& ClaimedPoints, FSkirmishTrenchSpotFilterCounts& OutCounts)
	{
		const FRTSCombatCoverSettings Settings = CoverSubsystem.BuildCombatCoverSettings();
		TArray<FSkirmishTrenchSpot> Spots;
		for (const FRTSCoverPoint& Point : CoverSubsystem.FindCoverPointsInRadius(ThreatLocation, SearchRadius))
		{
			++OutCounts.Candidates;
			if (not GetIsOwnTrenchPoint(CoverSubsystem, Point, Player))
			{
				continue;
			}
			++OutCounts.Own;
			OutCounts.OwnGuns += Point.bIsEmplacementOperatorSlot ? 1 : 0;
			if (not GetIsPointFreeForSquad(CoverSubsystem, Point, Squad, ClaimedPoints))
			{
				continue;
			}
			++OutCounts.Free;
			OutCounts.FreeGuns += Point.bIsEmplacementOperatorSlot ? 1 : 0;
			if (not GetIsFacingThreat(Point, ThreatLocation, Settings))
			{
				continue;
			}
			++OutCounts.Facing;
			OutCounts.FacingGuns += Point.bIsEmplacementOperatorSlot ? 1 : 0;
			if (FVector::DistSquared2D(Point.Location, SquadLocation) > FMath::Square(MaximumWalkToTrench))
			{
				continue;
			}
			FSkirmishTrenchSpot& Spot = Spots.AddDefaulted_GetRef();
			Spot.Point = Point;
			Spot.bIsFreeEmplacement = Point.bIsEmplacementOperatorSlot && Point.Emplacement.IsValid();
		}
		SkirmishTrenchSpots::SortGunsFirst(Spots, SquadLocation);
		return Spots;
	}

	FVector GetSquadLocation(const TArray<ASquadUnit*>& Soldiers)
	{
		FVector Sum = FVector::ZeroVector;
		for (const ASquadUnit* Soldier : Soldiers)
		{
			Sum += Soldier->GetActorLocation();
		}
		return Soldiers.IsEmpty() ? Sum : Sum / static_cast<double>(Soldiers.Num());
	}

	ESquadPlannedPositionType GetPlannedTypeForCover(const ERTSCoverType CoverType)
	{
		if (CoverType == ERTSCoverType::Prone)
		{
			return ESquadPlannedPositionType::ProneCover;
		}
		return CoverType == ERTSCoverType::Crouch
			       ? ESquadPlannedPositionType::CrouchCover
			       : ESquadPlannedPositionType::StandingCover;
	}

	FSquadUnitPlannedDestination MakeTrenchDestination(ASquadUnit& Soldier, const FRTSCoverPoint& Point)
	{
		FSquadUnitPlannedDestination Destination;
		Destination.SquadUnit = &Soldier;
		Destination.Position.Location = Point.Location;
		Destination.Position.Facing = -Point.CoverNormal.GetSafeNormal2D();
		Destination.Position.Type = GetPlannedTypeForCover(Point.CoverType);
		Destination.Position.CoverPoint = Point;
		return Destination;
	}

	/** @return The soldiers' planned destinations, for those SkirmishTrenchSpots gave a spot. */
	TArray<FSquadUnitPlannedDestination> AssignSoldiersToSpots(const TArray<ASquadUnit*>& Soldiers,
		const TArray<FSkirmishTrenchSpot>& Spots, const FVector& ThreatLocation, int32& OutEmplacementSpots,
		int32& OutInRangeSpots)
	{
		TArray<float> SoldierRanges;
		for (const ASquadUnit* Soldier : Soldiers)
		{
			SoldierRanges.Add(GetSoldierWeaponRange(*Soldier));
		}
		const TArray<int32> SpotPerSoldier = SkirmishTrenchSpots::AssignSpotsToSoldiers(Spots, SoldierRanges, ThreatLocation);
		TArray<FSquadUnitPlannedDestination> Destinations;
		for (int32 SoldierIndex = 0; SoldierIndex < Soldiers.Num(); ++SoldierIndex)
		{
			const int32 SpotIndex = SpotPerSoldier[SoldierIndex];
			if (SpotIndex == INDEX_NONE)
			{
				continue;
			}
			++OutInRangeSpots;
			OutEmplacementSpots += Spots[SpotIndex].bIsFreeEmplacement ? 1 : 0;
			Destinations.Add(MakeTrenchDestination(*Soldiers[SoldierIndex], Spots[SpotIndex].Point));
		}
		return Destinations;
	}

	/** @return True when the soldier holds, or walks to, an own trench spot that faces the threat within his range. */
	bool GetSoldierHoldsTrenchAgainst(const ASquadUnit& Soldier, const URTSCoverFinderWorldSubsystem& CoverSubsystem,
		const FRTSCombatCoverSettings& Settings, const FVector& ThreatLocation, const int32 Player)
	{
		const FSquadUnitCoverRuntimeState& Cover = Soldier.GetCoverRuntimeState();
		if (not Cover.GetHasAssignment() || not GetIsOwnTrenchPoint(CoverSubsystem, Cover.AssignedCoverPoint, Player))
		{
			return false;
		}
		// Kept while he can still aim at the attacker from there, a wider arc than the one spots are picked in, so a
		// holder does not leave when the attacker steps a little to the side.
		const double KeepRange = GetSoldierWeaponRange(Soldier) * KeepRangeSlack;
		return FRTSCombatCoverScoring::GetCanAimAt(Cover.AssignedCoverPoint, ThreatLocation, Settings)
			&& FVector::DistSquared2D(Cover.AssignedCoverPoint.GetHoldLocation(), ThreatLocation) <= FMath::Square(KeepRange);
	}

	/** @return For the leave log: per soldier whether he has a point, whether it is own trench, its yaw and distance. */
	FString DescribeSoldiersInTrench(ASquadController& Squad, const URTSCoverFinderWorldSubsystem& CoverSubsystem,
		const FVector& ThreatLocation, const int32 Player)
	{
		FString Description;
		for (const ASquadUnit* Soldier : GetLivingSoldiers(Squad))
		{
			const FSquadUnitCoverRuntimeState& Cover = Soldier->GetCoverRuntimeState();
			if (not Cover.GetHasAssignment())
			{
				Description += TEXT(" none");
				continue;
			}
			Description += FString::Printf(TEXT(" own=%d,yaw=%.0f,d=%.0f"),
			                               GetIsOwnTrenchPoint(CoverSubsystem, Cover.AssignedCoverPoint, Player) ? 1 : 0,
			                               FRTSCombatCoverScoring::GetYawToLocationDegrees(Cover.AssignedCoverPoint, ThreatLocation),
			                               FVector::Dist2D(Cover.AssignedCoverPoint.GetHoldLocation(), ThreatLocation));
		}
		return Description;
	}

	bool GetSquadHoldsTrenchAgainst(ASquadController& Squad, const URTSCoverFinderWorldSubsystem& CoverSubsystem,
		const FVector& ThreatLocation, const int32 Player)
	{
		const FRTSCombatCoverSettings Settings = CoverSubsystem.BuildCombatCoverSettings();
		return GetLivingSoldiers(Squad).ContainsByPredicate([&](const ASquadUnit* Soldier)
		{
			return GetSoldierHoldsTrenchAgainst(*Soldier, CoverSubsystem, Settings, ThreatLocation, Player);
		});
	}

	/** @return True when at least one soldier of the squad has a cover point; a squad with none cannot use the trench. */
	bool GetSquadHasAnyCoverAssignment(ASquadController& Squad)
	{
		return GetLivingSoldiers(Squad).ContainsByPredicate([](const ASquadUnit* Soldier)
		{
			return Soldier->GetCoverRuntimeState().GetHasAssignment();
		});
	}

	/** @return The cover points the squad's soldiers have now. */
	TArray<int64> GetSquadCoverPointIds(ASquadController& Squad)
	{
		TArray<int64> PointIds;
		for (const ASquadUnit* Soldier : GetLivingSoldiers(Squad))
		{
			const FSquadUnitCoverRuntimeState& Cover = Soldier->GetCoverRuntimeState();
			if (Cover.GetHasAssignment())
			{
				PointIds.Add(Cover.AssignedCoverPoint.PointId);
			}
		}
		return PointIds;
	}

	void LogNoTrenchSpot(const int32 Player, const ASquadController& Squad, const FSkirmishTrenchSpotFilterCounts& Counts,
		const float LongestRange)
	{
		// Most attacks come where no own trench is near: only a miss with trenches around is worth a line.
		if (Counts.Own == 0)
		{
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d trench_none squad=%s candidates=%d own=%d "
		       "free=%d facing=%d guns=%d/%d/%d in_range=%d range=%.0f"), Player, *Squad.GetName(), Counts.Candidates,
		       Counts.Own, Counts.Free, Counts.Facing, Counts.FacingGuns, Counts.FreeGuns, Counts.OwnGuns, Counts.InRange,
		       LongestRange);
	}

	float GetSquadLongestRange(const TArray<ASquadUnit*>& Soldiers)
	{
		float LongestRange = 0.f;
		for (const ASquadUnit* Soldier : Soldiers)
		{
			LongestRange = FMath::Max(LongestRange, GetSoldierWeaponRange(*Soldier));
		}
		return LongestRange;
	}
}

bool USkirmishBaseDefenseComponent::TryOrderSquadIntoTrench(ASquadController& Squad,
	UEnemyDirectControlComponent& DirectControl, const FSkirmishBaseThreat& Threat, const int32 Player,
	TSet<int64>& InOutClaimedPoints)
{
	using namespace SkirmishTrenchDefensePrivate;
	URTSCoverFinderWorldSubsystem* const CoverSubsystem = GetCoverSubsystem(*this);
	// Team weapon crews stand at their gun; the cover system keeps them out of cover anyway.
	if (not IsValid(CoverSubsystem) || Squad.GetSquadAlreadyHasTeamWeapon() || M_TrenchRefusedSquads.Contains(&Squad))
	{
		return false;
	}
	const TArray<ASquadUnit*> Soldiers = GetLivingSoldiers(Squad);
	const float LongestRange = GetSquadLongestRange(Soldiers);
	if (Soldiers.IsEmpty() || LongestRange <= 0.f)
	{
		return false;
	}
	const ERTSAggroBehaviour StanceBefore = Squad.GetEngagementStance();
	// Its soldiers already hold the trench against this attacker (it was released for a siege's release period).
	if (GetSquadHoldsTrenchAgainst(Squad, *CoverSubsystem, Threat.Location, Player))
	{
		TArray<int64> HeldPoints = GetSquadCoverPointIds(Squad);
		InOutClaimedPoints.Append(HeldPoints);
		AddTrenchHolder(Squad, DirectControl, StanceBefore, MoveTemp(HeldPoints));
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d trench_keep squad=%s"), Player, *Squad.GetName());
		return true;
	}
	FSkirmishTrenchSpotFilterCounts Counts;
	const TArray<FSkirmishTrenchSpot> Spots = GatherTrenchSpots(*CoverSubsystem, Squad, GetSquadLocation(Soldiers),
	                                                            Threat.Location, LongestRange, Player, InOutClaimedPoints, Counts);
	int32 EmplacementSpots = 0;
	TArray<FSquadUnitPlannedDestination> Destinations = AssignSoldiersToSpots(Soldiers, Spots, Threat.Location,
	                                                                          EmplacementSpots, Counts.InRange);
	const int32 MinimumSpots = FMath::Max(1, FMath::CeilToInt(Soldiers.Num() * MinimumShareOfSquadInSpots));
	if (Destinations.Num() < MinimumSpots)
	{
		++M_TrenchCounts.NoSpotFallbacks;
		LogNoTrenchSpot(Player, Squad, Counts, LongestRange);
		return false;
	}
	const int32 SpotCount = Destinations.Num();
	TArray<int64> PointIds;
	for (const FSquadUnitPlannedDestination& Destination : Destinations)
	{
		PointIds.Add(Destination.Position.CoverPoint.PointId);
	}
	const FVector CommandLocation = Destinations[0].Position.Location;
	bool bHoldOrder = false;
	if (not TrySendSquadToSpots(Squad, DirectControl, MoveTemp(Destinations), Threat.Location, bHoldOrder))
	{
		return false;
	}
	InOutClaimedPoints.Append(PointIds);
	AddTrenchHolder(Squad, DirectControl, StanceBefore, MoveTemp(PointIds));
	++M_TrenchCounts.TrenchOrders;
	M_TrenchCounts.SpotsAssigned += SpotCount;
	M_TrenchCounts.EmplacementSpotsAssigned += EmplacementSpots;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d trench squad=%s soldiers=%d spots=%d gun_spots=%d "
	       "candidates=%d own=%d free=%d facing=%d guns=%d/%d/%d range=%.0f hold_order=%d at=(%.0f,%.0f)"), Player,
	       *Squad.GetName(), Soldiers.Num(), SpotCount, EmplacementSpots, Counts.Candidates, Counts.Own, Counts.Free,
	       Counts.Facing, Counts.FacingGuns, Counts.FreeGuns, Counts.OwnGuns, LongestRange, bHoldOrder ? 1 : 0,
	       CommandLocation.X, CommandLocation.Y);
	return true;
}

bool USkirmishBaseDefenseComponent::TrySendSquadToSpots(ASquadController& Squad,
	UEnemyDirectControlComponent& DirectControl, TArray<FSquadUnitPlannedDestination>&& Destinations,
	const FVector& ThreatLocation, bool& bOutHoldOrder)
{
	// The squad matches its starting move to the plan by this exact location.
	const FVector CommandLocation = Destinations[0].Position.Location;
	const FRotator Facing = (ThreatLocation - CommandLocation).GetSafeNormal2D().Rotation();
	Squad.SetPlannedMoveDestinations(CommandLocation, MoveTemp(Destinations));
	constexpr bool bSetUnitToIdle = true;
	ICommands& Commands = Squad;
	if (Commands.MoveToLocation(CommandLocation, bSetUnitToIdle, Facing) != ECommandQueueError::NoError)
	{
		// The refused order still cleared what the squad was doing, its own way back to the pool included.
		DirectControl.RegisterDirectControlUnit(&Squad);
		return false;
	}
	// Soldiers without a spot take the nearest cover there; then the squad holds position.
	constexpr bool bQueueBehindMove = false;
	bOutHoldOrder = Commands.EnterCoverAndHold(bQueueBehindMove) == ECommandQueueError::NoError;
	if (not bOutHoldOrder)
	{
		// The AI's squads mostly lack the order on their card: hold position does what it would end with.
		Squad.SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
	}
	return true;
}

void USkirmishBaseDefenseComponent::AddTrenchHolder(ASquadController& Squad, UEnemyDirectControlComponent& DirectControl,
	const ERTSAggroBehaviour StanceBefore, TArray<int64>&& PointIds)
{
	// Out of the pool while it holds; ReleaseTrenchHolders puts it back.
	DirectControl.DeregisterDirectControlUnit(&Squad);
	FSkirmishTrenchHolder& Holder = M_TrenchHolders.AddDefaulted_GetRef();
	Holder.Squad = &Squad;
	Holder.StanceBefore = StanceBefore;
	Holder.OrderedAt = GetWorld()->GetTimeSeconds();
	Holder.PointIds = MoveTemp(PointIds);
	M_Defenders.Add(&Squad);
	M_DefendOrderTimes.Add(&Squad, GetWorld()->GetTimeSeconds());
}

void USkirmishBaseDefenseComponent::LogTrenchReservationOnce(FSkirmishTrenchHolder& Holder, const int32 Player) const
{
	const URTSCoverFinderWorldSubsystem* const CoverSubsystem = SkirmishTrenchDefensePrivate::GetCoverSubsystem(*this);
	ASquadController* const Squad = Holder.Squad.Get();
	if (Holder.bReservationLogged || not IsValid(CoverSubsystem) || not IsValid(Squad))
	{
		return;
	}
	Holder.bReservationLogged = true;
	int32 Reserved = 0;
	for (const int64 PointId : Holder.PointIds)
	{
		const ASquadUnit* const Owner = CoverSubsystem->GetCoverReservationOwner(PointId);
		Reserved += IsValid(Owner) && Owner->GetSquadControllerChecked().Get() == Squad ? 1 : 0;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d trench_reserved squad=%s reserved=%d/%d"), Player,
	       *Squad->GetName(), Reserved, Holder.PointIds.Num());
}

bool USkirmishBaseDefenseComponent::GetKeepsHoldingTrench(AActor& Unit, const FSkirmishBaseThreat& Threat)
{
	using namespace SkirmishTrenchDefensePrivate;
	const int32 HolderIndex = M_TrenchHolders.IndexOfByPredicate([&Unit](const FSkirmishTrenchHolder& Holder)
	{
		return Holder.Squad.Get() == &Unit;
	});
	if (HolderIndex == INDEX_NONE)
	{
		return false;
	}
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
	LogTrenchReservationOnce(M_TrenchHolders[HolderIndex], Player);
	ASquadController* const Squad = M_TrenchHolders[HolderIndex].Squad.Get();
	const bool bIsWalkingIn = IsValid(Squad) && not Squad->GetIsUnitIdle()
		&& GetWorld()->GetTimeSeconds() - M_TrenchHolders[HolderIndex].OrderedAt < WalkInGraceSeconds;
	if (bIsWalkingIn)
	{
		return true;
	}
	const URTSCoverFinderWorldSubsystem* const CoverSubsystem = GetCoverSubsystem(*this);
	// Its soldiers hold their spots from the moment their walk starts; one that has none any more lost it.
	if (IsValid(Squad) && IsValid(CoverSubsystem)
		&& GetSquadHoldsTrenchAgainst(*Squad, *CoverSubsystem, Threat.Location, Player))
	{
		return true;
	}
	// Not one soldier got a cover point: sending it back would only repeat this.
	const bool bRefused = IsValid(Squad) && not GetSquadHasAnyCoverAssignment(*Squad);
	if (bRefused)
	{
		M_TrenchRefusedSquads.Add(Squad);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d trench_leave squad=%s refused=%d threat=(%.0f,%.0f) "
	       "soldiers:%s"), Player, *Unit.GetName(), bRefused ? 1 : 0, Threat.Location.X, Threat.Location.Y,
	       IsValid(Squad) && IsValid(CoverSubsystem)
		       ? *DescribeSoldiersInTrench(*Squad, *CoverSubsystem, Threat.Location, Player)
		       : TEXT(" squad_gone"));
	ReleaseTrenchHolderAt(HolderIndex, GetDirectControl());
	// Ordered again at once, as any other unit near the base.
	M_Defenders.Remove(&Unit);
	return false;
}

void USkirmishBaseDefenseComponent::ReleaseTrenchHolders(const TCHAR* Reason)
{
	if (M_TrenchHolders.IsEmpty())
	{
		return;
	}
	const int32 HolderCount = M_TrenchHolders.Num();
	UEnemyDirectControlComponent* const DirectControl = GetDirectControl();
	for (int32 HolderIndex = M_TrenchHolders.Num() - 1; HolderIndex >= 0; --HolderIndex)
	{
		ReleaseTrenchHolderAt(HolderIndex, DirectControl);
	}
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d trench_release squads=%d reason=%s"),
	       IsValid(Controller) ? Controller->GetControlledPlayer() : INDEX_NONE, HolderCount, Reason);
}

void USkirmishBaseDefenseComponent::ReleaseTrenchHolderAt(const int32 HolderIndex,
	UEnemyDirectControlComponent* DirectControl)
{
	if (not M_TrenchHolders.IsValidIndex(HolderIndex))
	{
		return;
	}
	const FSkirmishTrenchHolder Holder = M_TrenchHolders[HolderIndex];
	M_TrenchHolders.RemoveAt(HolderIndex);
	ASquadController* const Squad = Holder.Squad.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Squad))
	{
		return;
	}
	++M_TrenchCounts.Releases;
	// The cover-and-hold order left the squad on hold position; a wave that takes it must chase again.
	Squad->SetAggroStance(Holder.StanceBefore);
	if (IsValid(DirectControl))
	{
		DirectControl->RegisterDirectControlUnit(Squad);
	}
}

bool USkirmishBaseDefenseComponent::GetIsTrenchHolder(const AActor* Unit) const
{
	return M_TrenchHolders.ContainsByPredicate([Unit](const FSkirmishTrenchHolder& Holder)
	{
		return Holder.Squad.Get() == Unit;
	});
}

TArray<int64> USkirmishBaseDefenseComponent::GetTrenchHolderPointIds(const AActor* Unit) const
{
	const FSkirmishTrenchHolder* const Holder = M_TrenchHolders.FindByPredicate([Unit](const FSkirmishTrenchHolder& Each)
	{
		return Each.Squad.Get() == Unit;
	});
	return Holder != nullptr ? Holder->PointIds : TArray<int64>();
}

TSet<int64> USkirmishBaseDefenseComponent::GetHeldTrenchPoints() const
{
	TSet<int64> HeldPoints;
	for (const FSkirmishTrenchHolder& Holder : M_TrenchHolders)
	{
		HeldPoints.Append(Holder.PointIds);
	}
	return HeldPoints;
}

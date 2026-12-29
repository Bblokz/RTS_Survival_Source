// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisBots.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"
#include "CoopParisStuckTest.h"

#include "Components/SlateWrapperTypes.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Misc/App.h"
#include "NavigationSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevour.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisStatus.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Tests/WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisBots, Log, All);

namespace CoopParisBotsPrivate
{
	constexpr double CommandSeconds = 5.0;
	constexpr double RecruitSeconds = 45.0;
	constexpr double TotalsSeconds = 60.0;
	// A group waits at home until it has this many units.
	constexpr int32 AttackGroup = 4;
	// The first attack on a garrison, and the fewest units that try the Tower.
	constexpr int32 FirstAttackGroup = 9;
	constexpr int32 TowerGroup = 8;
	constexpr int32 Rescuers = 2;
	constexpr double ReportSeconds = 15.0;
	constexpr double UnitsSeconds = 20.0;
	constexpr int32 LargestArmy = 30;
	// The golden angle spreads units round a place without two of them on one spot.
	constexpr double SpreadDegrees = 137.5;

	/**
	 * @brief The root spines of a nest make it stronger, so a player shoots them before the nest.
	 * @param From The root nearest to this place comes first.
	 * @return Null when no root stands that this player can see.
	 */
	APurpleDeathTarget* FindRootOf(const UWorld& World, const APurpleDeathTarget& Nest, const FVector& From, const uint8 Player)
	{
		// Roots stand 9 to 20 m from their nest, and their target stands on the same spot.
		constexpr double ReachCm = 2500.0;
		constexpr double SameSpotCm = 100.0;
		const UPurpleDeathGrowthSubsystem* const Growth = World.GetSubsystem<UPurpleDeathGrowthSubsystem>();
		APurpleDeathTarget* Nearest = nullptr;
		for (TActorIterator<APurpleDeathTarget> It(&World); IsValid(Growth) && It; ++It)
		{
			const FVector Place = It->GetActorLocation();
			// A root can be of either standing kind, so the class does not tell it from another spine.
			const bool bIsRoot = It->GetHealthShare() > 0.f && FVector::Dist2D(Place, Nest.GetActorLocation()) < ReachCm
				&& Growth->GetSpines().GetAll().ContainsByPredicate([&Place](const FPurpleDeathSpine& Spine)
				{
					return Spine.bIsRoot && not Spine.GetIsDying() && FVector::Dist2D(Spine.Location, Place) < SameSpotCm;
				});
			const bool bIsNearer = Nearest == nullptr
				|| FVector::DistSquared2D(Place, From) < FVector::DistSquared2D(Nearest->GetActorLocation(), From);
			if (bIsRoot && bIsNearer && RTSFunctionLibrary::RTSIsVisibleTarget(*It, Player))
			{
				Nearest = *It;
			}
		}
		return Nearest;
	}

	/** @brief What a group is busy attacking, and whether something stands in its line of sight. */
	struct FHeldBy
	{
		int32 Units = 0;
		int32 Blocked = 0;
		double NearestCm = TNumericLimits<double>::Max();
		double FarthestCm = 0.0;
		FString Blocker;
		FString Places;
	};

	void AddHeldUnit(AActor& Unit, AActor& Target, TMap<TWeakObjectPtr<AActor>, FHeldBy>& Held)
	{
		const FVector From = SkirmishUnitOrders::GetUnitLocation(Unit);
		const double DistanceCm = FVector::Dist2D(From, Target.GetActorLocation());
		FHeldBy& Entry = Held.FindOrAdd(&Target);
		++Entry.Units;
		Entry.NearestCm = FMath::Min(Entry.NearestCm, DistanceCm);
		Entry.FarthestCm = FMath::Max(Entry.FarthestCm, DistanceCm);
		const FString Blocker = CoopParisLineOfFire::FindBlocker(Unit, Target);
		Entry.Blocked += Blocker.IsEmpty() ? 0 : 1;
		Entry.Blocker = Blocker.IsEmpty() ? Entry.Blocker : Blocker;
		Entry.Places += FString::Printf(TEXT(" (%.0f,%.0f,%.0f)"), From.X, From.Y, From.Z);
	}

	// A group that stands for minutes on one attack order wins nothing: the log must name what it attacks.
	void LogHeld(const double Seconds, const TCHAR* Side, const TMap<TWeakObjectPtr<AActor>, FHeldBy>& Held)
	{
		constexpr double CmPerMetre = 100.0;
		constexpr float Percent = 100.f;
		for (const TPair<TWeakObjectPtr<AActor>, FHeldBy>& Entry : Held)
		{
			const AActor* const Target = Entry.Key.Get();
			if (not IsValid(Target))
			{
				continue;
			}
			const UHealthComponent* const Health = Target->FindComponentByClass<UHealthComponent>();
			const FVector At = Target->GetActorLocation();
			UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_HELD t=%.0f %s units=%d target=%s owner=%d hp=%.0f at=(%.0f,%.0f,%.0f) "
				       "distance=%.0f-%.0fm blocked=%d by=%s units_at%s"),
			       Seconds, Side, Entry.Value.Units, *Target->GetName(), FRTSPlayers::GetOwningPlayerOfActor(Target),
			       IsValid(Health) ? Health->GetHealthPercentage() * Percent : -1.f, At.X, At.Y, At.Z,
			       Entry.Value.NearestCm / CmPerMetre, Entry.Value.FarthestCm / CmPerMetre, Entry.Value.Blocked, *Entry.Value.Blocker,
			       *Entry.Value.Places);
		}
	}

	FTrainingOption GetRecruit(const int32 Index, const bool bIsMechanic, const bool bIsTank)
	{
		if (bIsMechanic)
		{
			return FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers));
		}
		const FTrainingOption Kinds[] = {
			FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k)),
			FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_H)),
			FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SturmPionieren)),
			FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIII_J))};
		// Every second kind is a tank.
		const int32 Kind = bIsTank ? 2 * Index + 1 : Index;
		return Kinds[Kind % UE_ARRAY_COUNT(Kinds)];
	}

	FVector Spread(const FVector& Place, const double RadiusCm, const int32 Index)
	{
		return Place + FRotator(0.0, SpreadDegrees * Index, 0.0).Vector() * RadiusCm;
	}

	/** Close to a place units stand all around it; from afar they stop on their own side, not across the river. */
	FVector GetStandPlace(AActor& Unit, const FVector& Place, const double StandCm, const int32 Index)
	{
		constexpr double AllAroundCm = 1000.0;
		if (StandCm < AllAroundCm)
		{
			return Spread(Place, StandCm, Index);
		}
		constexpr double FanDegrees = 12.0;
		constexpr int32 FanSteps = 5;
		const FVector Outwards = (SkirmishUnitOrders::GetUnitLocation(Unit) - Place).GetSafeNormal2D();
		const double Yaw = FanDegrees * (Index % FanSteps - FanSteps / 2);
		return Place + FRotator(0.0, Yaw, 0.0).RotateVector(Outwards) * StandCm;
	}

	/** @brief The walkable ground nearest to a place: a player sees where that is, and an order to closed ground is refused. */
	FVector FindOpenGround(const AActor& Unit, const FVector& Place)
	{
		const FVector Extent(2500.0, 2500.0, 1400.0);
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Unit.GetWorld());
		FNavLocation Spot;
		return IsValid(Navigation) && Navigation->ProjectPointToNavigation(Place, Spot, Extent) ? Spot.Location : Place;
	}

	bool GetIsFighter(const AActor& Unit)
	{
		return not Unit.IsA<ANomadicVehicle>() && not IsValid(Unit.FindComponentByClass<UHarvester>());
	}

	const TCHAR* GetSideName(const uint8 Player)
	{
		return Player == FRTSMatchSlots::Host ? TEXT("south") : TEXT("north");
	}
}

FCoopParisBots::~FCoopParisBots()
{
	FDamageMapTestHooks::OnDamageApplied().Remove(M_DamageHandle);
}

void FCoopParisBots::Step(UWorld& World, const UCoopParisDirector& Director, const float DeltaTime)
{
	using namespace CoopParisBotsPrivate;
	if (not M_DamageHandle.IsValid())
	{
		M_DamageHandle = FDamageMapTestHooks::OnDamageApplied().AddRaw(this, &FCoopParisBots::RecordDamage);
	}
	M_Director = &Director;
	M_Seconds += DeltaTime;
	const FCoopParisSnapshot& Snapshot = Director.GetStatus()->GetSnapshot();
	WatchTick(World, Snapshot);
	WatchCrowns(Snapshot, DeltaTime);
	WatchMatch(World, Director);
	M_StandWatch.Step(World, M_Seconds);
	M_AttackWatch.Step(World, Director, M_Seconds);
	M_RaidWatch.Step(World, M_Seconds);
	M_FactoryWatch.Step(World, M_Seconds);
	M_GunStates.Step(World, M_Seconds);
	M_BlindAttack.Step(World, M_Seconds);
	if (M_Seconds < M_NextCommand)
	{
		return;
	}
	M_NextCommand = M_Seconds + CommandSeconds;
	M_LossWatch.WatchOrders(M_Seconds);
	const bool bRecruits = M_Seconds >= M_NextRecruit;
	M_NextRecruit = bRecruits ? M_Seconds + RecruitSeconds : M_NextRecruit;
	WatchContact(World, Director);
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		EnlistUnits(World, Player);
		if (bRecruits)
		{
			Recruit(World, Player);
		}
		ReleaseGroup(Player);
		Command(World, Director, Player);
	}
	if (M_Seconds >= M_NextUnits)
	{
		M_NextUnits = M_Seconds + UnitsSeconds;
		WatchUnits(FRTSMatchSlots::Host);
		WatchUnits(FRTSMatchSlots::Guest);
	}
}

void FCoopParisBots::WatchUnits(const uint8 Player) const
{
	constexpr double CmPerMetre = 100.0;
	constexpr float Percent = 100.f;
	FString Line;
	TMap<TWeakObjectPtr<AActor>, CoopParisBotsPrivate::FHeldBy> Held;
	for (const TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
	{
		AActor* const Unit = Entry.Key.Get();
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			continue;
		}
		const UHealthComponent* const Health = Unit->FindComponentByClass<UHealthComponent>();
		Line += FString::Printf(TEXT(" [%s>%s %.0fm hp%.0f %s e%d]"), *Unit->GetClass()->GetName().Left(18), *Entry.Value.Goal.Right(16),
		                        FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Entry.Value.Place) / CmPerMetre,
		                        IsValid(Health) ? Health->GetHealthPercentage() * Percent : -1.f,
		                        SkirmishUnitOrders::GetIsFreeForOrders(*Unit) ? TEXT("free") : TEXT("busy"),
		                        Entry.Value.Answer);
		ICommands* const Commands = Cast<ICommands>(Unit);
		AActor* const Target = Commands != nullptr ? Commands->GetActiveCommandTargetActor() : nullptr;
		if (IsValid(Target))
		{
			CoopParisBotsPrivate::AddHeldUnit(*Unit, *Target, Held);
		}
	}
	CoopParisBotsPrivate::LogHeld(M_Seconds, CoopParisBotsPrivate::GetSideName(Player), Held);
	UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_UNITS t=%.0f %s%s"), M_Seconds,
	       CoopParisBotsPrivate::GetSideName(Player), *Line);
}

void FCoopParisBots::EnlistUnits(const UWorld& World, const uint8 Player)
{
	FSide& Side = M_Sides[Player - 1];
	for (auto It = Side.Units.CreateIterator(); It; ++It)
	{
		if (not RTSFunctionLibrary::RTSIsValid(It.Key().Get()))
		{
			It.RemoveCurrent();
		}
	}
	const auto Enlist = [this, &Side, Player](AActor* const Unit, const bool bIsSquad)
	{
		if (not RTSFunctionLibrary::RTSIsValid(Unit) || FRTSPlayers::GetOwningPlayerOfActor(Unit) != Player
			|| Side.Units.Contains(Unit) || not CoopParisBotsPrivate::GetIsFighter(*Unit))
		{
			return;
		}
		constexpr int32 OneGuardIn = 3;
		FSoldierJob Job;
		Job.Job = Side.Units.Num() % OneGuardIn == 0 ? EJob::Guard : EJob::Strike;
		// Only infantry can go down the quay stairs.
		const ICommands* const Commands = Cast<ICommands>(Unit);
		const bool bIsMechanic = bIsSquad && GetNeedsMechanic(Player) && Commands != nullptr
			&& const_cast<ICommands*>(Commands)->HasAbility(EAbilityID::IdRepair);
		const bool bIsRescuer = bIsSquad && not bIsMechanic && Player == FRTSMatchSlots::Host && Side.Rescuers < CoopParisBotsPrivate::Rescuers;
		Job.Job = bIsRescuer ? EJob::Rescue : Job.Job;
		Side.Rescuers += bIsRescuer ? 1 : 0;
		if (bIsMechanic)
		{
			Job.Job = EJob::Mechanic;
			Job.bIsReleased = true;
		}
		Side.Units.Add(Unit, Job);
	};
	for (TActorIterator<ASquadController> It(&World); It; ++It)
	{
		Enlist(*It, true);
	}
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		Enlist(*It, false);
	}
}

void FCoopParisBots::Recruit(UWorld& World, const uint8 Player)
{
	using namespace CoopParisBotsPrivate;
	constexpr double SpawnDistanceCm = 2500.0;
	constexpr double LiftCm = 100.0;
	const FVector Extent(600.0, 600.0, 1400.0);
	FSide& Side = M_Sides[Player - 1];
	ANomadicVehicle* const Home = EnemyMissionPlayers::LivingHQ(&World, Player);
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Home) || not IsValid(Spawner) || not IsValid(Navigation) || Side.Units.Num() >= LargestArmy)
	{
		return;
	}
	const int32 Index = Side.Recruits++;
	FNavLocation Spot;
	if (not Navigation->ProjectPointToNavigation(Spread(Home->GetActorLocation(), SpawnDistanceCm, Index), Spot, Extent))
	{
		return;
	}
	Spawner->AsyncSpawnOptionForPlayer(Player, GetRecruit(Index, GetNeedsMechanic(Player), GetNeedsTanks(Player)), Spot.Location + FVector::UpVector * LiftCm, Home, Index,
	                                   [](const FTrainingOption&, AActor*, int32) {}, FRotator::ZeroRotator, Player);
}

bool FCoopParisBots::TryFindGrowth(const UWorld& World, const UCoopParisDirector& Director, const FVector& From,
                                   FGoal& OutGoal) const
{
	const FCoopParisSnapshot& Snapshot = Director.GetStatus()->GetSnapshot();
	const APurpleDeathTarget* Nearest = nullptr;
	// Its death wins the match, so nobody spends time on a nest any more.
	const bool bOnlyHeart = GetGathersForHeart() && Snapshot.bIsHeartExposed;
	for (TActorIterator<APurpleDeathTarget> It(&World); It; ++It)
	{
		// The heart cannot be hurt while an artery feeds it.
		const EPurpleDeathTargetKind Kind = It->GetTargetKind();
		const bool bCounts = (Kind == EPurpleDeathTargetKind::Nest && not bM_SparesNests) || Kind == EPurpleDeathTargetKind::ArteryWeakSpot
			|| (Kind == EPurpleDeathTargetKind::Heart && Snapshot.bIsHeartExposed);
		const bool bIsWanted = bCounts && (not bOnlyHeart || Kind == EPurpleDeathTargetKind::Heart);
		if (bIsWanted && It->GetHealthShare() > 0.f && (Nearest == nullptr
			|| FVector::DistSquared2D(It->GetActorLocation(), From) < FVector::DistSquared2D(Nearest->GetActorLocation(), From)))
		{
			Nearest = *It;
		}
	}
	if (Nearest == nullptr)
	{
		return false;
	}
	OutGoal.Name = Nearest->GetName();
	OutGoal.Place = Nearest->GetActorLocation();
	OutGoal.Target = const_cast<APurpleDeathTarget*>(Nearest);
	OutGoal.bIsHeart = Nearest->GetTargetKind() == EPurpleDeathTargetKind::Heart;
	if (Nearest->GetTargetKind() == EPurpleDeathTargetKind::Nest)
	{
		OutGoal.Nest = OutGoal.Place;
	}
	return true;
}

FCoopParisBots::FGoal FCoopParisBots::ChooseGoal(const UWorld& World, const UCoopParisDirector& Director,
                                                 const uint8 Player, const EJob Job) const
{
	const FCoopParisMap& Map = Director.GetMap();
	const FCoopParisSnapshot& Snapshot = Director.GetStatus()->GetSnapshot();
	const ECoopParisCrown Home = Player == FRTSMatchSlots::Host ? ECoopParisCrown::Invalides : ECoopParisCrown::Arc;
	FGoal Goal;
	const bool bHasHome = (Snapshot.PlayerFlags & CoopParis::Bit(Home)) != 0;
	const bool bIsMetroOpen = Snapshot.Metro != ECoopParisMetroState::Freed && Snapshot.Metro != ECoopParisMetroState::Lost;
	if (Job == EJob::Rescue && bHasHome && bIsMetroOpen)
	{
		return {TEXT("Metro"), Map.Metro, nullptr};
	}
	const bool bIsHomeSwallowed = (Snapshot.Swallowed & CoopParis::Bit(Home)) != 0;
	// Guards beside a nest that opens at their own crown shoot at it at once; nobody would let them watch.
	const bool bIsNestAtHome = Snapshot.Nests[static_cast<int32>(Home)].Phase == ECoopParisNestPhase::Alive;
	const bool bMayShoot = Job != EJob::Guard || bIsHomeSwallowed || bIsNestAtHome || Snapshot.Phase == ECoopParisPhase::MotherNest;
	// The hold drains only with two crowns, so a lost crown that can be taken back comes before a nest elsewhere.
	const bool bRetakesHome = Snapshot.Phase == ECoopParisPhase::Crowns && not bHasHome && not bIsHomeSwallowed && not bIsNestAtHome;
	if (bMayShoot && not bRetakesHome && TryFindGrowth(World, Director, Map.GetCrownLocation(Home), Goal))
	{
		if (not RTSFunctionLibrary::RTSIsVisibleTarget(Goal.Target.Get(), Player))
		{
			// A player cannot click what is hidden. An attack order on it would leave the unit waiting for ever.
			constexpr double OutsideGrowthCm = 4000.0;
			Goal.Name += TEXT("_unseen");
			Goal.Target = nullptr;
			Goal.StandCm = OutsideGrowthCm;
			return Goal;
		}
		const APurpleDeathTarget* const Growth = Cast<APurpleDeathTarget>(Goal.Target.Get());
		APurpleDeathTarget* const Root = Goal.Nest.IsSet() && IsValid(Growth)
			? CoopParisBotsPrivate::FindRootOf(World, *Growth, Map.GetCrownLocation(Home), Player) : nullptr;
		if (Root != nullptr)
		{
			Goal.Name = TEXT("Root_") + Root->GetName();
			Goal.Place = Root->GetActorLocation();
			Goal.Target = Root;
		}
		return Goal;
	}
	const bool bIsHomeOurs = (Snapshot.PlayerFlags & CoopParis::Bit(Home)) != 0;
	const ECoopParisCrown Crown = Job == EJob::Guard || not bIsHomeOurs ? Home : ChooseCrownAway(Snapshot, Player);
	return {CoopParis::Name(Crown), Map.GetCrownLocation(Crown), nullptr};
}

ECoopParisCrown FCoopParisBots::ChooseCrownAway(const FCoopParisSnapshot& Snapshot, const uint8 Player) const
{
	const bool bIsHost = Player == FRTSMatchSlots::Host;
	const ECoopParisCrown Home = bIsHost ? ECoopParisCrown::Invalides : ECoopParisCrown::Arc;
	const ECoopParisCrown Other = bIsHost ? ECoopParisCrown::Arc : ECoopParisCrown::Invalides;
	// Two crowns drain the hold, so the crown of the other player comes before the Tower.
	const uint8 NeedsNoHelp = Snapshot.PlayerFlags | Snapshot.Swallowed;
	if ((NeedsNoHelp & CoopParis::Bit(Other)) == 0 && Snapshot.Phase == ECoopParisPhase::Crowns)
	{
		return Other;
	}
	int32 Strong = 0;
	for (const TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
	{
		const bool bMayStrike = Entry.Value.bIsReleased && Entry.Value.Job != EJob::Guard;
		Strong += bMayStrike && RTSFunctionLibrary::RTSIsValid(Entry.Key.Get()) ? 1 : 0;
	}
	return Strong >= CoopParisBotsPrivate::TowerGroup ? ECoopParisCrown::Tower : Home;
}

int32 FCoopParisBots::Order(AActor& Unit, const FGoal& Goal, const EJob Job, const int32 Index)
{
	constexpr bool bReplacesOrders = true;
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (Commands == nullptr)
	{
		return static_cast<int32>(ECommandQueueError::CommandDataInvalid);
	}
	if (AActor* const Target = Goal.Target.Get())
	{
		return static_cast<int32>(Commands->AttackActor(Target, bReplacesOrders));
	}
	if (Goal.bIsPlainMove)
	{
		constexpr double SearchCm = 300.0;
		return static_cast<int32>(SkirmishUnitOrders::IssueMove(Unit, Goal.Place, SearchCm));
	}
	const FVector Stand = CoopParisBotsPrivate::GetStandPlace(Unit, Goal.Place, Goal.StandCm, Index);
	return static_cast<int32>(Commands->AttackMoveToLocation(CoopParisBotsPrivate::FindOpenGround(Unit, Stand), bReplacesOrders,
	                                                         FRotator::ZeroRotator));
}

bool FCoopParisBots::GetIsCareless(const uint8 Player)
{
	static const FString Careless = []
	{
		FString Side;
		FParse::Value(FCommandLine::Get(), TEXT("ParisCareless="), Side);
		return Side;
	}();
	return Careless == CoopParisBotsPrivate::GetSideName(Player);
}

bool FCoopParisBots::GetIsLeavingGrowth(const UWorld& World, AActor& Unit, FSoldierJob& Job, const FVector& Home)
{
	constexpr double HomeExtentCm = 1500.0;
	// The cover slows a vehicle from 0.6 on; a player waits until shortly before.
	constexpr float LeavesAtClockShare = 0.55f;
	// The front moves half a metre a second.
	constexpr float ClearForSeconds = 20.f;
	const UPurpleDeathGrowthSubsystem* const Growth = World.GetSubsystem<UPurpleDeathGrowthSubsystem>();
	if (not IsValid(Growth))
	{
		return false;
	}
	if (not Job.bIsLeaving && FPurpleDeathDevour::GetClockShare(Unit) >= LeavesAtClockShare)
	{
		// No nest reaches the bases of the players.
		Job.bIsLeaving = SkirmishUnitOrders::IssueMove(Unit, Home, HomeExtentCm) == ESkirmishOrderResult::Issued;
		return Job.bIsLeaving;
	}
	if (Job.bIsLeaving && not Growth->IsCoveredSoon(SkirmishUnitOrders::GetUnitLocation(Unit), ClearForSeconds))
	{
		Job.bIsLeaving = false;
		// Counts as a new goal, so it gets an order at once.
		Job.Goal.Reset();
	}
	return Job.bIsLeaving;
}

void FCoopParisBots::Command(UWorld& World, const UCoopParisDirector& Director, const uint8 Player)
{
	constexpr double ArrivedCm = 1500.0;
	const FVector Home = Director.GetMap().Starts[Player - 1].GetLocation();
	StepHomeGuard(World, Home, Player);
	TArray<FPlan> Plans = MakePlans(World, Director, Player);
	StepBlindAttack(World, Director, Player, Plans);
	StepStorm(World, Home, Player, Plans);
	StepHeartStorm(World, Home, Player, Plans);
	for (const FPlan& Plan : Plans)
	{
		AActor& Unit = *Plan.Unit;
		FSoldierJob& Job = *Plan.Job;
		const FGoal& Goal = Plan.Goal;
		const bool bIsTestedNow = M_BlindAttack.Owns(Unit) && not Job.bDefendsHome;
		const bool bIsLeaving = M_HeartStorm.GetIsOn() ? GetIsLeavingHeart(World, Unit, Job, Player)
			: not GetIsCareless(Player) && GetIsLeavingGrowth(World, Unit, Job, Home);
		if (bIsTestedNow || bIsLeaving)
		{
			continue;
		}
		const bool bHasArrived = not Goal.Target.IsValid() && not Goal.bIsPlainMove
			&& FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Goal.Place) < Goal.StandCm + ArrivedCm;
		const bool bIsNewGoal = Job.Goal != Goal.Name;
		// A unit on a plain move counts as free, but the same move again every few seconds would only make it hesitate.
		const ICommands* const Commands = Cast<ICommands>(&Unit);
		const bool bIsFree = Goal.bIsPlainMove ? Commands != nullptr && const_cast<ICommands*>(Commands)->GetIsUnitIdle()
			: SkirmishUnitOrders::GetIsFreeForOrders(Unit);
		if (bIsNewGoal || (not bHasArrived && bIsFree))
		{
			Job.Goal = Goal.Name;
			Job.Place = Goal.Place;
			Job.Answer = Order(Unit, Goal, Job.Job, Plan.Index);
			M_LossWatch.RecordOrder(Unit, Goal.Place, M_Seconds);
		}
	}
}

void FCoopParisBots::StepBlindAttack(const UWorld& World, const UCoopParisDirector& Director, const uint8 Player, const TArray<FPlan>& Plans)
{
	// The north goes first to the Arc and nobody else fights there then, so only this group can clear the flag.
	constexpr ECoopParisCrown Crown = ECoopParisCrown::Arc;
	const bool bIsSoviet = (Director.GetStatus()->GetSnapshot().SovietFlags & CoopParis::Bit(Crown)) != 0;
	const ASupplyPoint* const Point = Director.GetMap().GetCrown(Crown);
	if (Player != FRTSMatchSlots::Guest || not M_BlindAttack.GetIsWanted() || not bIsSoviet || not IsValid(Point))
	{
		return;
	}
	TArray<AActor*> Group;
	for (const FPlan& Plan : Plans)
	{
		if (Plan.Goal.Name == CoopParis::Name(Crown) && not Plan.Job->bDefendsHome)
		{
			Group.Add(Plan.Unit);
		}
	}
	M_BlindAttack.TryBegin(World, *Point, Crown, Group, M_Seconds);
}

TArray<FCoopParisBots::FPlan> FCoopParisBots::MakePlans(const UWorld& World, const UCoopParisDirector& Director, const uint8 Player)
{
	TArray<FPlan> Plans;
	int32 Index = 0;
	const FVector Home = Director.GetMap().Starts[Player - 1].GetLocation();
	const FGoal HomeGoal = M_Sides[Player - 1].bIsHomeAlarmed ? FindHomeGoal(World, Home, Player) : FGoal();
	for (TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
	{
		AActor* const Unit = Entry.Key.Get();
		FSoldierJob& Job = Entry.Value;
		++Index;
		if (not RTSFunctionLibrary::RTSIsValid(Unit) || not (Job.bIsReleased || Job.bDefendsHome))
		{
			continue;
		}
		if (Job.Job == EJob::Mechanic)
		{
			CommandMechanic(*Unit, Job, Home, Player);
			continue;
		}
		Plans.Add({Unit, &Job, Job.bDefendsHome ? HomeGoal : ChooseGoal(World, Director, Player, Job.Job), Index});
	}
	return Plans;
}

void FCoopParisBots::ReleaseGroup(const uint8 Player)
{
	TArray<FSoldierJob*> Waiting;
	for (TPair<TWeakObjectPtr<AActor>, FSoldierJob>& Entry : M_Sides[Player - 1].Units)
	{
		if (not Entry.Value.bIsReleased)
		{
			Waiting.Add(&Entry.Value);
		}
	}
	FSide& Side = M_Sides[Player - 1];
	const int32 Group = Side.bHasSetOut ? CoopParisBotsPrivate::AttackGroup : CoopParisBotsPrivate::FirstAttackGroup;
	// Against a nest the whole side gathers at home anyway, against the mother nest at its gathering place.
	if (Waiting.Num() < (Side.Storm.GetIsOn() || M_HeartStorm.GetIsOn() ? 1 : Group))
	{
		return;
	}
	Side.bHasSetOut = true;
	for (FSoldierJob* const Job : Waiting)
	{
		Job->bIsReleased = true;
	}
	UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_SUM t=%.0f group %s units=%d"), M_Seconds,
	       CoopParisBotsPrivate::GetSideName(Player), Waiting.Num());
}

void FCoopParisBots::WatchContact(const UWorld& World, const UCoopParisDirector& Director)
{
	constexpr double ContactCm = 9000.0;
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		FSide& Side = M_Sides[Player - 1];
		const FVector Home = Director.GetMap().Starts[Player - 1].GetLocation();
		const int32 Near = Side.bHasContact ? 0
			: WorldBuilderTestChecks::CountUnitsNear(World, FRTSMatchSlots::Soviet, FVector2D(Home), ContactCm);
		if (Near > 0)
		{
			Side.bHasContact = true;
			UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_LONG t=%.0f first_soviets_near_base bank=%s units=%d"), M_Seconds,
			       CoopParisBotsPrivate::GetSideName(Player), Near);
		}
	}
}

void FCoopParisBots::WatchMatch(const UWorld& World, const UCoopParisDirector& Director)
{
	const FCoopParisSnapshot& Now = Director.GetStatus()->GetSnapshot();
	bool bHasChanged = Now.Phase != M_Last.Phase || Now.PlayerFlags != M_Last.PlayerFlags
		|| Now.SovietFlags != M_Last.SovietFlags || Now.Swallowed != M_Last.Swallowed || Now.Metro != M_Last.Metro
		|| Now.LivingArteries != M_Last.LivingArteries || Now.bIsHeartExposed != M_Last.bIsHeartExposed
		|| Now.Result != M_Last.Result;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		bHasChanged |= Now.Nests[Index].Phase != M_Last.Nests[Index].Phase;
	}
	if (not bHasChanged && M_Seconds < M_NextReport)
	{
		return;
	}
	const auto Count = [&World](const uint8 Player) { return WorldBuilderTestChecks::CountActorsOfPlayer(World, Player); };
	const double Frames = FMath::Max(M_Frames, 1);
	UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_LONG t=%.0f %s phase=%d hold=%.3f loss=%.1f players=%d soviets=%d swallowed=%d "
		       "nests=%d/%d/%d nest_health=%d/%d/%d arteries=%d heart=%d exposed=%d metro=%d hq=%d/%d result=%d units=%d/%d/%d "
		       "busy_ms=%.1f longest_ms=%.1f frames=%d"),
	       M_Seconds, bHasChanged ? TEXT("CHANGE") : TEXT("state"), static_cast<int32>(Now.Phase), Now.Hold, Now.Loss,
	       Now.PlayerFlags, Now.SovietFlags, Now.Swallowed, static_cast<int32>(Now.Nests[0].Phase),
	       static_cast<int32>(Now.Nests[1].Phase), static_cast<int32>(Now.Nests[2].Phase), Now.Nests[0].HealthPercent,
	       Now.Nests[1].HealthPercent, Now.Nests[2].HealthPercent, Now.LivingArteries, Now.HeartPercent, Now.bIsHeartExposed,
	       static_cast<int32>(Now.Metro), Now.HeadquartersPercent[0], Now.HeadquartersPercent[1], static_cast<int32>(Now.Result),
	       Count(FRTSMatchSlots::Host), Count(FRTSMatchSlots::Guest), Count(FRTSMatchSlots::Soviet), M_BusyMs / Frames,
	       M_LongestMs, M_Frames);
	ReportGrowthDamage();
	M_DrainStartedAt = M_DrainStartedAt <= 0.0 && Now.Loss > 0.f ? M_Seconds : M_DrainStartedAt;
	M_DrainEndedAt = M_DrainEndedAt <= 0.0 && Now.Hold <= 0.f ? M_Seconds : M_DrainEndedAt;
	if (M_Seconds >= M_NextTotals || Now.Phase != M_Last.Phase)
	{
		M_NextTotals = M_Seconds + CoopParisBotsPrivate::TotalsSeconds;
		ReportTotals(World);
	}
	M_Last = Now;
	M_NextReport = M_Seconds + CoopParisBotsPrivate::ReportSeconds;
	M_BusyMs = 0.0;
	M_LongestMs = 0.0;
	M_Frames = 0;
}

void FCoopParisBots::RecordDamage(const FMapTestDamageReport& Report)
{
	const AActor* const Victim = Report.Victim.Get();
	const bool bIsOwned = Report.VictimOwner > 0 && Report.VictimOwner < FGrowthDamage::PlayerSlots;
	if (Report.bKilled && bIsOwned && IsValid(Victim))
	{
		FLosses& Losses = M_Losses[Report.VictimOwner];
		const bool bIsVehicle = Victim->IsA<ATankMaster>() && not Victim->IsA<ANomadicVehicle>();
		Losses.Soldiers += Victim->IsA<ASquadUnit>() ? 1 : 0;
		Losses.Vehicles += bIsVehicle ? 1 : 0;
		Losses.VehiclesWithoutShooter += bIsVehicle && Report.AttackingPlayer <= 0 ? 1 : 0;
	}
	if (M_Director.IsValid())
	{
		M_LossWatch.RecordDeath(M_Director->GetMap(), Report);
	}
	const APurpleDeathTarget* const Target = Cast<APurpleDeathTarget>(Victim);
	if (not IsValid(Target) || Target->GetTargetKind() == EPurpleDeathTargetKind::Boil)
	{
		return;
	}
	FGrowthDamage& Damage = M_GrowthDamage.FindOrAdd(Target->GetName());
	const bool bIsKnown = Report.AttackingPlayer > 0 && Report.AttackingPlayer < FGrowthDamage::PlayerSlots;
	Damage.ByPlayer[bIsKnown ? Report.AttackingPlayer : 0] += Report.AppliedDamage;
	Damage.bIsNews = true;
	Damage.FirstHitAt = Damage.FirstHitAt <= 0.0 ? M_Seconds : Damage.FirstHitAt;
	Damage.bIsDead |= Report.bKilled;
}

void FCoopParisBots::ReportGrowthDamage()
{
	for (TPair<FString, FGrowthDamage>& Entry : M_GrowthDamage)
	{
		FGrowthDamage& Damage = Entry.Value;
		if (not Damage.bIsNews)
		{
			continue;
		}
		Damage.bIsNews = false;
		UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_DAMAGE t=%.0f %s south=%.0f north=%.0f soviets=%.0f unknown=%.0f dead=%d under_fire=%.0f"),
		       M_Seconds, *Entry.Key, Damage.ByPlayer[FRTSMatchSlots::Host], Damage.ByPlayer[FRTSMatchSlots::Guest],
		       Damage.ByPlayer[FRTSMatchSlots::Soviet], Damage.ByPlayer[0], Damage.bIsDead ? 1 : 0, M_Seconds - Damage.FirstHitAt);
	}
}

void FCoopParisBots::WatchTick(UWorld& World, const FCoopParisSnapshot& Snapshot)
{
	constexpr double MsPerSecond = 1000.0;
	const double BusyMs = FMath::Max(FApp::GetDeltaTime() - FApp::GetIdleTime(), 0.0) * MsPerSecond;
	M_BusyMs += BusyMs;
	M_LongestMs = FMath::Max(M_LongestMs, BusyMs);
	++M_Frames;
	M_AllFrames.Add(static_cast<float>(BusyMs));
	WatchSlowFrames(World, Snapshot, BusyMs);
	bool bLives = false;
	for (const FCoopParisNestRow& Nest : Snapshot.Nests)
	{
		bLives |= Nest.Phase == ECoopParisNestPhase::Alive;
	}
	if (bLives || Snapshot.Phase == ECoopParisPhase::MotherNest)
	{
		M_GrowthFrames.Add(static_cast<float>(BusyMs));
	}
}

void FCoopParisBots::WatchSlowFrames(UWorld& World, const FCoopParisSnapshot& Snapshot, const double BusyMs)
{
	constexpr double SlowMs = 50.0;
	const bool bIsOver = Snapshot.Phase == ECoopParisPhase::Over;
	// The whole match, because nobody knows before which moment is slow. The file names the work of every frame.
	if (not bM_IsProfiling && not bM_HasProfiled && not bIsOver)
	{
		bM_IsProfiling = true;
		GEngine->Exec(&World, TEXT("csvprofile start"));
	}
	if (bM_IsProfiling && bIsOver)
	{
		bM_IsProfiling = false;
		bM_HasProfiled = true;
		GEngine->Exec(&World, TEXT("csvprofile stop"));
	}
	if (BusyMs >= SlowMs)
	{
		// The time belongs to the frame before this one.
		UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_SLOW t=%.0f busy_ms=%.1f row=%d phase=%d"), M_Seconds, BusyMs,
		       M_AllFrames.Num(), static_cast<int32>(Snapshot.Phase));
	}
}

void FCoopParisBots::WatchCrowns(const FCoopParisSnapshot& Snapshot, const float DeltaTime)
{
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const uint8 Bit = CoopParis::Bit(CoopParis::CrownAt(Index));
		FCrownTime& Time = M_CrownTimes[Index];
		const bool bIsSwallowed = (Snapshot.Swallowed & Bit) != 0;
		const bool bIsPlayers = (Snapshot.PlayerFlags & Bit) != 0;
		const bool bIsSoviet = (Snapshot.SovietFlags & Bit) != 0;
		Time.Swallowed += bIsSwallowed ? DeltaTime : 0.0;
		Time.Players += bIsPlayers && not bIsSwallowed ? DeltaTime : 0.0;
		Time.Soviets += bIsSoviet && not bIsSwallowed ? DeltaTime : 0.0;
		// Between two holders a crown belongs to nobody, which is no change of hands.
		const bool bHasChanged = bIsPlayers ? not Time.bWasPlayers : bIsSoviet && Time.bWasPlayers;
		Time.Changes += bHasChanged ? 1 : 0;
		Time.bWasPlayers = bHasChanged ? bIsPlayers : Time.bWasPlayers;
	}
}

void FCoopParisBots::ReportSovietEconomy(const UWorld& World) const
{
	int32 Refineries = 0;
	int32 Harvesters = 0;
	int32 TrainingPoints = 0;
	int32 BuildingPoints = 0;
	for (TActorIterator<ABuildingExpansion> It(&World); It; ++It)
	{
		const USovietRefineryComponent* const Refinery = It->FindComponentByClass<USovietRefineryComponent>();
		if (not IsValid(Refinery) || not It->IsUnitAlive() || not It->GetIsStanding())
		{
			continue;
		}
		++Refineries;
		Harvesters += Refinery->GetHarvesters().Num();
		TrainingPoints += Refinery->GetTotalTrainingPointsGranted();
		BuildingPoints += Refinery->GetTotalBuildingPointsGranted();
	}
	UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_SUM t=%.0f soviet_economy refineries=%d harvesters=%d training_points=%d building_points=%d"),
	       M_Seconds, Refineries, Harvesters, TrainingPoints, BuildingPoints);
}

void FCoopParisBots::ReportTotals(const UWorld& World)
{
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const FCrownTime& Time = M_CrownTimes[Index];
		UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_SUM t=%.0f crown %s players=%.0f soviets=%.0f swallowed=%.0f changes=%d"),
		       M_Seconds, CoopParis::Name(CoopParis::CrownAt(Index)), Time.Players, Time.Soviets, Time.Swallowed, Time.Changes);
	}
	const UPurpleDeathGrowthSubsystem* const Growth = World.GetSubsystem<UPurpleDeathGrowthSubsystem>();
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest, FRTSMatchSlots::Soviet})
	{
		const FLosses& Losses = M_Losses[Player];
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&World);
		const int32 Fighters = IsValid(Manager) ? SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, Player).Num() : 0;
		UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_SUM t=%.0f player=%d fighters=%d lost soldiers=%d of_these_to_growth=%d vehicles=%d no_shooter=%d"),
		       M_Seconds, Player, Fighters, Losses.Soldiers, IsValid(Growth) ? Growth->GetInfantryLost(Player) : 0, Losses.Vehicles,
		       Losses.VehiclesWithoutShooter);
	}
	ReportSovietEconomy(World);
	M_LossWatch.Report(M_Seconds);
	UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_SUM t=%.0f stood_still=%d guns_seen=%d guns_deployed_on_the_move=%d"), M_Seconds,
	       M_StandWatch.GetCount(), M_GunStates.GetGunsSeen(), M_GunStates.GetGunsDeployedOnTheMove());
	const auto Describe = [](const TArray<float>& Frames)
	{
		if (Frames.IsEmpty())
		{
			return FString(TEXT("none"));
		}
		constexpr double WorstShare = 0.99;
		TArray<float> Sorted = Frames;
		Sorted.Sort();
		return FString::Printf(TEXT("median=%.1f worst_1_percent=%.1f frames=%d"), Sorted[Sorted.Num() / 2],
		                       Sorted[FMath::FloorToInt32((Sorted.Num() - 1) * WorstShare)], Sorted.Num());
	};
	UE_LOG(LogCoopParisBots, Display, TEXT("RTS_PARIS_SUM t=%.0f frame_ms all: %s; nests alive: %s; drain from %.0f to %.0f"),
	       M_Seconds, *Describe(M_AllFrames), *Describe(M_GrowthFrames), M_DrainStartedAt, M_DrainEndedAt);
}

#endif

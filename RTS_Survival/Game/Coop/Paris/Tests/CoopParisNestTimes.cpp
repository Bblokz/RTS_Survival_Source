// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisNestTimes.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "NavigationSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/Tests/PurpleDeathFlameHook.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisStatus.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/WorldBuilder/Tests/WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisNestTimes, Log, All);

namespace CoopParisNestTimesPrivate
{
	constexpr double ClearSeconds = 4.0;
	constexpr double OrderAgainSeconds = 1.0;
	constexpr double LongestTurnSeconds = 180.0;
	constexpr double ClearCm = 8000.0;
	constexpr int32 TurnsPerKind = 2;

	/** A unit to time, and its distance from the middle of the nest. */
	struct FKind
	{
		const TCHAR* Name;
		// INDEX_NONE for the squad, which no training option names.
		int32 Tank;
		double StandCm;
		double SecondStandCm;
	};

	// The light flamethrower reaches 792 cm and the medium one 1320 cm; the nest itself is 330 cm to its side.
	const FKind Kinds[] = {
		{TEXT("flame_squad"), INDEX_NONE, 650.0, 4000.0},
		{TEXT("flame_tank"), static_cast<int32>(ETankSubtype::Tank_PzIII_FLamm), 1000.0, 1000.0},
		{TEXT("panzer_iv"), static_cast<int32>(ETankSubtype::Tank_PzIV_H), 1000.0, 1000.0}};

	const TCHAR* const FlameSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers.Squad_Ger_FlameTroopers_C");

	const FKind& GetKind(const int32 Turn)
	{
		return Kinds[Turn % UE_ARRAY_COUNT(Kinds)];
	}

	UClass* LoadUnitClass(const UWorld& World, const FKind& Kind)
	{
		if (Kind.Tank == INDEX_NONE)
		{
			return TSoftClassPtr<AActor>(FSoftObjectPath(FlameSquad)).LoadSynchronous();
		}
		const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		if (not IsValid(Spawner))
		{
			return nullptr;
		}
		const FTrainingOption Option(EAllUnitType::UNType_Tank, static_cast<uint8>(Kind.Tank));
		return Spawner->GetTrainingOptionClassForPlayer(Option, FRTSMatchSlots::Host).LoadSynchronous();
	}

	APurpleDeathTarget* FindNest(const UWorld& World, const FVector& Place)
	{
		constexpr double SamePlaceCm = 1500.0;
		for (TActorIterator<APurpleDeathNestTarget> It(&World); It; ++It)
		{
			if (RTSFunctionLibrary::RTSIsValid(*It) && FVector::Dist2D(It->GetActorLocation(), Place) < SamePlaceCm)
			{
				return *It;
			}
		}
		return nullptr;
	}

	float GetHealth(const APurpleDeathTarget& Nest)
	{
		const UHealthComponent* const Health = Nest.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	}

	/** What the growth has left of the unit: soldiers of a squad, health of a tank. */
	FString Describe(AActor* const Unit)
	{
		if (const ASquadController* const Squad = Cast<ASquadController>(Unit))
		{
			int32 Living = 0;
			for (ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
			{
				Living += RTSFunctionLibrary::RTSIsValid(Soldier) ? 1 : 0;
			}
			return FString::Printf(TEXT("soldiers=%d"), Living);
		}
		constexpr float Percent = 100.f;
		const UHealthComponent* const Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
		return FString::Printf(TEXT("health=%.0f%%"), IsValid(Health) ? Health->GetHealthPercentage() * Percent : 0.f);
	}
}

int32 FCoopParisNestTimes::CountTurns() const
{
	return CoopParisNestTimesPrivate::TurnsPerKind * UE_ARRAY_COUNT(CoopParisNestTimesPrivate::Kinds);
}

bool FCoopParisNestTimes::GetHasPassed() const
{
	return M_Stage == EStage::Done && M_NestsDown == CountTurns();
}

FCoopParisNestTimes::~FCoopParisNestTimes()
{
	FPurpleDeathFlameHook::OnFlameTick().Remove(M_FlameHandle);
	FDamageMapTestHooks::OnDamageApplied().Remove(M_DeathHandle);
}

void FCoopParisNestTimes::Step(UWorld& World, const UCoopParisDirector& Director, const double Seconds)
{
	const ECoopParisCrown Crown = Director.GetStatus()->GetSnapshot().Nests[0].Crown;
	APurpleDeathTarget* const Nest = CoopParisNestTimesPrivate::FindNest(World, Director.GetMap().GetNest(Crown));
	if (M_Stage == EStage::Done || Nest == nullptr)
	{
		return;
	}
	if (M_NestHealth <= 0.f)
	{
		M_NestHealth = Nest->FindComponentByClass<UHealthComponent>()->GetMaxHealth();
		M_StageSeconds = Seconds;
	}
	M_Nest = Nest;
	Listen();
	DestroyOthers(World, Nest->GetActorLocation());
	switch (M_Stage)
	{
	case EStage::Clear:
		StepClear(World, *Nest, Seconds);
		break;
	case EStage::Order:
		StepOrder(*Nest, Seconds);
		break;
	default:
		StepShoot(*Nest, Seconds);
		break;
	}
	if (M_Turn < CountTurns())
	{
		return;
	}
	M_Stage = EStage::Done;
	// The dead nest tells both games that the case is over.
	World.GetSubsystem<UPurpleDeathGrowthSubsystem>()->KillGrowth(CoopParis::NestId(Crown));
}

void FCoopParisNestTimes::DestroyOthers(const UWorld& World, const FVector& Place) const
{
	TArray<AActor*> Others;
	const auto Note = [this, &Others, &Place](AActor* const Unit)
	{
		const bool bIsOther = RTSFunctionLibrary::RTSIsValid(Unit) && Unit != M_Unit.Get() && not Unit->IsA<ANomadicVehicle>();
		if (bIsOther && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Place) < CoopParisNestTimesPrivate::ClearCm)
		{
			Others.Add(Unit);
		}
	};
	for (TActorIterator<ASquadController> It(&World); It; ++It)
	{
		Note(*It);
	}
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		Note(*It);
	}
	for (AActor* const Unit : Others)
	{
		WorldBuilderTestChecks::DestroyUnit(*Unit);
	}
}

void FCoopParisNestTimes::StepClear(UWorld& World, const APurpleDeathTarget& Nest, const double Seconds)
{
	using namespace CoopParisNestTimesPrivate;
	if (Seconds - M_StageSeconds < ClearSeconds)
	{
		return;
	}
	if (not TrySpawnUnit(World, Nest.GetActorLocation()))
	{
		UE_LOG(LogCoopParisNestTimes, Display, TEXT("RTS_PARIS_NEST turn=%d %s FAILED no unit"), M_Turn, GetKind(M_Turn).Name);
		++M_Turn;
		return;
	}
	M_Stage = EStage::Order;
	M_StageSeconds = Seconds;
	M_NextOrderSeconds = Seconds + OrderAgainSeconds;
}

bool FCoopParisNestTimes::TrySpawnUnit(UWorld& World, const FVector& NestPlace)
{
	using namespace CoopParisNestTimesPrivate;
	constexpr double LiftCm = 100.0;
	const FVector Extent(150.0, 150.0, 1400.0);
	const FKind& Kind = GetKind(M_Turn);
	UClass* const UnitClass = LoadUnitClass(World, Kind);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (UnitClass == nullptr || not IsValid(Navigation))
	{
		return false;
	}
	// Every turn its own side of the nest: the wrecks of the earlier ones stay where they are.
	constexpr double FullCircle = 360.0;
	constexpr int32 Tries = 24;
	const double StandCm = M_Turn < static_cast<int32>(UE_ARRAY_COUNT(Kinds)) ? Kind.StandCm : Kind.SecondStandCm;
	const double FirstYaw = FullCircle * M_Turn / CountTurns();
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		const FVector Outwards = FRotator(0.0, FirstYaw + FullCircle * Try / Tries, 0.0).Vector();
		FNavLocation Spot;
		if (not Navigation->ProjectPointToNavigation(NestPlace + Outwards * StandCm, Spot, Extent))
		{
			continue;
		}
		const FTransform Place((-Outwards).Rotation(), Spot.Location + FVector::UpVector * LiftCm);
		AActor* const Unit = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, UnitClass, Place, FRTSMatchSlots::Host);
		if (IsValid(Unit))
		{
			M_Unit = Unit;
			return true;
		}
	}
	return false;
}

void FCoopParisNestTimes::StepOrder(APurpleDeathTarget& Nest, const double Seconds)
{
	using namespace CoopParisNestTimesPrivate;
	AActor* const Unit = M_Unit.Get();
	if (Seconds - M_StageSeconds > LongestTurnSeconds || not IsValid(Unit))
	{
		EndTurn(Nest, Seconds, false);
		return;
	}
	const ASquadController* const Squad = Cast<ASquadController>(Unit);
	const bool bIsReady = Squad == nullptr || Squad->GetIsSquadFullyLoadedAndInitialized();
	// A player cannot click what is hidden either.
	const bool bCanAttack = bIsReady && RTSFunctionLibrary::RTSIsVisibleTarget(&Nest, FRTSMatchSlots::Host);
	if (Seconds < M_NextOrderSeconds || not bCanAttack)
	{
		return;
	}
	M_NextOrderSeconds = Seconds + OrderAgainSeconds;
	ICommands* const Commands = Cast<ICommands>(Unit);
	constexpr bool bReplacesOrders = true;
	if (Commands == nullptr || Commands->AttackActor(&Nest, bReplacesOrders) != ECommandQueueError::NoError)
	{
		return;
	}
	constexpr float Doubled = 2.f;
	constexpr float Unhurt = 1.f;
	Nest.SetHealth(Doubled * M_NestHealth, Unhurt);
	M_Stage = EStage::Shoot;
	M_StageSeconds = Seconds;
	M_FirstHitSeconds = 0.0;
	UE_LOG(LogCoopParisNestTimes, Display, TEXT("RTS_PARIS_NEST turn=%d %s start metres=%.1f nest_health=%.0f gives_cover=%d %s"), M_Turn,
	       GetKind(M_Turn).Name, FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Nest.GetActorLocation()) / 100.0,
	       M_NestHealth, not Nest.ActorHasTag(RTSCoverFinderConstants::NoCoverActorTag), *Describe(Unit));
}

void FCoopParisNestTimes::StepShoot(APurpleDeathTarget& Nest, const double Seconds)
{
	using namespace CoopParisNestTimesPrivate;
	const float Health = GetHealth(Nest);
	constexpr float Doubled = 2.f;
	if (M_FirstHitSeconds <= 0.0 && Health < Doubled * M_NestHealth)
	{
		M_FirstHitSeconds = Seconds;
	}
	LogSoldiers(Nest, Seconds);
	const bool bIsNestDown = Health <= M_NestHealth;
	const bool bIsUnitLost = not RTSFunctionLibrary::RTSIsValid(M_Unit.Get());
	if (bIsNestDown || bIsUnitLost || Seconds - M_StageSeconds > LongestTurnSeconds)
	{
		EndTurn(Nest, Seconds, bIsNestDown);
		return;
	}
	if (Seconds >= M_NextOrderSeconds && SkirmishUnitOrders::GetIsFreeForOrders(*M_Unit))
	{
		// It has dropped the attack; a player would click again.
		M_NextOrderSeconds = Seconds + OrderAgainSeconds;
		Cast<ICommands>(M_Unit.Get())->AttackActor(&Nest, true);
	}
}

void FCoopParisNestTimes::Listen()
{
	if (M_FlameHandle.IsValid())
	{
		return;
	}
	M_FlameHandle = FPurpleDeathFlameHook::OnFlameTick().AddRaw(this, &FCoopParisNestTimes::LogFlame);
	M_DeathHandle = FDamageMapTestHooks::OnDamageApplied().AddRaw(this, &FCoopParisNestTimes::LogDeath);
}

void FCoopParisNestTimes::LogSoldiers(const APurpleDeathTarget& Nest, const double Seconds)
{
	constexpr double LogEverySeconds = 2.0;
	constexpr float Percent = 100.f;
	const ASquadController* const Squad = Cast<ASquadController>(M_Unit.Get());
	if (not IsValid(Squad) || Seconds < M_NextSoldiersSeconds)
	{
		return;
	}
	M_NextSoldiersSeconds = Seconds + LogEverySeconds;
	const UPurpleDeathGrowthSubsystem* const Growth = Nest.GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const FVector Middle = Nest.GetActorLocation();
	for (ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		if (not RTSFunctionLibrary::RTSIsValid(Soldier))
		{
			continue;
		}
		const FVector Place = Soldier->GetActorLocation();
		const UHealthComponent* const Health = Soldier->FindComponentByClass<UHealthComponent>();
		UE_LOG(LogCoopParisNestTimes, Display,
		       TEXT("RTS_PARIS_SOLDIER t=%.2f turn=%d %s at=(%.0f,%.0f,%.0f) flat=%.0f straight=%.0f health=%.0f%% growth=%d speed=%.0f"),
		       Nest.GetWorld()->GetTimeSeconds(), M_Turn, *Soldier->GetName(), Place.X, Place.Y, Place.Z,
		       FVector::Dist2D(Place, Middle), FVector::Dist(Place, Middle),
		       IsValid(Health) ? Health->GetHealthPercentage() * Percent : -1.f, Growth->IsCovered(Place),
		       Soldier->GetVelocity().Size());
	}
}

ASquadUnit* FCoopParisNestTimes::FindSoldierAt(const FVector& Place) const
{
	// A muzzle is this close to the soldier that carries it.
	constexpr double ReachCm = 250.0;
	const ASquadController* const Squad = Cast<ASquadController>(M_Unit.Get());
	ASquadUnit* Nearest = nullptr;
	double Shortest = ReachCm;
	if (not IsValid(Squad))
	{
		return nullptr;
	}
	for (ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		const double Distance = IsValid(Soldier) ? FVector::Dist(Soldier->GetActorLocation(), Place) : ReachCm;
		Nearest = Distance < Shortest ? Soldier : Nearest;
		Shortest = FMath::Min(Distance, Shortest);
	}
	return Nearest;
}

void FCoopParisNestTimes::LogFlame(const FVector& Muzzle, const FVector& Direction, const float RangeCm) const
{
	const APurpleDeathTarget* const Nest = M_Nest.Get();
	ASquadUnit* const Soldier = FindSoldierAt(Muzzle);
	if (not IsValid(Nest) || Soldier == nullptr)
	{
		return;
	}
	// The same two ends as UWeaponStateFlameThrower::DispatchIterationTraces makes for its middle ray.
	constexpr float LowerShare = 0.2f;
	const FVector Aim = Direction.GetSafeNormal();
	const FVector Flat = FRotator(0.0, Aim.Rotation().Yaw, 0.0).Vector();
	const FVector Level = Muzzle + Flat * (RangeCm / FMath::Max(FVector::DotProduct(Flat, Aim), UE_KINDA_SMALL_NUMBER));
	const FVector Lower = Level - FVector::UpVector * (RangeCm * LowerShare);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ParisNestTimes), false, Soldier);
	const auto Describe = [Nest, &Muzzle, &Query](const FVector& End)
	{
		TArray<FHitResult> Hits;
		Nest->GetWorld()->LineTraceMultiByChannel(Hits, Muzzle, End, COLLISION_TRACE_HUMAN_WEAPONS, Query);
		const FHitResult First = Hits.IsEmpty() ? FHitResult() : Hits[0];
		const bool bHitsNest = Hits.ContainsByPredicate([Nest](const FHitResult& Hit) { return Hit.GetActor() == Nest; });
		return FString::Printf(TEXT("end=(%.0f,%.0f,%.0f) first=%s.%s after=%.0f inside=%d nest=%d"), End.X, End.Y, End.Z,
		                       *GetNameSafe(First.GetActor()), *GetNameSafe(First.GetComponent()), First.Distance,
		                       First.bStartPenetrating, bHitsNest);
	};
	const FVector Middle = Nest->GetActorLocation();
	const double ToNest = (Middle - Muzzle).Rotation().Yaw;
	const USkeletalMeshComponent* const Body = Soldier->GetMesh();
	// The muzzle only follows the aim while the bones are refreshed, which by default needs a drawn soldier.
	UE_LOG(LogCoopParisNestTimes, Display, TEXT("RTS_PARIS_AIM t=%.2f turn=%d %s muzzle_off=%.0f body_off=%.0f drawn=%d bones=%d"),
	       Nest->GetWorld()->GetTimeSeconds(), M_Turn, *Soldier->GetName(),
	       FRotator::NormalizeAxis(Aim.Rotation().Yaw - ToNest), FRotator::NormalizeAxis(Soldier->GetActorRotation().Yaw - ToNest),
	       IsValid(Body) && Body->bRecentlyRendered, IsValid(Body) ? int32(Body->VisibilityBasedAnimTickOption) : -1);
	UE_LOG(LogCoopParisNestTimes, Display,
	       TEXT("RTS_PARIS_FLAME t=%.2f turn=%d %s muzzle=(%.0f,%.0f,%.0f) flat=%.0f pitch=%.0f box=%.0f..%.0f level %s lower %s"),
	       Nest->GetWorld()->GetTimeSeconds(), M_Turn, *Soldier->GetName(), Muzzle.X, Muzzle.Y, Muzzle.Z,
	       FVector::Dist2D(Muzzle, Middle), Aim.Rotation().Pitch, Middle.Z - Nest->GetHalfSize().Z,
	       Middle.Z + Nest->GetHalfSize().Z, *Describe(Level), *Describe(Lower));
}

void FCoopParisNestTimes::LogDeath(const FMapTestDamageReport& Report) const
{
	const ASquadUnit* const Soldier = Cast<ASquadUnit>(Report.Victim.Get());
	const ASquadController* const Squad = Cast<ASquadController>(M_Unit.Get());
	if (not Report.bKilled || Soldier == nullptr || not IsValid(Squad) || not Squad->GetSquadUnitsForNetRoster().Contains(Soldier))
	{
		return;
	}
	// Damage of the growth names no attacker.
	UE_LOG(LogCoopParisNestTimes, Display, TEXT("RTS_PARIS_SOLDIER_DEAD t=%.2f turn=%d %s player=%d by=%s"),
	       Soldier->GetWorld()->GetTimeSeconds(), M_Turn, *Soldier->GetName(), Report.AttackingPlayer,
	       *GetNameSafe(Report.AttackingActor.Get()));
}

void FCoopParisNestTimes::EndTurn(const APurpleDeathTarget& Nest, const double Seconds, const bool bIsNestDown)
{
	using namespace CoopParisNestTimesPrivate;
	AActor* const Unit = M_Unit.Get();
	M_NestsDown += bIsNestDown ? 1 : 0;
	const double FromHit = M_FirstHitSeconds > 0.0 ? Seconds - M_FirstHitSeconds : -1.0;
	const double Metres = IsValid(Unit)
		? FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Nest.GetActorLocation()) / 100.0 : -1.0;
	UE_LOG(LogCoopParisNestTimes, Display, TEXT("RTS_PARIS_NEST turn=%d %s end %s from_order=%.1f from_first_hit=%.1f metres=%.1f %s"),
	       M_Turn, GetKind(M_Turn).Name, bIsNestDown ? TEXT("down") : TEXT("FAILED"), Seconds - M_StageSeconds, FromHit, Metres,
	       *Describe(Unit));
	if (RTSFunctionLibrary::RTSIsValid(Unit))
	{
		WorldBuilderTestChecks::DestroyUnit(*Unit);
	}
	M_Unit = nullptr;
	++M_Turn;
	M_Stage = EStage::Clear;
	M_StageSeconds = Seconds;
}

#endif

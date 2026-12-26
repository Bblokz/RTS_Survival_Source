// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisStuckTest.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/SlateWrapperTypes.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/Tests/SquadStrandTestHelpers.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/WorldBuilder/Tests/WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisStuck, Log, All);

namespace CoopParisStuckTestPrivate
{
	constexpr double HeldSeconds = 45.0;
	// A unit in a fight shifts a little; one that closes in moves much further in this time.
	constexpr double StandsStillCm = 300.0;
	constexpr double ArrivedCm = 2500.0;
	constexpr double RoundLimitSeconds = 240.0;
	constexpr double LogSeconds = 5.0;
	constexpr double SovietLogSeconds = 20.0;
	constexpr double SovietReachCm = 7000.0;
	constexpr double CmPerMetre = 100.0;

	const TCHAR* const Squad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers.Squad_Ger_SturmPioneers_C");
	const TCHAR* const Pak = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak38_50mm/Ger_SquadTW_Pak38.Ger_SquadTW_Pak38_C");

	float GetHealth(const AActor* const Actor)
	{
		const UHealthComponent* const Health = IsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		return IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	}

	TArray<ASquadUnit*> GetSoldiers(const AActor* const Unit)
	{
		const ASquadController* const SquadUnit = Cast<ASquadController>(Unit);
		return IsValid(SquadUnit)
			? SquadUnit->GetSquadUnitsForNetRoster().FilterByPredicate(
				[](ASquadUnit* const Soldier) { return RTSFunctionLibrary::RTSIsValid(Soldier); })
			: TArray<ASquadUnit*>();
	}

	/** The fight is not the point here: the units must live long enough to stand still. */
	void Heal(const AActor& Unit)
	{
		TArray<const AActor*> Bodies = {&Unit};
		Bodies.Append(GetSoldiers(&Unit));
		for (const AActor* const Body : Bodies)
		{
			UHealthComponent* const Health = Body->FindComponentByClass<UHealthComponent>();
			if (IsValid(Health))
			{
				Health->Heal(Health->GetMaxHealth());
			}
		}
	}

	/** A squad has arrived with its last soldier, not with its average. */
	double GetFurthestCm(AActor& Unit, const FVector& Goal)
	{
		double Furthest = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Goal);
		for (const ASquadUnit* const Soldier : GetSoldiers(&Unit))
		{
			Furthest = FMath::Max(Furthest, FVector::Dist2D(Soldier->GetActorLocation(), Goal));
		}
		return Furthest;
	}

	TArray<UWeaponState*> GetWeapons(AActor& Unit)
	{
		TArray<UWeaponState*> Weapons;
		if (const ATankMaster* const Tank = Cast<ATankMaster>(&Unit))
		{
			for (ACPPTurretsMaster* const Turret : Tank->GetTurrets())
			{
				Weapons.Append(IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>());
			}
		}
		if (const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(&Unit))
		{
			ATeamWeapon* const Gun = Crew->GetControlledTeamWeaponNoReport();
			Weapons.Append(IsValid(Gun) ? Gun->GetWeapons() : TArray<UWeaponState*>());
		}
		for (const ASquadUnit* const Soldier : GetSoldiers(&Unit))
		{
			AInfantryWeaponMaster* const Weapon = Soldier->GetInfantryWeapon();
			Weapons.Append(IsValid(Weapon) ? Weapon->GetWeapons() : TArray<UWeaponState*>());
		}
		return Weapons;
	}

	/** @return The longest reach of its weapons; a target further off is a case of its own. */
	double GetReachCm(AActor& Unit)
	{
		double Reach = 0.0;
		for (const UWeaponState* const Weapon : GetWeapons(Unit))
		{
			Reach = IsValid(Weapon) ? FMath::Max(Reach, static_cast<double>(Weapon->GetRange())) : Reach;
		}
		return Reach;
	}
}

FString CoopParisLineOfFire::FindBlocker(AActor& Unit, const AActor& Target)
{
	const FVector Gun(0.0, 0.0, 150.0);
	// A soldier's origin is his middle, a vehicle's its underside.
	const FVector Body(0.0, 0.0, Target.IsA<ASquadUnit>() ? 0.0 : 100.0);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CoopParisLineOfFire), false, &Unit);
	TArray<AActor*> Own;
	Unit.GetAttachedActors(Own);
	Query.AddIgnoredActors(Own);
	for (const ASquadUnit* const Soldier : CoopParisStuckTestPrivate::GetSoldiers(&Unit))
	{
		Query.AddIgnoredActor(Soldier);
	}
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Query, Player);
	FHitResult Hit;
	const FVector From = SkirmishUnitOrders::GetUnitLocation(Unit) + Gun;
	const FVector To = Target.GetActorLocation() + Body;
	if (not Unit.GetWorld()->LineTraceSingleByChannel(Hit, From, To, FRTSPlayerCollision::GetWeaponTraceChannel(Player), Query))
	{
		return FString();
	}
	const AActor* const Struck = Hit.GetActor();
	const bool bIsTarget = Struck == &Target || (IsValid(Struck) && Struck->IsAttachedTo(&Target));
	return bIsTarget ? FString()
		: FString::Printf(TEXT("%s/%s_after_%.0fm_z%.0f"), *GetNameSafe(Struck), *GetNameSafe(Hit.GetComponent()),
		                  Hit.Distance / CoopParisStuckTestPrivate::CmPerMetre, Hit.ImpactPoint.Z);
}

void FCoopParisStuckTest::ClearSoviets(const UWorld& World, const FVector& Place, const double RadiusCm) const
{
	TArray<AActor*> Found;
	const auto Note = [&Found, &Place, RadiusCm](AActor* const Unit)
	{
		const bool bIsSoviet = RTSFunctionLibrary::RTSIsValid(Unit) && not Unit->IsA<ANomadicVehicle>()
			&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == FRTSMatchSlots::Soviet;
		if (bIsSoviet && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Place) < RadiusCm)
		{
			Found.Add(Unit);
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
	for (AActor* const Unit : Found)
	{
		WorldBuilderTestChecks::DestroyUnit(*Unit);
	}
}

void FCoopParisStuckTest::AddRunners(UWorld& World, const TCHAR* const Side, const FVector& From, const FVector& Goal)
{
	using namespace CoopParisStuckTestPrivate;
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Spawner) || not IsValid(Navigation))
	{
		++M_Failed;
		return;
	}
	const FTrainingOption Tank(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_H));
	const TPair<const TCHAR*, UClass*> Kinds[] = {
		{TEXT("squad"), TSoftClassPtr<AActor>(FSoftObjectPath(Squad)).LoadSynchronous()},
		{TEXT("panzer_iv"), Spawner->GetTrainingOptionClassForPlayer(Tank, FRTSMatchSlots::Host).LoadSynchronous()},
		{TEXT("pak38"), TSoftClassPtr<AActor>(FSoftObjectPath(Pak)).LoadSynchronous()}};
	constexpr double ApartCm = 1100.0;
	constexpr double LiftCm = 100.0;
	const FVector Extent(400.0, 400.0, 400.0);
	const FVector Ahead = (Goal - From).GetSafeNormal2D();
	const FVector Sideways(-Ahead.Y, Ahead.X, 0.0);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Kinds); ++Index)
	{
		FNavLocation Spot;
		const bool bHasSpot = Navigation->ProjectPointToNavigation(From + Sideways * ApartCm * (Index - 1), Spot, Extent);
		AActor* const Unit = bHasSpot && Kinds[Index].Value != nullptr
			? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Kinds[Index].Value,
			                                            FTransform(Ahead.Rotation(), Spot.Location + FVector::UpVector * LiftCm), FRTSMatchSlots::Host)
			: nullptr;
		FRunner& Runner = M_Runners.AddDefaulted_GetRef();
		Runner.Name = FString(Side) + TEXT("_") + Kinds[Index].Key;
		Runner.Unit = Unit;
	}
}

void FCoopParisStuckTest::BeginRound(UWorld& World, const UCoopParisDirector& Director, const double Seconds)
{
	const FCoopParisMap& Map = Director.GetMap();
	const FVector Goal = Map.GetCrownLocation(ECoopParisCrown::Arc);
	const FVector South = Map.GetCrownLocation(ECoopParisCrown::Invalides);
	const FVector North = Map.Starts[FRTSMatchSlots::Guest - 1].GetLocation();
	constexpr double StartClearCm = 7000.0;
	ClearSoviets(World, South, StartClearCm);
	if (M_Round > 0)
	{
		const double Reach = 2.0 * UCoopParisData::Load()->Metro.HoldRadiusCm;
		ClearSoviets(World, Map.Metro, Reach);
	}
	M_Runners.Empty();
	AddRunners(World, TEXT("south"), South, Goal);
	// Clear of the headquarters and its buildings.
	constexpr double AheadOfBaseCm = 6000.0;
	AddRunners(World, TEXT("north"), North + (Goal - North).GetSafeNormal2D() * AheadOfBaseCm, Goal);
	M_RoundSeconds = Seconds;
	bM_IsRunning = true;
	UE_LOG(LogCoopParisStuck, Display, TEXT("RTS_PARIS_HELDTEST round=%d start metro_guards=%d units=%d"), M_Round, M_Round == 0 ? 1 : 0,
	       M_Runners.Num());
}

void FCoopParisStuckTest::StrandOne(const FRunner& Runner) const
{
	// In the second round one soldier starts where there is no path, so that the guest too sees how he comes back.
	const TArray<ASquadUnit*> Soldiers = CoopParisStuckTestPrivate::GetSoldiers(Runner.Unit.Get());
	if (M_Round == 0 || Runner.Name != TEXT("south_squad") || Soldiers.IsEmpty())
	{
		return;
	}
	const FVector Aside(0.0, 1800.0, 0.0);
	const FVector Extent(800.0, 800.0, 600.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Runner.Unit->GetWorld());
	FNavLocation Spot;
	if (IsValid(Navigation) && Navigation->ProjectPointToNavigation(Soldiers.Last()->GetActorLocation() + Aside, Spot, Extent))
	{
		if (AActor* const Block = SquadStrandTestHelpers::StrandOnBlock(*Runner.Unit->GetWorld(), {Soldiers.Last()}, Spot.Location))
		{
			SquadStrandTestHelpers::WallIn(*Block);
		}
	}
}

void FCoopParisJumpWatch::Step(const UWorld& World, const FVector& Near)
{
	constexpr double NearCm = 6000.0;
	// The block is 5 m high and beside the squad: whoever leaves it falls this far or jumps.
	constexpr double DropCm = 300.0;
	constexpr double SlideCm = 60.0;
	for (TActorIterator<ASquadUnit> It(&World); It; ++It)
	{
		const FVector Now = It->GetActorLocation();
		const FVector Before = M_Places.FindOrAdd(*It, Now);
		M_Places[*It] = Now;
		const double Drop = Before.Z - Now.Z;
		if (It->IsHidden() || Drop < SlideCm || FVector::Dist2D(Before, Near) > NearCm)
		{
			continue;
		}
		M_Jumps += Drop > DropCm ? 1 : 0;
		M_SlideFrames += Drop > DropCm ? 0 : 1;
		UE_LOG(LogCoopParisStuck, Display, TEXT("RTS_PARIS_HELDTEST guest sees %s go from %s to %s in one frame"), *It->GetName(),
		       *Before.ToCompactString(), *Now.ToCompactString());
	}
}

bool FCoopParisStuckTest::TryOrder(FRunner& Runner, const FVector& Goal) const
{
	AActor* const Unit = Runner.Unit.Get();
	const ASquadController* const Squad = Cast<ASquadController>(Unit);
	ICommands* const Commands = Cast<ICommands>(Unit);
	if (Commands == nullptr || (IsValid(Squad) && not Squad->GetIsSquadFullyLoadedAndInitialized()))
	{
		return false;
	}
	StrandOne(Runner);
	constexpr bool bReplacesOrders = true;
	Runner.bIsOrdered = Commands->AttackMoveToLocation(Goal, bReplacesOrders, FRotator::ZeroRotator) == ECommandQueueError::NoError;
	return Runner.bIsOrdered;
}

void FCoopParisStuckTest::CountShots(FRunner& Runner) const
{
	for (UWeaponState* const Weapon : CoopParisStuckTestPrivate::GetWeapons(*Runner.Unit))
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		const int32 Now = Weapon->GetCurrentMagCapacity();
		int32& Before = Runner.Magazines.FindOrAdd(Weapon, Now);
		// A reload fills the magazine; only a smaller number is a shot.
		const int32 Fired = FMath::Max(0, Before - Now);
		Runner.Shots += Fired;
		Runner.ShotsAtTarget += Runner.Target.IsValid() ? Fired : 0;
		Before = Now;
	}
}

void FCoopParisStuckTest::StepRunner(FRunner& Runner, const FVector& Goal, const double Seconds) const
{
	using namespace CoopParisStuckTestPrivate;
	AActor* const Unit = Runner.Unit.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Unit))
	{
		if (Runner.End != EEnd::Lost)
		{
			LogDeath(Runner, Seconds);
		}
		Runner.End = EEnd::Lost;
		return;
	}
	Heal(*Unit);
	// At once, while the soldiers still drop to the ground: whoever finds no path then has to follow later.
	if (not Runner.bIsOrdered && not TryOrder(Runner, Goal))
	{
		return;
	}
	CountShots(Runner);
	const FVector Place = SkirmishUnitOrders::GetUnitLocation(*Unit);
	if (Runner.StoodSince <= 0.0 || FVector::Dist2D(Place, Runner.StoodAt) >= StandsStillCm)
	{
		Runner.StoodAt = Place;
		Runner.StoodSince = Seconds;
	}
	AActor* const Target = Cast<ICommands>(Unit)->GetActiveCommandTargetActor();
	const float TargetHealth = GetHealth(Target);
	const bool bIsSameStandstill = Runner.HeldSince > 0.0 && Target == Runner.Target.Get()
		&& FVector::Dist2D(Place, Runner.HeldAt) < StandsStillCm && TargetHealth >= Runner.TargetHealth;
	if (not bIsSameStandstill)
	{
		Runner.ShotsAtTarget = 0;
		Runner.Target = Target;
		Runner.HeldAt = Place;
		Runner.TargetHealth = TargetHealth;
		Runner.HeldSince = Seconds;
	}
	const bool bIsHeld = Seconds - Runner.HeldSince > HeldSeconds;
	Runner.End = bIsHeld ? EEnd::Held : EEnd::Runs;
	Runner.End = GetFurthestCm(*Unit, Goal) < ArrivedCm ? EEnd::Arrived : Runner.End;
	Runner.bWasHeld |= Runner.End == EEnd::Held;
}

FCoopParisStuckTest::~FCoopParisStuckTest()
{
	FDamageMapTestHooks::OnDamageApplied().Remove(M_DamageHandle);
}

void FCoopParisStuckTest::RecordHit(const FMapTestDamageReport& Report)
{
	constexpr double KeepSeconds = 2.0;
	const AActor* const Victim = Report.Victim.Get();
	FRunner* const Runner = IsValid(Victim) ? M_Runners.FindByPredicate([Victim](const FRunner& Entry)
	{
		const AActor* const Unit = Entry.Unit.Get();
		return Unit == Victim || CoopParisStuckTestPrivate::GetSoldiers(Unit).ContainsByPredicate(
			[Victim](const ASquadUnit* const Soldier) { return Soldier == Victim; });
	}) : nullptr;
	if (Runner == nullptr)
	{
		return;
	}
	Runner->Hits.RemoveAll([this](const FHit& Hit) { return M_Now - Hit.Seconds > KeepSeconds; });
	const UHealthComponent* const Health = Victim->FindComponentByClass<UHealthComponent>();
	Runner->Hits.Add({M_Now, Report.AppliedDamage,
		FString::Printf(TEXT("%s frame=%llu damage=%.0f of=%.0f killed=%d by=%s player=%d"), *Victim->GetName(), GFrameCounter, Report.AppliedDamage,
		                IsValid(Health) ? Health->GetMaxHealth() : 0.f, Report.bKilled ? 1 : 0, *GetNameSafe(Report.AttackingActor.Get()),
		                Report.AttackingPlayer)});
}

void FCoopParisStuckTest::LogDeath(const FRunner& Runner, const double Seconds) const
{
	float Damage = 0.f;
	for (const FHit& Hit : Runner.Hits)
	{
		Damage += Hit.Damage;
	}
	UE_LOG(LogCoopParisStuck, Display,
	       TEXT("RTS_PARIS_HELDTEST round=%d death t=%.0f %s stood=%.0f without_effect=%.0f was_held=%d at=(%.0f,%.0f) hits=%d damage=%.0f"), M_Round,
	       Seconds - M_RoundSeconds, *Runner.Name, Seconds - Runner.StoodSince, Seconds - Runner.HeldSince, Runner.bWasHeld ? 1 : 0,
	       Runner.StoodAt.X, Runner.StoodAt.Y, Runner.Hits.Num(), Damage);
	for (const FHit& Hit : Runner.Hits)
	{
		UE_LOG(LogCoopParisStuck, Display, TEXT("RTS_PARIS_HELDTEST round=%d death %s hit %.2f s before: %s"), M_Round, *Runner.Name,
		       Seconds - Hit.Seconds, *Hit.Text);
	}
}

namespace CoopParisStuckTestPrivate
{
	/** @return The state of a gun and its crew as ETeamWeaponState, -1 for any other unit. */
	int32 GetGunState(const AActor& Unit)
	{
		const ATeamWeaponController* const Gun = Cast<ATeamWeaponController>(&Unit);
		return IsValid(Gun) ? static_cast<int32>(Gun->GetTeamWeaponState()) : -1;
	}
}

void FCoopParisStuckTest::LogRunner(const FRunner& Runner, const FVector& Goal, const double Seconds, const TCHAR* const Moment) const
{
	using namespace CoopParisStuckTestPrivate;
	constexpr const TCHAR* Ends[] = {TEXT("runs"), TEXT("arrived"), TEXT("HELD"), TEXT("lost")};
	AActor* const Unit = Runner.Unit.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Unit))
	{
		UE_LOG(LogCoopParisStuck, Display, TEXT("RTS_PARIS_HELDTEST round=%d %s t=%.0f %s lost"), M_Round, Moment, Seconds - M_RoundSeconds,
		       *Runner.Name);
		return;
	}
	const FVector At = SkirmishUnitOrders::GetUnitLocation(*Unit);
	FString Aim = TEXT("target=none");
	if (const AActor* const Target = Runner.Target.Get())
	{
		const FVector There = Target->GetActorLocation();
		const FString Blocker = CoopParisLineOfFire::FindBlocker(*Unit, *Target);
		Aim = FString::Printf(TEXT("target=%s owner=%d health=%.0f there=(%.0f,%.0f,%.0f) distance=%.1fm reach=%.1fm since=%.0f shots=%d line=%s"),
		                      *Target->GetName(), FRTSPlayers::GetOwningPlayerOfActor(Target), GetHealth(Target), There.X, There.Y, There.Z,
		                      FVector::Dist(At, There) / CmPerMetre, GetReachCm(*Unit) / CmPerMetre, Seconds - Runner.HeldSince, Runner.ShotsAtTarget,
		                      Blocker.IsEmpty() ? TEXT("clear") : *Blocker);
	}
	UE_LOG(LogCoopParisStuck, Display, TEXT("RTS_PARIS_HELDTEST round=%d %s t=%.0f %s %s at=(%.0f,%.0f,%.0f) to_goal=%.0fm furthest=%.0fm command=%d gun=%d all_shots=%d %s"),
	       M_Round, Moment, Seconds - M_RoundSeconds, *Runner.Name, Ends[static_cast<int32>(Runner.End)], At.X, At.Y, At.Z,
	       FVector::Dist2D(At, Goal) / CmPerMetre, GetFurthestCm(*Unit, Goal) / CmPerMetre,
	       static_cast<int32>(Cast<ICommands>(Unit)->GetActiveCommandID()), GetGunState(*Unit), Runner.Shots, *Aim);
}

void FCoopParisStuckTest::LogSoviets(const UWorld& World, const double Seconds) const
{
	using namespace CoopParisStuckTestPrivate;
	const auto Log = [this, Seconds](AActor* const Unit)
	{
		const bool bIsSoviet = RTSFunctionLibrary::RTSIsValid(Unit)
			&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == FRTSMatchSlots::Soviet;
		ICommands* const Commands = bIsSoviet ? Cast<ICommands>(Unit) : nullptr;
		if (Commands == nullptr)
		{
			return;
		}
		const FVector At = SkirmishUnitOrders::GetUnitLocation(*Unit);
		const bool bIsNear = M_Runners.ContainsByPredicate([&At](const FRunner& Runner)
		{
			return Runner.Unit.IsValid() && FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Runner.Unit), At) < SovietReachCm;
		});
		if (not bIsNear)
		{
			return;
		}
		const AActor* const Target = Commands->GetActiveCommandTargetActor();
		UE_LOG(LogCoopParisStuck, Display,
		       TEXT("RTS_PARIS_HELDTEST round=%d soviet t=%.0f %s at=(%.0f,%.0f,%.0f) command=%d target=%s distance=%.1fm reach=%.1fm line=%s"),
		       M_Round, Seconds - M_RoundSeconds, *Unit->GetName(), At.X, At.Y, At.Z, static_cast<int32>(Commands->GetActiveCommandID()),
		       *GetNameSafe(Target), IsValid(Target) ? FVector::Dist(At, Target->GetActorLocation()) / CmPerMetre : -1.0,
		       GetReachCm(*Unit) / CmPerMetre,
		       IsValid(Target) ? *CoopParisLineOfFire::FindBlocker(*Unit, *Target) : TEXT("no_order"));
	};
	for (TActorIterator<ASquadController> It(&World); It; ++It)
	{
		Log(*It);
	}
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		Log(*It);
	}
}

void FCoopParisStuckTest::EndRound(const FVector& Goal, const double Seconds)
{
	// One who dies in a fight was not stuck. When nobody is left, nothing was tested.
	const bool bAnyoneLeft = M_Runners.ContainsByPredicate([](const FRunner& Runner) { return Runner.End != EEnd::Lost; });
	M_Failed += bAnyoneLeft ? 0 : 1;
	for (const FRunner& Runner : M_Runners)
	{
		LogRunner(Runner, Goal, Seconds, TEXT("end"));
		M_Failed += Runner.bWasHeld ? 1 : 0;
		if (RTSFunctionLibrary::RTSIsValid(Runner.Unit.Get()))
		{
			WorldBuilderTestChecks::DestroyUnit(*Runner.Unit);
		}
	}
	M_Runners.Empty();
	bM_IsRunning = false;
	++M_Round;
}

void FCoopParisStuckTest::Step(UWorld& World, const UCoopParisDirector& Director, const double Seconds)
{
	using namespace CoopParisStuckTestPrivate;
	if (GetIsDone())
	{
		return;
	}
	M_Now = Seconds;
	if (not M_DamageHandle.IsValid())
	{
		M_DamageHandle = FDamageMapTestHooks::OnDamageApplied().AddRaw(this, &FCoopParisStuckTest::RecordHit);
	}
	if (not bM_IsRunning)
	{
		BeginRound(World, Director, Seconds);
		return;
	}
	M_GunStates.Step(World, Seconds);
	const FVector Goal = Director.GetMap().GetCrownLocation(ECoopParisCrown::Arc);
	for (FRunner& Runner : M_Runners)
	{
		StepRunner(Runner, Goal, Seconds);
	}
	if (Seconds >= M_NextLogSeconds)
	{
		M_NextLogSeconds = Seconds + LogSeconds;
		for (const FRunner& Runner : M_Runners)
		{
			LogRunner(Runner, Goal, Seconds, TEXT("state"));
		}
	}
	if (Seconds >= M_NextSovietLogSeconds)
	{
		M_NextSovietLogSeconds = Seconds + SovietLogSeconds;
		LogSoviets(World, Seconds);
	}
	const bool bAnyRuns = M_Runners.ContainsByPredicate([](const FRunner& Runner) { return Runner.End == EEnd::Runs; });
	if (not bAnyRuns || Seconds - M_RoundSeconds > RoundLimitSeconds)
	{
		EndRound(Goal, Seconds);
	}
}

#endif

// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDReachMapTest.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PDTrueGap.h"
#include "PDUnitsMapTest.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDReach.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDReachTest, Log, All);

namespace PDReachMapTestPrivate
{
	struct FCreature
	{
		const TCHAR* Name;
		EAllUnitType Type;
		uint8 Subtype;
	};

	struct FVictim
	{
		const TCHAR* Name;
		ETankSubtype Subtype;
	};

	struct FSide
	{
		const TCHAR* Name;
		// Round the vehicle, from its front.
		float Degrees;
	};

	/** A place beside the vehicle where a distance is compared. */
	struct FPlace
	{
		const TCHAR* Name;
		float ForwardCm;
		float Degrees;
	};

	/** Who reads a distance: from which height, and how far away he stands when he is just in reach. */
	struct FReader
	{
		const TCHAR* Name;
		float HeightCm;
		float FurthestCm;
	};

	const FCreature Creatures[] = {
		{TEXT("Crawlers"), EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers)},
		{TEXT("Ram"), EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PD_Ram)},
		{TEXT("Latcher"), EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PD_Latcher)},
		{TEXT("Burster"), EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PD_Burster)},
		{TEXT("PurpleSwarm"), EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PD_PurpleSwarm)},
		{TEXT("RustSwarm"), EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PD_RustSwarm)},
	};
	constexpr int32 NumCreatures = UE_ARRAY_COUNT(Creatures);

	const FVictim Victims[] = {
		{TEXT("Luchs"), ETankSubtype::Tank_PzII_Luchs},
		{TEXT("Panzer4"), ETankSubtype::Tank_PzIV_H},
		{TEXT("Sdkfz251"), ETankSubtype::Tank_Sdkfz251_Transport},
		{TEXT("T34"), ETankSubtype::Tank_T34_85},
	};
	constexpr int32 NumVictims = UE_ARRAY_COUNT(Victims);

	const FSide Sides[] = {{TEXT("front"), 0.f}, {TEXT("corner"), 40.f}, {TEXT("side"), 90.f}, {TEXT("rear"), 180.f}};
	constexpr int32 NumSides = UE_ARRAY_COUNT(Sides);

	const FPlace Places[] = {
		{TEXT("front"), 0.f, 0.f}, {TEXT("front_corner"), 0.f, 40.f}, {TEXT("side_front"), 180.f, 90.f},
		{TEXT("side"), 0.f, 90.f}, {TEXT("side_rear"), -180.f, 90.f}, {TEXT("rear_corner"), 0.f, 145.f},
		{TEXT("rear"), 0.f, 180.f}};

	constexpr float AnchorX = -12145.f;
	constexpr float AnchorY = -20000.f;
	// Across the axes of the world: a box along them is then widest round the vehicle.
	constexpr float VictimYaw = 45.f;
	constexpr float ComesFromCm = 1700.f;
	constexpr double StartDelaySeconds = 4.0;
	constexpr double SettleSeconds = 2.0;
	constexpr double SpawnTimeoutSeconds = 40.0;
	constexpr double FightTimeoutSeconds = 30.0;

	bool GetIsAsked(const TCHAR* const Key, const TCHAR* const Name)
	{
		FString Only;
		(void)FParse::Value(FCommandLine::Get(), Key, Only);
		return Only.IsEmpty() || FString(Name).Contains(Only);
	}

	/** @return Whether a sting of the pack has stabbed; the plates of a tank stop all of them. */
	bool GetHasStabbed(AActor& Creature)
	{
		for (AActor* const Body : UPDUnitsMapTest::GetBodies(&Creature))
		{
			const ASquadUnit* const Crawler = Cast<ASquadUnit>(Body);
			AInfantryWeaponMaster* const Sting = IsValid(Crawler) ? Crawler->GetInfantryWeapon() : nullptr;
			const TArray<UWeaponState*> Weapons = IsValid(Sting) ? Sting->GetWeapons() : TArray<UWeaponState*>();
			const auto GetHasFired = [](const UWeaponState* const Weapon)
			{
				return IsValid(Weapon) && Weapon->GetCurrentMagCapacity() < Weapon->GetRawWeaponData().MagCapacity;
			};
			if (Weapons.ContainsByPredicate(GetHasFired))
			{
				return true;
			}
		}
		return false;
	}
}

bool UPDReachMapTest::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("PDReachTest"));
}

TStatId UPDReachMapTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDReachMapTest, STATGROUP_Tickables);
}

double UPDReachMapTest::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UPDReachMapTest::EnterStep(const EStep Step)
{
	M_Step = Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
}

void UPDReachMapTest::Check(const bool bPassed, const FString& What, const FString& Details)
{
	M_NumPassed += bPassed ? 1 : 0;
	M_NumFailed += bPassed ? 0 : 1;
	UE_LOG(LogPDReachTest, Display, TEXT("PD_UNITS_TEST CHECK %s %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *What, *Details);
}

ECollisionChannel UPDReachMapTest::GetChannel() const
{
	return FRTSPlayerCollision::GetWeaponTraceChannel(1);
}

void UPDReachMapTest::Tick(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	UPDUnitsMapTest::ShowToEverybody(M_Creature.Get());
	UPDUnitsMapTest::ShowToEverybody(M_Victim.Get());
	switch (M_Step)
	{
	case EStep::WaitingForStart: return Start();
	case EStep::SpawningVictim: return TickSpawningVictim();
	case EStep::SpawningCreature: return TickSpawningCreature();
	case EStep::Fighting: return TickFighting();
	case EStep::Finished: return;
	}
}

void UPDReachMapTest::Start()
{
	using namespace PDReachMapTestPrivate;
	UWorld& World = *GetWorld();
	if (not UPDUnitsMapTest::StartMatch(World))
	{
		return;
	}
	M_MatchStart = M_MatchStart < 0.0 ? World.GetTimeSeconds() : M_MatchStart;
	if (World.GetTimeSeconds() - M_MatchStart < StartDelaySeconds)
	{
		return;
	}
	M_Anchor = UPDUnitsMapTest::PutOnGround(World, FVector(AnchorX, AnchorY, 0.f));
	UPDUnitsMapTest::AddMissingRows(World);
	UPDUnitsMapTest::ClearEnemies(World);
	NextVictim();
}

void UPDReachMapTest::Spawn(const uint8 Type, const uint8 Subtype, const int32 Side, const FVector& Place, const float Yaw,
                            TWeakObjectPtr<AActor>& OutUnit)
{
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		return;
	}
	const TWeakObjectPtr<UPDReachMapTest> WeakThis(this);
	TWeakObjectPtr<AActor>* const Unit = &OutUnit;
	constexpr int32 AnyId = 0;
	const int32 Seat = Side == 1 ? 1 : FRTSPlayers::EnemySeat();
	(void)Spawner->AsyncSpawnOptionAtLocation(FTrainingOption(static_cast<EAllUnitType>(Type), Subtype),
		UPDUnitsMapTest::PutOnGround(*this, Place), this, AnyId,
		[WeakThis, Unit](const FTrainingOption&, AActor* const Actor, const int32)
		{
			if (WeakThis.IsValid())
			{
				*Unit = Actor;
			}
		}, FRotator(0.f, Yaw, 0.f), Seat);
}

void UPDReachMapTest::MakeLasting(AActor& Unit)
{
	constexpr float NeverDies = 1000000.f;
	for (AActor* const Body : UPDUnitsMapTest::GetBodies(&Unit))
	{
		if (UHealthComponent* const Health = Body->FindComponentByClass<UHealthComponent>())
		{
			Health->SetMaxHealth(NeverDies);
			Health->SetCurrentHealth(NeverDies);
		}
	}
	TArray<AActor*> Children;
	Unit.GetAllChildActors(Children);
	for (AActor* const Child : Children)
	{
		if (ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(Child))
		{
			Turret->DisableTurret();
		}
	}
}

void UPDReachMapTest::Remove(TWeakObjectPtr<AActor>& Unit)
{
	AActor* const Actor = Unit.Get();
	Unit.Reset();
	if (not IsValid(Actor))
	{
		return;
	}
	for (AActor* const Body : UPDUnitsMapTest::GetBodies(Actor))
	{
		Body->Destroy();
	}
	Actor->Destroy();
}

void UPDReachMapTest::NextVictim()
{
	using namespace PDReachMapTestPrivate;
	Remove(M_Victim);
	do
	{
		++M_VictimIndex;
	}
	while (M_VictimIndex < NumVictims && not GetIsAsked(TEXT("PDReachVictims="), Victims[M_VictimIndex].Name));
	if (M_VictimIndex >= NumVictims)
	{
		Finish();
		return;
	}
	constexpr int32 Enemy = 2;
	EnterStep(EStep::SpawningVictim);
	Spawn(static_cast<uint8>(EAllUnitType::UNType_Tank), static_cast<uint8>(Victims[M_VictimIndex].Subtype), Enemy, M_Anchor,
	      VictimYaw, M_Victim);
}

void UPDReachMapTest::TickSpawningVictim()
{
	using namespace PDReachMapTestPrivate;
	if (not M_Victim.IsValid())
	{
		if (GetStepSeconds() > SpawnTimeoutSeconds)
		{
			Check(false, TEXT("victim_spawned"), Victims[M_VictimIndex].Name);
			NextVictim();
		}
		return;
	}
	if (GetStepSeconds() < SettleSeconds)
	{
		return;
	}
	MakeLasting(*M_Victim);
	CompareDistances();
	M_CreatureIndex = 0;
	M_Side = INDEX_NONE;
	NextFight();
}

void UPDReachMapTest::NextFight()
{
	using namespace PDReachMapTestPrivate;
	++M_Side;
	if (M_Side >= NumSides)
	{
		M_Side = 0;
		++M_CreatureIndex;
	}
	while (M_CreatureIndex < NumCreatures && not GetIsAsked(TEXT("PDReachOnly="), Creatures[M_CreatureIndex].Name))
	{
		++M_CreatureIndex;
	}
	if (M_CreatureIndex >= NumCreatures || not M_Victim.IsValid())
	{
		NextVictim();
		return;
	}
	StartFight();
}

void UPDReachMapTest::StartFight()
{
	using namespace PDReachMapTestPrivate;
	M_Fight = FFight();
	EnterStep(EStep::SpawningCreature);
	const FCreature& Creature = Creatures[M_CreatureIndex];
	const FRotator Way(0.f, M_Victim->GetActorRotation().Yaw + Sides[M_Side].Degrees, 0.f);
	constexpr float HalfTurn = 180.f;
	constexpr int32 Ours = 1;
	Spawn(static_cast<uint8>(Creature.Type), Creature.Subtype, Ours, M_Victim->GetActorLocation() + Way.Vector() * ComesFromCm,
	      Way.Yaw + HalfTurn, M_Creature);
}

void UPDReachMapTest::TickSpawningCreature()
{
	using namespace PDReachMapTestPrivate;
	if (not UPDUnitsMapTest::GetIsReady(M_Creature.Get()))
	{
		if (GetStepSeconds() > SpawnTimeoutSeconds)
		{
			Check(false, TEXT("creature_spawned"), Creatures[M_CreatureIndex].Name);
			NextFight();
		}
		return;
	}
	MakeLasting(*M_Creature);
	ICommands* const Commands = Cast<ICommands>(M_Creature.Get());
	constexpr bool bInsteadOfOtherOrders = true;
	(void)Commands->AttackActor(M_Victim.Get(), bInsteadOfOtherOrders);
	EnterStep(EStep::Fighting);
}

void UPDReachMapTest::TickFighting()
{
	using namespace PDReachMapTestPrivate;
	if (not M_Victim.IsValid())
	{
		EndFight();
		return;
	}
	const UHealthComponent* const Health = M_Victim->FindComponentByClass<UHealthComponent>();
	const bool bHurt = IsValid(Health) && Health->GetCurrentHealth() < Health->GetMaxHealth();
	const bool bIsPack = Creatures[M_CreatureIndex].Type == EAllUnitType::UNType_Squad;
	M_Fight.bStruck = bHurt || (bIsPack && M_Creature.IsValid() && GetHasStabbed(*M_Creature));
	for (const AActor* const Body : UPDUnitsMapTest::GetBodies(M_Creature.Get()))
	{
		const PDTrueGap::FStand Stand = PDTrueGap::FindStand(*Body, {M_Victim.Get()}, GetChannel());
		M_Fight.NearestCm = FMath::Min(M_Fight.NearestCm, Stand.GapCm);
		M_Fight.MostSeconds = PDTrueGap::GetMostSecondsToStrike(*Body);
		M_Fight.ReachedAt = M_Fight.ReachedAt < 0.0 && Stand.GetIsInReach() ? GetStepSeconds() : M_Fight.ReachedAt;
	}
	if (M_Fight.bStruck || GetStepSeconds() > FightTimeoutSeconds)
	{
		EndFight();
	}
}

void UPDReachMapTest::EndFight()
{
	using namespace PDReachMapTestPrivate;
	const FCreature& Creature = Creatures[M_CreatureIndex];
	const double InReach = M_Fight.ReachedAt < 0.0 ? 0.0 : GetStepSeconds() - M_Fight.ReachedAt;
	Check(M_Fight.bStruck && InReach <= M_Fight.MostSeconds, TEXT("strikes_soon_in_reach"),
	      FString::Printf(TEXT("%s at %s from %s struck=%d after=%.1f in_reach=%.1f nearest=%.0f"), Creature.Name,
	                      Victims[M_VictimIndex].Name, Sides[M_Side].Name, M_Fight.bStruck, GetStepSeconds(), InReach,
	                      M_Fight.NearestCm));
	Remove(M_Creature);
	if (M_Victim.IsValid())
	{
		MakeLasting(*M_Victim);
	}
	NextFight();
}

FVector UPDReachMapTest::FindPlaceAt(const FVector& Base, const FVector& Direction, const float WantedCm) const
{
	constexpr int32 Halvings = 12;
	double Near = 0.0;
	double Far = PDTrueGap::FurthestCm;
	for (int32 Step = 0; Step < Halvings; ++Step)
	{
		const double Middle = (Near + Far) * 0.5;
		(PDTrueGap::Find(*M_Victim, Base + Direction * Middle, GetChannel()) < WantedCm ? Near : Far) = Middle;
	}
	return Base + Direction * Far;
}

void UPDReachMapTest::CompareDistances()
{
	using namespace PDReachMapTestPrivate;
	constexpr float JustInReach = 0.99f;
	constexpr float CloseBy = 0.6f;
	// One answer is too quick for the clock.
	constexpr int32 NumAsks = 20;
	constexpr float ToleranceCm = 15.f;
	// About half the length of each hull and its reach.
	const FReader Readers[] = {
		{TEXT("Crawler"), 60.f, PDUnitNumbers::Crawler::StingReachCm},
		{TEXT("Ram"), 110.f, 300.f + PDUnitNumbers::Ram::DrillReachCm},
		{TEXT("Latcher"), 90.f, 200.f + PDUnitNumbers::Latcher::LeapGapCm},
		{TEXT("Burster"), 80.f, 150.f + PDUnitNumbers::Burster::BurstReachCm}};
	const FVector Ground = UPDUnitsMapTest::PutOnGround(*this, M_Victim->GetActorLocation());
	const FRotator Facing(0.f, M_Victim->GetActorRotation().Yaw, 0.f);
	double SecondsAsked = 0.0;
	int32 NumAsked = 0;
	for (const FReader& Reader : Readers)
	{
		float Furthest = 0.f;
		FString Worst;
		for (const FPlace& Place : Places)
		{
			const FVector Base = Ground + Facing.Vector() * Place.ForwardCm + FVector(0.f, 0.f, Reader.HeightCm);
			for (const float Wanted : {Reader.FurthestCm * JustInReach, Reader.FurthestCm * CloseBy})
			{
				const FVector From = FindPlaceAt(Base, (Facing + FRotator(0.f, Place.Degrees, 0.f)).Vector(), Wanted);
				const float True = PDTrueGap::Find(*M_Victim, From, GetChannel());
				FVector Surface;
				const double Before = FPlatformTime::Seconds();
				float Read = 0.f;
				for (int32 Ask = 0; Ask < NumAsks; ++Ask)
				{
					Read = PDReach::FindNearestSurface(*M_Victim, From, GetChannel(), Surface);
				}
				SecondsAsked += FPlatformTime::Seconds() - Before;
				NumAsked += NumAsks;
				UE_LOG(LogPDReachTest, Display, TEXT("PD_REACH_GEO %s %s %s true=%.0f read=%.0f"), Victims[M_VictimIndex].Name,
				       Reader.Name, Place.Name, True, Read);
				Worst = FMath::Abs(Read - True) > Furthest ? Place.Name : Worst;
				Furthest = FMath::Max(Furthest, FMath::Abs(Read - True));
			}
		}
		Check(Furthest <= ToleranceCm, TEXT("reads_the_true_distance"),
		      FString::Printf(TEXT("%s beside %s furthest_off=%.0f at %s"), Reader.Name, Victims[M_VictimIndex].Name,
		                      Furthest, *Worst));
	}
	UE_LOG(LogPDReachTest, Display, TEXT("PD_REACH_COST %s microseconds=%.1f"), Victims[M_VictimIndex].Name,
	       SecondsAsked / NumAsked * 1000000.0);
}

void UPDReachMapTest::Finish()
{
	EnterStep(EStep::Finished);
	UE_LOG(LogPDReachTest, Display, TEXT("PD_UNITS_TEST RESULT %s passed=%d failed=%d"),
	       M_NumFailed == 0 && M_NumPassed > 0 ? TEXT("PASS") : TEXT("FAIL"), M_NumPassed, M_NumFailed);
	if (APlayerController* const Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

#else

bool UPDReachMapTest::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDReachMapTest::Tick(float DeltaTime) {}
TStatId UPDReachMapTest::GetStatId() const { return TStatId(); }

#endif

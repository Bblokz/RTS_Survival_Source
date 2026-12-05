// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitBurrowerTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFieldKitBurrowerTest, Log, All);

namespace FieldKitBurrowerTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_BurrowerStG44;
	constexpr int32 TestPlayer = 1;
	constexpr float StartDelaySeconds = 2.f;
	constexpr float SquadTimeoutSeconds = 40.f;
	constexpr double TechMapTimeoutRealSeconds = 30.0;
	// The kit soldier loads async and the late squad trains through the spawner; give both time to join.
	constexpr float AfterResearchSeconds = 12.f;
	constexpr float ReapplyAtSeconds = 6.f;
	constexpr float AfterKillSeconds = 3.f;
	constexpr float KillDamage = 1000000.f;
	constexpr float SquadSpacing = 900.f;
	constexpr float GroundTraceHalfHeight = 200000.f;
	const FVector2D DefaultAnchor = FVector2D(16796.f, -15808.f);
	const TCHAR* const KitSoldierClassName = TEXT("Ger_Inf_BurrowerKumpelSTG_C");
	const TCHAR* const KitSoldierPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Burrowers/Ger_Inf_BurrowerKumpelSTG.Ger_Inf_BurrowerKumpelSTG_C");

	int32 CountKitSoldiers(ASquadController* Squad, int32& OutWithStg44, int32& OutOwnedByPlayer)
	{
		int32 KitSoldiers = 0;
		OutWithStg44 = 0;
		OutOwnedByPlayer = 0;
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			if (not IsValid(Soldier) || Soldier->GetClass()->GetName() != KitSoldierClassName)
			{
				continue;
			}
			++KitSoldiers;
			const UWeaponState* WeaponState = Soldier->GetWeaponState();
			const AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon();
			UE_LOG(LogRTSFieldKitBurrowerTest, Display,
			       TEXT("RTS_FIELDKIT_BURROWER kit soldier weapon actor=%s state=%s name=%d"),
			       IsValid(Weapon) ? *Weapon->GetClass()->GetName() : TEXT("none"),
			       IsValid(WeaponState) ? *WeaponState->GetClass()->GetName() : TEXT("none"),
			       IsValid(WeaponState) ? static_cast<int32>(WeaponState->GetRawWeaponData().WeaponName) : -1);
			if (IsValid(WeaponState) && WeaponState->GetRawWeaponData().WeaponName == EWeaponName::STG44_7_92MM)
			{
				++OutWithStg44;
			}
			if (Soldier->GetOwningPlayer() == TestPlayer)
			{
				++OutOwnedByPlayer;
			}
		}
		return KitSoldiers;
	}

	int32 GetMaxRoster(const ASquadController* Squad)
	{
		const USquadReinforcementComponent* Reinforcement = Squad->GetSquadReinforcementComponent();
		return IsValid(Reinforcement) ? Reinforcement->GetExpectedSquadUnitCount() : -1;
	}
}

bool UFieldKitBurrowerTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("FieldKitBurrowerValidate"));
}

TStatId UFieldKitBurrowerTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitBurrowerTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitBurrowerTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitBurrowerTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitBurrowerTestPhase::WaitingForSquads:
		TickWaitingForSquads();
		return;
	case EFieldKitBurrowerTestPhase::WaitingForTechMap:
		TickWaitingForTechMap();
		return;
	case EFieldKitBurrowerTestPhase::AfterResearch:
		TickAfterResearch();
		return;
	case EFieldKitBurrowerTestPhase::AfterKitSoldierKilled:
		TickAfterKitSoldierKilled();
		return;
	case EFieldKitBurrowerTestPhase::Finished:
		return;
	}
}

void UFieldKitBurrowerTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSFieldKitBurrowerTest, Display, TEXT("RTS_FIELDKIT_BURROWER CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSFieldKitBurrowerTest, Error, TEXT("RTS_FIELDKIT_BURROWER CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitBurrowerTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitBurrowerTestSubsystem::EnterPhase(const EFieldKitBurrowerTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitBurrowerTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSFieldKitBurrowerTest, Display, TEXT("RTS_FIELDKIT_BURROWER RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitBurrowerTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitBurrowerTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitBurrowerTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = GetNow();
		return;
	}
	if (GetNow() - M_PhaseStartSeconds < StartDelaySeconds)
	{
		return;
	}
	if (not GetGroundAt(DefaultAnchor, M_Anchor))
	{
		M_Anchor = FVector(DefaultAnchor.X, DefaultAnchor.Y, 0.f);
	}
	RequestSquad(TEXT("Scavengers_A"), ESquadSubtype::Squad_Ger_Scavengers, true, false, M_Anchor);
	RequestSquad(TEXT("Scavengers_B"), ESquadSubtype::Squad_Ger_Scavengers, true, false,
	             M_Anchor + FVector(SquadSpacing, 0.f, 0.f));
	RequestSquad(TEXT("EliteScavengers_Control"), ESquadSubtype::Squad_Ger_EliteScavengers, false, false,
	             M_Anchor + FVector(0.f, SquadSpacing, 0.f));
	EnterPhase(EFieldKitBurrowerTestPhase::WaitingForSquads);
}

void UFieldKitBurrowerTestSubsystem::RequestSquad(const FString& Label, const ESquadSubtype Subtype,
                                                  const bool bExpectsKitSoldier, const bool bSpawnedAfterResearch,
                                                  const FVector& Location)
{
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	Check(IsValid(Spawner), TEXT("async_spawner_found"), Label);
	if (not IsValid(Spawner))
	{
		return;
	}
	const int32 EntryIndex = M_Squads.AddDefaulted();
	M_Squads[EntryIndex].Label = Label;
	M_Squads[EntryIndex].bExpectsKitSoldier = bExpectsKitSoldier;
	M_Squads[EntryIndex].bSpawnedAfterResearch = bSpawnedAfterResearch;
	TWeakObjectPtr<UFieldKitBurrowerTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(Subtype)), Location, this, EntryIndex,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnID)
		{
			if (WeakThis.IsValid() && WeakThis->M_Squads.IsValidIndex(SpawnID))
			{
				WeakThis->M_Squads[SpawnID].Squad = Cast<ASquadController>(SpawnedActor);
			}
		},
		FRotator::ZeroRotator, FieldKitBurrowerTestPrivate::TestPlayer);
	Check(bRequested, TEXT("spawner_accepted_squad"), Label);
}

void UFieldKitBurrowerTestSubsystem::TickWaitingForSquads()
{
	using namespace FieldKitBurrowerTestPrivate;
	bool bAllLoaded = true;
	for (const FFieldKitBurrowerSquadUnderTest& Entry : M_Squads)
	{
		const ASquadController* Squad = Entry.Squad.Get();
		bAllLoaded &= IsValid(Squad) && Squad->GetIsSquadFullyLoadedAndInitialized();
	}
	if (not bAllLoaded)
	{
		if (GetNow() - M_PhaseStartSeconds >= SquadTimeoutSeconds)
		{
			Check(false, TEXT("squads_loaded"));
			Finish();
		}
		return;
	}
	for (FFieldKitBurrowerSquadUnderTest& Entry : M_Squads)
	{
		ASquadController* Squad = Entry.Squad.Get();
		Entry.SoldiersBefore = Squad->GetSquadUnitsCount();
		Entry.MaxRosterBefore = GetMaxRoster(Squad);
		int32 WithStg = 0;
		int32 Owned = 0;
		Check(CountKitSoldiers(Squad, WithStg, Owned) == 0 && not Squad->GetHasFieldKitSoldier(),
		      TEXT("no_kit_soldier_before_research"), Entry.Label);
		Check(Entry.SoldiersBefore > 0 && Entry.MaxRosterBefore == Entry.SoldiersBefore, TEXT("roster_matches_squad"),
		      FString::Printf(TEXT("%s soldiers=%d roster=%d"), *Entry.Label, Entry.SoldiersBefore,
		                      Entry.MaxRosterBefore));
		if (Entry.bExpectsKitSoldier)
		{
			M_ScavengerSoldiersBefore = Entry.SoldiersBefore;
		}
	}
	EnterPhase(EFieldKitBurrowerTestPhase::WaitingForTechMap);
}

void UFieldKitBurrowerTestSubsystem::TickWaitingForTechMap()
{
	using namespace FieldKitBurrowerTestPrivate;
	if (M_TechMapWaitStartRealSeconds < 0.0)
	{
		M_TechMapWaitStartRealSeconds = FPlatformTime::Seconds();
	}
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	const bool bReady = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	const double RealWait = FPlatformTime::Seconds() - M_TechMapWaitStartRealSeconds;
	if (not bReady && RealWait < TechMapTimeoutRealSeconds)
	{
		return;
	}
	UE_LOG(LogRTSFieldKitBurrowerTest, Display, TEXT("RTS_FIELDKIT_BURROWER tech map ready=%d after %.1f real s num=%d"),
	       bReady ? 1 : 0, RealWait, IsValid(Controller) ? Controller->GetTechnologyEffectsMap().Num() : -1);
	ResearchKit();
	EnterPhase(EFieldKitBurrowerTestPhase::AfterResearch);
}

void UFieldKitBurrowerTestSubsystem::ResearchKit()
{
	using namespace FieldKitBurrowerTestPrivate;
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	// No direct fallback: research must work the way the player researches, or the test fails.
	if (bInControllerMap && IsValid(TechManager))
	{
		TechManager->OnTechResearched(KitTechnology);
		UE_LOG(LogRTSFieldKitBurrowerTest, Display, TEXT("RTS_FIELDKIT_BURROWER research path=tech_manager"));
	}
}

void UFieldKitBurrowerTestSubsystem::TickAfterResearch()
{
	using namespace FieldKitBurrowerTestPrivate;
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if (not bM_RequestedLateSquad && Elapsed >= 1.f)
	{
		bM_RequestedLateSquad = true;
		RequestSquad(TEXT("Scavengers_TrainedAfterResearch"), ESquadSubtype::Squad_Ger_Scavengers, true, true,
		             M_Anchor + FVector(-SquadSpacing, 0.f, 0.f));
	}
	if (not bM_ReappliedKit && Elapsed >= ReapplyAtSeconds)
	{
		// A second apply (a tech re-sent to the squad) must not add a second kit soldier.
		bM_ReappliedKit = true;
		if (ASquadController* Squad = M_Squads[0].Squad.Get())
		{
			Squad->AddFieldKitSoldier(TSoftClassPtr<ASquadUnit>(FSoftObjectPath(KitSoldierPath)));
		}
	}
	if (Elapsed < AfterResearchSeconds)
	{
		return;
	}
	for (const FFieldKitBurrowerSquadUnderTest& Entry : M_Squads)
	{
		CheckSquadAfterResearch(Entry);
	}
	KillKitSoldier();
	EnterPhase(EFieldKitBurrowerTestPhase::AfterKitSoldierKilled);
}

void UFieldKitBurrowerTestSubsystem::CheckSquadAfterResearch(const FFieldKitBurrowerSquadUnderTest& Entry)
{
	using namespace FieldKitBurrowerTestPrivate;
	ASquadController* Squad = Entry.Squad.Get();
	Check(IsValid(Squad), TEXT("squad_alive"), Entry.Label);
	if (not IsValid(Squad))
	{
		return;
	}
	int32 WithStg = 0;
	int32 Owned = 0;
	const int32 KitSoldiers = CountKitSoldiers(Squad, WithStg, Owned);
	const int32 Soldiers = Squad->GetSquadUnitsCount();
	const int32 MaxRoster = GetMaxRoster(Squad);
	const FString Details = FString::Printf(TEXT("%s soldiers=%d kit=%d stg=%d owned=%d roster=%d before=%d/%d"),
	                                        *Entry.Label, Soldiers, KitSoldiers, WithStg, Owned, MaxRoster,
	                                        Entry.SoldiersBefore, Entry.MaxRosterBefore);
	if (not Entry.bExpectsKitSoldier)
	{
		Check(KitSoldiers == 0 && Soldiers == Entry.SoldiersBefore && MaxRoster == Entry.MaxRosterBefore
		      && not Squad->GetHasFieldKitSoldier(), TEXT("control_untouched"), Details);
		return;
	}
	const int32 ExpectedSoldiers = (Entry.bSpawnedAfterResearch ? M_ScavengerSoldiersBefore : Entry.SoldiersBefore)
		+ 1;
	Check(KitSoldiers == 1, TEXT("exactly_one_kit_soldier"), Details);
	Check(WithStg == 1, TEXT("kit_soldier_has_stg44"), Details);
	Check(Owned == 1, TEXT("kit_soldier_owned_by_player"), Details);
	Check(Soldiers == ExpectedSoldiers, TEXT("squad_grew_by_one"), Details);
	Check(MaxRoster == ExpectedSoldiers, TEXT("reinforcement_roster_grew_by_one"), Details);
	Check(Squad->GetHasFieldKitSoldier(), TEXT("squad_flags_kit_soldier"), Details);
}

void UFieldKitBurrowerTestSubsystem::KillKitSoldier()
{
	using namespace FieldKitBurrowerTestPrivate;
	ASquadController* Squad = M_Squads.IsValidIndex(1) ? M_Squads[1].Squad.Get() : nullptr;
	if (not IsValid(Squad))
	{
		return;
	}
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		if (IsValid(Soldier) && Soldier->GetClass()->GetName() == KitSoldierClassName)
		{
			const FDamageEvent DamageEvent;
			Soldier->TakeDamage(KillDamage, DamageEvent, nullptr, nullptr);
			UE_LOG(LogRTSFieldKitBurrowerTest, Display, TEXT("RTS_FIELDKIT_BURROWER killed the kit soldier of %s"),
			       *M_Squads[1].Label);
			return;
		}
	}
}

void UFieldKitBurrowerTestSubsystem::TickAfterKitSoldierKilled()
{
	using namespace FieldKitBurrowerTestPrivate;
	if (GetNow() - M_PhaseStartSeconds < AfterKillSeconds)
	{
		return;
	}
	const FFieldKitBurrowerSquadUnderTest& Entry = M_Squads[1];
	ASquadController* Squad = Entry.Squad.Get();
	if (IsValid(Squad))
	{
		int32 WithStg = 0;
		int32 Owned = 0;
		const int32 KitSoldiers = CountKitSoldiers(Squad, WithStg, Owned);
		const int32 MaxRoster = GetMaxRoster(Squad);
		const FString Details = FString::Printf(TEXT("soldiers=%d kit=%d roster=%d"), Squad->GetSquadUnitsCount(),
		                                        KitSoldiers, MaxRoster);
		// The roster still expects him, so the squad shows a missing soldier and Reinforce brings him back.
		Check(KitSoldiers == 0 && Squad->GetSquadUnitsCount() == Entry.SoldiersBefore
		      && MaxRoster == Entry.SoldiersBefore + 1, TEXT("killed_kit_soldier_counts_as_missing"), Details);
	}
	Finish();
}

bool UFieldKitBurrowerTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitBurrowerTestPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Start(Location2D.X, Location2D.Y, GroundTraceHalfHeight);
	const FVector End(Location2D.X, Location2D.Y, -GroundTraceHalfHeight);
	FHitResult GroundHit;
	const FCollisionObjectQueryParams ObjectParams(ECC_WorldStatic);
	if (not World->LineTraceSingleByObjectType(GroundHit, Start, End, ObjectParams))
	{
		return false;
	}
	OutGround = GroundHit.Location;
	return true;
}

#else

bool UFieldKitBurrowerTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UFieldKitBurrowerTestSubsystem::Tick(float DeltaTime) {}
TStatId UFieldKitBurrowerTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitBurrowerTestSubsystem, STATGROUP_Tickables);
}

#endif

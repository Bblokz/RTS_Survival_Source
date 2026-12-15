// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitZeissTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFieldKitZeissTest, Log, All);

namespace FieldKitZeissTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_ZeissOptics;
	constexpr int32 TestPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float StartDelaySeconds = 2.f;
	constexpr float SquadTimeoutSeconds = 40.f;
	constexpr float TierTwoTimeoutSeconds = 30.f;
	constexpr double TechMapTimeoutRealSeconds = 30.0;
	// The kit meshes load async and the late squad trains through the spawner; give both time.
	constexpr float AfterResearchSeconds = 10.f;
	constexpr float LateSquadAtSeconds = 1.f;
	constexpr float SquadSpacing = 900.f;
	constexpr float EnemySquadDistance = 6000.f;
	constexpr float SniperLoftDistance = 1800.f;
	constexpr float TierTwoBuildingDistance = 3200.f;
	constexpr float GroundTraceHalfHeight = 200000.f;
	const FVector2D DefaultAnchor = FVector2D(16796.f, -15808.f);
	const FName LightBeamSlotName(TEXT("ZeissIRBeam"));
	const TCHAR* const ZeissMeshSuffix = TEXT("_Zeiss");
	const TCHAR* const Stg44WeaponPrefix = TEXT("Ger_Weapon_STG44");
	const TCHAR* const Fg42WeaponPrefix = TEXT("Ger_Weapon_FG42");
	const TCHAR* const Stg44DefaultMeshPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/STG44/Meshes/SM_Weapon_MP44.SM_Weapon_MP44");
	const TCHAR* const Fg42DefaultMeshPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/FG42/Mesh/SM_Ger_InfWeapon_FG42.SM_Ger_InfWeapon_FG42");
	const TCHAR* const Fg42WeaponClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/FG42/Ger_Weapon_FG42.Ger_Weapon_FG42_C");
	const TCHAR* const SniperLoftClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Barracks/SniperLoft/"
		"Ger_Bxp_BarracksSniperLoft.Ger_Bxp_BarracksSniperLoft_C");

	bool GetIsStg44(const AInfantryWeaponMaster* Weapon)
	{
		return Weapon->GetClass()->GetName().StartsWith(Stg44WeaponPrefix);
	}

	bool GetIsKitWeapon(const AInfantryWeaponMaster* Weapon)
	{
		return GetIsStg44(Weapon) || Weapon->GetClass()->GetName().StartsWith(Fg42WeaponPrefix);
	}

	TSet<FName> GetSocketNames(const UStaticMesh* Mesh)
	{
		TSet<FName> SocketNames;
		if (not IsValid(Mesh))
		{
			return SocketNames;
		}
		for (const UStaticMeshSocket* Socket : Mesh->Sockets)
		{
			if (IsValid(Socket))
			{
				SocketNames.Add(Socket->SocketName);
			}
		}
		return SocketNames;
	}

	FString JoinSocketNames(const TSet<FName>& SocketNames)
	{
		FString Joined;
		for (const FName& SocketName : SocketNames)
		{
			Joined += SocketName.ToString() + TEXT(",");
		}
		return Joined;
	}
}

bool UFieldKitZeissTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("FieldKitZeissValidate"));
}

TStatId UFieldKitZeissTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitZeissTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitZeissTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitZeissTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitZeissTestPhase::WaitingForSquads:
		TickWaitingForSquads();
		return;
	case EFieldKitZeissTestPhase::WaitingForTierTwo:
		TickWaitingForTierTwo();
		return;
	case EFieldKitZeissTestPhase::WaitingForTechMap:
		TickWaitingForTechMap();
		return;
	case EFieldKitZeissTestPhase::AfterResearch:
		TickAfterResearch();
		return;
	case EFieldKitZeissTestPhase::Finished:
		return;
	}
}

void UFieldKitZeissTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSFieldKitZeissTest, Display, TEXT("RTS_FIELDKIT_ZEISS CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSFieldKitZeissTest, Error, TEXT("RTS_FIELDKIT_ZEISS CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitZeissTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitZeissTestSubsystem::EnterPhase(const EFieldKitZeissTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitZeissTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSFieldKitZeissTest, Display, TEXT("RTS_FIELDKIT_ZEISS RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitZeissTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitZeissTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitZeissTestPrivate;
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
	// Elite Scavengers carry the StG 44; Scavengers carry neither kit gun.
	RequestSquad(TEXT("EliteScavengers_Player"), ESquadSubtype::Squad_Ger_EliteScavengers, TestPlayer, false, M_Anchor);
	RequestSquad(TEXT("Scavengers_Control"), ESquadSubtype::Squad_Ger_Scavengers, TestPlayer, false,
	             M_Anchor + FVector(0.f, SquadSpacing, 0.f));
	// Out of weapon range: the two sides must not kill each other before the after-research check.
	RequestSquad(TEXT("EliteScavengers_Enemy"), ESquadSubtype::Squad_Ger_EliteScavengers, EnemyPlayer, false,
	             M_Anchor + FVector(0.f, EnemySquadDistance, 0.f));
	SpawnSniperLoft();
	EnterPhase(EFieldKitZeissTestPhase::WaitingForSquads);
}

void UFieldKitZeissTestSubsystem::RequestSquad(const FString& Label, const ESquadSubtype Subtype, const int32 Player,
                                               const bool bSpawnedAfterResearch, const FVector& Location)
{
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	Check(IsValid(Spawner), TEXT("async_spawner_found"), Label);
	if (not IsValid(Spawner))
	{
		return;
	}
	const int32 EntryIndex = M_Squads.AddDefaulted();
	M_Squads[EntryIndex].Label = Label;
	M_Squads[EntryIndex].Player = Player;
	M_Squads[EntryIndex].bSpawnedAfterResearch = bSpawnedAfterResearch;
	TWeakObjectPtr<UFieldKitZeissTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(Subtype)), Location, this, EntryIndex,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnID)
		{
			if (WeakThis.IsValid() && WeakThis->M_Squads.IsValidIndex(SpawnID))
			{
				WeakThis->M_Squads[SpawnID].Squad = Cast<ASquadController>(SpawnedActor);
			}
		},
		FRotator::ZeroRotator, Player);
	Check(bRequested, TEXT("spawner_accepted_squad"), Label);
}

void UFieldKitZeissTestSubsystem::SpawnSniperLoft()
{
	using namespace FieldKitZeissTestPrivate;
	UWorld* World = GetWorld();
	UClass* SniperLoftClass = LoadClass<ABuildingExpansion>(nullptr, SniperLoftClassPath);
	Check(IsValid(SniperLoftClass), TEXT("sniper_loft_class_loaded"));
	if (not IsValid(World) || not IsValid(SniperLoftClass))
	{
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Location = M_Anchor + FVector(-SniperLoftDistance, 0.f, 0.f);
	ABuildingExpansion* SniperLoft = World->SpawnActor<ABuildingExpansion>(
		SniperLoftClass, Location, FRotator::ZeroRotator, SpawnParameters);
	Check(IsValid(SniperLoft), TEXT("sniper_loft_spawned"));
	if (not IsValid(SniperLoft))
	{
		return;
	}
	if (URTSComponent* RTSComponent = SniperLoft->GetRTSComponent())
	{
		RTSComponent->SetOwningPlayerRuntime(TestPlayer);
	}
	SniperLoft->StartFieldDefenseConstruction(Location, FRotator::ZeroRotator);
	SniperLoft->FinishFieldDefenseConstruction();
	M_SniperLoft = SniperLoft;
}

void UFieldKitZeissTestSubsystem::TickWaitingForSquads()
{
	using namespace FieldKitZeissTestPrivate;
	bool bAllLoaded = true;
	for (const FFieldKitZeissSquadUnderTest& Entry : M_Squads)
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
	FFieldKitZeissWeaponTally Tally;
	for (const FFieldKitZeissSquadUnderTest& Entry : M_Squads)
	{
		CheckSquadWeapons(Entry, false, Tally);
	}
	CheckResearchLockedWithoutTierTwo();
	SpawnTierTwoBuilding();
	EnterPhase(EFieldKitZeissTestPhase::WaitingForTierTwo);
}

void UFieldKitZeissTestSubsystem::CheckResearchLockedWithoutTierTwo()
{
	using namespace FieldKitZeissTestPrivate;
	ABuildingExpansion* SniperLoft = M_SniperLoft.Get();
	const UResearchTechnologyAbilityComp* ResearchComp =
		FAbilityHelpers::GetResearchTechnologyAbilityCompOfType(KitTechnology, SniperLoft);
	Check(IsValid(ResearchComp), TEXT("sniper_loft_offers_zeiss_research"));
	if (not IsValid(ResearchComp))
	{
		return;
	}
	Check(ResearchComp->GetRequiredBuildingForCurrentTechnology() == ENomadicSubtype::Nomadic_GerCommunicationCenter,
	      TEXT("research_needs_communication_center"));
	Check(not ResearchComp->GetIsRequiredBuildingPresent(), TEXT("research_locked_without_tier_two"));
	ICommands* LoftCommands = Cast<ICommands>(SniperLoft);
	const ECommandQueueError Result = LoftCommands
		                                  ? LoftCommands->ResearchTechnology(KitTechnology, TArray<ETechnology>(), true)
		                                  : ECommandQueueError::CommandDataInvalid;
	Check(Result == ECommandQueueError::MissingBuildingRequirement, TEXT("research_command_refused_without_tier_two"),
	      FString::Printf(TEXT("result=%d"), static_cast<int32>(Result)));
}

void UFieldKitZeissTestSubsystem::SpawnTierTwoBuilding()
{
	using namespace FieldKitZeissTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	FVector Ground;
	if (not IsValid(Spawner)
		|| not GetGroundAt(FVector2D(M_Anchor) + FVector2D(0.f, -TierTwoBuildingDistance), Ground))
	{
		Check(false, TEXT("tier_two_spawn_setup"));
		return;
	}
	const FTrainingOption CommunicationCenterOption(
		EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerCommunicationCenter));
	TWeakObjectPtr<UFieldKitZeissTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		CommunicationCenterOption, Ground, this, 0,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_TierTwoBuilding = SpawnedActor;
			}
		},
		FRotator::ZeroRotator, TestPlayer);
	Check(bRequested, TEXT("tier_two_spawn_requested"));
}

void UFieldKitZeissTestSubsystem::TickWaitingForTierTwo()
{
	using namespace FieldKitZeissTestPrivate;
	const UResearchTechnologyAbilityComp* ResearchComp =
		FAbilityHelpers::GetResearchTechnologyAbilityCompOfType(KitTechnology, M_SniperLoft.Get());
	const bool bUnlocked = IsValid(ResearchComp) && ResearchComp->GetIsRequiredBuildingPresent();
	if (not bUnlocked && GetNow() - M_PhaseStartSeconds < TierTwoTimeoutSeconds)
	{
		return;
	}
	Check(bUnlocked, TEXT("research_unlocked_by_communication_center"),
	      FString::Printf(TEXT("tier_two_actor=%s"), M_TierTwoBuilding.IsValid()
		                                                 ? *M_TierTwoBuilding->GetClass()->GetName()
		                                                 : TEXT("none")));
	EnterPhase(EFieldKitZeissTestPhase::WaitingForTechMap);
}

void UFieldKitZeissTestSubsystem::TickWaitingForTechMap()
{
	using namespace FieldKitZeissTestPrivate;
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
	ResearchKit();
	EnterPhase(EFieldKitZeissTestPhase::AfterResearch);
}

void UFieldKitZeissTestSubsystem::ResearchKit()
{
	using namespace FieldKitZeissTestPrivate;
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	// No direct fallback: research must work the way the player researches, or the test fails.
	if (bInControllerMap && IsValid(TechManager))
	{
		TechManager->OnTechResearched(KitTechnology);
	}
}

void UFieldKitZeissTestSubsystem::TickAfterResearch()
{
	using namespace FieldKitZeissTestPrivate;
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if (not bM_RequestedLateSquad && Elapsed >= LateSquadAtSeconds)
	{
		bM_RequestedLateSquad = true;
		RequestSquad(TEXT("EliteScavengers_TrainedAfterResearch"), ESquadSubtype::Squad_Ger_EliteScavengers, TestPlayer,
		             true, M_Anchor + FVector(-SquadSpacing, SquadSpacing, 0.f));
		SpawnStandaloneFg42();
	}
	if (Elapsed < AfterResearchSeconds)
	{
		return;
	}
	FFieldKitZeissWeaponTally Tally;
	for (const FFieldKitZeissSquadUnderTest& Entry : M_Squads)
	{
		CheckSquadWeapons(Entry, true, Tally);
	}
	if (AInfantryWeaponMaster* Fg42 = M_StandaloneFg42.Get())
	{
		FFieldKitZeissSquadUnderTest Fg42Entry;
		Fg42Entry.Label = TEXT("Fg42_HandedToPlayerSoldier");
		CheckOneWeapon(Fg42Entry, Fg42, true, Tally);
		Fg42->Destroy();
	}
	const FString Details = FString::Printf(TEXT("kit=%d stg44=%d fg42=%d"), Tally.KitWeaponsWithOptic,
	                                        Tally.Stg44WithOptic, Tally.Fg42WithOptic);
	Check(Tally.Stg44WithOptic > 0, TEXT("some_stg44_got_optic"), Details);
	Check(Tally.Fg42WithOptic > 0, TEXT("some_fg42_got_optic"), Details);
	Finish();
}

void UFieldKitZeissTestSubsystem::SpawnStandaloneFg42()
{
	using namespace FieldKitZeissTestPrivate;
	UWorld* World = GetWorld();
	UClass* Fg42Class = LoadClass<AInfantryWeaponMaster>(nullptr, Fg42WeaponClassPath);
	ASquadController* PlayerSquad = M_Squads.IsValidIndex(0) ? M_Squads[0].Squad.Get() : nullptr;
	const TArray<ASquadUnit*> Soldiers = IsValid(PlayerSquad) ? PlayerSquad->GetSquadUnitsChecked() : TArray<ASquadUnit*>();
	Check(IsValid(Fg42Class) && not Soldiers.IsEmpty(), TEXT("fg42_setup"));
	if (not IsValid(World) || not IsValid(Fg42Class) || Soldiers.IsEmpty())
	{
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AInfantryWeaponMaster* Fg42 = World->SpawnActor<AInfantryWeaponMaster>(
		Fg42Class, Soldiers[0]->GetActorLocation(), FRotator::ZeroRotator, SpawnParameters);
	if (not IsValid(Fg42))
	{
		Check(false, TEXT("fg42_spawned"));
		return;
	}
	Fg42->SetupOwner(Soldiers[0]);
	M_StandaloneFg42 = Fg42;
}

void UFieldKitZeissTestSubsystem::CheckSquadWeapons(const FFieldKitZeissSquadUnderTest& Entry,
                                                    const bool bAfterResearch, FFieldKitZeissWeaponTally& InOutTally)
{
	ASquadController* Squad = Entry.Squad.Get();
	Check(IsValid(Squad), TEXT("squad_alive"), Entry.Label);
	if (not IsValid(Squad))
	{
		return;
	}
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		const AInfantryWeaponMaster* Weapon = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
		if (IsValid(Weapon))
		{
			CheckOneWeapon(Entry, Weapon, bAfterResearch, InOutTally);
		}
	}
}

void UFieldKitZeissTestSubsystem::CheckOneWeapon(const FFieldKitZeissSquadUnderTest& Entry,
                                                 const AInfantryWeaponMaster* Weapon, const bool bAfterResearch,
                                                 FFieldKitZeissWeaponTally& InOutTally)
{
	using namespace FieldKitZeissTestPrivate;
	const UStaticMesh* Mesh = Weapon->GetWeaponMesh();
	const FString MeshName = IsValid(Mesh) ? Mesh->GetName() : TEXT("none");
	const FString Details = FString::Printf(TEXT("%s weapon=%s mesh=%s"), *Entry.Label,
	                                        *Weapon->GetClass()->GetName(), *MeshName);
	const bool bShouldHaveOptic = bAfterResearch && Entry.Player == TestPlayer && GetIsKitWeapon(Weapon);
	const bool bHasOptic = Weapon->GetHasFieldKitWeaponMesh() && MeshName.EndsWith(ZeissMeshSuffix);
	if (not bShouldHaveOptic)
	{
		Check(not bHasOptic && not MeshName.EndsWith(ZeissMeshSuffix), TEXT("weapon_keeps_default_mesh"), Details);
		return;
	}
	Check(bHasOptic, TEXT("weapon_shows_zeiss_mesh"), Details);
	if (not bHasOptic)
	{
		return;
	}
	++InOutTally.KitWeaponsWithOptic;
	const bool bIsStg44 = GetIsStg44(Weapon);
	InOutTally.Stg44WithOptic += bIsStg44 ? 1 : 0;
	InOutTally.Fg42WithOptic += bIsStg44 ? 0 : 1;
	Check(Mesh->GetMaterialIndex(LightBeamSlotName) != INDEX_NONE, TEXT("zeiss_mesh_has_beam_slot"), Details);
	const UStaticMesh* DefaultMesh = LoadObject<UStaticMesh>(nullptr, bIsStg44 ? Stg44DefaultMeshPath
		                                                                       : Fg42DefaultMeshPath);
	const TSet<FName> DefaultSockets = GetSocketNames(DefaultMesh);
	const TSet<FName> ZeissSockets = GetSocketNames(Mesh);
	Check(DefaultSockets.Num() == ZeissSockets.Num() && DefaultSockets.Includes(ZeissSockets),
	      TEXT("zeiss_mesh_keeps_default_sockets"), Details + TEXT(" default=") + JoinSocketNames(DefaultSockets)
	      + TEXT(" zeiss=") + JoinSocketNames(ZeissSockets));
	if (Entry.bSpawnedAfterResearch)
	{
		Check(true, TEXT("squad_trained_after_research_has_optic"), Details);
	}
}

bool UFieldKitZeissTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitZeissTestPrivate;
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

bool UFieldKitZeissTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UFieldKitZeissTestSubsystem::Tick(float DeltaTime) {}
TStatId UFieldKitZeissTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitZeissTestSubsystem, STATGROUP_Tickables);
}

#endif

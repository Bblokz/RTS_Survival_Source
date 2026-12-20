// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitRecoveryCrewTestSubsystem.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/RepairCrewBehaviour.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/RecoveryCrewKit/RecoveryCrewComponent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRecoveryCrewTest, Log, All);

namespace FieldKitRecoveryCrewTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_RecoveryCrews;
	constexpr ETechnology SquadKitTechnology = ETechnology::Tech_FieldKit_BurrowerStG44;
	constexpr uint8 PlayerIndex = 1;
	constexpr int32 ExpectedCrewSize = 3;
	constexpr float StartDelaySeconds = 3.f;
	constexpr float BeforeResearchSeconds = 3.f;
	constexpr float CrewTimeoutSeconds = 30.f;
	// Game seconds at TestTimeDilation; the repair must have made clear progress by then.
	constexpr float RepairPhaseSeconds = 90.f;
	constexpr float HammerAfterSeconds = 10.f;
	constexpr float MinRepairedFractionOfMax = 0.1f;
	constexpr float DamagedHealthFraction = 0.4f;
	constexpr float HealthTolerance = 0.5f;
	constexpr float HammerDamage = 1000000.f;
	constexpr float DeployTimeoutSeconds = 40.f;
	constexpr float PackUpTimeoutSeconds = 60.f;
	constexpr float FastForwardDelaySeconds = 1.f;
	constexpr float TestTimeDilation = 4.f;
	// Inside the default 28 m range, clear of the building; the far tank and the truck factory are well outside.
	const FVector NearTankOffset(0.f, 2200.f, 0.f);
	const FVector FarTankOffset(0.f, 6200.f, 0.f);
	const FVector MedFactoryOffset(0.f, -8000.f, 0.f);
	const FVector2D DefaultAnchor(16796.f, -15808.f);
	const TCHAR* const NearTankPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/"
		"PanzerIII/Ger_Vehicle_PanzerIII_J.Ger_Vehicle_PanzerIII_J_C");
}

bool UFieldKitRecoveryCrewTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("FieldKitRecoveryCrewValidate"));
}

TStatId UFieldKitRecoveryCrewTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRecoveryCrewTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitRecoveryCrewTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitRecoveryCrewTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitRecoveryCrewTestPhase::BeforeResearch:
		TickBeforeResearch();
		return;
	case EFieldKitRecoveryCrewTestPhase::WaitingForCrew:
		TickWaitingForCrew();
		return;
	case EFieldKitRecoveryCrewTestPhase::Repairing:
		TickRepairing();
		return;
	case EFieldKitRecoveryCrewTestPhase::DeployingTruckFactory:
		TickDeployingTruckFactory();
		return;
	case EFieldKitRecoveryCrewTestPhase::CancellingPackUp:
		TickCancellingPackUp();
		return;
	case EFieldKitRecoveryCrewTestPhase::PackingUp:
		TickPackingUp();
		return;
	case EFieldKitRecoveryCrewTestPhase::Redeploying:
		TickRedeploying();
		return;
	case EFieldKitRecoveryCrewTestPhase::KillingFactory:
		TickKillingFactory();
		return;
	case EFieldKitRecoveryCrewTestPhase::Finished:
		return;
	}
}

void UFieldKitRecoveryCrewTestSubsystem::Check(const bool bCondition, const FString& Description,
                                               const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSRecoveryCrewTest, Display, TEXT("RTS_RECOVERYCREW_TEST CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSRecoveryCrewTest, Error, TEXT("RTS_RECOVERYCREW_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitRecoveryCrewTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

float UFieldKitRecoveryCrewTestSubsystem::GetPhaseElapsed() const
{
	return GetNow() - M_PhaseStartSeconds;
}

void UFieldKitRecoveryCrewTestSubsystem::EnterPhase(const EFieldKitRecoveryCrewTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
	bM_PhaseActionDone = false;
	UE_LOG(LogRTSRecoveryCrewTest, Display, TEXT("RTS_RECOVERYCREW_TEST PHASE %s"),
	       *UEnum::GetValueAsString(NewPhase));
}

void UFieldKitRecoveryCrewTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSRecoveryCrewTest, Display, TEXT("RTS_RECOVERYCREW_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitRecoveryCrewTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitRecoveryCrewTestSubsystem::StartGameAndUnpause() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerStartGameControl* StartGameControl = IsValid(Controller)
		                                            ? Controller->FindComponentByClass<UPlayerStartGameControl>()
		                                            : nullptr;
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		if (Controller->GetIsGameOnPause())
		{
			Controller->PauseAndLockGame(false);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Scene and research
// ---------------------------------------------------------------------------------------------------------------

void UFieldKitRecoveryCrewTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	if (not IsValid(FRTS_Statics::GetRTSController(GetWorld())))
	{
		return;
	}
	StartGameAndUnpause();
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = GetNow();
		return;
	}
	if (GetPhaseElapsed() < StartDelaySeconds)
	{
		return;
	}
	if (not SpawnScene())
	{
		Check(false, TEXT("scene_spawned"));
		Finish();
		return;
	}
	Check(true, TEXT("scene_spawned"));
	// A squad kit first: the crew must not take it (Burrower StG 44 would make it a squad of 4).
	ResearchKit(SquadKitTechnology, TEXT("burrower_stg44"));
	UGameplayStatics::SetGlobalTimeDilation(this, TestTimeDilation);
	EnterPhase(EFieldKitRecoveryCrewTestPhase::BeforeResearch);
}

bool UFieldKitRecoveryCrewTestSubsystem::SpawnScene()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(DefaultAnchor, 0.f), M_Anchor))
	{
		return false;
	}
	M_LightForge = SpawnFactory(ENomadicSubtype::Nomadic_GerLightSteelForge, M_Anchor, true);
	FVector MedFactoryGround;
	if (GlobalAbilityHelpers::TryFindGroundLocation(this, M_Anchor + MedFactoryOffset, MedFactoryGround))
	{
		M_MedFactory = SpawnFactory(ENomadicSubtype::Nomadic_GerMedTankFactory, MedFactoryGround, false);
	}
	FVector NearGround;
	FVector FarGround;
	if (GlobalAbilityHelpers::TryFindGroundLocation(this, M_Anchor + NearTankOffset, NearGround))
	{
		M_NearTank = SpawnDamagedTank(NearGround);
	}
	if (GlobalAbilityHelpers::TryFindGroundLocation(this, M_Anchor + FarTankOffset, FarGround))
	{
		M_FarTank = SpawnDamagedTank(FarGround);
	}
	M_NearTankStartHealth = GetHealth(M_NearTank.Get());
	M_FarTankStartHealth = GetHealth(M_FarTank.Get());
	M_NearTankHighestFraction = GetHealthFraction(M_NearTank.Get());
	UE_LOG(LogRTSRecoveryCrewTest, Display,
	       TEXT("RTS_RECOVERYCREW_TEST SCENE forge=%s med=%s near=%s (%.0f hp) far=%s (%.0f hp)"),
	       *GetNameSafe(M_LightForge.Get()), *GetNameSafe(M_MedFactory.Get()), *GetNameSafe(M_NearTank.Get()),
	       M_NearTankStartHealth, *GetNameSafe(M_FarTank.Get()), M_FarTankStartHealth);
	return M_LightForge.IsValid() && M_MedFactory.IsValid() && M_NearTank.IsValid() && M_FarTank.IsValid();
}

ANomadicVehicle* UFieldKitRecoveryCrewTestSubsystem::SpawnFactory(const ENomadicSubtype Subtype,
                                                                  const FVector& Location,
                                                                  const bool bStartAsBuilding) const
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	UWorld* World = GetWorld();
	const ARTSAsyncSpawner* AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(World) || not IsValid(AsyncSpawner))
	{
		return nullptr;
	}
	const FTrainingOption Option(EAllUnitType::UNType_Nomadic, static_cast<uint8>(Subtype));
	UClass* FactoryClass = AsyncSpawner->GetTrainingOptionClass(Option).LoadSynchronous();
	if (not IsValid(FactoryClass) || not FactoryClass->IsChildOf(ANomadicVehicle::StaticClass()))
	{
		UE_LOG(LogRTSRecoveryCrewTest, Error, TEXT("RTS_RECOVERYCREW_TEST no class for %s"),
		       *UEnum::GetValueAsString(Subtype));
		return nullptr;
	}
	const FTransform SpawnTransform(FRotator::ZeroRotator, Location);
	AActor* Spawned = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, FactoryClass, SpawnTransform, PlayerIndex, ESpawnActorCollisionHandlingMethod::AlwaysSpawn,
		[bStartAsBuilding](AActor& Actor)
		{
			// Protected Blueprint setting; set through reflection like a level-placed, unpacked building.
			if (const FBoolProperty* StartAsBuilding = FindFProperty<FBoolProperty>(
				ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding")))
			{
				StartAsBuilding->SetPropertyValue_InContainer(&Actor, bStartAsBuilding);
			}
		});
	ANomadicVehicle* Factory = Cast<ANomadicVehicle>(Spawned);
	if (IsValid(Factory) && bStartAsBuilding)
	{
		// Unattended runs never draw the truck, so its deploy montage never ends on its own.
		Factory->ShippingTest_ForceFinishConversionToBuilding();
	}
	return Factory;
}

ATankMaster* UFieldKitRecoveryCrewTestSubsystem::SpawnDamagedTank(const FVector& Location) const
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	UWorld* World = GetWorld();
	UClass* TankClass = LoadClass<ATankMaster>(nullptr, NearTankPath);
	if (not IsValid(World) || not IsValid(TankClass))
	{
		return nullptr;
	}
	ATankMaster* Tank = Cast<ATankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, TankClass, FTransform(Location), PlayerIndex,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn));
	if (UHealthComponent* Health = IsValid(Tank) ? Tank->FindComponentByClass<UHealthComponent>() : nullptr)
	{
		Health->SetCurrentHealth(Health->GetMaxHealth() * DamagedHealthFraction);
	}
	return Tank;
}

void UFieldKitRecoveryCrewTestSubsystem::ResearchKit(const ETechnology Technology, const TCHAR* Label)
{
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(Technology);
	Check(bInControllerMap, FString::Printf(TEXT("%s_in_controller_tech_map"), Label));
	if (not bInControllerMap || not IsValid(TechManager))
	{
		return;
	}
	TechManager->OnTechResearched(Technology);
	UE_LOG(LogRTSRecoveryCrewTest, Display, TEXT("RTS_RECOVERYCREW_TEST research %s path=tech_manager"), Label);
}

// ---------------------------------------------------------------------------------------------------------------
// Phases
// ---------------------------------------------------------------------------------------------------------------

void UFieldKitRecoveryCrewTestSubsystem::TickBeforeResearch()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	if (GetPhaseElapsed() < BeforeResearchSeconds)
	{
		return;
	}
	Check(GetCrewComponent(M_LightForge.Get()) == nullptr && CountCrewSquadsInWorld() == 0,
	      TEXT("no_crew_before_research"));
	Check(FMath::IsNearlyEqual(GetHealth(M_NearTank.Get()), M_NearTankStartHealth, HealthTolerance),
	      TEXT("no_repair_before_research"));
	ResearchKit(KitTechnology, TEXT("recovery_crews"));
	EnterPhase(EFieldKitRecoveryCrewTestPhase::WaitingForCrew);
}

void UFieldKitRecoveryCrewTestSubsystem::TickWaitingForCrew()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	if (not GetHasWorkingCrew(M_LightForge.Get()))
	{
		if (GetPhaseElapsed() > CrewTimeoutSeconds)
		{
			Check(false, TEXT("light_forge_crew_working"));
			Finish();
		}
		return;
	}
	Check(true, TEXT("light_forge_crew_working"), FString::Printf(TEXT("after %.1f s"), GetPhaseElapsed()));
	CheckCrew(M_LightForge.Get(), TEXT("light_forge"));
	const URecoveryCrewComponent* TruckComponent = GetCrewComponent(M_MedFactory.Get());
	Check(IsValid(TruckComponent) && TruckComponent->GetIsKitApplied()
	      && TruckComponent->GetCrewState() == ERecoveryCrewState::NoCrew,
	      TEXT("truck_factory_kit_applied_without_crew"));
	CheckSecondApplyAddsNothing();
	CheckRangeDisc();
	EnterPhase(EFieldKitRecoveryCrewTestPhase::Repairing);
}

void UFieldKitRecoveryCrewTestSubsystem::TickRepairing()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	M_NearTankHighestFraction = FMath::Max(M_NearTankHighestFraction, GetHealthFraction(M_NearTank.Get()));
	if (not bM_HammeredCrew && GetPhaseElapsed() > HammerAfterSeconds)
	{
		bM_HammeredCrew = true;
		HammerCrew();
	}
	const bool bFullyRepaired = M_NearTankHighestFraction >= 1.f;
	if (not bFullyRepaired && GetPhaseElapsed() < RepairPhaseSeconds)
	{
		return;
	}
	const ATankMaster* NearTank = M_NearTank.Get();
	const float NearMaxHealth = IsValid(NearTank) ? NearTank->FindComponentByClass<UHealthComponent>()->GetMaxHealth()
		                            : 0.f;
	const float Repaired = GetHealth(NearTank) - M_NearTankStartHealth;
	Check(Repaired >= NearMaxHealth * MinRepairedFractionOfMax, TEXT("near_tank_repaired"),
	      FString::Printf(TEXT("repaired=%.0f of max %.0f, fraction now %.2f, after %.1f s"), Repaired,
	                      NearMaxHealth, GetHealthFraction(NearTank), GetPhaseElapsed()));
	Check(FMath::IsNearlyEqual(GetHealth(M_FarTank.Get()), M_FarTankStartHealth, HealthTolerance),
	      TEXT("far_tank_not_repaired"), FString::Printf(TEXT("health %.0f start %.0f"), GetHealth(M_FarTank.Get()),
	                                                     M_FarTankStartHealth));
	CheckCrew(M_LightForge.Get(), TEXT("light_forge_after_repair"));
	EnterPhase(EFieldKitRecoveryCrewTestPhase::DeployingTruckFactory);
}

void UFieldKitRecoveryCrewTestSubsystem::TickDeployingTruckFactory()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	ANomadicVehicle* MedFactory = M_MedFactory.Get();
	if (not GetHasWorkingCrew(MedFactory))
	{
		(void)DeployAndForceFinish(MedFactory);
		if (GetPhaseElapsed() > DeployTimeoutSeconds)
		{
			Check(false, TEXT("truck_factory_crew_after_deploy"));
			EnterPhase(EFieldKitRecoveryCrewTestPhase::CancellingPackUp);
		}
		return;
	}
	Check(true, TEXT("truck_factory_crew_after_deploy"));
	CheckCrew(MedFactory, TEXT("med_factory"));
	M_MedFactoryCrew = GetCrewComponent(MedFactory)->GetCrew();
	EnterPhase(EFieldKitRecoveryCrewTestPhase::CancellingPackUp);
}

void UFieldKitRecoveryCrewTestSubsystem::TickCancellingPackUp()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	ANomadicVehicle* Forge = M_LightForge.Get();
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	const URecoveryCrewComponent* CrewComponent = GetCrewComponent(Forge);
	if (not IsValid(Forge) || not IsValid(Controller) || not IsValid(CrewComponent))
	{
		Check(false, TEXT("pack_up_cancel_setup"));
		Finish();
		return;
	}
	if (not bM_PhaseActionDone)
	{
		// Selected while it packs up: the disc must go with the crew.
		Forge->GetSelectionComponent()->SetUnitSelected();
		Controller->ConvertBackToVehicle(Forge);
		bM_PhaseActionDone = true;
		return;
	}
	if (Forge->GetNomadicStatus() == ENomadStatus::CreatingTruck
		&& CrewComponent->GetCrewState() != ERecoveryCrewState::NoCrew)
	{
		return;
	}
	if (Forge->GetNomadicStatus() == ENomadStatus::CreatingTruck)
	{
		CheckCrewGone(Forge, TEXT("pack_up_started"));
		Check(not CrewComponent->GetIsShowingYardRadius(), TEXT("disc_hidden_while_packing_up_selected"));
		const int32 CrewsBefore = CrewComponent->GetCrewsSpawnedCount();
		Forge->StopCommand();
		Check(Forge->GetNomadicStatus() == ENomadStatus::Building, TEXT("pack_up_cancelled"),
		      UEnum::GetValueAsString(Forge->GetNomadicStatus()));
		Check(CrewComponent->GetCrewsSpawnedCount() == CrewsBefore + 1, TEXT("crew_back_after_cancel"),
		      FString::Printf(TEXT("spawned %d before %d"), CrewComponent->GetCrewsSpawnedCount(), CrewsBefore));
		Forge->GetSelectionComponent()->SetUnitDeselected();
		EnterPhase(EFieldKitRecoveryCrewTestPhase::PackingUp);
		return;
	}
	if (GetPhaseElapsed() > PackUpTimeoutSeconds)
	{
		Check(false, TEXT("pack_up_started"), UEnum::GetValueAsString(Forge->GetNomadicStatus()));
		EnterPhase(EFieldKitRecoveryCrewTestPhase::PackingUp);
	}
}

void UFieldKitRecoveryCrewTestSubsystem::TickPackingUp()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	ANomadicVehicle* Forge = M_LightForge.Get();
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Forge) || not IsValid(Controller))
	{
		Check(false, TEXT("pack_up_setup"));
		Finish();
		return;
	}
	if (not bM_PhaseActionDone)
	{
		if (GetHasWorkingCrew(Forge))
		{
			Controller->ConvertBackToVehicle(Forge);
			bM_PhaseActionDone = true;
		}
		return;
	}
	if (Forge->GetNomadicStatus() != ENomadStatus::Truck)
	{
		if (GetPhaseElapsed() > PackUpTimeoutSeconds)
		{
			Check(false, TEXT("light_forge_packed_up"), UEnum::GetValueAsString(Forge->GetNomadicStatus()));
			Finish();
		}
		return;
	}
	Check(true, TEXT("light_forge_packed_up"));
	CheckCrewGone(Forge, TEXT("packed_up"));
	EnterPhase(EFieldKitRecoveryCrewTestPhase::Redeploying);
}

void UFieldKitRecoveryCrewTestSubsystem::TickRedeploying()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	ANomadicVehicle* Forge = M_LightForge.Get();
	if (not GetHasWorkingCrew(Forge))
	{
		(void)DeployAndForceFinish(Forge);
		if (GetPhaseElapsed() > DeployTimeoutSeconds)
		{
			Check(false, TEXT("crew_after_redeploy"));
			EnterPhase(EFieldKitRecoveryCrewTestPhase::KillingFactory);
		}
		return;
	}
	Check(true, TEXT("crew_after_redeploy"));
	CheckCrew(Forge, TEXT("light_forge_redeployed"));
	Check(CountCrewSquadsInWorld() == 2, TEXT("one_crew_per_standing_factory"),
	      FString::Printf(TEXT("crews=%d"), CountCrewSquadsInWorld()));
	EnterPhase(EFieldKitRecoveryCrewTestPhase::KillingFactory);
}

void UFieldKitRecoveryCrewTestSubsystem::TickKillingFactory()
{
	ANomadicVehicle* MedFactory = M_MedFactory.Get();
	if (not bM_PhaseActionDone)
	{
		bM_PhaseActionDone = true;
		if (IsValid(MedFactory))
		{
			MedFactory->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
		return;
	}
	const ASquadController* Crew = M_MedFactoryCrew.Get();
	Check(not IsValid(Crew), TEXT("crew_gone_with_destroyed_factory"));
	Check(CountCrewSquadsInWorld() == 1, TEXT("only_light_forge_crew_left"),
	      FString::Printf(TEXT("crews=%d"), CountCrewSquadsInWorld()));
	Finish();
}

// ---------------------------------------------------------------------------------------------------------------
// Checks
// ---------------------------------------------------------------------------------------------------------------

URecoveryCrewComponent* UFieldKitRecoveryCrewTestSubsystem::GetCrewComponent(const ANomadicVehicle* Factory) const
{
	return IsValid(Factory) ? Factory->FindComponentByClass<URecoveryCrewComponent>() : nullptr;
}

bool UFieldKitRecoveryCrewTestSubsystem::GetHasWorkingCrew(const ANomadicVehicle* Factory) const
{
	const URecoveryCrewComponent* CrewComponent = GetCrewComponent(Factory);
	return IsValid(CrewComponent) && CrewComponent->GetCrewState() == ERecoveryCrewState::Working
		&& IsValid(CrewComponent->GetCrew());
}

void UFieldKitRecoveryCrewTestSubsystem::CheckCrew(const ANomadicVehicle* Factory, const FString& Label)
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	const URecoveryCrewComponent* CrewComponent = GetCrewComponent(Factory);
	ASquadController* Crew = IsValid(CrewComponent) ? CrewComponent->GetCrew() : nullptr;
	if (not IsValid(Crew))
	{
		Check(false, Label + TEXT("_crew_valid"));
		return;
	}
	const TArray<ASquadUnit*> Soldiers = Crew->GetSquadUnitsChecked();
	Check(Soldiers.Num() == ExpectedCrewSize, Label + TEXT("_crew_size"),
	      FString::Printf(TEXT("soldiers=%d"), Soldiers.Num()));
	const URTSComponent* CrewRTS = Crew->GetRTSComponent();
	Check(IsValid(CrewRTS) && CrewRTS->GetOwningPlayer() == PlayerIndex && CrewRTS->GetSkipTechnologyUpgrades(),
	      Label + TEXT("_crew_owner_and_no_upgrades"));
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	const TConstArrayView<ASquadUnit*> RegisteredSoldiers = IsValid(UnitManager)
		                                                         ? UnitManager->GetSquadUnitsOfPlayerView(PlayerIndex)
		                                                         : TConstArrayView<ASquadUnit*>();
	int32 GoodSoldiers = 0;
	FString Problems;
	for (ASquadUnit* Soldier : Soldiers)
	{
		const UHealthComponent* Health = Soldier->FindComponentByClass<UHealthComponent>();
		const USelectionComponent* Selection = Soldier->FindComponentByClass<USelectionComponent>();
		const AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon();
		const bool bInvulnerable = IsValid(Health) && Health->GetIsInvulnerable();
		const bool bUnselectable = IsValid(Selection) && not Selection->GetCanBeSelected();
		const bool bNotTargetable = not RegisteredSoldiers.Contains(Soldier);
		const bool bWeaponLocked = IsValid(Weapon) && Weapon->GetIsWeaponFireLocked();
		if (bInvulnerable && bUnselectable && bNotTargetable && bWeaponLocked)
		{
			++GoodSoldiers;
			continue;
		}
		Problems += FString::Printf(TEXT(" %s(inv=%d sel=%d tgt=%d wpn=%d)"), *Soldier->GetName(), bInvulnerable,
		                            not bUnselectable, not bNotTargetable, bWeaponLocked);
	}
	Check(GoodSoldiers == Soldiers.Num(), Label + TEXT("_soldiers_invulnerable_unselectable_untargetable_quiet"),
	      Problems);
	const float PostDistance = FVector::Dist2D(CrewComponent->GetCrewPostLocation(), Factory->GetActorLocation());
	Check(PostDistance < CrewComponent->GetRepairRadius(), Label + TEXT("_post_inside_range"),
	      FString::Printf(TEXT("post %.0f cm from the factory"), PostDistance));
}

void UFieldKitRecoveryCrewTestSubsystem::CheckSecondApplyAddsNothing()
{
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const URecoveryCrewComponent* CrewComponent = GetCrewComponent(M_LightForge.Get());
	if (not IsValid(TechManager) || not IsValid(CrewComponent))
	{
		Check(false, TEXT("second_apply_setup"));
		return;
	}
	const ASquadController* CrewBefore = CrewComponent->GetCrew();
	TechManager->CheckTechsToApplyToNomadic(M_LightForge.Get());
	TArray<URecoveryCrewComponent*> Components;
	M_LightForge->GetComponents<URecoveryCrewComponent>(Components);
	Check(Components.Num() == 1 && CrewComponent->GetCrewsSpawnedCount() == 1
	      && CrewComponent->GetCrew() == CrewBefore && CountCrewSquadsInWorld() == 1,
	      TEXT("second_apply_adds_nothing"),
	      FString::Printf(TEXT("components=%d spawned=%d crews=%d"), Components.Num(),
	                      CrewComponent->GetCrewsSpawnedCount(), CountCrewSquadsInWorld()));
}

void UFieldKitRecoveryCrewTestSubsystem::CheckRangeDisc()
{
	const URecoveryCrewComponent* CrewComponent = GetCrewComponent(M_LightForge.Get());
	USelectionComponent* Selection = M_LightForge.IsValid() ? M_LightForge->GetSelectionComponent() : nullptr;
	if (not IsValid(CrewComponent) || not IsValid(Selection))
	{
		Check(false, TEXT("range_disc_setup"));
		return;
	}
	Check(not CrewComponent->GetIsShowingYardRadius(), TEXT("disc_hidden_while_not_selected"));
	Selection->SetUnitSelected();
	Check(CrewComponent->GetIsShowingYardRadius(), TEXT("disc_shown_while_selected"));
	UBehaviourComp* Behaviours = M_LightForge->FindComponentByClass<UBehaviourComp>();
	const URepairCrewBehaviour* Hover = IsValid(Behaviours)
		? Cast<URepairCrewBehaviour>(Behaviours->GetBehaviourByClass(URepairCrewBehaviour::StaticClass())) : nullptr;
	Check(IsValid(Hover), TEXT("recovery_crew_behaviour"));
	if (IsValid(Hover))
	{
		Behaviours->OnBehaviourHovered(true, Hover->GetUIData());
		Check(Hover->GetVisibleDotCount() > 0 && Hover->GetShownRadiusId() == INDEX_NONE,
		      TEXT("crew_links_reuse_selection_disc"));
		Behaviours->OnBehaviourHovered(false, Hover->GetUIData());
		Check(Hover->GetVisibleDotCount() == 0 && CrewComponent->GetIsShowingYardRadius(),
		      TEXT("unhover_keeps_selection_disc"));
	}
	Selection->SetUnitDeselected();
	Check(not CrewComponent->GetIsShowingYardRadius(), TEXT("disc_hidden_after_deselect"));
	// The truck factory has the kit but no crew yet: no disc.
	const URecoveryCrewComponent* TruckComponent = GetCrewComponent(M_MedFactory.Get());
	if (USelectionComponent* TruckSelection = M_MedFactory.IsValid() ? M_MedFactory->GetSelectionComponent() : nullptr;
		IsValid(TruckComponent) && IsValid(TruckSelection))
	{
		TruckSelection->SetUnitSelected();
		Check(not TruckComponent->GetIsShowingYardRadius(), TEXT("no_disc_on_truck"));
		TruckSelection->SetUnitDeselected();
	}
}

void UFieldKitRecoveryCrewTestSubsystem::HammerCrew()
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	const URecoveryCrewComponent* CrewComponent = GetCrewComponent(M_LightForge.Get());
	ASquadController* Crew = IsValid(CrewComponent) ? CrewComponent->GetCrew() : nullptr;
	if (not IsValid(Crew))
	{
		Check(false, TEXT("hammer_crew_valid"));
		return;
	}
	int32 Survivors = 0;
	FString HealthText;
	const TArray<ASquadUnit*> Soldiers = Crew->GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		UHealthComponent* Health = Soldier->FindComponentByClass<UHealthComponent>();
		const float HealthBefore = IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
		// A shell through the actor and a direct burn on the health component.
		Soldier->TakeDamage(HammerDamage, FDamageEvent(), nullptr, nullptr);
		if (IsValid(Health))
		{
			float FireDamage = HammerDamage;
			(void)Health->TakeDamage(FireDamage, ERTSDamageType::Fire);
		}
		const float HealthAfter = IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
		HealthText += FString::Printf(TEXT(" %.0f->%.0f"), HealthBefore, HealthAfter);
		if (IsValid(Soldier) && Soldier->IsUnitAlive() && FMath::IsNearlyEqual(HealthBefore, HealthAfter))
		{
			++Survivors;
		}
	}
	Check(Survivors == ExpectedCrewSize, TEXT("crew_survives_heavy_damage"), HealthText);
}

void UFieldKitRecoveryCrewTestSubsystem::CheckCrewGone(const ANomadicVehicle* Factory, const FString& Label)
{
	const URecoveryCrewComponent* CrewComponent = GetCrewComponent(Factory);
	Check(IsValid(CrewComponent) && CrewComponent->GetCrewState() == ERecoveryCrewState::NoCrew
	      && not IsValid(CrewComponent->GetCrew()), Label + TEXT("_crew_removed"));
}

int32 UFieldKitRecoveryCrewTestSubsystem::CountCrewSquadsInWorld() const
{
	int32 Count = 0;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return Count;
	}
	const FRecoveryCrewSettings DefaultSettings;
	const UClass* CrewClass = DefaultSettings.CrewSquadClass.Get();
	for (TActorIterator<ASquadController> It(World); It; ++It)
	{
		if (IsValid(*It) && IsValid(CrewClass) && It->IsA(CrewClass))
		{
			++Count;
		}
	}
	return Count;
}

bool UFieldKitRecoveryCrewTestSubsystem::DeployAndForceFinish(ANomadicVehicle* Factory)
{
	using namespace FieldKitRecoveryCrewTestPrivate;
	if (not IsValid(Factory))
	{
		return false;
	}
	if (Factory->GetNomadicStatus() == ENomadStatus::Truck && not bM_PhaseActionDone)
	{
		// The convert order of the command card, on the truck's own spot.
		bM_PhaseActionDone = Factory->CreateBuildingAtLocation(Factory->GetActorLocation(),
		                                                       FRotator::ZeroRotator, true)
			== ECommandQueueError::NoError;
		return false;
	}
	if (bM_PhaseActionDone && GetPhaseElapsed() > FastForwardDelaySeconds)
	{
		// Skips the truck rotation, montage and deploy animation, which wait on rendering headless.
		return Factory->ShippingTest_ForceFinishConversionToBuilding();
	}
	return false;
}

float UFieldKitRecoveryCrewTestSubsystem::GetHealth(const ATankMaster* Tank) const
{
	const UHealthComponent* Health = IsValid(Tank) ? Tank->FindComponentByClass<UHealthComponent>() : nullptr;
	return IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
}

float UFieldKitRecoveryCrewTestSubsystem::GetHealthFraction(const ATankMaster* Tank) const
{
	const UHealthComponent* Health = IsValid(Tank) ? Tank->FindComponentByClass<UHealthComponent>() : nullptr;
	return IsValid(Health) ? Health->GetHealthPercentage() : 0.f;
}

#else

bool UFieldKitRecoveryCrewTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldKitRecoveryCrewTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldKitRecoveryCrewTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRecoveryCrewTestSubsystem, STATGROUP_Tickables);
}

#endif

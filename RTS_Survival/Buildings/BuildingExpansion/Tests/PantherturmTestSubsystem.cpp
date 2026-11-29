// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "PantherturmTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BXPConstructionRules/BXPConstructionRules.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVatLoop/BxpVatLoopMeshes.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployEditorLibrary.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSPantherturmTest, Log, All);

namespace PantherturmTestPrivate
{
	constexpr float StartDelaySeconds = 4.f;
	constexpr float CameraTraceLength = 500000.f;
	constexpr float TestTimeDilation = 6.f;
	constexpr float FastForwardDelaySeconds = 1.f;
	constexpr float SpawnTimeoutSeconds = 40.f;
	constexpr float DeployTimeoutSeconds = 60.f;
	constexpr float BxpLoadTimeoutSeconds = 30.f;
	constexpr float BxpBuildTimeoutSeconds = 120.f;
	constexpr float TurretDamageTimeoutSeconds = 60.f;
	constexpr float DeathTimeoutSeconds = 30.f;
	constexpr int32 TestResourceAmount = 1000000;
	constexpr int32 RequiredSlotCount = 2;
	constexpr float TestHitCalibreMm = 75.f;
	constexpr float TestHitStandOff = 400.f;
	constexpr float TestHitReach = 800.f;
	constexpr uint8 EnemyPlayer = 2;
	// The Panther's ring on the casemate roof in the expansion's (= the factory's) frame: mesh socket Turret.
	const FVector TurretSocketLocal(780.f, 530.f, 420.f);
	constexpr float TurretLocationTolerance = 10.f;
	// 20 m in front of the turret (the gun rests toward the gate, +X), inside the KwK 42's range.
	const FVector EnemyOffsetLocal(2780.f, 530.f, 0.f);
	const TCHAR* const EnemyClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");

	FString MeshName(const UStaticMeshComponent* Mesh)
	{
		return IsValid(Mesh) ? GetNameSafe(Mesh->GetStaticMesh()) : TEXT("none");
	}
}

bool UPantherturmTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("PantherturmValidate"));
}

TStatId UPantherturmTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPantherturmTestSubsystem, STATGROUP_Tickables);
}

void UPantherturmTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case EPantherturmTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EPantherturmTestStage::WaitingForTruck:
		TickWaitingForTruck();
		return;
	case EPantherturmTestStage::WaitingForDeploy:
		TickWaitingForDeploy();
		return;
	case EPantherturmTestStage::WaitingForBxpLoaded:
		TickWaitingForBxpLoaded();
		return;
	case EPantherturmTestStage::WaitingForBxpBuilt:
		TickWaitingForBxpBuilt();
		return;
	case EPantherturmTestStage::WaitingForTurretDamage:
		TickWaitingForTurretDamage();
		return;
	case EPantherturmTestStage::WaitingForPackUpCheck:
		TickWaitingForPackUpCheck();
		return;
	case EPantherturmTestStage::WaitingForBxpDeath:
		TickWaitingForBxpDeath();
		return;
	case EPantherturmTestStage::Finished:
		return;
	}
}

void UPantherturmTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSPantherturmTest, Display, TEXT("RTS_PANTHERTURM_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSPantherturmTest, Error, TEXT("RTS_PANTHERTURM_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UPantherturmTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UPantherturmTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

void UPantherturmTestSubsystem::EnterStage(const EPantherturmTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
	bM_StageActionDone = false;
	UE_LOG(LogRTSPantherturmTest, Display, TEXT("RTS_PANTHERTURM_TEST STAGE %s"), *UEnum::GetValueAsString(NewStage));
}

void UPantherturmTestSubsystem::FailAndFinish(const FString& Description, const FString& Details)
{
	Check(false, Description, Details);
	Finish();
}

void UPantherturmTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSPantherturmTest, Display, TEXT("RTS_PANTHERTURM_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	EnterStage(EPantherturmTestStage::Finished);
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

ACPPController* UPantherturmTestSubsystem::GetPlayerController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

int32 UPantherturmTestSubsystem::GetResource(const ERTSResourceType ResourceType) const
{
	const ACPPController* Controller = GetPlayerController();
	const UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	return IsValid(Resources) ? Resources->GetResourceAmount(ResourceType) : 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Start, truck, deploy, placement
// ---------------------------------------------------------------------------------------------------------------

void UPantherturmTestSubsystem::TickWaitingForStart()
{
	using namespace PantherturmTestPrivate;
	if (not StartGameAndGetIsReady())
	{
		return;
	}
	if (M_BootSeconds < 0.f)
	{
		M_BootSeconds = GetNow();
		return;
	}
	if (GetNow() - M_BootSeconds < StartDelaySeconds)
	{
		return;
	}
	if (not FindAnchor(M_Anchor))
	{
		FailAndFinish(TEXT("found_ground_anchor"));
		return;
	}
	GivePlayerResources();
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		FailAndFinish(TEXT("async_spawner_found"));
		return;
	}
	// The class mapping shows when the option click loads the Pantherturm; the preview mesh mapping here.
	const UStaticMesh* PreviewMesh =
		Spawner->SyncGetBuildingExpansionPreviewMesh(EBuildingExpansionType::BTX_GerExperimentalPantherturm);
	Check(IsValid(PreviewMesh), TEXT("spawner_maps_preview_mesh"), GetNameSafe(PreviewMesh));
	TWeakObjectPtr<UPantherturmTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic,
		                static_cast<uint8>(ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory)),
		M_Anchor, this, 0,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_Factory = Cast<ANomadicVehicle>(SpawnedActor);
			}
		},
		FRotator::ZeroRotator);
	Check(bRequested, TEXT("factory_truck_spawn_requested"));
	EnterStage(EPantherturmTestStage::WaitingForTruck);
}

bool UPantherturmTestSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller))
	{
		return false;
	}
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

bool UPantherturmTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace PantherturmTestPrivate;
	float AnchorX = 0.f;
	float AnchorY = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("PantherturmAnchorX="), AnchorX)
		&& FParse::Value(FCommandLine::Get(), TEXT("PantherturmAnchorY="), AnchorY))
	{
		return GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(AnchorX, AnchorY, 0.f), OutAnchor);
	}
	const UWorld* World = GetWorld();
	const APlayerController* Controller = GetPlayerController();
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return false;
	}
	const FVector CameraLocation = Controller->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = Controller->PlayerCameraManager->GetCameraRotation().Vector();
	FHitResult GroundHit;
	if (not World->LineTraceSingleByChannel(GroundHit, CameraLocation, CameraLocation + CameraForward * CameraTraceLength,
	                                        ECC_Visibility))
	{
		return false;
	}
	return GlobalAbilityHelpers::TryFindGroundLocation(this, GroundHit.Location, OutAnchor);
}

void UPantherturmTestSubsystem::GivePlayerResources() const
{
	using namespace PantherturmTestPrivate;
	const ACPPController* Controller = GetPlayerController();
	UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return;
	}
	const TArray<ERTSResourceType> ResourceTypes = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal, ERTSResourceType::Resource_VehicleParts,
		ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo, ERTSResourceType::Resource_Intel,
		ERTSResourceType::Blueprint_Weapon, ERTSResourceType::Blueprint_Vehicle, ERTSResourceType::Blueprint_Energy,
		ERTSResourceType::Blueprint_Construction,
	};
	for (const ERTSResourceType ResourceType : ResourceTypes)
	{
		Resources->CheatAddStorage(ResourceType, TestResourceAmount);
		Resources->AddResource(ResourceType, TestResourceAmount);
	}
}

void UPantherturmTestSubsystem::TickWaitingForTruck()
{
	using namespace PantherturmTestPrivate;
	if (not M_Factory.IsValid())
	{
		if (GetStageElapsed() > SpawnTimeoutSeconds)
		{
			FailAndFinish(TEXT("factory_truck_spawned"));
		}
		return;
	}
	Check(true, TEXT("factory_truck_spawned"), M_Factory->GetName());
	UGameplayStatics::SetGlobalTimeDilation(this, TestTimeDilation);
	EnterStage(EPantherturmTestStage::WaitingForDeploy);
}

void UPantherturmTestSubsystem::TickWaitingForDeploy()
{
	using namespace PantherturmTestPrivate;
	ANomadicVehicle* Factory = M_Factory.Get();
	if (not IsValid(Factory))
	{
		FailAndFinish(TEXT("factory_alive_for_deploy"));
		return;
	}
	if (Factory->GetNomadicStatus() == ENomadStatus::Truck)
	{
		const ECommandQueueError Error = Factory->CreateBuildingAtLocation(Factory->GetActorLocation(),
		                                                                  FRotator::ZeroRotator, true);
		bM_StageActionDone |= Error == ECommandQueueError::NoError;
	}
	else if (Factory->GetNomadicStatus() != ENomadStatus::Building && bM_StageActionDone
		&& GetStageElapsed() > FastForwardDelaySeconds)
	{
		(void)Factory->ShippingTest_ForceFinishConversionToBuilding();
	}
	if (Factory->GetNomadicStatus() != ENomadStatus::Building)
	{
		if (GetStageElapsed() > DeployTimeoutSeconds)
		{
			FailAndFinish(TEXT("factory_deployed"));
		}
		return;
	}
	Check(true, TEXT("factory_deployed"));
	const int32 SlotCount = Factory->GetBuildingExpansions().Num();
	Check(SlotCount >= RequiredSlotCount, TEXT("factory_has_two_slots"), FString::Printf(TEXT("slots=%d"), SlotCount));
	const TArray<FBxpOptionData> Options = Factory->GetUnlockedBuildingExpansionTypes();
	const bool bOffered = Options.ContainsByPredicate([](const FBxpOptionData& Option)
	{
		return Option.ExpansionType == EBuildingExpansionType::BTX_GerExperimentalPantherturm
			&& Option.BxpConstructionRules.ConstructionType == EBxpConstructionType::AtBuildingOrigin;
	});
	FString OptionNames;
	for (const FBxpOptionData& Option : Options)
	{
		OptionNames += UEnum::GetValueAsString(Option.ExpansionType) + TEXT(" ");
	}
	Check(bOffered, TEXT("factory_offers_pantherturm_origin_option"), OptionNames);
	if (not bOffered || SlotCount < RequiredSlotCount)
	{
		Finish();
		return;
	}
	StartPlacingPantherturm();
}

void UPantherturmTestSubsystem::StartPlacingPantherturm()
{
	ACPPController* Controller = GetPlayerController();
	ANomadicVehicle* Factory = M_Factory.Get();
	const TArray<FBxpOptionData> Options = Factory->GetUnlockedBuildingExpansionTypes();
	const FBxpOptionData* Option = Options.FindByPredicate([](const FBxpOptionData& Each)
	{
		return Each.ExpansionType == EBuildingExpansionType::BTX_GerExperimentalPantherturm;
	});
	if (not IsValid(Controller) || Option == nullptr)
	{
		FailAndFinish(TEXT("controller_and_option_for_click"));
		return;
	}
	TScriptInterface<IBuildingExpansionOwner> Owner;
	Owner.SetObject(Factory);
	Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Factory));
	// Slot 0 stays empty (the 37mm Flak's), so a slot index that skips empty slots shows.
	M_SlotIndex = 1;
	M_RadixiteBeforeClick = GetResource(ERTSResourceType::Resource_Radixite);
	M_MetalBeforeClick = GetResource(ERTSResourceType::Resource_Metal);
	Controller->ExpandBuildingWithBxpAndStartPreview(*Option, Owner, M_SlotIndex, false);
	EnterStage(EPantherturmTestStage::WaitingForBxpLoaded);
}

void UPantherturmTestSubsystem::TickWaitingForBxpLoaded()
{
	using namespace PantherturmTestPrivate;
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement())
	{
		if (GetStageElapsed() > BxpLoadTimeoutSeconds)
		{
			FailAndFinish(TEXT("pantherturm_loaded_for_placement"));
		}
		return;
	}
	const UStaticMeshComponent* AttachMesh = M_Factory->GetAttachToMeshComponent();
	if (not IsValid(AttachMesh) || not IsValid(Controller->CPPConstructionPreviewRef))
	{
		FailAndFinish(TEXT("found_placement_click_location"));
		return;
	}
	FVector ClickLocation = AttachMesh->GetComponentLocation();
	Controller->CPPConstructionPreviewRef->ShippingTest_PrimeBxpPlacementAtLocation(ClickLocation);
	const bool bPlaced = Controller->MapTest_PlaceLoadedBxpAtLocation(ClickLocation);
	Check(bPlaced, TEXT("pantherturm_placed_by_click"));
	if (not bPlaced)
	{
		Finish();
		return;
	}
	EnterStage(EPantherturmTestStage::WaitingForBxpBuilt);
}

// ---------------------------------------------------------------------------------------------------------------
// Construction and the built Pantherturm
// ---------------------------------------------------------------------------------------------------------------

UStaticMeshComponent* UPantherturmTestSubsystem::GetLoopMesh(const ABuildingExpansion& Pantherturm) const
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes(&Pantherturm);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->ComponentHasTag(FName(BxpVatLoopPrimitiveData::ComponentTag)))
		{
			return Mesh;
		}
	}
	return nullptr;
}

ACPPTurretsMaster* UPantherturmTestSubsystem::GetTurret() const
{
	const ABuildingExpansion* Pantherturm = M_Pantherturm.Get();
	if (not IsValid(Pantherturm))
	{
		return nullptr;
	}
	const TArray<ACPPTurretsMaster*> Turrets = Pantherturm->GetTurrets();
	return Turrets.Num() > 0 ? Turrets[0] : nullptr;
}

float UPantherturmTestSubsystem::GetClock(const UStaticMeshComponent& Mesh)
{
	const TArray<float>& Data = Mesh.GetCustomPrimitiveData().Data;
	return Data.IsValidIndex(BxpVatLoopPrimitiveData::ClockIndex) ? Data[BxpVatLoopPrimitiveData::ClockIndex] : 0.f;
}

void UPantherturmTestSubsystem::TickWaitingForBxpBuilt()
{
	using namespace PantherturmTestPrivate;
	ABuildingExpansion* Pantherturm = IsValid(M_Factory.Get())
		                                  ? M_Factory->GetBuildingExpansionAtIndex(M_SlotIndex)
		                                  : nullptr;
	if (IsValid(Pantherturm))
	{
		M_Pantherturm = Pantherturm;
		if (not bM_SawConstructionState
			&& Pantherturm->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild)
		{
			bM_SawConstructionState = true;
			CheckConstructionState(*Pantherturm);
		}
	}
	if (not IsValid(Pantherturm) || Pantherturm->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
	{
		if (GetStageElapsed() > BxpBuildTimeoutSeconds)
		{
			FailAndFinish(TEXT("pantherturm_built"),
			              FString::Printf(TEXT("bxp=%s status=%s"), *GetNameSafe(Pantherturm),
			                              IsValid(Pantherturm)
				                              ? *UEnum::GetValueAsString(Pantherturm->GetBuildingExpansionStatus())
				                              : TEXT("-")));
		}
		return;
	}
	Check(true, TEXT("pantherturm_built"));
	CheckBuiltPantherturm(*Pantherturm);
	SpawnEnemyInFront();
}

void UPantherturmTestSubsystem::CheckConstructionState(const ABuildingExpansion& Pantherturm)
{
	const UWallHoleDamageComponent* Holes = Pantherturm.FindComponentByClass<UWallHoleDamageComponent>();
	const UStaticMeshComponent* Building = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	const UStaticMeshComponent* Loop = GetLoopMesh(Pantherturm);
	Check(IsValid(Loop) && not Loop->IsVisible(), TEXT("loop_mesh_hidden_while_building"),
	      FString::Printf(TEXT("loop=%s visible=%d"), *GetNameSafe(Loop), IsValid(Loop) && Loop->IsVisible() ? 1 : 0));
	Check(PantherturmTestPrivate::MeshName(Building).EndsWith(TEXT("_Construction")),
	      TEXT("construction_mesh_carries_the_crane_pieces"), PantherturmTestPrivate::MeshName(Building));
}

void UPantherturmTestSubsystem::CheckBuiltPantherturm(ABuildingExpansion& Pantherturm)
{
	using namespace DeveloperSettings::GameBalance::UnitCosts::Bxps;
	Check(bM_SawConstructionState, TEXT("saw_the_construction_state"));
	const int32 RadixitePaid = M_RadixiteBeforeClick - GetResource(ERTSResourceType::Resource_Radixite);
	const int32 MetalPaid = M_MetalBeforeClick - GetResource(ERTSResourceType::Resource_Metal);
	Check(RadixitePaid == GerExperimentalPantherturm_Radixite && MetalPaid == GerExperimentalPantherturm_Metal,
	      TEXT("pantherturm_price_taken"), FString::Printf(TEXT("radixite=%d metal=%d"), RadixitePaid, MetalPaid));
	Check(Pantherturm.GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerExperimentalPantherturm,
	      TEXT("pantherturm_type_matches_blueprint"), UEnum::GetValueAsString(Pantherturm.GetBuildingExpansionType()));
	const UWallHoleDamageComponent* Holes = Pantherturm.FindComponentByClass<UWallHoleDamageComponent>();
	const UStaticMeshComponent* Building = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	Check(PantherturmTestPrivate::MeshName(Building) == TEXT("SM_GerExperimental_Pantherturm"),
	      TEXT("building_mesh_is_the_static_casemate"), PantherturmTestPrivate::MeshName(Building));
	const UStaticMeshComponent* Loop = GetLoopMesh(Pantherturm);
	const float Clock = IsValid(Loop) ? GetClock(*Loop) : -9.f;
	const float Now = GetWorld()->GetTimeSeconds();
	Check(IsValid(Loop) && Loop->IsVisible() && Clock >= 0.f && Clock <= Now + 0.01f,
	      TEXT("loop_mesh_shown_with_running_clock"),
	      FString::Printf(TEXT("loop=%s visible=%d clock=%.2f now=%.2f"), *PantherturmTestPrivate::MeshName(Loop),
	                      IsValid(Loop) && Loop->IsVisible() ? 1 : 0, Clock, Now));
	if (IsValid(Loop))
	{
		CheckLoopMaterials(*Loop);
	}
	CheckTurret(Pantherturm);
	CheckHoles(Pantherturm);
}

void UPantherturmTestSubsystem::CheckTurret(const ABuildingExpansion& Pantherturm)
{
	using namespace PantherturmTestPrivate;
	ACPPTurretsMaster* Turret = GetTurret();
	TArray<UWeaponState*> Weapons = IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>();
	FString WeaponNames;
	for (const UWeaponState* Weapon : Weapons)
	{
		if (IsValid(Weapon))
		{
			WeaponNames += UEnum::GetValueAsString(Weapon->GetRawWeaponData().WeaponName) + TEXT(" ");
		}
	}
	Check(IsValid(Turret) && GetNameSafe(Turret->GetClass()).Contains(TEXT("PantherD")) && Weapons.Num() > 0,
	      TEXT("pantherturm_has_panther_turret_with_weapons"),
	      FString::Printf(TEXT("turret=%s class=%s weapons=%d [%s]"), *GetNameSafe(Turret),
	                      IsValid(Turret) ? *GetNameSafe(Turret->GetClass()) : TEXT("-"), Weapons.Num(), *WeaponNames));
	if (not IsValid(Turret))
	{
		return;
	}
	const FVector Expected = Pantherturm.GetActorTransform().TransformPosition(TurretSocketLocal);
	const FVector Local = Pantherturm.GetActorTransform().InverseTransformPosition(Turret->GetActorLocation());
	const float Distance = FVector::Distance(Turret->GetActorLocation(), Expected);
	const FRotator RelativeRotation = (Turret->GetActorQuat() * Pantherturm.GetActorQuat().Inverse()).Rotator();
	Check(Distance <= TurretLocationTolerance && FMath::Abs(RelativeRotation.Pitch) < 1.f
	      && FMath::Abs(RelativeRotation.Roll) < 1.f && Turret->IsHidden() == false,
	      TEXT("turret_sits_upright_on_the_casemate_ring"),
	      FString::Printf(TEXT("local=%s expected=%s off=%.1f rot=%s hidden=%d"), *Local.ToCompactString(),
	                      *TurretSocketLocal.ToCompactString(), Distance, *RelativeRotation.ToCompactString(),
	                      Turret->IsHidden() ? 1 : 0));
}

void UPantherturmTestSubsystem::CheckLoopMaterials(const UStaticMeshComponent& Loop)
{
	const UStaticMesh* Mesh = Loop.GetStaticMesh();
	const int32 UvSets = IsValid(Mesh) && Mesh->GetRenderData() && Mesh->GetRenderData()->LODResources.Num() > 0
		                     ? Mesh->GetRenderData()->LODResources[0].GetNumTexCoords()
		                     : 0;
	Check(UvSets == 6 && Loop.GetCollisionEnabled() == ECollisionEnabled::NoCollision
	      && IsValid(Mesh) && Mesh->GetPositiveBoundsExtension().Size() > 100.f,
	      TEXT("loop_mesh_has_vat_uvs_bounds_extension_no_collision"),
	      FString::Printf(TEXT("uv_sets=%d collision=%d extension=%s"), UvSets,
	                      static_cast<int32>(Loop.GetCollisionEnabled()),
	                      IsValid(Mesh) ? *Mesh->GetPositiveBoundsExtension().ToCompactString() : TEXT("-")));
	const UStaticMeshComponent* Template = Cast<UStaticMeshComponent>(Loop.GetArchetype());
	for (int32 Slot = 0; Slot < Loop.GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Material = IsValid(Template) ? Template->GetMaterial(Slot) : Loop.GetMaterial(Slot);
		FString Chain;
		for (const UMaterialInterface* Cur = Material; IsValid(Cur);)
		{
			Chain += Cur->GetName() + TEXT(">");
			const UMaterialInstance* Instance = Cast<UMaterialInstance>(Cur);
			Cur = IsValid(Instance) ? Instance->Parent.Get() : nullptr;
		}
		float LoopSeconds = 0.f;
		float Frames = 0.f;
		UTexture* Offset = nullptr;
		if (IsValid(Material))
		{
			(void)Material->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("VatLoopSeconds"))), LoopSeconds);
			(void)Material->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("VatLoopFrames"))), Frames);
			(void)Material->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("VatLoopOffset"))), Offset);
		}
		const FString Compiled = UNomadicDeployEditorLibrary::DescribeCompiledResource(Material);
		const bool bCompiledOk = Compiled.Contains(TEXT("uses_wpo=1")) && not Compiled.Contains(TEXT("ERROR"));
		// Headless -nullrhi has no shader maps; then only the parameters and the chain are checked.
		const bool bNoResource = Compiled.Contains(TEXT("no resource"));
		Check(Chain.Contains(TEXT("VatLoop")) && FMath::IsNearlyEqual(LoopSeconds, 20.f) && FMath::IsNearlyEqual(Frames, 181.f)
		      && IsValid(Offset) && GetNameSafe(Offset).Contains(TEXT("Pantherturm_VatLoopOffset"))
		      && (bCompiledOk || bNoResource),
		      FString::Printf(TEXT("loop_material_slot_%d_vat_loop_wpo"), Slot),
		      FString::Printf(TEXT("chain=%s seconds=%.1f frames=%.0f offset=%s compiled=[%s]"), *Chain, LoopSeconds, Frames,
		                      *GetNameSafe(Offset), *Compiled));
	}
}

void UPantherturmTestSubsystem::CheckHoles(ABuildingExpansion& Pantherturm)
{
	using namespace PantherturmTestPrivate;
	UWallHoleDamageComponent* Holes = Pantherturm.FindComponentByClass<UWallHoleDamageComponent>();
	UStaticMeshComponent* WallMesh = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	Check(IsValid(WallMesh), TEXT("pantherturm_has_wall_hole_component"));
	if (not IsValid(WallMesh))
	{
		return;
	}
	TArray<FVector> LocalAimPoints;
	Pantherturm.GetAimOffsetPoints(LocalAimPoints);
	const FVector Centre = WallMesh->Bounds.Origin;
	int32 Hits = 0;
	float RemovedArea = 0.f;
	for (const FVector& LocalAimPoint : LocalAimPoints)
	{
		const FVector AimPoint = Pantherturm.GetActorTransform().TransformPosition(LocalAimPoint);
		FVector Outward = (AimPoint - Centre).GetSafeNormal2D();
		if (Outward.IsNearlyZero())
		{
			Outward = FVector(1.f, 0.f, 0.f);
		}
		const FVector Direction = (Outward + FVector(0.f, 0.f, 0.35f)).GetSafeNormal();
		const FVector ShotStart = AimPoint + Direction * TestHitStandOff;
		const FVector ShotEnd = ShotStart - Direction * TestHitReach;
		FHitResult Hit;
		if (not WallMesh->LineTraceComponent(Hit, ShotStart, ShotEnd, FCollisionQueryParams(NAME_None, true)))
		{
			UE_LOG(LogRTSPantherturmTest, Display, TEXT("RTS_PANTHERTURM_TEST HOLE_SHOT aim=%s missed collision"),
			       *LocalAimPoint.ToCompactString());
			continue;
		}
		++Hits;
		const float Removed = Holes->Debug_FireTestHit(Hit.Location, -Direction, TestHitCalibreMm);
		RemovedArea += Removed;
		UE_LOG(LogRTSPantherturmTest, Display, TEXT("RTS_PANTHERTURM_TEST HOLE_SHOT aim=%s hit=%s removed=%.3f holes=%d"),
		       *LocalAimPoint.ToCompactString(),
		       *Pantherturm.GetActorTransform().InverseTransformPosition(Hit.Location).ToCompactString(), Removed,
		       Holes->GetHoleCount());
	}
	FString SlotMaterials;
	for (int32 Slot = 0; Slot < WallMesh->GetNumMaterials(); ++Slot)
	{
		SlotMaterials += GetNameSafe(WallMesh->GetMaterial(Slot)) + TEXT(" ");
	}
	Check(LocalAimPoints.Num() >= 3 && Hits > 0 && Holes->GetHoleCount() > 0, TEXT("pantherturm_shell_holes_cut"),
	      FString::Printf(TEXT("aim_points=%d hits=%d holes=%d removed_m2=%.3f materials=%s"), LocalAimPoints.Num(), Hits,
	                      Holes->GetHoleCount(), RemovedArea, *SlotMaterials));
}

// ---------------------------------------------------------------------------------------------------------------
// The turret fights
// ---------------------------------------------------------------------------------------------------------------

void UPantherturmTestSubsystem::SpawnEnemyInFront()
{
	using namespace PantherturmTestPrivate;
	UWorld* World = GetWorld();
	const ABuildingExpansion* Pantherturm = M_Pantherturm.Get();
	UClass* EnemyClass = LoadClass<AActor>(nullptr, EnemyClassPath);
	if (not IsValid(World) || not IsValid(Pantherturm) || not IsValid(EnemyClass))
	{
		FailAndFinish(TEXT("enemy_tank_class_and_pantherturm"));
		return;
	}
	FVector EnemyGround = Pantherturm->GetActorTransform().TransformPosition(EnemyOffsetLocal);
	GlobalAbilityHelpers::TryFindGroundLocation(this, EnemyGround, EnemyGround);
	const FRotator FacingTurret = (Pantherturm->GetActorLocation() - EnemyGround).GetSafeNormal2D().Rotation();
	AActor* Enemy = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, EnemyClass, FTransform(FacingTurret, EnemyGround),
	                                                          EnemyPlayer);
	Check(IsValid(Enemy), TEXT("enemy_tank_spawned_in_front"), EnemyGround.ToCompactString());
	const UHealthComponent* Health = IsValid(Enemy) ? Enemy->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(Health))
	{
		Finish();
		return;
	}
	M_Enemy = Enemy;
	M_EnemyStartHealth = Health->GetCurrentHealth();
	EnterStage(EPantherturmTestStage::WaitingForTurretDamage);
}

void UPantherturmTestSubsystem::TickWaitingForTurretDamage()
{
	using namespace PantherturmTestPrivate;
	AActor* Enemy = M_Enemy.Get();
	const UHealthComponent* Health = IsValid(Enemy) ? Enemy->FindComponentByClass<UHealthComponent>() : nullptr;
	const bool bDamaged = not IsValid(Health) || Health->GetCurrentHealth() < M_EnemyStartHealth;
	if (not bDamaged && GetStageElapsed() <= TurretDamageTimeoutSeconds)
	{
		return;
	}
	const ACPPTurretsMaster* Turret = GetTurret();
	Check(bDamaged, TEXT("panther_turret_damages_enemy_tank"),
	      FString::Printf(TEXT("health=%.0f start=%.0f targeted=%d"), IsValid(Health) ? Health->GetCurrentHealth() : 0.f,
	                      M_EnemyStartHealth,
	                      IsValid(Turret) && Enemy != nullptr && Turret->GetCurrentTargetActor() == Enemy ? 1 : 0));
	if (IsValid(Enemy))
	{
		UGameplayStatics::ApplyDamage(Enemy, 1000000.f, GetPlayerController(), nullptr, nullptr);
	}
	// Start the pack-up check on the Pantherturm itself (what the factory's pack-up calls on its expansions).
	ABuildingExpansion* Pantherturm = M_Pantherturm.Get();
	if (not IsValid(Pantherturm))
	{
		FailAndFinish(TEXT("pantherturm_alive_for_pack_up"));
		return;
	}
	UNomadicDeployEditorLibrary::TestStartBxpPackUp(Pantherturm, 30.f);
	const UStaticMeshComponent* Loop = GetLoopMesh(*Pantherturm);
	const UWallHoleDamageComponent* Holes = Pantherturm->FindComponentByClass<UWallHoleDamageComponent>();
	const UStaticMeshComponent* Building = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	Check(IsValid(Loop) && not Loop->IsVisible() && MeshName(Building).EndsWith(TEXT("_Construction")),
	      TEXT("loop_mesh_hidden_during_pack_up"),
	      FString::Printf(TEXT("visible=%d building=%s status=%s"), IsValid(Loop) && Loop->IsVisible() ? 1 : 0,
	                      *MeshName(Building), *UEnum::GetValueAsString(Pantherturm->GetBuildingExpansionStatus())));
	EnterStage(EPantherturmTestStage::WaitingForPackUpCheck);
}

void UPantherturmTestSubsystem::TickWaitingForPackUpCheck()
{
	ABuildingExpansion* Pantherturm = M_Pantherturm.Get();
	if (GetStageElapsed() < 1.f)
	{
		return;
	}
	if (not IsValid(Pantherturm))
	{
		FailAndFinish(TEXT("pantherturm_alive_for_cancel"));
		return;
	}
	UNomadicDeployEditorLibrary::TestCancelBxpPackUp(Pantherturm);
	const UStaticMeshComponent* Loop = GetLoopMesh(*Pantherturm);
	const float Clock = IsValid(Loop) ? GetClock(*Loop) : -9.f;
	Check(IsValid(Loop) && Loop->IsVisible() && Clock >= 0.f
	      && Pantherturm->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built,
	      TEXT("loop_mesh_back_after_cancelled_pack_up"),
	      FString::Printf(TEXT("visible=%d clock=%.2f status=%s"), IsValid(Loop) && Loop->IsVisible() ? 1 : 0, Clock,
	                      *UEnum::GetValueAsString(Pantherturm->GetBuildingExpansionStatus())));
	UGameplayStatics::ApplyDamage(Pantherturm, 1000000.f, GetPlayerController(), nullptr, nullptr);
	EnterStage(EPantherturmTestStage::WaitingForBxpDeath);
}

void UPantherturmTestSubsystem::TickWaitingForBxpDeath()
{
	using namespace PantherturmTestPrivate;
	const ABuildingExpansion* Pantherturm = M_Pantherturm.Get();
	const UStaticMeshComponent* Loop = IsValid(Pantherturm) ? GetLoopMesh(*Pantherturm) : nullptr;
	const bool bFrozenOrGone = not IsValid(Loop) || GetClock(*Loop) < 0.f;
	if (not bFrozenOrGone)
	{
		if (GetStageElapsed() > DeathTimeoutSeconds)
		{
			FailAndFinish(TEXT("loop_frozen_on_death"), FString::Printf(TEXT("clock=%.3f"), IsValid(Loop) ? GetClock(*Loop) : 0.f));
		}
		return;
	}
	Check(true, TEXT("loop_frozen_on_death"),
	      FString::Printf(TEXT("bxp=%s loop_clock=%.3f (negative = frozen, no loop = destroyed)"), *GetNameSafe(Pantherturm),
	                      IsValid(Loop) ? GetClock(*Loop) : 0.f));
	Finish();
}

#else

bool UPantherturmTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UPantherturmTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UPantherturmTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPantherturmTestSubsystem, STATGROUP_Tickables);
}

#endif

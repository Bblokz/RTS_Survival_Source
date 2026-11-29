// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "SchuerzenRackTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Animation/AnimInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#if WITH_EDITORONLY_DATA
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#endif
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpBonuses/SchuerzenRackBonus/SchuerzenRackBonusSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVatLoop/BxpVatLoopMeshes.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Missions/Tests/MissionMapTestLibrary.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployEditorLibrary.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSchuerzenTest, Log, All);

namespace SchuerzenRackTestPrivate
{
	constexpr float StartDelaySeconds = 4.f;
	constexpr float CameraTraceLength = 500000.f;
	constexpr float TestTimeDilation = 6.f;
	constexpr float FastForwardDelaySeconds = 1.f;
	constexpr float SpawnTimeoutSeconds = 40.f;
	constexpr float DeployTimeoutSeconds = 60.f;
	constexpr float BxpLoadTimeoutSeconds = 30.f;
	constexpr float BxpBuildTimeoutSeconds = 90.f;
	constexpr float TrainTimeoutSeconds = 90.f;
	constexpr float DeathTimeoutSeconds = 30.f;
	// Real seconds the trained tank gets to finish its module setup before its zones are counted.
	constexpr float ModuleSettleSeconds = 2.f;
	constexpr int32 TestResourceAmount = 1000000;
	constexpr int32 RequiredSlotCount = 3;
	constexpr float TestHitCalibreMm = 75.f;
	constexpr float TestHitStandOff = 400.f;
	constexpr float TestHitReach = 800.f;
	constexpr uint8 PlayerIndex = 1;
	// Sphere radii (cm) swept along each crane bone segment against the rack's collision.
	const float ClearanceLadder[] = {25.f, 50.f, 100.f, 200.f, 400.f};
	// The davit's swept envelope in factory space (cm): pillar axis, jib + plate radius, heights.
	const FVector2D DavitAxis(-516.3f, 374.9f);
	constexpr float DavitEnvelopeRadius = 330.f;
	constexpr float DavitEnvelopeMinZ = 380.f;
	constexpr float DavitEnvelopeMaxZ = 710.f;
	const TCHAR* const PanelHullPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/SpacedArmor/SM_PanzerIIIM_SpacedArmor_Hull_AddOnPanels.SM_PanzerIIIM_SpacedArmor_Hull_AddOnPanels");

	FTrainingOption GetPzIIIMOption()
	{
		return FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIII_M));
	}

	FString MeshName(const UStaticMeshComponent* Mesh)
	{
		return IsValid(Mesh) ? GetNameSafe(Mesh->GetStaticMesh()) : TEXT("none");
	}

	UStaticMeshComponent* FindHull(const ATankMaster& Tank)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Tank);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->GetName().StartsWith(TEXT("Hull")) && not Mesh->GetName().StartsWith(TEXT("HullMg")))
			{
				return Mesh;
			}
		}
		return nullptr;
	}

	float DistanceToDavitEnvelope(const FVector& FactoryLocal)
	{
		const float Radial = FVector2D::Distance(FVector2D(FactoryLocal.X, FactoryLocal.Y), DavitAxis);
		const float OutRadial = FMath::Max(0.f, Radial - DavitEnvelopeRadius);
		const float OutZ = FactoryLocal.Z < DavitEnvelopeMinZ
			                   ? DavitEnvelopeMinZ - FactoryLocal.Z
			                   : FMath::Max(0.f, FactoryLocal.Z - DavitEnvelopeMaxZ);
		return FMath::Sqrt(OutRadial * OutRadial + OutZ * OutZ);
	}
}

bool USchuerzenRackTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("SchuerzenRackValidate"));
}

TStatId USchuerzenRackTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USchuerzenRackTestSubsystem, STATGROUP_Tickables);
}

void USchuerzenRackTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case ESchuerzenRackTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case ESchuerzenRackTestStage::WaitingForTruck:
		TickWaitingForTruck();
		return;
	case ESchuerzenRackTestStage::WaitingForDeploy:
		TickWaitingForDeploy();
		return;
	case ESchuerzenRackTestStage::WaitingForBxpLoaded:
		TickWaitingForBxpLoaded();
		return;
	case ESchuerzenRackTestStage::WaitingForBxpBuilt:
		TickWaitingForBxpBuilt();
		return;
	case ESchuerzenRackTestStage::WaitingForSkirtedTank:
		TickWaitingForSkirtedTank();
		return;
	case ESchuerzenRackTestStage::WaitingForPackUpCheck:
		TickWaitingForPackUpCheck();
		return;
	case ESchuerzenRackTestStage::WaitingForBxpDeath:
		TickWaitingForBxpDeath();
		return;
	case ESchuerzenRackTestStage::WaitingForPlainTank:
		TickWaitingForPlainTank();
		return;
	case ESchuerzenRackTestStage::Finished:
		return;
	}
}

void USchuerzenRackTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSSchuerzenTest, Error, TEXT("RTS_SCHUERZEN_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float USchuerzenRackTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float USchuerzenRackTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

void USchuerzenRackTestSubsystem::EnterStage(const ESchuerzenRackTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
	bM_StageActionDone = false;
	UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST STAGE %s"), *UEnum::GetValueAsString(NewStage));
}

void USchuerzenRackTestSubsystem::FailAndFinish(const FString& Description, const FString& Details)
{
	Check(false, Description, Details);
	Finish();
}

void USchuerzenRackTestSubsystem::Finish()
{
	LogCrane();
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	EnterStage(ESchuerzenRackTestStage::Finished);
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

ACPPController* USchuerzenRackTestSubsystem::GetPlayerController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

// ---------------------------------------------------------------------------------------------------------------
// Start, truck, deploy, placement
// ---------------------------------------------------------------------------------------------------------------

void USchuerzenRackTestSubsystem::TickWaitingForStart()
{
	using namespace SchuerzenRackTestPrivate;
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
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		M_KnownTanks.Add(*It);
	}
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		FailAndFinish(TEXT("async_spawner_found"));
		return;
	}
	// The class mapping shows when the option click loads the rack; the preview mesh mapping here.
	const UStaticMesh* PreviewMesh =
		Spawner->SyncGetBuildingExpansionPreviewMesh(EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack);
	Check(IsValid(PreviewMesh), TEXT("spawner_maps_preview_mesh"), GetNameSafe(PreviewMesh));
	TWeakObjectPtr<USchuerzenRackTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMedTankFactory)),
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
	EnterStage(ESchuerzenRackTestStage::WaitingForTruck);
}

bool USchuerzenRackTestSubsystem::StartGameAndGetIsReady() const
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

bool USchuerzenRackTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace SchuerzenRackTestPrivate;
	float AnchorX = 0.f;
	float AnchorY = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("SchuerzenAnchorX="), AnchorX)
		&& FParse::Value(FCommandLine::Get(), TEXT("SchuerzenAnchorY="), AnchorY))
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

void USchuerzenRackTestSubsystem::GivePlayerResources() const
{
	using namespace SchuerzenRackTestPrivate;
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

void USchuerzenRackTestSubsystem::TickWaitingForTruck()
{
	using namespace SchuerzenRackTestPrivate;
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
	EnterStage(ESchuerzenRackTestStage::WaitingForDeploy);
}

void USchuerzenRackTestSubsystem::TickWaitingForDeploy()
{
	using namespace SchuerzenRackTestPrivate;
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
	Check(SlotCount >= RequiredSlotCount, TEXT("factory_has_three_slots"), FString::Printf(TEXT("slots=%d"), SlotCount));
	const TArray<FBxpOptionData> Options = Factory->GetUnlockedBuildingExpansionTypes();
	const bool bOffered = Options.ContainsByPredicate([](const FBxpOptionData& Option)
	{
		return Option.ExpansionType == EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack
			&& Option.BxpConstructionRules.ConstructionType == EBxpConstructionType::AtBuildingOrigin;
	});
	FString OptionNames;
	for (const FBxpOptionData& Option : Options)
	{
		OptionNames += UEnum::GetValueAsString(Option.ExpansionType) + TEXT(" ");
	}
	Check(bOffered, TEXT("factory_offers_schuerzen_rack_origin_option"), OptionNames);
	if (not bOffered || SlotCount < RequiredSlotCount)
	{
		Finish();
		return;
	}
	StartPlacingRack();
}

void USchuerzenRackTestSubsystem::StartPlacingRack()
{
	ACPPController* Controller = GetPlayerController();
	ANomadicVehicle* Factory = M_Factory.Get();
	const TArray<FBxpOptionData> Options = Factory->GetUnlockedBuildingExpansionTypes();
	const FBxpOptionData* Option = Options.FindByPredicate([](const FBxpOptionData& Each)
	{
		return Each.ExpansionType == EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack;
	});
	if (not IsValid(Controller) || Option == nullptr)
	{
		FailAndFinish(TEXT("controller_and_option_for_click"));
		return;
	}
	TScriptInterface<IBuildingExpansionOwner> Owner;
	Owner.SetObject(Factory);
	Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Factory));
	// Slot 0 stays empty, as in the round-2 test, so a slot index that skips empty slots shows.
	M_SlotIndex = 1;
	Controller->ExpandBuildingWithBxpAndStartPreview(*Option, Owner, M_SlotIndex, false);
	EnterStage(ESchuerzenRackTestStage::WaitingForBxpLoaded);
}

void USchuerzenRackTestSubsystem::TickWaitingForBxpLoaded()
{
	using namespace SchuerzenRackTestPrivate;
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement())
	{
		if (GetStageElapsed() > BxpLoadTimeoutSeconds)
		{
			FailAndFinish(TEXT("rack_loaded_for_placement"));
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
	Check(bPlaced, TEXT("rack_placed_by_click"));
	if (not bPlaced)
	{
		Finish();
		return;
	}
	EnterStage(ESchuerzenRackTestStage::WaitingForBxpBuilt);
}

// ---------------------------------------------------------------------------------------------------------------
// Construction and the built rack
// ---------------------------------------------------------------------------------------------------------------

UStaticMeshComponent* USchuerzenRackTestSubsystem::GetLoopMesh(const ABuildingExpansion& Rack) const
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes(&Rack);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->ComponentHasTag(FName(BxpVatLoopPrimitiveData::ComponentTag)))
		{
			return Mesh;
		}
	}
	return nullptr;
}

float USchuerzenRackTestSubsystem::GetClock(const UStaticMeshComponent& Mesh)
{
	const TArray<float>& Data = Mesh.GetCustomPrimitiveData().Data;
	return Data.IsValidIndex(BxpVatLoopPrimitiveData::ClockIndex) ? Data[BxpVatLoopPrimitiveData::ClockIndex] : 0.f;
}

void USchuerzenRackTestSubsystem::TickWaitingForBxpBuilt()
{
	using namespace SchuerzenRackTestPrivate;
	ABuildingExpansion* Rack = IsValid(M_Factory.Get()) ? M_Factory->GetBuildingExpansionAtIndex(M_SlotIndex) : nullptr;
	if (IsValid(Rack))
	{
		M_Rack = Rack;
		if (not bM_SawConstructionState && Rack->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild)
		{
			bM_SawConstructionState = true;
			CheckConstructionState(*Rack);
		}
	}
	if (not IsValid(Rack) || Rack->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
	{
		if (GetStageElapsed() > BxpBuildTimeoutSeconds)
		{
			FailAndFinish(TEXT("rack_built"), FString::Printf(TEXT("rack=%s status=%s"), *GetNameSafe(Rack),
			                                                 IsValid(Rack) ? *UEnum::GetValueAsString(Rack->GetBuildingExpansionStatus()) : TEXT("-")));
		}
		return;
	}
	Check(true, TEXT("rack_built"));
	CheckBuiltRack(*Rack);
	if (not ClickTrainPzIIIM())
	{
		Finish();
		return;
	}
	EnterStage(ESchuerzenRackTestStage::WaitingForSkirtedTank);
}

void USchuerzenRackTestSubsystem::CheckConstructionState(const ABuildingExpansion& Rack)
{
	const UWallHoleDamageComponent* Holes = Rack.FindComponentByClass<UWallHoleDamageComponent>();
	const UStaticMeshComponent* Building = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	const UStaticMeshComponent* Loop = GetLoopMesh(Rack);
	Check(IsValid(Loop) && not Loop->IsVisible(), TEXT("loop_mesh_hidden_while_building"),
	      FString::Printf(TEXT("loop=%s visible=%d"), *GetNameSafe(Loop), IsValid(Loop) && Loop->IsVisible() ? 1 : 0));
	Check(SchuerzenRackTestPrivate::MeshName(Building).EndsWith(TEXT("_Construction")),
	      TEXT("construction_mesh_carries_the_moving_pieces"), SchuerzenRackTestPrivate::MeshName(Building));
}

void USchuerzenRackTestSubsystem::CheckBuiltRack(ABuildingExpansion& Rack)
{
	Check(bM_SawConstructionState, TEXT("saw_the_construction_state"));
	Check(Rack.GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack,
	      TEXT("rack_type_matches_blueprint"), UEnum::GetValueAsString(Rack.GetBuildingExpansionType()));
	const UWallHoleDamageComponent* Holes = Rack.FindComponentByClass<UWallHoleDamageComponent>();
	const UStaticMeshComponent* Building = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	Check(SchuerzenRackTestPrivate::MeshName(Building) == TEXT("SM_GerMedFactory_SchuerzenRack"),
	      TEXT("building_mesh_is_the_static_rack"), SchuerzenRackTestPrivate::MeshName(Building));
	const UStaticMeshComponent* Loop = GetLoopMesh(Rack);
	const float Clock = IsValid(Loop) ? GetClock(*Loop) : -9.f;
	const float Now = GetWorld()->GetTimeSeconds();
	Check(IsValid(Loop) && Loop->IsVisible() && Clock >= 0.f && Clock <= Now + 0.01f,
	      TEXT("loop_mesh_shown_with_running_clock"),
	      FString::Printf(TEXT("loop=%s visible=%d clock=%.2f now=%.2f"), *SchuerzenRackTestPrivate::MeshName(Loop),
	                      IsValid(Loop) && Loop->IsVisible() ? 1 : 0, Clock, Now));
	if (IsValid(Loop))
	{
		CheckLoopMaterials(*Loop);
	}
	const USchuerzenRackBonusSubsystem* Bonus = GetWorld()->GetSubsystem<USchuerzenRackBonusSubsystem>();
	Check(IsValid(Bonus) && Bonus->GetIsBonusActiveForFactory(M_Factory.Get()), TEXT("bonus_active_for_factory"));
	CheckHoles(Rack);
}

void USchuerzenRackTestSubsystem::CheckLoopMaterials(const UStaticMeshComponent& Loop)
{
	const UStaticMesh* Mesh = Loop.GetStaticMesh();
	const int32 UvSets = IsValid(Mesh) && Mesh->GetRenderData() && Mesh->GetRenderData()->LODResources.Num() > 0
		                     ? Mesh->GetRenderData()->LODResources[0].GetNumTexCoords()
		                     : 0;
	const FBoxSphereBounds MeshBounds = IsValid(Mesh) ? Mesh->GetBounds() : FBoxSphereBounds();
	Check(UvSets == 6 && Loop.GetCollisionEnabled() == ECollisionEnabled::NoCollision
	      && IsValid(Mesh) && Mesh->GetPositiveBoundsExtension().Size() > 100.f,
	      TEXT("loop_mesh_has_vat_uvs_bounds_extension_no_collision"),
	      FString::Printf(TEXT("uv_sets=%d collision=%d extension=%s bounds=%s"), UvSets,
	                      static_cast<int32>(Loop.GetCollisionEnabled()),
	                      IsValid(Mesh) ? *Mesh->GetPositiveBoundsExtension().ToCompactString() : TEXT("-"),
	                      *MeshBounds.BoxExtent.ToCompactString()));
	// The Blueprint's own materials: the energy component swaps every mesh to the low-power material while the owner
	// lacks power (then the loop stands still at the modelled pose) and restores them afterwards.
	const UStaticMeshComponent* Template = Cast<UStaticMeshComponent>(Loop.GetArchetype());
	UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST loop live material 0 = %s (template %s)"),
	       *GetNameSafe(Loop.GetMaterial(0)), *GetNameSafe(Template));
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
		      && IsValid(Offset) && GetNameSafe(Offset).Contains(TEXT("VatLoopOffset")) && (bCompiledOk || bNoResource),
		      FString::Printf(TEXT("loop_material_slot_%d_vat_loop_wpo"), Slot),
		      FString::Printf(TEXT("chain=%s seconds=%.1f frames=%.0f offset=%s compiled=[%s]"), *Chain, LoopSeconds, Frames,
		                      *GetNameSafe(Offset), *Compiled));
	}
}

void USchuerzenRackTestSubsystem::CheckHoles(ABuildingExpansion& Rack)
{
	using namespace SchuerzenRackTestPrivate;
	UWallHoleDamageComponent* Holes = Rack.FindComponentByClass<UWallHoleDamageComponent>();
	UStaticMeshComponent* WallMesh = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	Check(IsValid(WallMesh), TEXT("rack_has_wall_hole_component"));
	if (not IsValid(WallMesh))
	{
		return;
	}
	TArray<FVector> LocalAimPoints;
	Rack.GetAimOffsetPoints(LocalAimPoints);
	const FVector Centre = WallMesh->Bounds.Origin;
	int32 Hits = 0;
	float RemovedArea = 0.f;
	for (const FVector& LocalAimPoint : LocalAimPoints)
	{
		const FVector AimPoint = Rack.GetActorTransform().TransformPosition(LocalAimPoint);
		FVector Outward = (AimPoint - Centre).GetSafeNormal2D();
		if (Outward.IsNearlyZero())
		{
			Outward = FVector(1.f, 0.f, 0.f);
		}
		// Shots come in from the outside and slightly from above, like a tank on lower ground would not; the roof is
		// the rack's biggest target.
		const FVector Direction = (Outward + FVector(0.f, 0.f, 0.35f)).GetSafeNormal();
		const FVector ShotStart = AimPoint + Direction * TestHitStandOff;
		const FVector ShotEnd = ShotStart - Direction * TestHitReach;
		FHitResult Hit;
		if (not WallMesh->LineTraceComponent(Hit, ShotStart, ShotEnd, FCollisionQueryParams(NAME_None, true)))
		{
			UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST HOLE_SHOT aim=%s missed collision"),
			       *LocalAimPoint.ToCompactString());
			continue;
		}
		++Hits;
		const float Removed = Holes->Debug_FireTestHit(Hit.Location, -Direction, TestHitCalibreMm);
		RemovedArea += Removed;
		UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST HOLE_SHOT aim=%s hit=%s removed=%.3f holes=%d"),
		       *LocalAimPoint.ToCompactString(),
		       *Rack.GetActorTransform().InverseTransformPosition(Hit.Location).ToCompactString(), Removed,
		       Holes->GetHoleCount());
	}
	FString SlotMaterials;
	for (int32 Slot = 0; Slot < WallMesh->GetNumMaterials(); ++Slot)
	{
		SlotMaterials += GetNameSafe(WallMesh->GetMaterial(Slot)) + TEXT(" ");
	}
	Check(LocalAimPoints.Num() >= 3 && Hits > 0 && Holes->GetHoleCount() > 0, TEXT("rack_shell_holes_cut"),
	      FString::Printf(TEXT("aim_points=%d hits=%d holes=%d removed_m2=%.3f materials=%s"), LocalAimPoints.Num(), Hits,
	                      Holes->GetHoleCount(), RemovedArea, *SlotMaterials));
}

// ---------------------------------------------------------------------------------------------------------------
// The bonus: trained tanks
// ---------------------------------------------------------------------------------------------------------------

bool USchuerzenRackTestSubsystem::ClickTrainPzIIIM()
{
	using namespace SchuerzenRackTestPrivate;
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		M_KnownTanks.Add(*It);
	}
	const int32 ClickResult = UMissionMapTestLibrary::MapTest_ClickTrainingOption(M_Factory.Get(), GetPzIIIMOption());
	constexpr int32 Queued = 1;
	Check(ClickResult == Queued, TEXT("pz3m_training_click_queued"), FString::Printf(TEXT("result=%d"), ClickResult));
	return ClickResult == Queued;
}

ATankMaster* USchuerzenRackTestSubsystem::FindNewTrainedPzIIIM()
{
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		if (M_KnownTanks.Contains(*It))
		{
			continue;
		}
		const URTSComponent* RTSComponent = It->GetRTSComponent();
		if (IsValid(RTSComponent) && RTSComponent->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PzIII_M
			&& RTSComponent->GetOwningPlayer() == SchuerzenRackTestPrivate::PlayerIndex)
		{
			return *It;
		}
	}
	return nullptr;
}

void USchuerzenRackTestSubsystem::TickWaitingForSkirtedTank()
{
	using namespace SchuerzenRackTestPrivate;
	SampleCrane();
	ATankMaster* Tank = M_SkirtedTank.IsValid() ? M_SkirtedTank.Get() : FindNewTrainedPzIIIM();
	const UTrainerComponent* Trainer = M_Factory.IsValid() ? M_Factory->GetTrainerComponent() : nullptr;
	const UArmorCalculation* Armor = IsValid(Tank) ? Tank->FindComponentByClass<UArmorCalculation>() : nullptr;
	if (IsValid(Tank) && not M_SkirtedTank.IsValid())
	{
		M_SkirtedTank = Tank;
	}
	const bool bReady = IsValid(Armor) && Armor->GetAreModulesFinalized() && IsValid(Trainer) && Trainer->GetIsQueueEmpty();
	if (not bReady)
	{
		if (GetStageElapsed() > TrainTimeoutSeconds)
		{
			FailAndFinish(TEXT("skirted_pz3m_trained"), GetNameSafe(Tank));
		}
		return;
	}
	if (not bM_StageActionDone)
	{
		// Let the zones install and the hull settle before counting.
		bM_StageActionDone = true;
		M_SettleStart = GetNow();
		return;
	}
	if (GetNow() - M_SettleStart < ModuleSettleSeconds)
	{
		return;
	}
	const UStaticMeshComponent* Hull = FindHull(*Tank);
	const UAddOnArmorPanelsComponent* Panels = Tank->FindComponentByClass<UAddOnArmorPanelsComponent>();
	const USchuerzenRackBonusSubsystem* Bonus = GetWorld()->GetSubsystem<USchuerzenRackBonusSubsystem>();
	M_SkirtedModuleCount = Armor->GetInstalledModuleCount();
	Check(IsValid(Hull) && Hull->GetStaticMesh() == LoadObject<UStaticMesh>(nullptr, PanelHullPath) && IsValid(Panels)
	      && IsValid(Bonus) && Bonus->GetSkirtedTankCount() == 1,
	      TEXT("trained_pz3m_got_panel_hull_and_panels"),
	      FString::Printf(TEXT("tank=%s hull=%s panels=%d skirted=%d modules=%d"), *Tank->GetName(), *MeshName(Hull),
	                      IsValid(Panels) ? 1 : 0, IsValid(Bonus) ? Bonus->GetSkirtedTankCount() : -1, M_SkirtedModuleCount));
	// Start the pack-up check on the rack itself (what the factory's pack-up calls on its expansions).
	ABuildingExpansion* Rack = M_Rack.Get();
	if (not IsValid(Rack))
	{
		FailAndFinish(TEXT("rack_alive_for_pack_up"));
		return;
	}
	UNomadicDeployEditorLibrary::TestStartBxpPackUp(Rack, 30.f);
	const UStaticMeshComponent* Loop = GetLoopMesh(*Rack);
	const UWallHoleDamageComponent* Holes = Rack->FindComponentByClass<UWallHoleDamageComponent>();
	Check(IsValid(Loop) && not Loop->IsVisible()
	      && MeshName(IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr).EndsWith(TEXT("_Construction")),
	      TEXT("loop_mesh_hidden_during_pack_up"),
	      FString::Printf(TEXT("visible=%d building=%s status=%s"), IsValid(Loop) && Loop->IsVisible() ? 1 : 0,
	                      *MeshName(IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr),
	                      *UEnum::GetValueAsString(Rack->GetBuildingExpansionStatus())));
	EnterStage(ESchuerzenRackTestStage::WaitingForPackUpCheck);
}

void USchuerzenRackTestSubsystem::TickWaitingForPackUpCheck()
{
	ABuildingExpansion* Rack = M_Rack.Get();
	if (GetStageElapsed() < 1.f)
	{
		return;
	}
	if (not IsValid(Rack))
	{
		FailAndFinish(TEXT("rack_alive_for_cancel"));
		return;
	}
	UNomadicDeployEditorLibrary::TestCancelBxpPackUp(Rack);
	const UStaticMeshComponent* Loop = GetLoopMesh(*Rack);
	const float Clock = IsValid(Loop) ? GetClock(*Loop) : -9.f;
	Check(IsValid(Loop) && Loop->IsVisible() && Clock >= 0.f
	      && Rack->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built,
	      TEXT("loop_mesh_back_after_cancelled_pack_up"),
	      FString::Printf(TEXT("visible=%d clock=%.2f status=%s"), IsValid(Loop) && Loop->IsVisible() ? 1 : 0, Clock,
	                      *UEnum::GetValueAsString(Rack->GetBuildingExpansionStatus())));
	// The rack dies: the bonus must go and the loop freeze.
	UGameplayStatics::ApplyDamage(Rack, 1000000.f, GetPlayerController(), nullptr, nullptr);
	EnterStage(ESchuerzenRackTestStage::WaitingForBxpDeath);
}

void USchuerzenRackTestSubsystem::TickWaitingForBxpDeath()
{
	using namespace SchuerzenRackTestPrivate;
	const USchuerzenRackBonusSubsystem* Bonus = GetWorld()->GetSubsystem<USchuerzenRackBonusSubsystem>();
	const bool bBonusGone = IsValid(Bonus) && not Bonus->GetIsBonusActiveForFactory(M_Factory.Get());
	const ABuildingExpansion* Rack = M_Rack.Get();
	if (not bBonusGone)
	{
		if (GetStageElapsed() > DeathTimeoutSeconds)
		{
			FailAndFinish(TEXT("bonus_removed_when_rack_dies"), FString::Printf(TEXT("rack=%s"), *GetNameSafe(Rack)));
		}
		return;
	}
	const UStaticMeshComponent* Loop = IsValid(Rack) ? GetLoopMesh(*Rack) : nullptr;
	Check(true, TEXT("bonus_removed_when_rack_dies"),
	      FString::Printf(TEXT("rack=%s loop_clock=%.3f (negative = frozen)"), *GetNameSafe(Rack),
	                      IsValid(Loop) ? GetClock(*Loop) : 0.f));
	if (IsValid(Loop))
	{
		Check(GetClock(*Loop) < 0.f, TEXT("loop_frozen_on_death"), FString::Printf(TEXT("clock=%.3f"), GetClock(*Loop)));
	}
	if (not ClickTrainPzIIIM())
	{
		Finish();
		return;
	}
	EnterStage(ESchuerzenRackTestStage::WaitingForPlainTank);
}

void USchuerzenRackTestSubsystem::TickWaitingForPlainTank()
{
	using namespace SchuerzenRackTestPrivate;
	SampleCrane();
	ATankMaster* Tank = FindNewTrainedPzIIIM();
	const UTrainerComponent* Trainer = M_Factory.IsValid() ? M_Factory->GetTrainerComponent() : nullptr;
	const UArmorCalculation* Armor = IsValid(Tank) ? Tank->FindComponentByClass<UArmorCalculation>() : nullptr;
	const bool bReady = IsValid(Armor) && Armor->GetAreModulesFinalized() && IsValid(Trainer) && Trainer->GetIsQueueEmpty();
	if (not bReady)
	{
		if (GetStageElapsed() > TrainTimeoutSeconds)
		{
			FailAndFinish(TEXT("plain_pz3m_trained"), GetNameSafe(Tank));
		}
		return;
	}
	const UStaticMeshComponent* Hull = FindHull(*Tank);
	const bool bPanels = IsValid(Tank->FindComponentByClass<UAddOnArmorPanelsComponent>());
	const int32 Modules = Armor->GetInstalledModuleCount();
	Check(IsValid(Hull) && Hull->GetStaticMesh() != LoadObject<UStaticMesh>(nullptr, PanelHullPath) && not bPanels,
	      TEXT("pz3m_trained_after_the_rack_died_is_plain"),
	      FString::Printf(TEXT("tank=%s hull=%s panels=%d"), *Tank->GetName(), *MeshName(Hull), bPanels ? 1 : 0));
	Check(M_SkirtedModuleCount == Modules + 2, TEXT("skirted_tank_has_two_more_add_on_zones"),
	      FString::Printf(TEXT("skirted=%d plain=%d"), M_SkirtedModuleCount, Modules));
	Finish();
}

// ---------------------------------------------------------------------------------------------------------------
// The factory crane's real reach
// ---------------------------------------------------------------------------------------------------------------

USkeletalMeshComponent* USchuerzenRackTestSubsystem::FindFactoryCrane() const
{
	const ANomadicVehicle* Factory = M_Factory.Get();
	if (not IsValid(Factory))
	{
		return nullptr;
	}
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (*It != Factory && It->GetAttachParentActor() != Factory)
		{
			continue;
		}
		TInlineComponentArray<USkeletalMeshComponent*> Skeletals(*It);
		for (USkeletalMeshComponent* Skeletal : Skeletals)
		{
			if (IsValid(Skeletal) && GetNameSafe(Skeletal->GetSkeletalMeshAsset()).Contains(TEXT("Crane")))
			{
				return Skeletal;
			}
		}
	}
	return nullptr;
}

void USchuerzenRackTestSubsystem::SampleCrane()
{
	using namespace SchuerzenRackTestPrivate;
	USkeletalMeshComponent* Crane = FindFactoryCrane();
	const ABuildingExpansion* Rack = M_Rack.Get();
	if (not IsValid(Crane) || not IsValid(M_Factory.Get()) || not IsValid(Crane->GetSkeletalMeshAsset()))
	{
		return;
	}
	// Headless the crane is never rendered; without this its pose would not follow the montage.
	Crane->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	const TArray<FTransform>& ComponentSpace = Crane->GetComponentSpaceTransforms();
	if (ComponentSpace.Num() == 0)
	{
		return;
	}
	const UAnimInstance* Anim = Crane->GetAnimInstance();
	const bool bMontage = IsValid(Anim) && Anim->IsAnyMontagePlaying();
	++M_CraneSamples;
	M_CraneMontageSamples += bMontage ? 1 : 0;
	const float RootScaleNow = ComponentSpace[0].GetScale3D().X;
	const float RootScaleRef = Crane->GetSkeletalMeshAsset()->GetRefSkeleton().GetRefBonePose()[0].GetScale3D().X;
	M_CraneRootScaleNow = RootScaleNow;
	M_CraneRootScaleRef = RootScaleRef;
	M_CraneMaxBoundsExtent = FMath::Max(M_CraneMaxBoundsExtent, static_cast<float>(Crane->Bounds.BoxExtent.GetMax()));
	const float FullSizeFactor = RootScaleNow > KINDA_SMALL_NUMBER ? RootScaleRef / RootScaleNow : 1.f;
	const UWallHoleDamageComponent* Holes = IsValid(Rack) ? Rack->FindComponentByClass<UWallHoleDamageComponent>() : nullptr;
	UStaticMeshComponent* RackMesh = IsValid(Holes) ? Holes->GetWallMeshComponent() : nullptr;
	const FTransform FactoryTransform = M_Factory->GetActorTransform();
	const FVector RootWorld = Crane->GetComponentTransform().TransformPosition(ComponentSpace[0].GetLocation());
	const FVector Pivot = FactoryTransform.InverseTransformPosition(RootWorld);
	auto FullSize = [&RootWorld, FullSizeFactor](const FVector& World)
	{
		return RootWorld + (World - RootWorld) * FullSizeFactor;
	};
	if (M_CraneSamples % 2 == 0)
	{
		SampleCraneVertices(*Crane, RackMesh, bMontage);
	}
	const int32 BoneCount = Crane->GetNumBones();
	for (int32 Bone = 0; Bone < BoneCount; ++Bone)
	{
		const FName BoneName = Crane->GetBoneName(Bone);
		const FVector World = Crane->GetBoneLocation(BoneName);
		for (int32 Reading = 0; Reading < 2; ++Reading)
		{
			const bool bFull = Reading == 1;
			const FVector Local = FactoryTransform.InverseTransformPosition(bFull ? FullSize(World) : World);
			float& MaxReach = bFull ? M_CraneFullMaxReach : M_CraneMaxReach;
			float& MinZ = bFull ? M_CraneFullMinZ : M_CraneMinZ;
			float& MaxZ = bFull ? M_CraneFullMaxZ : M_CraneMaxZ;
			float& EnvelopeGap = bFull ? M_CraneFullMinDavitEnvelopeGap : M_CraneMinDavitEnvelopeGap;
			FString& Closest = bFull ? M_CraneFullClosestBone : M_CraneClosestBone;
			MaxReach = FMath::Max(MaxReach, static_cast<float>(FVector2D::Distance(FVector2D(Local), FVector2D(Pivot))));
			MinZ = FMath::Min(MinZ, static_cast<float>(Local.Z));
			MaxZ = FMath::Max(MaxZ, static_cast<float>(Local.Z));
			const float Gap = DistanceToDavitEnvelope(Local);
			if (Gap < EnvelopeGap)
			{
				EnvelopeGap = Gap;
				Closest = BoneName.ToString();
			}
		}
		const FName ParentName = Crane->GetParentBone(BoneName);
		if (ParentName.IsNone() || not IsValid(RackMesh))
		{
			continue;
		}
		const FVector ParentWorld = Crane->GetBoneLocation(ParentName);
		const FString Label = ParentName.ToString() + TEXT(">") + BoneName.ToString();
		SweepCraneSegment(*RackMesh, ParentWorld, World, M_CraneMinClearanceBracket, TEXT("as_posed ") + Label, bMontage);
		SweepCraneSegment(*RackMesh, FullSize(ParentWorld), FullSize(World), M_CraneFullMinClearanceBracket,
		                  TEXT("mesh_size ") + Label, bMontage);
	}
}

void USchuerzenRackTestSubsystem::SweepCraneSegment(UStaticMeshComponent& RackMesh, const FVector& From, const FVector& To,
                                                    float& InOutBracket, const FString& Label, const bool bMontage) const
{
	for (const float Radius : SchuerzenRackTestPrivate::ClearanceLadder)
	{
		if (InOutBracket >= 0.f && Radius >= InOutBracket)
		{
			return;
		}
		FHitResult Hit;
		if (RackMesh.SweepComponent(Hit, From, To + FVector(0.f, 0.f, 0.01f), FQuat::Identity,
		                            FCollisionShape::MakeSphere(Radius), true))
		{
			InOutBracket = Radius;
			UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST CRANE touch r=%.0f %s montage=%d at=%s"), Radius,
			       *Label, bMontage ? 1 : 0,
			       *M_Factory->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint).ToCompactString());
			return;
		}
	}
}

void USchuerzenRackTestSubsystem::CacheCraneVertices(const USkeletalMeshComponent& Crane)
{
	bM_CraneVertsCached = true;
	const USkeletalMesh* Mesh = Crane.GetSkeletalMeshAsset();
#if WITH_EDITORONLY_DATA
	const FSkeletalMeshModel* Model = IsValid(Mesh) ? Mesh->GetImportedModel() : nullptr;
	if (Model == nullptr || Model->LODModels.Num() == 0)
	{
		UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST CRANE no imported model for vertex clearance"));
		return;
	}
	for (const FSkelMeshSection& Section : Model->LODModels[0].Sections)
	{
		for (const FSoftSkinVertex& Vertex : Section.SoftVertices)
		{
			int32 Best = 0;
			for (int32 Influence = 1; Influence < MAX_TOTAL_INFLUENCES; ++Influence)
			{
				if (Vertex.InfluenceWeights[Influence] > Vertex.InfluenceWeights[Best])
				{
					Best = Influence;
				}
			}
			const int32 LocalBone = Vertex.InfluenceBones[Best];
			if (not Section.BoneMap.IsValidIndex(LocalBone))
			{
				continue;
			}
			M_CraneVerts.Add(Vertex.Position);
			M_CraneVertBones.Add(Section.BoneMap[LocalBone]);
		}
	}
	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	const TArray<FTransform>& Local = RefSkeleton.GetRefBonePose();
	TArray<FTransform> RefComponentSpace;
	RefComponentSpace.SetNum(Local.Num());
	M_CraneRefInverse.SetNum(Local.Num());
	for (int32 Bone = 0; Bone < Local.Num(); ++Bone)
	{
		const int32 Parent = RefSkeleton.GetParentIndex(Bone);
		RefComponentSpace[Bone] = Parent == INDEX_NONE ? Local[Bone] : Local[Bone] * RefComponentSpace[Parent];
		M_CraneRefInverse[Bone] = RefComponentSpace[Bone].Inverse();
	}
	UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST CRANE cached %d vertices on %d bones"), M_CraneVerts.Num(),
	       Local.Num());
#endif
}

void USchuerzenRackTestSubsystem::SampleCraneVertices(const USkeletalMeshComponent& Crane, UStaticMeshComponent* RackMesh,
                                                      const bool bMontage)
{
	using namespace SchuerzenRackTestPrivate;
	if (not bM_CraneVertsCached)
	{
		CacheCraneVertices(Crane);
	}
	const TArray<FTransform>& ComponentSpace = Crane.GetComponentSpaceTransforms();
	if (M_CraneVerts.Num() == 0 || ComponentSpace.Num() != M_CraneRefInverse.Num())
	{
		return;
	}
	++M_CraneVertSamples;
	const FTransform ComponentToWorld = Crane.GetComponentTransform();
	const FTransform FactoryTransform = M_Factory->GetActorTransform();
	const FVector Pivot = FactoryTransform.InverseTransformPosition(ComponentToWorld.GetLocation());
	const FBox RackBox = IsValid(RackMesh) ? RackMesh->Bounds.GetBox().ExpandBy(250.f) : FBox(ForceInit);
	static const float VertexLadder[] = {10.f, 25.f, 50.f, 100.f, 200.f};
	for (int32 Index = 0; Index < M_CraneVerts.Num(); ++Index)
	{
		const int32 Bone = M_CraneVertBones[Index];
		const FVector Posed = ComponentSpace[Bone].TransformPosition(
			M_CraneRefInverse[Bone].TransformPosition(FVector(M_CraneVerts[Index])));
		const FVector World = ComponentToWorld.TransformPosition(Posed);
		const FVector Local = FactoryTransform.InverseTransformPosition(World);
		M_CraneVertMaxReach = FMath::Max(M_CraneVertMaxReach,
		                                 static_cast<float>(FVector2D::Distance(FVector2D(Local), FVector2D(Pivot))));
		M_CraneVertMinZ = FMath::Min(M_CraneVertMinZ, static_cast<float>(Local.Z));
		M_CraneVertMaxZ = FMath::Max(M_CraneVertMaxZ, static_cast<float>(Local.Z));
		M_CraneVertEnvelopeGap = FMath::Min(M_CraneVertEnvelopeGap, DistanceToDavitEnvelope(Local));
		if (IsValid(RackMesh) && RackBox.IsInside(World))
		{
			M_CraneNearCells.Add(FIntVector(FMath::RoundToInt(Local.X / 5.f), FMath::RoundToInt(Local.Y / 5.f),
			                                FMath::RoundToInt(Local.Z / 5.f)));
		}
		if (not IsValid(RackMesh) || not RackBox.IsInside(World))
		{
			continue;
		}
		for (const float Radius : VertexLadder)
		{
			if (M_CraneVertRackBracket >= 0.f && Radius >= M_CraneVertRackBracket)
			{
				break;
			}
			if (RackMesh->OverlapComponent(World, FQuat::Identity, FCollisionShape::MakeSphere(Radius)))
			{
				M_CraneVertRackBracket = Radius;
				M_CraneVertTouch = FString::Printf(TEXT("bone=%s at=%s montage=%d"),
				                                   *Crane.GetBoneName(Bone).ToString(), *Local.ToCompactString(),
				                                   bMontage ? 1 : 0);
				break;
			}
		}
	}
}

void USchuerzenRackTestSubsystem::LogCrane()
{
	{
		FString Points;
		for (const FIntVector& Cell : M_CraneNearCells)
		{
			Points += FString::Printf(TEXT("%d %d %d\n"), Cell.X * 5, Cell.Y * 5, Cell.Z * 5);
		}
		const FString PointsPath = FPaths::ProjectSavedDir() / TEXT("SchuerzenRack/crane_points.txt");
		const bool bWritten = FFileHelper::SaveStringToFile(Points, *PointsPath);
		UE_LOG(LogRTSSchuerzenTest, Display, TEXT("RTS_SCHUERZEN_TEST CRANE near-rack points=%d written=%d %s"),
		       M_CraneNearCells.Num(), bWritten ? 1 : 0, *PointsPath);
	}
	UE_LOG(LogRTSSchuerzenTest, Display,
	       TEXT("RTS_SCHUERZEN_TEST CRANE vertices samples=%d max_reach_cm=%.0f z_cm=%.0f..%.0f ")
	       TEXT("vertex_to_rack_cm=%s davit_envelope_gap_cm=%.0f %s"), M_CraneVertSamples, M_CraneVertMaxReach,
	       M_CraneVertMinZ, M_CraneVertMaxZ,
	       M_CraneVertRackBracket < 0.f ? TEXT(">200") : *FString::Printf(TEXT("<%.0f"), M_CraneVertRackBracket),
	       M_CraneVertEnvelopeGap, *M_CraneVertTouch);

	auto Bracket = [](const float Value)
	{
		return Value < 0.f ? FString(TEXT(">400")) : FString::Printf(TEXT("<%.0f"), Value);
	};
	UE_LOG(LogRTSSchuerzenTest, Display,
	       TEXT("RTS_SCHUERZEN_TEST CRANE samples=%d montage_samples=%d root_scale_now=%.2f root_scale_ref=%.2f ")
	       TEXT("max_bounds_extent_cm=%.0f"), M_CraneSamples, M_CraneMontageSamples, M_CraneRootScaleNow,
	       M_CraneRootScaleRef, M_CraneMaxBoundsExtent);
	UE_LOG(LogRTSSchuerzenTest, Display,
	       TEXT("RTS_SCHUERZEN_TEST CRANE as_posed max_reach_cm=%.0f z_cm=%.0f..%.0f bone_segment_to_rack_cm=%s ")
	       TEXT("davit_envelope_gap_cm=%.0f closest_bone=%s"), M_CraneMaxReach, M_CraneMinZ, M_CraneMaxZ,
	       *Bracket(M_CraneMinClearanceBracket), M_CraneMinDavitEnvelopeGap, *M_CraneClosestBone);
	UE_LOG(LogRTSSchuerzenTest, Display,
	       TEXT("RTS_SCHUERZEN_TEST CRANE mesh_size max_reach_cm=%.0f z_cm=%.0f..%.0f bone_segment_to_rack_cm=%s ")
	       TEXT("davit_envelope_gap_cm=%.0f closest_bone=%s"), M_CraneFullMaxReach, M_CraneFullMinZ, M_CraneFullMaxZ,
	       *Bracket(M_CraneFullMinClearanceBracket), M_CraneFullMinDavitEnvelopeGap, *M_CraneFullClosestBone);
}

#else

bool USchuerzenRackTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void USchuerzenRackTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId USchuerzenRackTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USchuerzenRackTestSubsystem, STATGROUP_Tickables);
}

#endif

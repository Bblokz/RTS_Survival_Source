// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "GammaCannonTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BXPConstructionRules/BXPConstructionRules.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpWeaponRangeHelpers.h"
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
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSGammaCannonTest, Log, All);

namespace GammaCannonTestPrivate
{
	constexpr float StartDelaySeconds = 4.f;
	constexpr float CameraTraceLength = 500000.f;
	constexpr float TestTimeDilation = 6.f;
	constexpr float FastForwardDelaySeconds = 1.f;
	constexpr float SpawnTimeoutSeconds = 40.f;
	constexpr float DeployTimeoutSeconds = 60.f;
	constexpr float BxpLoadTimeoutSeconds = 30.f;
	constexpr float BxpBuildTimeoutSeconds = 120.f;
	constexpr float OutsideArcWatchSeconds = 12.f;
	constexpr float InsideArcTimeoutSeconds = 40.f;
	// Longer than the 16 s reload, so the gun is loaded and holds its fire by choice.
	constexpr float HoldAtEdgeSeconds = 26.f;
	constexpr float ShellGroundOutsideAngle = 90.f;
	constexpr float ShellGroundInsideAngle = 45.f;
	constexpr float ArcEdgeTolerance = 2.f;
	constexpr int32 TestResourceAmount = 1000000;
	constexpr int32 RequiredSlotCount = 2;
	constexpr uint8 EnemyPlayer = 2;
	// Not square to the map axes, so a mix-up of world and local yaw shows.
	const FRotator BuildingRotation(0.f, 90.f, 0.f);
	constexpr float ExpectedArc = 60.f;
	constexpr float ArcTolerance = 0.5f;
	// Turntable centre on the deck in the expansion's (= the facility's) frame, see gc_info.json.
	const FVector TurretLocal(60.f, -12.f, 284.f);
	constexpr float TurretLocationTolerance = 5.f;
	const FName MuzzleSocket(TEXT("BulletLaunch0"));
	constexpr float MuzzleYawTolerance = 3.f;
	constexpr float EnemyDistance = 3500.f;
	constexpr float EnemyDistanceOutside = 2500.f;
	const TArray<float> AnglesOutside = {75.f, -75.f, 110.f, -110.f};
	const TArray<float> AnglesInside = {50.f, -50.f};
	const TCHAR* const EnemyClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");

	/**
	 * @brief -GammaCannonRegister: puts the cannon in the spawner's maps in memory, for a run before RTS_BP_RTSAsyncSpawner
	 * could be saved. Without the flag the saved spawner has to know it.
	 */
	void RegisterInMemory(ARTSAsyncSpawner& Spawner)
	{
		const TCHAR* const Folder = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Gamma/RadixiteCannon/");
		const FString ClassPath = FString(Folder) + TEXT("Ger_Bxp_GammaRadixiteCannon.Ger_Bxp_GammaRadixiteCannon_C");
		const FString MeshPath = FString(Folder)
			+ TEXT("Meshes/SM_GerGamma_RadixiteCannon_PreviewMesh.SM_GerGamma_RadixiteCannon_PreviewMesh");
		const FProperty* Classes = Spawner.GetClass()->FindPropertyByName(TEXT("BuildingExpansionMap"));
		const FProperty* Previews = Spawner.GetClass()->FindPropertyByName(TEXT("BxpPreviewMeshMap"));
		if (Classes == nullptr || Previews == nullptr)
		{
			return;
		}
		constexpr EBuildingExpansionType Type = EBuildingExpansionType::BTX_GerGammaRadixiteCannon;
		Classes->ContainerPtrToValuePtr<TMap<EBuildingExpansionType, TSoftClassPtr<ABuildingExpansion>>>(&Spawner)
		       ->Add(Type, TSoftClassPtr<ABuildingExpansion>(FSoftObjectPath(ClassPath)));
		Previews->ContainerPtrToValuePtr<TMap<EBuildingExpansionType, UStaticMesh*>>(&Spawner)
		        ->Add(Type, LoadObject<UStaticMesh>(nullptr, *MeshPath));
		UE_LOG(LogRTSGammaCannonTest, Display, TEXT("RTS_GAMMA_CANNON_TEST registered in memory only"));
	}
}

bool UGammaCannonTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("GammaCannonValidate"));
}

TStatId UGammaCannonTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGammaCannonTestSubsystem, STATGROUP_Tickables);
}

void UGammaCannonTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case EGammaCannonTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EGammaCannonTestStage::WaitingForTruck:
		TickWaitingForTruck();
		return;
	case EGammaCannonTestStage::WaitingForDeploy:
		TickWaitingForDeploy();
		return;
	case EGammaCannonTestStage::WaitingForBxpLoaded:
		TickWaitingForBxpLoaded();
		return;
	case EGammaCannonTestStage::WaitingForBxpBuilt:
		TickWaitingForBxpBuilt();
		return;
	case EGammaCannonTestStage::IgnoringEnemiesOutsideArc:
		TickIgnoringEnemiesOutsideArc();
		return;
	case EGammaCannonTestStage::HittingEnemiesInsideArc:
		TickHittingEnemiesInsideArc();
		return;
	case EGammaCannonTestStage::HoldingAtArcEdge:
		TickHoldingAtArcEdge();
		return;
	case EGammaCannonTestStage::ShellingGroundInsideArc:
		TickShellingGroundInsideArc();
		return;
	case EGammaCannonTestStage::Finished:
		return;
	}
}

void UGammaCannonTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSGammaCannonTest, Display, TEXT("RTS_GAMMA_CANNON_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSGammaCannonTest, Error, TEXT("RTS_GAMMA_CANNON_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UGammaCannonTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UGammaCannonTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

void UGammaCannonTestSubsystem::EnterStage(const EGammaCannonTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
	bM_StageActionDone = false;
	UE_LOG(LogRTSGammaCannonTest, Display, TEXT("RTS_GAMMA_CANNON_TEST STAGE %s"), *UEnum::GetValueAsString(NewStage));
}

void UGammaCannonTestSubsystem::FailAndFinish(const FString& Description, const FString& Details)
{
	Check(false, Description, Details);
	Finish();
}

void UGammaCannonTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSGammaCannonTest, Display, TEXT("RTS_GAMMA_CANNON_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	EnterStage(EGammaCannonTestStage::Finished);
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

ACPPController* UGammaCannonTestSubsystem::GetPlayerController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

int32 UGammaCannonTestSubsystem::GetResource(const ERTSResourceType ResourceType) const
{
	const ACPPController* Controller = GetPlayerController();
	const UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	return IsValid(Resources) ? Resources->GetResourceAmount(ResourceType) : 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Start, truck, deploy, placement
// ---------------------------------------------------------------------------------------------------------------

void UGammaCannonTestSubsystem::TickWaitingForStart()
{
	using namespace GammaCannonTestPrivate;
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
	if (FParse::Param(FCommandLine::Get(), TEXT("GammaCannonRegister")))
	{
		GammaCannonTestPrivate::RegisterInMemory(*Spawner);
	}
	// The class mapping shows when the option click loads the Cannon; the preview mesh mapping here.
	const UStaticMesh* PreviewMesh =
		Spawner->SyncGetBuildingExpansionPreviewMesh(EBuildingExpansionType::BTX_GerGammaRadixiteCannon);
	Check(IsValid(PreviewMesh), TEXT("spawner_maps_preview_mesh"), GetNameSafe(PreviewMesh));
	TWeakObjectPtr<UGammaCannonTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic,
		                static_cast<uint8>(ENomadicSubtype::Nomadic_GerGammaFacility)),
		M_Anchor, this, 0,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_Factory = Cast<ANomadicVehicle>(SpawnedActor);
			}
		},
		BuildingRotation);
	Check(bRequested, TEXT("factory_truck_spawn_requested"));
	EnterStage(EGammaCannonTestStage::WaitingForTruck);
}

bool UGammaCannonTestSubsystem::StartGameAndGetIsReady() const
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

bool UGammaCannonTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace GammaCannonTestPrivate;
	float AnchorX = 0.f;
	float AnchorY = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("GammaCannonAnchorX="), AnchorX)
		&& FParse::Value(FCommandLine::Get(), TEXT("GammaCannonAnchorY="), AnchorY))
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

void UGammaCannonTestSubsystem::GivePlayerResources() const
{
	using namespace GammaCannonTestPrivate;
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

void UGammaCannonTestSubsystem::TickWaitingForTruck()
{
	using namespace GammaCannonTestPrivate;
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
	EnterStage(EGammaCannonTestStage::WaitingForDeploy);
}

void UGammaCannonTestSubsystem::TickWaitingForDeploy()
{
	using namespace GammaCannonTestPrivate;
	ANomadicVehicle* Factory = M_Factory.Get();
	if (not IsValid(Factory))
	{
		FailAndFinish(TEXT("factory_alive_for_deploy"));
		return;
	}
	if (Factory->GetNomadicStatus() == ENomadStatus::Truck)
	{
		const ECommandQueueError Error = Factory->CreateBuildingAtLocation(Factory->GetActorLocation(),
		                                                                  BuildingRotation, true);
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
		return Option.ExpansionType == EBuildingExpansionType::BTX_GerGammaRadixiteCannon
			&& Option.BxpConstructionRules.ConstructionType == EBxpConstructionType::AtBuildingOrigin;
	});
	FString OptionNames;
	for (const FBxpOptionData& Option : Options)
	{
		OptionNames += UEnum::GetValueAsString(Option.ExpansionType) + TEXT(" ");
	}
	Check(bOffered, TEXT("factory_offers_cannon_origin_option"), OptionNames);
	if (not bOffered || SlotCount < RequiredSlotCount)
	{
		Finish();
		return;
	}
	StartPlacingCannon();
}

void UGammaCannonTestSubsystem::StartPlacingCannon()
{
	ACPPController* Controller = GetPlayerController();
	ANomadicVehicle* Factory = M_Factory.Get();
	const TArray<FBxpOptionData> Options = Factory->GetUnlockedBuildingExpansionTypes();
	const FBxpOptionData* Option = Options.FindByPredicate([](const FBxpOptionData& Each)
	{
		return Each.ExpansionType == EBuildingExpansionType::BTX_GerGammaRadixiteCannon;
	});
	if (not IsValid(Controller) || Option == nullptr)
	{
		FailAndFinish(TEXT("controller_and_option_for_click"));
		return;
	}
	TScriptInterface<IBuildingExpansionOwner> Owner;
	Owner.SetObject(Factory);
	Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Factory));
	// Slot 0 stays empty (another expansion's), so a slot index that skips empty slots shows.
	M_SlotIndex = 1;
	M_RadixiteBeforeClick = GetResource(ERTSResourceType::Resource_Radixite);
	M_MetalBeforeClick = GetResource(ERTSResourceType::Resource_Metal);
	Controller->ExpandBuildingWithBxpAndStartPreview(*Option, Owner, M_SlotIndex, false);
	EnterStage(EGammaCannonTestStage::WaitingForBxpLoaded);
}

void UGammaCannonTestSubsystem::TickWaitingForBxpLoaded()
{
	using namespace GammaCannonTestPrivate;
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement())
	{
		if (GetStageElapsed() > BxpLoadTimeoutSeconds)
		{
			FailAndFinish(TEXT("cannon_loaded_for_placement"));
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
	CheckPlacementArc();
	const bool bPlaced = Controller->MapTest_PlaceLoadedBxpAtLocation(ClickLocation);
	Check(bPlaced, TEXT("cannon_placed_by_click"));
	if (not bPlaced)
	{
		Finish();
		return;
	}
	EnterStage(EGammaCannonTestStage::WaitingForBxpBuilt);
}

// ---------------------------------------------------------------------------------------------------------------
// The arc of the preview, and the built cannon
// ---------------------------------------------------------------------------------------------------------------

void UGammaCannonTestSubsystem::CheckPlacementArc()
{
	using namespace GammaCannonTestPrivate;
	const ACPPController* Controller = GetPlayerController();
	const ACPPConstructionPreview* Preview = Controller->CPPConstructionPreviewRef;
	const FLongestWeaponRange& Shown = Preview->MapTest_GetShownWeaponRange();
	Check(Preview->MapTest_GetIsWeaponRangeRingShown() && FMath::IsNearlyEqual(Shown.TurretYawLimit, ExpectedArc),
	      TEXT("placing_shows_the_60_degree_arc"),
	      FString::Printf(TEXT("range=%.0f half_angle=%.1f"), Shown.Range, Shown.TurretYawLimit));
	// The arc opens along the preview actor's front.
	const float YawError = FMath::FindDeltaAngleDegrees(Preview->GetActorRotation().Yaw, M_Factory->GetActorRotation().Yaw);
	Check(FMath::Abs(YawError) < ArcTolerance, TEXT("placement_arc_faces_the_building_front"),
	      FString::Printf(TEXT("preview_yaw=%.1f building_yaw=%.1f"), Preview->GetActorRotation().Yaw,
	                      M_Factory->GetActorRotation().Yaw));
}

ACPPTurretsMaster* UGammaCannonTestSubsystem::GetTurret() const
{
	const ABuildingExpansion* Cannon = M_Cannon.Get();
	if (not IsValid(Cannon))
	{
		return nullptr;
	}
	const TArray<ACPPTurretsMaster*> Turrets = Cannon->GetTurrets();
	return Turrets.Num() > 0 ? Turrets[0] : nullptr;
}

void UGammaCannonTestSubsystem::TickWaitingForBxpBuilt()
{
	using namespace GammaCannonTestPrivate;
	ABuildingExpansion* Cannon = M_Factory.IsValid() ? M_Factory->GetBuildingExpansionAtIndex(M_SlotIndex) : nullptr;
	if (not IsValid(Cannon) || Cannon->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
	{
		if (GetStageElapsed() > BxpBuildTimeoutSeconds)
		{
			FailAndFinish(TEXT("cannon_built"), GetNameSafe(Cannon));
		}
		return;
	}
	M_Cannon = Cannon;
	Check(true, TEXT("cannon_built"));
	CheckBuiltCannon(*Cannon);
	if (not IsValid(GetTurret()))
	{
		Finish();
		return;
	}
	SpawnEnemiesOutsideArc();
}

void UGammaCannonTestSubsystem::CheckBuiltCannon(ABuildingExpansion& Cannon)
{
	using namespace DeveloperSettings::GameBalance::UnitCosts::Bxps;
	const int32 RadixitePaid = M_RadixiteBeforeClick - GetResource(ERTSResourceType::Resource_Radixite);
	const int32 MetalPaid = M_MetalBeforeClick - GetResource(ERTSResourceType::Resource_Metal);
	Check(RadixitePaid == GerGammaRadixiteCannon_Radixite && MetalPaid == GerGammaRadixiteCannon_Metal,
	      TEXT("cannon_price_taken"), FString::Printf(TEXT("radixite=%d metal=%d"), RadixitePaid, MetalPaid));
	Check(Cannon.GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerGammaRadixiteCannon,
	      TEXT("cannon_type_matches_blueprint"), UEnum::GetValueAsString(Cannon.GetBuildingExpansionType()));
	CheckTurret(Cannon);
}

void UGammaCannonTestSubsystem::CheckTurret(ABuildingExpansion& Cannon)
{
	using namespace GammaCannonTestPrivate;
	ACPPTurretsMaster* Turret = GetTurret();
	const TArray<UWeaponState*> Weapons = IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>();
	const bool bHasWeapon = Weapons.Num() == 1 && IsValid(Weapons[0]);
	Check(bHasWeapon && Weapons[0]->GetRawWeaponData().WeaponName == EWeaponName::Radixite_150MM_GammaCannon,
	      TEXT("cannon_turret_has_its_weapon"),
	      FString::Printf(TEXT("turret=%s weapons=%d"), *GetNameSafe(Turret), Weapons.Num()));
	if (not IsValid(Turret))
	{
		return;
	}
	const FVector Local = Cannon.GetActorTransform().InverseTransformPosition(Turret->GetActorLocation());
	Check(FVector::Distance(Local, TurretLocal) <= TurretLocationTolerance, TEXT("turret_stands_on_the_deck"),
	      Local.ToCompactString());
	const FLongestWeaponRange Built = BxpWeaponRange::GetLongestRangeOfExpansion(Cannon);
	Check(FMath::IsNearlyEqual(Built.TurretYawLimit, ExpectedArc), TEXT("built_cannon_has_the_arc_the_preview_showed"),
	      FString::Printf(TEXT("range=%.0f half_angle=%.1f"), Built.Range, Built.TurretYawLimit));
	const FVector TurretLocation = Turret->GetActorLocation();
	const auto GetCanTurnTo = [&Cannon, Turret, TurretLocation](const float Angle)
	{
		const FVector Direction = FRotator(0.f, Cannon.GetActorRotation().Yaw + Angle, 0.f).Vector();
		return Turret->GetCanTraverseToLocation(TurretLocation + Direction * EnemyDistance);
	};
	Check(GetCanTurnTo(0.f) && GetCanTurnTo(ExpectedArc - 1.f) && GetCanTurnTo(1.f - ExpectedArc)
	      && not GetCanTurnTo(ExpectedArc + 1.f) && not GetCanTurnTo(-ExpectedArc - 1.f) && not GetCanTurnTo(180.f),
	      TEXT("turret_turns_60_degrees_to_either_side"),
	      FString::Printf(TEXT("0=%d 59=%d -59=%d 61=%d -61=%d 180=%d"), GetCanTurnTo(0.f), GetCanTurnTo(ExpectedArc - 1.f),
	                      GetCanTurnTo(1.f - ExpectedArc), GetCanTurnTo(ExpectedArc + 1.f), GetCanTurnTo(-ExpectedArc - 1.f),
	                      GetCanTurnTo(180.f)));
	const USkeletalMeshComponent* Gun = GetGunMesh();
	const float MuzzleYaw = IsValid(Gun) ? Gun->GetSocketRotation(MuzzleSocket).Yaw : 0.f;
	Check(IsValid(Gun) && FMath::Abs(FMath::FindDeltaAngleDegrees(MuzzleYaw, Cannon.GetActorRotation().Yaw))
	      <= MuzzleYawTolerance, TEXT("resting_barrel_points_along_the_middle_of_the_arc"),
	      FString::Printf(TEXT("muzzle_yaw=%.1f building_yaw=%.1f muzzle_at=%s"), MuzzleYaw, Cannon.GetActorRotation().Yaw,
	                      IsValid(Gun)
		                      ? *Cannon.GetActorTransform().InverseTransformPosition(Gun->GetSocketLocation(MuzzleSocket))
		                               .ToCompactString()
		                      : TEXT("-")));
}

// ---------------------------------------------------------------------------------------------------------------
// The cannon fights inside its arc only
// ---------------------------------------------------------------------------------------------------------------

AActor* UGammaCannonTestSubsystem::SpawnEnemyAtAngle(const float AngleFromFront, const float Distance)
{
	using namespace GammaCannonTestPrivate;
	UWorld* World = GetWorld();
	const ACPPTurretsMaster* Turret = GetTurret();
	UClass* EnemyClass = LoadClass<AActor>(nullptr, EnemyClassPath);
	if (not IsValid(World) || not IsValid(Turret) || not IsValid(EnemyClass))
	{
		return nullptr;
	}
	const FVector Direction = FRotator(0.f, M_Cannon->GetActorRotation().Yaw + AngleFromFront, 0.f).Vector();
	FVector Ground = Turret->GetActorLocation() + Direction * Distance;
	GlobalAbilityHelpers::TryFindGroundLocation(this, Ground, Ground);
	AActor* Enemy = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, EnemyClass, FTransform((-Direction).Rotation(), Ground), EnemyPlayer);
	UE_LOG(LogRTSGammaCannonTest, Display, TEXT("RTS_GAMMA_CANNON_TEST ENEMY angle=%.0f at=%s actor=%s"), AngleFromFront,
	       *Ground.ToCompactString(), *GetNameSafe(Enemy));
	return Enemy;
}

void UGammaCannonTestSubsystem::KeepCannonAlive() const
{
	const TArray<AActor*> Owned = {M_Cannon.Get(), M_Factory.Get()};
	for (const AActor* Each : Owned)
	{
		UHealthComponent* Health = IsValid(Each) ? Each->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() < Health->GetMaxHealth())
		{
			(void)Health->Heal(Health->GetMaxHealth());
		}
	}
}

void UGammaCannonTestSubsystem::SpawnEnemiesOutsideArc()
{
	for (const float Angle : GammaCannonTestPrivate::AnglesOutside)
	{
		M_EnemiesOutside.Add(SpawnEnemyAtAngle(Angle, GammaCannonTestPrivate::EnemyDistanceOutside));
	}
	const bool bAllSpawned = not M_EnemiesOutside.ContainsByPredicate([](const TWeakObjectPtr<AActor>& Enemy)
	{
		return not Enemy.IsValid();
	});
	Check(bAllSpawned, TEXT("enemies_outside_the_arc_spawned"));
	EnterStage(EGammaCannonTestStage::IgnoringEnemiesOutsideArc);
}

void UGammaCannonTestSubsystem::TickIgnoringEnemiesOutsideArc()
{
	using namespace GammaCannonTestPrivate;
	KeepCannonAlive();
	const ACPPTurretsMaster* Turret = GetTurret();
	if (not IsValid(Turret))
	{
		FailAndFinish(TEXT("cannon_alive_while_watching"));
		return;
	}
	const AActor* Target = Turret->GetCurrentTargetActor();
	if (IsValid(Target) && not bM_TargetedOutsideArc)
	{
		bM_TargetedOutsideArc = true;
		const float Bearing = (Target->GetActorLocation() - Turret->GetActorLocation()).Rotation().Yaw;
		UE_LOG(LogRTSGammaCannonTest, Display, TEXT("RTS_GAMMA_CANNON_TEST TARGET %s at %.1f degrees from the front"),
		       *Target->GetName(), FMath::FindDeltaAngleDegrees(M_Cannon->GetActorRotation().Yaw, Bearing));
	}
	if (GetStageElapsed() < OutsideArcWatchSeconds)
	{
		return;
	}
	Check(not bM_TargetedOutsideArc, TEXT("enemies_outside_the_arc_never_targeted"));
	// They stay: closer than the ones inside the arc, so the search has to look past them.
	SpawnEnemyInsideArc();
}

void UGammaCannonTestSubsystem::SpawnEnemyInsideArc()
{
	using namespace GammaCannonTestPrivate;
	const float Angle = AnglesInside[M_InsideAngleIndex];
	AActor* Enemy = SpawnEnemyAtAngle(Angle, EnemyDistance);
	const UHealthComponent* Health = IsValid(Enemy) ? Enemy->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(Health))
	{
		FailAndFinish(TEXT("enemy_inside_the_arc_spawned"));
		return;
	}
	M_Enemy = Enemy;
	M_EnemyStartHealth = Health->GetCurrentHealth();
	EnterStage(EGammaCannonTestStage::HittingEnemiesInsideArc);
}

void UGammaCannonTestSubsystem::TickHittingEnemiesInsideArc()
{
	using namespace GammaCannonTestPrivate;
	KeepCannonAlive();
	AActor* Enemy = M_Enemy.Get();
	const UHealthComponent* Health = IsValid(Enemy) ? Enemy->FindComponentByClass<UHealthComponent>() : nullptr;
	const bool bDamaged = not IsValid(Health) || Health->GetCurrentHealth() < M_EnemyStartHealth;
	if (not bDamaged && GetStageElapsed() <= InsideArcTimeoutSeconds)
	{
		return;
	}
	const ACPPTurretsMaster* Turret = GetTurret();
	const bool bAimedAtEnemy = IsValid(Turret) && Enemy != nullptr && Turret->GetCurrentTargetActor() == Enemy;
	Check(bDamaged, FString::Printf(TEXT("hits_enemy_at_%.0f_degrees"), AnglesInside[M_InsideAngleIndex]),
	      FString::Printf(TEXT("health=%.0f start=%.0f targeted=%d after=%.1fs"),
	                      IsValid(Health) ? Health->GetCurrentHealth() : 0.f, M_EnemyStartHealth, bAimedAtEnemy ? 1 : 0,
	                      GetStageElapsed()));
	if (IsValid(Enemy))
	{
		UGameplayStatics::ApplyDamage(Enemy, 1000000.f, GetPlayerController(), nullptr, nullptr);
	}
	++M_InsideAngleIndex;
	if (AnglesInside.IsValidIndex(M_InsideAngleIndex))
	{
		SpawnEnemyInsideArc();
		return;
	}
	OrderShellingAtAngle(ShellGroundOutsideAngle, EGammaCannonTestStage::HoldingAtArcEdge);
}

// ---------------------------------------------------------------------------------------------------------------
// The player's own attack-ground order
// ---------------------------------------------------------------------------------------------------------------

const USkeletalMeshComponent* UGammaCannonTestSubsystem::GetGunMesh() const
{
	const ACPPTurretsMaster* Turret = GetTurret();
	if (not IsValid(Turret))
	{
		return nullptr;
	}
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(Turret);
	for (const USkeletalMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->DoesSocketExist(GammaCannonTestPrivate::MuzzleSocket))
		{
			return Mesh;
		}
	}
	return nullptr;
}

float UGammaCannonTestSubsystem::GetMuzzleYawFromFront() const
{
	const USkeletalMeshComponent* Gun = GetGunMesh();
	return IsValid(Gun) && M_Cannon.IsValid()
		       ? FMath::FindDeltaAngleDegrees(M_Cannon->GetActorRotation().Yaw,
		                                      Gun->GetSocketRotation(GammaCannonTestPrivate::MuzzleSocket).Yaw)
		       : 0.f;
}

void UGammaCannonTestSubsystem::OrderShellingAtAngle(const float AngleFromFront, const EGammaCannonTestStage NewStage)
{
	using namespace GammaCannonTestPrivate;
	const ACPPTurretsMaster* Turret = GetTurret();
	ICommands* Commands = Cast<ICommands>(M_Cannon.Get());
	if (not IsValid(Turret) || Commands == nullptr)
	{
		FailAndFinish(TEXT("cannon_takes_orders"));
		return;
	}
	const FVector Direction = FRotator(0.f, M_Cannon->GetActorRotation().Yaw + AngleFromFront, 0.f).Vector();
	FVector Ground = Turret->GetActorLocation() + Direction * EnemyDistance;
	GlobalAbilityHelpers::TryFindGroundLocation(this, Ground, Ground);
	const ECommandQueueError Error = Commands->AttackGround(Ground, true);
	Check(Error == ECommandQueueError::NoError, FString::Printf(TEXT("attack_ground_order_at_%.0f_accepted"), AngleFromFront),
	      UEnum::GetValueAsString(Error));
	M_LargestMuzzleYaw = 0.f;
	M_ShotCount = 0;
	EnterStage(NewStage);
}

void UGammaCannonTestSubsystem::SampleGun()
{
	KeepCannonAlive();
	ACPPTurretsMaster* Turret = GetTurret();
	const TArray<UWeaponState*> Weapons = IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>();
	const int32 Magazine = Weapons.Num() > 0 && IsValid(Weapons[0]) ? Weapons[0]->GetCurrentMagCapacity() : 0;
	M_ShotCount += Magazine < M_LastMagazine ? 1 : 0;
	M_LastMagazine = Magazine;
	M_LargestMuzzleYaw = FMath::Max(M_LargestMuzzleYaw, FMath::Abs(GetMuzzleYawFromFront()));
}

void UGammaCannonTestSubsystem::TickHoldingAtArcEdge()
{
	using namespace GammaCannonTestPrivate;
	SampleGun();
	if (GetStageElapsed() < HoldAtEdgeSeconds)
	{
		return;
	}
	const FString Details = FString::Printf(TEXT("muzzle_yaw=%.1f largest=%.1f shots=%d loaded=%d"), GetMuzzleYawFromFront(),
	                                        M_LargestMuzzleYaw, M_ShotCount, M_LastMagazine);
	Check(M_LargestMuzzleYaw <= ExpectedArc + ArcEdgeTolerance, TEXT("ordered_outside_the_arc_never_turns_past_60"), Details);
	Check(M_ShotCount == 0 && M_LastMagazine > 0, TEXT("ordered_outside_the_arc_holds_a_loaded_gun"), Details);
	OrderShellingAtAngle(ShellGroundInsideAngle, EGammaCannonTestStage::ShellingGroundInsideArc);
}

void UGammaCannonTestSubsystem::TickShellingGroundInsideArc()
{
	using namespace GammaCannonTestPrivate;
	SampleGun();
	if (M_ShotCount == 0 && GetStageElapsed() <= InsideArcTimeoutSeconds)
	{
		return;
	}
	Check(M_ShotCount > 0 && FMath::Abs(GetMuzzleYawFromFront() - ShellGroundInsideAngle) <= MuzzleYawTolerance,
	      TEXT("ordered_inside_the_arc_shells_the_ground"),
	      FString::Printf(TEXT("muzzle_yaw=%.1f shots=%d after=%.1fs"), GetMuzzleYawFromFront(), M_ShotCount, GetStageElapsed()));
	Finish();
}

#else

bool UGammaCannonTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UGammaCannonTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UGammaCannonTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGammaCannonTestSubsystem, STATGROUP_Tickables);
}

#endif

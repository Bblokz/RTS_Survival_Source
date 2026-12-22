// Copyright (C) Bas Blokzijl - All rights reserved.

#include "NomadicConverterCardTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BXPConstructionRules/BXPConstructionRules.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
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
#include "RTS_Survival/RTSComponents/ResourceConverter/ResourceConverterComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSConverterCardTest, Log, All);

namespace NomadicConverterCardTestPrivate
{
	constexpr float StartDelaySeconds = 4.f;
	constexpr float CameraTraceLength = 500000.f;
	constexpr float DeployYaw = 90.f;
	// Speeds up building the converters and the pack-up; only the initial deploy is fast-forwarded.
	constexpr float TestTimeDilation = 10.f;
	constexpr float FastForwardDelaySeconds = 1.f;
	constexpr float TruckSpawnTimeoutSeconds = 30.f;
	constexpr float DeployTimeoutSeconds = 60.f;
	constexpr float BxpLoadTimeoutSeconds = 30.f;
	constexpr float BxpBuildTimeoutSeconds = 90.f;
	constexpr float PackUpTimeoutSeconds = 60.f;
	// Real seconds to let a click settle before reading the card.
	constexpr float SettleSeconds = 0.5f;
	constexpr int32 TestResourceAmount = 1000000;
	constexpr int32 WantedConverterCount = 2;
	constexpr int32 MaxExtraClicks = 1;

	/**
	 * The test map runs enemy AI, strafes and bombers; at 10x time they can kill the refinery before the card is
	 * checked. bIsInvulnerable is an edit-only property, so the test sets it through reflection.
	 */
	void MakeInvulnerable(const AActor* Actor)
	{
		UHealthComponent* HealthComponent = IsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		const FBoolProperty* InvulnerableProperty = FindFProperty<FBoolProperty>(
			UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
		if (not IsValid(HealthComponent) || InvulnerableProperty == nullptr)
		{
			return;
		}
		InvulnerableProperty->SetPropertyValue_InContainer(HealthComponent, true);
	}

	bool GetIsConversionEntry(const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == EAbilityID::IdEnableResourceConversion
			|| Entry.AbilityId == EAbilityID::IdDisableResourceConversion;
	}
}

bool UNomadicConverterCardTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("NomadicConverterCardValidate"));
}

TStatId UNomadicConverterCardTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNomadicConverterCardTestSubsystem, STATGROUP_Tickables);
}

void UNomadicConverterCardTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case ENomadicConverterCardTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case ENomadicConverterCardTestStage::WaitingForTruckSpawn:
		TickWaitingForTruckSpawn();
		return;
	case ENomadicConverterCardTestStage::WaitingForDeploy:
		TickWaitingForDeploy();
		return;
	case ENomadicConverterCardTestStage::WaitingForBxpLoaded:
		TickWaitingForBxpLoaded();
		return;
	case ENomadicConverterCardTestStage::WaitingForBxpsBuilt:
		TickWaitingForBxpsBuilt();
		return;
	case ENomadicConverterCardTestStage::WaitingAfterCardClick:
		TickWaitingAfterCardClick();
		return;
	case ENomadicConverterCardTestStage::WaitingAfterSingleToggle:
		TickWaitingAfterSingleToggle();
		return;
	case ENomadicConverterCardTestStage::WaitingAfterSecondCardClick:
		TickWaitingAfterSecondCardClick();
		return;
	case ENomadicConverterCardTestStage::WaitingForPackUp:
		TickWaitingForPackUp();
		return;
	case ENomadicConverterCardTestStage::WaitingForRedeploy:
		TickWaitingForRedeploy();
		return;
	case ENomadicConverterCardTestStage::WaitingForReplacedConverters:
		TickWaitingForReplacedConverters();
		return;
	case ENomadicConverterCardTestStage::WaitingAfterFirstDestroy:
		TickWaitingAfterFirstDestroy();
		return;
	case ENomadicConverterCardTestStage::WaitingAfterSecondDestroy:
		TickWaitingAfterSecondDestroy();
		return;
	case ENomadicConverterCardTestStage::Finished:
		return;
	}
}

void UNomadicConverterCardTestSubsystem::Check(const bool bCondition, const FString& Description,
                                               const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSConverterCardTest, Display, TEXT("RTS_CONVERTER_CARD_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSConverterCardTest, Error, TEXT("RTS_CONVERTER_CARD_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UNomadicConverterCardTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	// Real time: the test dilates game time.
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UNomadicConverterCardTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

void UNomadicConverterCardTestSubsystem::EnterStage(const ENomadicConverterCardTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
	bM_StageActionDone = false;
	UE_LOG(LogRTSConverterCardTest, Display, TEXT("RTS_CONVERTER_CARD_TEST STAGE %s"),
	       *UEnum::GetValueAsString(NewStage));
}

void UNomadicConverterCardTestSubsystem::FailAndFinish(const FString& Description, const FString& Details)
{
	Check(false, Description, Details);
	Finish();
}

void UNomadicConverterCardTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSConverterCardTest, Display, TEXT("RTS_CONVERTER_CARD_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	EnterStage(ENomadicConverterCardTestStage::Finished);
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

ACPPController* UNomadicConverterCardTestSubsystem::GetPlayerController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

// ---------------------------------------------------------------------------------------------------------------
// Start, spawn, deploy and converter placement
// ---------------------------------------------------------------------------------------------------------------

void UNomadicConverterCardTestSubsystem::TickWaitingForStart()
{
	using namespace NomadicConverterCardTestPrivate;
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller))
	{
		return;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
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
	SpawnRefineryTruck();
}

bool UNomadicConverterCardTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace NomadicConverterCardTestPrivate;
	// FParse::Value stops at commas, so the anchor comes as two values.
	float AnchorX = 0.f;
	float AnchorY = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("ConverterCardAnchorX="), AnchorX)
		&& FParse::Value(FCommandLine::Get(), TEXT("ConverterCardAnchorY="), AnchorY))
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

void UNomadicConverterCardTestSubsystem::GivePlayerResources() const
{
	using namespace NomadicConverterCardTestPrivate;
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

void UNomadicConverterCardTestSubsystem::SpawnRefineryTruck()
{
	using namespace NomadicConverterCardTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		FailAndFinish(TEXT("async_spawner_found"));
		return;
	}
	TWeakObjectPtr<UNomadicConverterCardTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerRefinery)),
		M_Anchor,
		this,
		0,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_Refinery = Cast<ANomadicVehicle>(SpawnedActor);
			}
		},
		FRotator(0.f, DeployYaw, 0.f));
	Check(bRequested, TEXT("refinery_truck_spawn_requested"), M_Anchor.ToCompactString());
	if (not bRequested)
	{
		Finish();
		return;
	}
	EnterStage(ENomadicConverterCardTestStage::WaitingForTruckSpawn);
}

void UNomadicConverterCardTestSubsystem::TickWaitingForTruckSpawn()
{
	using namespace NomadicConverterCardTestPrivate;
	if (M_Refinery.IsValid())
	{
		Check(true, TEXT("refinery_truck_spawned"), M_Refinery->GetName());
		MakeInvulnerable(M_Refinery.Get());
		UGameplayStatics::SetGlobalTimeDilation(this, TestTimeDilation);
		EnterStage(ENomadicConverterCardTestStage::WaitingForDeploy);
		return;
	}
	if (GetStageElapsed() > TruckSpawnTimeoutSeconds)
	{
		FailAndFinish(TEXT("refinery_truck_spawned"));
	}
}

void UNomadicConverterCardTestSubsystem::TickWaitingForDeploy()
{
	using namespace NomadicConverterCardTestPrivate;
	if (not M_Refinery.IsValid())
	{
		FailAndFinish(TEXT("refinery_valid_while_deploying"));
		return;
	}
	if (TickDeployAndGetIsBuilding())
	{
		Check(true, TEXT("refinery_deployed"));
		Check(GetRefineryConversionEntries().IsEmpty(), TEXT("no_conversion_button_without_converters"),
		      DescribeConversionState());
		if (not PickConverterSlots())
		{
			Finish();
			return;
		}
		StartPlacingConverter(0);
		return;
	}
	if (GetStageElapsed() > DeployTimeoutSeconds)
	{
		FailAndFinish(TEXT("refinery_deployed"));
	}
}

bool UNomadicConverterCardTestSubsystem::TickDeployAndGetIsBuilding()
{
	using namespace NomadicConverterCardTestPrivate;
	ANomadicVehicle* Refinery = M_Refinery.Get();
	if (not IsValid(Refinery))
	{
		return false;
	}
	if (Refinery->GetNomadicStatus() == ENomadStatus::Building)
	{
		return true;
	}
	if (not bM_StageActionDone && Refinery->GetNomadicStatus() == ENomadStatus::Truck)
	{
		// The convert order of the command card, on the truck's own spot.
		const ECommandQueueError Error = Refinery->CreateBuildingAtLocation(
			Refinery->GetActorLocation(), FRotator(0.f, DeployYaw, 0.f), true);
		bM_StageActionDone = Error == ECommandQueueError::NoError;
		UE_LOG(LogRTSConverterCardTest, Display, TEXT("RTS_CONVERTER_CARD_TEST DEPLOY_ORDER error=%s at=%s"),
		       *UEnum::GetValueAsString(Error), *Refinery->GetActorLocation().ToCompactString());
		return false;
	}
	if (M_Stage == ENomadicConverterCardTestStage::WaitingForRedeploy)
	{
		FreezeConversionVisuals(*Refinery);
		return false;
	}
	if (bM_StageActionDone && GetStageElapsed() > FastForwardDelaySeconds)
	{
		// Skip setup time before testing the converter card.
		return Refinery->ShippingTest_ForceFinishConversionToBuilding();
	}
	return false;
}

bool UNomadicConverterCardTestSubsystem::PickConverterSlots()
{
	using namespace NomadicConverterCardTestPrivate;
	const ANomadicVehicle* Refinery = M_Refinery.Get();
	const TArray<FBxpOptionData> Options = Refinery->GetUnlockedBuildingExpansionTypes();
	const bool bOffersConverter = Options.ContainsByPredicate([](const FBxpOptionData& Option)
	{
		return Option.ExpansionType == EBuildingExpansionType::BTX_RefConverter;
	});
	Check(bOffersConverter, TEXT("refinery_offers_converter"));
	const TArray<FBuildingExpansionItem>& Items = Refinery->GetBuildingExpansions();
	for (int32 SlotIndex = 0; SlotIndex < Items.Num() && M_ConverterSlots.Num() < WantedConverterCount; ++SlotIndex)
	{
		if (Items[SlotIndex].Expansion == nullptr
			&& Items[SlotIndex].ExpansionStatus == EBuildingExpansionStatus::BXS_UnlockedButNotBuild)
		{
			M_ConverterSlots.Add(SlotIndex);
		}
	}
	Check(M_ConverterSlots.Num() == WantedConverterCount, TEXT("refinery_has_two_free_slots"),
	      FString::Printf(TEXT("slots=%d free=%d"), Items.Num(), M_ConverterSlots.Num()));
	return bOffersConverter && M_ConverterSlots.Num() == WantedConverterCount;
}

void UNomadicConverterCardTestSubsystem::StartPlacingConverter(const int32 PlacingIndex)
{
	M_PlacingIndex = PlacingIndex;
	EnterStage(ENomadicConverterCardTestStage::WaitingForBxpLoaded);
}

void UNomadicConverterCardTestSubsystem::ClickConverterOption()
{
	const int32 PlacingIndex = M_PlacingIndex;
	ACPPController* Controller = GetPlayerController();
	ANomadicVehicle* Refinery = M_Refinery.Get();
	if (not IsValid(Controller) || not IsValid(Refinery))
	{
		FailAndFinish(TEXT("controller_and_refinery_valid_for_option_click"));
		return;
	}
	const TArray<FBxpOptionData> Options = Refinery->GetUnlockedBuildingExpansionTypes();
	const FBxpOptionData* ConverterOption = Options.FindByPredicate([](const FBxpOptionData& Option)
	{
		return Option.ExpansionType == EBuildingExpansionType::BTX_RefConverter;
	});
	if (ConverterOption == nullptr)
	{
		FailAndFinish(TEXT("converter_option_still_offered"), FString::FromInt(PlacingIndex));
		return;
	}
	TScriptInterface<IBuildingExpansionOwner> Owner;
	Owner.SetObject(Refinery);
	Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Refinery));
	// What the option button does when the player clicks it for this slot.
	Controller->ExpandBuildingWithBxpAndStartPreview(*ConverterOption, Owner, M_ConverterSlots[PlacingIndex], false);
	bM_StageActionDone = true;
}

void UNomadicConverterCardTestSubsystem::TickWaitingForBxpLoaded()
{
	using namespace NomadicConverterCardTestPrivate;
	ACPPController* Controller = GetPlayerController();
	const ANomadicVehicle* Refinery = M_Refinery.Get();
	const int32 SlotIndex = M_ConverterSlots[M_PlacingIndex];
	if (not bM_StageActionDone)
	{
		// A player clicks the next option at least a frame after the placement click, never in the same frame.
		if (GetStageElapsed() >= SettleSeconds)
		{
			ClickConverterOption();
		}
		return;
	}
	if (not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement())
	{
		if (GetStageElapsed() > BxpLoadTimeoutSeconds)
		{
			FailAndFinish(TEXT("converter_loaded_for_placement"), FString::FromInt(SlotIndex));
		}
		return;
	}
	const UStaticMeshComponent* AttachMesh = IsValid(Refinery) ? Refinery->GetAttachToMeshComponent() : nullptr;
	const TArray<UStaticMeshSocket*> FreeSockets = IsValid(Refinery)
		                                               ? Refinery->GetFreeSocketList(SlotIndex)
		                                               : TArray<UStaticMeshSocket*>();
	if (not IsValid(AttachMesh) || FreeSockets.IsEmpty() || FreeSockets[0] == nullptr
		|| not IsValid(Controller->CPPConstructionPreviewRef))
	{
		FailAndFinish(TEXT("found_converter_socket"), FString::FromInt(SlotIndex));
		return;
	}
	FVector ClickLocation = AttachMesh->GetSocketLocation(FreeSockets[0]->SocketName);
	// The preview tick snaps to the socket under the cursor; headless there is no cursor, so prime it.
	Controller->CPPConstructionPreviewRef->ShippingTest_PrimeBxpPlacementAtLocation(ClickLocation);
	const bool bPlaced = Controller->MapTest_PlaceLoadedBxpAtLocation(ClickLocation);
	Check(bPlaced, TEXT("converter_placed_by_click"), FString::Printf(TEXT("slot=%d socket=%s"), SlotIndex,
		      *FreeSockets[0]->SocketName.ToString()));
	if (not bPlaced)
	{
		Finish();
		return;
	}
	if (IsValid(Refinery))
	{
		MakeInvulnerable(Refinery->GetBuildingExpansionAtIndex(SlotIndex));
	}
	if (M_PlacingIndex + 1 < M_ConverterSlots.Num())
	{
		StartPlacingConverter(M_PlacingIndex + 1);
		return;
	}
	EnterStage(ENomadicConverterCardTestStage::WaitingForBxpsBuilt);
}

// ---------------------------------------------------------------------------------------------------------------
// Card checks
// ---------------------------------------------------------------------------------------------------------------

void UNomadicConverterCardTestSubsystem::TickWaitingForBxpsBuilt()
{
	using namespace NomadicConverterCardTestPrivate;
	const TArray<UResourceConverterComponent*> Converters = GetBuiltConverters();
	if (Converters.Num() < M_ConverterSlots.Num())
	{
		LogWaitProgress();
		if (GetStageElapsed() > BxpBuildTimeoutSeconds)
		{
			FailAndFinish(TEXT("converters_built_and_initialized"), DescribeConversionState());
		}
		return;
	}
	if (GetStageElapsed() < SettleSeconds)
	{
		return;
	}
	Check(true, TEXT("converters_built_and_initialized"), DescribeConversionState());
	Check(Converters[0]->GetConversionAbilityCustomType() == Converters[1]->GetConversionAbilityCustomType(),
	      TEXT("both_converters_same_type"), DescribeConversionState());
	bool bAllRequested = true;
	for (const UResourceConverterComponent* Converter : Converters)
	{
		bAllRequested &= Converter->GetIsConversionRequested();
	}
	CheckSingleConversionButton(TEXT("built"), bAllRequested);
	if (not ClickRefineryConversionButton())
	{
		Finish();
		return;
	}
	EnterStage(ENomadicConverterCardTestStage::WaitingAfterCardClick);
}

void UNomadicConverterCardTestSubsystem::TickWaitingAfterCardClick()
{
	if (GetStageElapsed() < NomadicConverterCardTestPrivate::SettleSeconds)
	{
		return;
	}
	const TArray<UResourceConverterComponent*> Converters = GetBuiltConverters();
	// The first click flips whatever the converters started as; turn them all off as the reference state.
	const bool bFirstRequested = Converters.Num() > 0 && Converters[0]->GetIsConversionRequested();
	bool bAllSame = true;
	for (const UResourceConverterComponent* Converter : Converters)
	{
		bAllSame &= Converter->GetIsConversionRequested() == bFirstRequested;
	}
	Check(bAllSame, TEXT("card_click_toggles_both_converters"), DescribeConversionState());
	CheckSingleConversionButton(TEXT("after_click"), bFirstRequested);
	if (bFirstRequested)
	{
		// Started off; click once more so both are off before the mixed-state step.
		++M_ExtraClickCount;
		if (M_ExtraClickCount > NomadicConverterCardTestPrivate::MaxExtraClicks)
		{
			FailAndFinish(TEXT("card_click_turns_converters_off"), DescribeConversionState());
			return;
		}
		if (not ClickRefineryConversionButton())
		{
			Finish();
			return;
		}
		EnterStage(ENomadicConverterCardTestStage::WaitingAfterCardClick);
		return;
	}
	// Turn on only the first converter through its own card path: a mixed state must offer Enable on the refinery.
	ABuildingExpansion* FirstExpansion = Cast<ABuildingExpansion>(Converters[0]->GetOwner());
	if (not IsValid(FirstExpansion))
	{
		FailAndFinish(TEXT("first_converter_expansion_valid"));
		return;
	}
	FirstExpansion->NoQueue_SetResourceConversionEnabled(true);
	EnterStage(ENomadicConverterCardTestStage::WaitingAfterSingleToggle);
}

void UNomadicConverterCardTestSubsystem::TickWaitingAfterSingleToggle()
{
	if (GetStageElapsed() < NomadicConverterCardTestPrivate::SettleSeconds)
	{
		return;
	}
	const TArray<UResourceConverterComponent*> Converters = GetBuiltConverters();
	Check(Converters.Num() == 2 && Converters[0]->GetIsConversionRequested()
	      && not Converters[1]->GetIsConversionRequested(), TEXT("single_bxp_toggle_gives_mixed_state"),
	      DescribeConversionState());
	CheckSingleConversionButton(TEXT("mixed"), false);
	if (not ClickRefineryConversionButton())
	{
		Finish();
		return;
	}
	EnterStage(ENomadicConverterCardTestStage::WaitingAfterSecondCardClick);
}

void UNomadicConverterCardTestSubsystem::TickWaitingAfterSecondCardClick()
{
	if (GetStageElapsed() < NomadicConverterCardTestPrivate::SettleSeconds)
	{
		return;
	}
	const TArray<UResourceConverterComponent*> Converters = GetBuiltConverters();
	bool bAllRequested = Converters.Num() == 2;
	for (const UResourceConverterComponent* Converter : Converters)
	{
		bAllRequested &= Converter->GetIsConversionRequested();
	}
	Check(bAllRequested, TEXT("enable_click_from_mixed_turns_both_on"), DescribeConversionState());
	CheckSingleConversionButton(TEXT("all_on"), true);
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller))
	{
		FailAndFinish(TEXT("controller_valid_for_pack_up"));
		return;
	}
	Controller->ConvertBackToVehicle(M_Refinery.Get());
	EnterStage(ENomadicConverterCardTestStage::WaitingForPackUp);
}

void UNomadicConverterCardTestSubsystem::FreezeConversionVisuals(const ANomadicVehicle& Refinery)
{
	// Simulate a frozen chassis and a VAT component that never receives another frame.
	const ENomadStatus Status = Refinery.GetNomadicStatus();
	if (Status == ENomadStatus::CreatingBuildingTruckAnim)
	{
		USkeletalMeshComponent* Chassis = Refinery.GetTankMesh();
		if (not IsValid(Chassis))
		{
			return;
		}
		if (not bM_FrozeTruckMontage)
		{
			bM_ChassisTickWasEnabled = Chassis->IsComponentTickEnabled();
		}
		Chassis->SetComponentTickEnabled(false);
		bM_FrozeTruckMontage = true;
		return;
	}
	auto* Deploy = Refinery.FindComponentByClass<UNomadicDeployAnimationComponent>();
	if (not IsValid(Deploy) || not Deploy->GetIsPlaying())
	{
		return;
	}
	Deploy->SetComponentTickEnabled(false);
	bM_FrozePackUp |= Status == ENomadStatus::CreatingTruck;
	bM_FrozeDeploy |= Status == ENomadStatus::CreatingBuildingMeshAnim;
}

void UNomadicConverterCardTestSubsystem::TickWaitingForPackUp()
{
	using namespace NomadicConverterCardTestPrivate;
	const ANomadicVehicle* Refinery = M_Refinery.Get();
	if (not IsValid(Refinery) || Refinery->GetNomadicStatus() != ENomadStatus::Truck)
	{
		if (IsValid(Refinery))
		{
			FreezeConversionVisuals(*Refinery);
		}
		if (GetStageElapsed() > PackUpTimeoutSeconds)
		{
			FailAndFinish(TEXT("refinery_packed_into_truck"), DescribeConversionState());
		}
		return;
	}
	Check(true, TEXT("refinery_packed_into_truck"));
	const USkeletalMeshComponent* Chassis = Refinery->GetTankMesh();
	Check(bM_FrozePackUp && IsValid(Chassis) && Chassis->IsVisible(), TEXT("frozen_pack_up_shows_truck"));
	Check(GetRefineryConversionEntries().IsEmpty(), TEXT("packed_truck_has_no_conversion_button"),
	      DescribeConversionState());
	EnterStage(ENomadicConverterCardTestStage::WaitingForRedeploy);
}

void UNomadicConverterCardTestSubsystem::TickWaitingForRedeploy()
{
	using namespace NomadicConverterCardTestPrivate;
	if (TickDeployAndGetIsBuilding())
	{
		Check(true, TEXT("refinery_redeployed"));
		const ANomadicVehicle* Refinery = M_Refinery.Get();
		const UStaticMeshComponent* Building = Refinery->MapTest_GetBuildingMeshComponent();
		Check(bM_FrozeTruckMontage && bM_FrozeDeploy && IsValid(Building) && Building->IsVisible(),
		      TEXT("frozen_redeploy_shows_building"));
		USkeletalMeshComponent* Chassis = Refinery->GetTankMesh();
		if (bM_FrozeTruckMontage && IsValid(Chassis))
		{
			Chassis->SetComponentTickEnabled(bM_ChassisTickWasEnabled);
		}
		EnterStage(ENomadicConverterCardTestStage::WaitingForReplacedConverters);
		return;
	}
	if (GetStageElapsed() > DeployTimeoutSeconds)
	{
		const ANomadicVehicle* Refinery = M_Refinery.Get();
		FailAndFinish(TEXT("refinery_redeployed"), FString::Printf(TEXT("status=%s order_accepted=%d"),
			              IsValid(Refinery) ? *UEnum::GetValueAsString(Refinery->GetNomadicStatus()) : TEXT("invalid"),
			              bM_StageActionDone ? 1 : 0));
	}
}

void UNomadicConverterCardTestSubsystem::TickWaitingForReplacedConverters()
{
	using namespace NomadicConverterCardTestPrivate;
	if (const ANomadicVehicle* Refinery = M_Refinery.Get())
	{
		// The redeploy spawns new expansion actors.
		for (const int32 SlotIndex : M_ConverterSlots)
		{
			MakeInvulnerable(Refinery->GetBuildingExpansionAtIndex(SlotIndex));
		}
	}
	if (GetBuiltConverters().Num() < M_ConverterSlots.Num())
	{
		LogWaitProgress();
		if (GetStageElapsed() > BxpBuildTimeoutSeconds)
		{
			FailAndFinish(TEXT("converters_back_after_redeploy"), DescribeConversionState());
		}
		return;
	}
	if (GetStageElapsed() < SettleSeconds)
	{
		return;
	}
	Check(true, TEXT("converters_back_after_redeploy"), DescribeConversionState());
	bool bAllRequested = true;
	for (const UResourceConverterComponent* Converter : GetBuiltConverters())
	{
		bAllRequested &= Converter->GetIsConversionRequested();
	}
	// Both ran when the refinery packed up; the redeployed converters restore that intent.
	Check(bAllRequested, TEXT("redeployed_converters_keep_running_intent"), DescribeConversionState());
	CheckSingleConversionButton(TEXT("redeployed"), true);
	if (not DestroyFirstBuiltConverter())
	{
		Finish();
		return;
	}
	EnterStage(ENomadicConverterCardTestStage::WaitingAfterFirstDestroy);
}

void UNomadicConverterCardTestSubsystem::TickWaitingAfterFirstDestroy()
{
	if (GetStageElapsed() < NomadicConverterCardTestPrivate::SettleSeconds)
	{
		return;
	}
	Check(GetBuiltConverters().Num() == 1, TEXT("one_converter_left_after_destroy"), DescribeConversionState());
	CheckSingleConversionButton(TEXT("one_destroyed"), true);
	if (not DestroyFirstBuiltConverter())
	{
		Finish();
		return;
	}
	EnterStage(ENomadicConverterCardTestStage::WaitingAfterSecondDestroy);
}

void UNomadicConverterCardTestSubsystem::TickWaitingAfterSecondDestroy()
{
	if (GetStageElapsed() < NomadicConverterCardTestPrivate::SettleSeconds)
	{
		return;
	}
	Check(GetBuiltConverters().IsEmpty(), TEXT("no_converter_left_after_destroy"), DescribeConversionState());
	Check(GetRefineryConversionEntries().IsEmpty(), TEXT("no_conversion_button_once_converters_destroyed"),
	      DescribeConversionState());
	Finish();
}

bool UNomadicConverterCardTestSubsystem::DestroyFirstBuiltConverter()
{
	const TArray<UResourceConverterComponent*> Converters = GetBuiltConverters();
	AActor* Expansion = Converters.Num() > 0 ? Converters[0]->GetOwner() : nullptr;
	if (not IsValid(Expansion))
	{
		Check(false, TEXT("built_converter_to_destroy"), DescribeConversionState());
		return false;
	}
	UE_LOG(LogRTSConverterCardTest, Display, TEXT("RTS_CONVERTER_CARD_TEST DESTROY %s"), *Expansion->GetName());
	Expansion->Destroy();
	return true;
}

TArray<UResourceConverterComponent*> UNomadicConverterCardTestSubsystem::GetBuiltConverters() const
{
	TArray<UResourceConverterComponent*> Converters;
	const ANomadicVehicle* Refinery = M_Refinery.Get();
	if (not IsValid(Refinery))
	{
		return Converters;
	}
	for (const int32 SlotIndex : M_ConverterSlots)
	{
		const ABuildingExpansion* Expansion = Refinery->GetBuildingExpansionAtIndex(SlotIndex);
		if (not IsValid(Expansion) || Expansion->GetStatus() != EBuildingExpansionStatus::BXS_Built)
		{
			continue;
		}
		UResourceConverterComponent* Converter = Expansion->FindComponentByClass<UResourceConverterComponent>();
		if (IsValid(Converter) && Converter->GetHasBeenInitialized())
		{
			Converters.Add(Converter);
		}
	}
	return Converters;
}

void UNomadicConverterCardTestSubsystem::LogWaitProgress()
{
	constexpr float ProgressLogIntervalSeconds = 5.f;
	if (GetNow() - M_LastProgressLogSeconds < ProgressLogIntervalSeconds)
	{
		return;
	}
	M_LastProgressLogSeconds = GetNow();
	UE_LOG(LogRTSConverterCardTest, Display, TEXT("RTS_CONVERTER_CARD_TEST WAIT %s %.0fs %s"),
	       *UEnum::GetValueAsString(M_Stage), GetStageElapsed(), *DescribeConversionState());
}

TArray<FUnitAbilityEntry> UNomadicConverterCardTestSubsystem::GetRefineryConversionEntries() const
{
	TArray<FUnitAbilityEntry> ConversionEntries;
	ANomadicVehicle* Refinery = M_Refinery.Get();
	if (not IsValid(Refinery))
	{
		return ConversionEntries;
	}
	const TArray<FUnitAbilityEntry> CardEntries = Refinery->GetUnitAbilityEntries();
	for (const FUnitAbilityEntry& Entry : CardEntries)
	{
		if (NomadicConverterCardTestPrivate::GetIsConversionEntry(Entry))
		{
			ConversionEntries.Add(Entry);
		}
	}
	return ConversionEntries;
}

FString UNomadicConverterCardTestSubsystem::DescribeConversionState() const
{
	const ANomadicVehicle* RefineryForHealth = M_Refinery.Get();
	const UHealthComponent* RefineryHealth = IsValid(RefineryForHealth)
		                                         ? RefineryForHealth->FindComponentByClass<UHealthComponent>()
		                                         : nullptr;
	FString Description = IsValid(RefineryHealth)
		                      ? FString::Printf(TEXT("refinery_health=%.0f/%.0f "), RefineryHealth->GetCurrentHealth(),
		                                        RefineryHealth->GetMaxHealth())
		                      : FString(TEXT("refinery=invalid "));
	Description += TEXT("converters=[");
	for (const UResourceConverterComponent* Converter : GetBuiltConverters())
	{
		Description += FString::Printf(TEXT("%s type=%d requested=%d; "), *GetNameSafe(Converter->GetOwner()),
		                               Converter->GetConversionAbilityCustomType(),
		                               Converter->GetIsConversionRequested() ? 1 : 0);
	}
	Description += TEXT("] slots=[");
	const ANomadicVehicle* Refinery = M_Refinery.Get();
	for (const int32 SlotIndex : M_ConverterSlots)
	{
		const FBuildingExpansionItem* Item = IsValid(Refinery) ? Refinery->GetBuildingExpansionItemAtIndex(SlotIndex) : nullptr;
		if (Item == nullptr)
		{
			continue;
		}
		const ABuildingExpansion* Expansion = Item->Expansion;
		const UResourceConverterComponent* Converter = IsValid(Expansion)
			                                               ? Expansion->FindComponentByClass<UResourceConverterComponent>()
			                                               : nullptr;
		Description += FString::Printf(TEXT("%d item=%s bxp=%s bxp_status=%s conv_init=%d; "), SlotIndex,
		                               *UEnum::GetValueAsString(Item->ExpansionStatus), *GetNameSafe(Expansion),
		                               IsValid(Expansion) ? *UEnum::GetValueAsString(Expansion->GetStatus()) : TEXT("-"),
		                               IsValid(Converter) && Converter->GetHasBeenInitialized() ? 1 : 0);
	}
	Description += TEXT("] refinery_card=[");
	for (const FUnitAbilityEntry& Entry : GetRefineryConversionEntries())
	{
		Description += FString::Printf(TEXT("%s type=%d; "), *Global_GetAbilityIDAsString(Entry.AbilityId),
		                               Entry.CustomType);
	}
	return Description + TEXT("]");
}

void UNomadicConverterCardTestSubsystem::CheckSingleConversionButton(const FString& CheckName,
                                                                    const bool bExpectDisableButton)
{
	const TArray<FUnitAbilityEntry> Entries = GetRefineryConversionEntries();
	const TArray<UResourceConverterComponent*> Converters = GetBuiltConverters();
	const int32 ExpectedType = Converters.Num() > 0 ? Converters[0]->GetConversionAbilityCustomType() : INDEX_NONE;
	const EAbilityID ExpectedAbility = bExpectDisableButton
		                                   ? EAbilityID::IdDisableResourceConversion
		                                   : EAbilityID::IdEnableResourceConversion;
	Check(Entries.Num() == 1, CheckName + TEXT("_one_conversion_button_for_both"), DescribeConversionState());
	Check(Entries.Num() == 1 && Entries[0].CustomType == ExpectedType && Entries[0].AbilityId == ExpectedAbility,
	      CheckName + TEXT("_button_type_and_state"),
	      FString::Printf(TEXT("expected %s type=%d; %s"), *Global_GetAbilityIDAsString(ExpectedAbility), ExpectedType,
	                      *DescribeConversionState()));
}

bool UNomadicConverterCardTestSubsystem::ClickRefineryConversionButton()
{
	ACPPController* Controller = GetPlayerController();
	ANomadicVehicle* Refinery = M_Refinery.Get();
	if (not IsValid(Controller) || not IsValid(Refinery))
	{
		Check(false, TEXT("controller_and_refinery_valid_for_card_click"));
		return false;
	}
	// The card buttons index the primary selected unit's ability array.
	Controller->SelectSingleUnitFromUI(Refinery);
	const TArray<FUnitAbilityEntry> CardEntries = Refinery->GetUnitAbilityEntries();
	const int32 ButtonIndex = CardEntries.IndexOfByPredicate(&NomadicConverterCardTestPrivate::GetIsConversionEntry);
	if (ButtonIndex == INDEX_NONE)
	{
		Check(false, TEXT("refinery_card_has_conversion_button_to_click"), DescribeConversionState());
		return false;
	}
	UE_LOG(LogRTSConverterCardTest, Display, TEXT("RTS_CONVERTER_CARD_TEST CLICK index=%d %s"), ButtonIndex,
	       *DescribeConversionState());
	Controller->ActivateActionButton(ButtonIndex);
	return true;
}

#else

bool UNomadicConverterCardTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UNomadicConverterCardTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UNomadicConverterCardTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNomadicConverterCardTestSubsystem, STATGROUP_Tickables);
}

#endif

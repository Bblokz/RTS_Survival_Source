// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Slate/SceneViewport.h"
#include "UObject/UObjectHash.h"
#include "Widgets/SViewport.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/HealthBarCursorPick/HealthBarCursorPick.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePlayerInput.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY(LogRTSPlayerInputTest);

// ---------------------------------------------------------------------------------------------------------------
// Shared state readers
// ---------------------------------------------------------------------------------------------------------------

const TArray<ERTSResourceType>& PlayerInputTestPrivate::GetTestResourceTypes()
{
	static const TArray<ERTSResourceType> ResourceTypes = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo,
		ERTSResourceType::Resource_Intel, ERTSResourceType::Blueprint_Weapon, ERTSResourceType::Blueprint_Vehicle,
		ERTSResourceType::Blueprint_Energy, ERTSResourceType::Blueprint_Construction,
	};
	return ResourceTypes;
}

FString PlayerInputTestPrivate::ResourceMapText(const TMap<ERTSResourceType, int32>& Resources)
{
	FString Text;
	for (const TPair<ERTSResourceType, int32>& Pair : Resources)
	{
		Text += FString::Printf(TEXT("%s%s=%d"), Text.IsEmpty() ? TEXT("") : TEXT(","),
		                        *Global_GetResourceTypeAsString(Pair.Key), Pair.Value);
	}
	return Text.IsEmpty() ? FString(TEXT("none")) : Text;
}

bool PlayerInputTestPrivate::GetHasPositiveAmount(const TMap<ERTSResourceType, int32>& Resources)
{
	for (const TPair<ERTSResourceType, int32>& Pair : Resources)
	{
		if (Pair.Value > 0)
		{
			return true;
		}
	}
	return false;
}

bool PlayerInputTestPrivate::GetIsActorPartOf(const AActor* Candidate, const AActor* Root)
{
	const AActor* Current = Candidate;
	for (int32 Depth = 0; Depth < MaxActorChainDepth && IsValid(Current); ++Depth)
	{
		if (Current == Root)
		{
			return true;
		}
		const AActor* Parent = Current->GetAttachParentActor();
		Parent = IsValid(Parent) ? Parent : Current->GetParentActor();
		Current = IsValid(Parent) ? Parent : Current->GetOwner();
	}
	return false;
}

bool PlayerInputTestPrivate::ReadQueuedCommands(const AActor* Unit, TArray<FQueueCommand>& OutCommands)
{
	OutCommands.Reset();
	if (not IsValid(Unit))
	{
		return false;
	}
	// The queue has no public reader; units create their command data with themselves as outer.
	const UCommandData* CommandData = Cast<UCommandData>(FindObjectWithOuter(Unit, UCommandData::StaticClass()));
	const FStructProperty* QueueProperty = FindFProperty<FStructProperty>(
		UCommandData::StaticClass(), FName(TEXT("M_TCommands")));
	if (not IsValid(CommandData) || QueueProperty == nullptr || QueueProperty->Struct != FQueueCommand::StaticStruct())
	{
		return false;
	}
	for (int32 QueueIndex = 0; QueueIndex < QueueProperty->ArrayDim; ++QueueIndex)
	{
		const FQueueCommand* Command = QueueProperty->ContainerPtrToValuePtr<FQueueCommand>(CommandData, QueueIndex);
		// The queue fills from the front and clears every slot when it empties.
		if (Command == nullptr || Command->CommandType == EAbilityID::IdNoAbility)
		{
			break;
		}
		OutCommands.Add(*Command);
	}
	return true;
}

void PlayerInputTestPrivate::MakeInvulnerable(const AActor* Actor)
{
	UHealthComponent* HealthComponent = IsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
	// An edit-only property, so the test sets it through reflection.
	const FBoolProperty* InvulnerableProperty = FindFProperty<FBoolProperty>(
		UHealthComponent::StaticClass(), FName(TEXT("bIsInvulnerable")));
	if (not IsValid(HealthComponent) || InvulnerableProperty == nullptr)
	{
		return;
	}
	InvulnerableProperty->SetPropertyValue_InContainer(HealthComponent, true);
}

// ---------------------------------------------------------------------------------------------------------------
// Subsystem lifetime and bookkeeping
// ---------------------------------------------------------------------------------------------------------------

bool UPlayerInputTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), PlayerInputTestPrivate::ValidateSwitch)
		|| PDMergePlayerInputTest::IsRequested();
}

TStatId UPlayerInputTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlayerInputTestSubsystem, STATGROUP_Tickables);
}

void UPlayerInputTestSubsystem::Tick(const float DeltaTime)
{
	if (M_Stage == EPlayerInputTestStage::Finished)
	{
		return;
	}
	if (M_Stage == EPlayerInputTestStage::ExitPending)
	{
		TickExitPending();
		return;
	}
	const bool bHasController = KeepGameRunning();
	if (PDMergePlayerInputTest::IsRequested())
	{
		if (UWorld* World = GetWorld())
		{
			PDMergePlayerInputTest::Tick(*this, *World, bHasController ? GetController() : nullptr,
				[this](const TCHAR* Event) { return CallControllerFunction(Event); },
				[this](const bool bHeld) { return SetModifierHeld(PlayerInputTestPrivate::ShiftHeldProperty, bHeld); });
		}
		return;
	}
	switch (M_Stage)
	{
	case EPlayerInputTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EPlayerInputTestStage::WaitingForBase:
		HoldCameraStill();
		TickWaitingForBase();
		return;
	case EPlayerInputTestStage::WaitingForUnits:
		HoldCameraStill();
		TickWaitingForUnits();
		return;
	case EPlayerInputTestStage::RunningCases:
		HoldCameraStill();
		if (bHasController)
		{
			TickRunningCases();
		}
		return;
	default:
		return;
	}
}

void UPlayerInputTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedChecks;
		UE_LOG(LogRTSPlayerInputTest, Display, TEXT("RTS_PLAYER_INPUT_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedChecks;
	UE_LOG(LogRTSPlayerInputTest, Error, TEXT("RTS_PLAYER_INPUT_TEST CHECK FAIL %s %s"), *Description, *Details);
}

void UPlayerInputTestSubsystem::LogNote(const FString& Text) const
{
	UE_LOG(LogRTSPlayerInputTest, Display, TEXT("RTS_PLAYER_INPUT_TEST NOTE %s"), *Text);
}

void UPlayerInputTestSubsystem::EnterStage(const EPlayerInputTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageStartRealSeconds = GetRealSeconds();
}

void UPlayerInputTestSubsystem::Finish()
{
	UE_LOG(LogRTSPlayerInputTest, Display, TEXT("RTS_PLAYER_INPUT_TEST RESULT %s passed=%d failed=%d"),
	       M_FailedChecks == 0 && M_PassedChecks > 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedChecks, M_FailedChecks);
	SetSyntheticCursorMovesEnabled(true);
	M_ExitFramesLeft = PlayerInputTestPrivate::ExitFrames;
	M_Stage = EPlayerInputTestStage::ExitPending;
}

void UPlayerInputTestSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	M_Stage = EPlayerInputTestStage::Finished;
	FPlatformMisc::RequestExit(false, PlayerInputTestPrivate::ValidateSwitch);
}

ACPPController* UPlayerInputTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(this);
}

double UPlayerInputTestSubsystem::GetRealSeconds() const
{
	return FPlatformTime::Seconds();
}

float UPlayerInputTestSubsystem::GetGameSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

double UPlayerInputTestSubsystem::GetStepRealSeconds() const
{
	return GetRealSeconds() - M_StepStartRealSeconds;
}

float UPlayerInputTestSubsystem::GetStepGameSeconds() const
{
	return GetGameSeconds() - M_StepStartGameSeconds;
}

void UPlayerInputTestSubsystem::AdvanceStep()
{
	++M_Step;
	M_StepStartRealSeconds = GetRealSeconds();
	M_StepStartGameSeconds = GetGameSeconds();
}

// ---------------------------------------------------------------------------------------------------------------
// Start and world setup
// ---------------------------------------------------------------------------------------------------------------

bool UPlayerInputTestSubsystem::KeepGameRunning() const
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause() && not bM_IsTechTreeOpen)
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

void UPlayerInputTestSubsystem::HoldCameraStill() const
{
	// Edge scrolling reads the machine's cursor even offscreen and would move the camera off the test's units.
	// Held every tick because starting the game turns camera movement back on.
	const ACPPController* Controller = GetController();
	if (IsValid(Controller))
	{
		Controller->SetCameraMovementDisabled(true);
	}
}

void UPlayerInputTestSubsystem::FocusCamera(const FVector& FocusLocation)
{
	const ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return;
	}
	// The camera is held still every tick; it only moves while it is free.
	Controller->SetCameraMovementDisabled(false);
	Controller->FocusCameraOnLocation(FocusLocation);
	Controller->SetCameraMovementDisabled(true);
	M_CameraFocus = FocusLocation;
	bM_HasCameraFocus = true;
}

void UPlayerInputTestSubsystem::TickWaitingForStart()
{
	using namespace PlayerInputTestPrivate;
	if (M_StageStartRealSeconds <= 0.0)
	{
		M_StageStartRealSeconds = GetRealSeconds();
	}
	if (GetRealSeconds() - M_StageStartRealSeconds > StartTimeoutRealSeconds)
	{
		Check(false, TEXT("game_started"), TEXT("no running game with a player controller in time"));
		Finish();
		return;
	}
	const ACPPController* Controller = GetController();
	if (not IsValid(Controller) || GetGameSeconds() < StartDelayGameSeconds)
	{
		return;
	}
	const bool bHasManagers = IsValid(Controller->GetPlayerResourceManager())
		&& IsValid(FRTS_Statics::GetAsyncSpawner(this));
	Check(bHasManagers, TEXT("resource_manager_and_spawner_found"));
	if (not bHasManagers || not SetupSpots())
	{
		Finish();
		return;
	}
	GrantResources();
	SetSyntheticCursorMovesEnabled(false);
	FocusCamera(M_UnitField);
	RequestBaseSpawns();
}

bool UPlayerInputTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace PlayerInputTestPrivate;
	float AnchorX = 0.f;
	float AnchorY = 0.f;
	if (FParse::Value(FCommandLine::Get(), AnchorXSwitch, AnchorX)
		&& FParse::Value(FCommandLine::Get(), AnchorYSwitch, AnchorY))
	{
		return GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(AnchorX, AnchorY, 0.f), OutAnchor);
	}
	// Without an anchor: the ground the start camera looks at, which is the player's own corner of the map.
	const UWorld* World = GetWorld();
	const APlayerController* Controller = GetController();
	if (not IsValid(World) || not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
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

bool UPlayerInputTestSubsystem::SetupSpots()
{
	using namespace PlayerInputTestPrivate;
	const bool bHasAnchor = FindAnchor(M_Anchor);
	const bool bHasFactorySpot = bHasAnchor
		&& GlobalAbilityHelpers::TryFindGroundLocation(this, M_Anchor + FactoryOffset, M_FactorySpot);
	const bool bHasUnitField = bHasAnchor
		&& GlobalAbilityHelpers::TryFindGroundLocation(this, M_Anchor + UnitFieldOffset, M_UnitField);
	Check(bHasAnchor && bHasFactorySpot && bHasUnitField, TEXT("test_ground_found"),
	      FString::Printf(TEXT("anchor=%s factory=%s unit_field=%s"), *M_Anchor.ToCompactString(),
	                      *M_FactorySpot.ToCompactString(), *M_UnitField.ToCompactString()));
	return bHasAnchor && bHasFactorySpot && bHasUnitField;
}

void UPlayerInputTestSubsystem::GrantResources() const
{
	using namespace PlayerInputTestPrivate;
	const ACPPController* Controller = GetController();
	UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return;
	}
	for (const ERTSResourceType ResourceType : GetTestResourceTypes())
	{
		// CheatAddStorage adds storage and stock alike; full storage would swallow the refunds the cases check.
		Resources->CheatAddStorage(ResourceType, StorageHeadroomAmount);
		Resources->SubtractResource(ResourceType, TestResourceAmount);
	}
}

void UPlayerInputTestSubsystem::RequestBaseSpawns()
{
	using namespace PlayerInputTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	TWeakObjectPtr<UPlayerInputTestSubsystem> WeakThis(this);
	const auto OnTruckSpawned = [WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnId)
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		TWeakObjectPtr<ANomadicVehicle>& Slot = SpawnId == HeadquartersSpawnId
			                                        ? WeakThis->M_Headquarters
			                                        : WeakThis->M_Factory;
		Slot = Cast<ANomadicVehicle>(SpawnedActor);
	};
	const bool bHeadquartersRequested = IsValid(Spawner) && Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq)), M_Anchor,
		this, HeadquartersSpawnId, OnTruckSpawned, FRotator(0.f, HeadquartersDeployYaw, 0.f));
	const bool bFactoryRequested = IsValid(Spawner) && Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMedTankFactory)),
		M_FactorySpot, this, FactorySpawnId, OnTruckSpawned, FRotator(0.f, FactoryDeployYaw, 0.f));
	Check(bHeadquartersRequested && bFactoryRequested, TEXT("base_truck_spawns_requested"));
	EnterStage(EPlayerInputTestStage::WaitingForBase);
}

void UPlayerInputTestSubsystem::TickWaitingForBase()
{
	using namespace PlayerInputTestPrivate;
	// The tanks do not wait for the buildings: they need the same seconds to settle.
	if (not bM_AreTanksSpawned)
	{
		SpawnTanks();
	}
	const bool bHeadquartersBuilt = TickDeployAndGetIsBuilding(
		M_Headquarters.Get(), bM_HeadquartersDeployOrdered, HeadquartersDeployYaw);
	const bool bFactoryBuilt = TickDeployAndGetIsBuilding(M_Factory.Get(), bM_FactoryDeployOrdered, FactoryDeployYaw);
	const bool bTimedOut = GetRealSeconds() - M_StageStartRealSeconds > BaseTimeoutRealSeconds;
	if (not (bHeadquartersBuilt && bFactoryBuilt) && not bTimedOut)
	{
		return;
	}
	// A missing building fails here and again in the setup of the cases that need it; the unit cases still run.
	Check(bHeadquartersBuilt, TEXT("headquarters_unpacked"));
	Check(bFactoryBuilt, TEXT("factory_unpacked"));
	EnterStage(EPlayerInputTestStage::WaitingForUnits);
}

bool UPlayerInputTestSubsystem::TickDeployAndGetIsBuilding(ANomadicVehicle* Truck, bool& bInOutDeployOrdered,
                                                           const float DeployYaw) const
{
	if (not IsValid(Truck))
	{
		return false;
	}
	if (Truck->GetNomadicStatus() == ENomadStatus::Building)
	{
		return true;
	}
	if (not bInOutDeployOrdered)
	{
		if (Truck->GetNomadicStatus() != ENomadStatus::Truck)
		{
			return false;
		}
		PlayerInputTestPrivate::MakeInvulnerable(Truck);
		// The convert order of the command card, on the truck's own spot.
		const ECommandQueueError Error = Truck->CreateBuildingAtLocation(
			Truck->GetActorLocation(), FRotator(0.f, DeployYaw, 0.f), true);
		bInOutDeployOrdered = Error == ECommandQueueError::NoError;
		return false;
	}
	if (GetRealSeconds() - M_StageStartRealSeconds < PlayerInputTestPrivate::DeployFastForwardRealSeconds)
	{
		return false;
	}
	// Skips the truck rotation, the truck montage and the deploy animation, which wait on rendering headless.
	return Truck->ShippingTest_ForceFinishConversionToBuilding();
}

void UPlayerInputTestSubsystem::SpawnTanks()
{
	using namespace PlayerInputTestPrivate;
	bM_AreTanksSpawned = true;
	M_FirstTank = SpawnTank(PlayerTankPath, M_UnitField + FirstTankOffset, HumanPlayer);
	M_SecondTank = SpawnTank(PlayerTankPath, M_UnitField + SecondTankOffset, HumanPlayer);
	Check(M_FirstTank.IsValid() && M_SecondTank.IsValid(), TEXT("player_tanks_spawned"));
	MakeInvulnerable(M_FirstTank.Get());
	MakeInvulnerable(M_SecondTank.Get());
}

AActor* UPlayerInputTestSubsystem::SpawnTank(const TCHAR* ClassPath, const FVector& GroundSpot,
                                             const uint8 OwningPlayer) const
{
	UWorld* World = GetWorld();
	UClass* TankClass = LoadClass<AActor>(nullptr, ClassPath);
	FVector Ground;
	if (not IsValid(World) || not IsValid(TankClass)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(this, GroundSpot, Ground))
	{
		return nullptr;
	}
	const FTransform SpawnTransform(
		FRotator::ZeroRotator, Ground + FVector::UpVector * PlayerInputTestPrivate::TankSpawnLiftCm);
	return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, TankClass, SpawnTransform, OwningPlayer);
}

void UPlayerInputTestSubsystem::TickWaitingForUnits()
{
	if (GetRealSeconds() - M_StageStartRealSeconds < PlayerInputTestPrivate::UnitSettleRealSeconds)
	{
		return;
	}
	M_Case = EPlayerInputTestCase::ClickSelect;
	M_Step = 0;
	bM_IsCasePrepared = false;
	M_CaseStartRealSeconds = GetRealSeconds();
	EnterStage(EPlayerInputTestStage::RunningCases);
}

// ---------------------------------------------------------------------------------------------------------------
// Case flow
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickRunningCases()
{
	if (M_Case == EPlayerInputTestCase::Done)
	{
		Finish();
		return;
	}
	if (GetRealSeconds() - M_CaseStartRealSeconds > GetCaseTimeoutRealSeconds())
	{
		Check(false, GetCaseName() + TEXT("_timeout"), FString::Printf(TEXT("step=%d"), M_Step));
		FinishCase();
		return;
	}
	if (M_Step == 0)
	{
		TickPrepareCase();
		return;
	}
	TickCurrentCase();
}

void UPlayerInputTestSubsystem::TickCurrentCase()
{
	switch (M_Case)
	{
	case EPlayerInputTestCase::ClickSelect: TickCase_ClickSelect();
		return;
	case EPlayerInputTestCase::MoveOrder: TickCase_MoveOrder();
		return;
	case EPlayerInputTestCase::AttackOrder: TickCase_AttackOrder();
		return;
	case EPlayerInputTestCase::ShiftQueue: TickCase_ShiftQueue();
		return;
	case EPlayerInputTestCase::Stop: TickCase_Stop();
		return;
	case EPlayerInputTestCase::AbilityArmCancel: TickCase_AbilityArmCancel();
		return;
	case EPlayerInputTestCase::ControlGroup: TickCase_ControlGroup();
		return;
	case EPlayerInputTestCase::MultiSelectMove: TickCase_MultiSelectMove();
		return;
	case EPlayerInputTestCase::TrainAndCancel: TickCase_TrainAndCancel();
		return;
	case EPlayerInputTestCase::RallyPoint: TickCase_RallyPoint();
		return;
	case EPlayerInputTestCase::Research: TickCase_Research();
		return;
	case EPlayerInputTestCase::Sell: TickCase_Sell();
		return;
	default:
		TickCurrentOrderCase();
		return;
	}
}

void UPlayerInputTestSubsystem::TickPrepareCase()
{
	using namespace PlayerInputTestPrivate;
	if (not bM_IsCasePrepared)
	{
		bM_IsCasePrepared = true;
		ResetInputAndUnits();
		const FVector Focus = GetCaseCameraFocus();
		bM_DidCaseMoveCamera = not bM_HasCameraFocus || not Focus.Equals(M_CameraFocus, 1.f);
		if (bM_DidCaseMoveCamera)
		{
			FocusCamera(Focus);
		}
		M_StepStartRealSeconds = GetRealSeconds();
		return;
	}
	if (GetStepRealSeconds() < (bM_DidCaseMoveCamera ? CameraSettleRealSeconds : PrepareRealSeconds))
	{
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::ResetInputAndUnits()
{
	using namespace PlayerInputTestPrivate;
	(void)SetModifierHeld(ShiftHeldProperty, false);
	(void)SetModifierHeld(ControlHeldProperty, false);
	for (const TWeakObjectPtr<AActor>& Tank : {M_FirstTank, M_SecondTank})
	{
		ICommands* Commands = Cast<ICommands>(Tank.Get());
		if (Commands != nullptr)
		{
			Commands->SetUnitToIdle();
		}
	}
	ResetOrderUnits();
	// An empty marquee: the selection empties and the game UI rebuilds, unlike a bare reset of the arrays.
	ClearSelection();
	// With nothing selected a right click gives no order; it only ends an armed ability or the sell mode.
	(void)RightClick();
}

void UPlayerInputTestSubsystem::FinishCase()
{
	CleanUpOrderCaseActors();
	if (M_Enemy.IsValid())
	{
		ResetInputAndUnits();
		M_Enemy->Destroy();
		M_Enemy = nullptr;
	}
	M_Case = static_cast<EPlayerInputTestCase>(static_cast<uint8>(M_Case) + 1);
	M_Step = 0;
	bM_IsCasePrepared = false;
	M_CaseStartRealSeconds = GetRealSeconds();
}

void UPlayerInputTestSubsystem::FailCaseSetup(const FString& Reason)
{
	Check(false, GetCaseName() + TEXT("_setup"), Reason);
	FinishCase();
}

FString UPlayerInputTestSubsystem::GetCaseName() const
{
	switch (M_Case)
	{
	case EPlayerInputTestCase::ClickSelect: return TEXT("click_select");
	case EPlayerInputTestCase::MoveOrder: return TEXT("move_order");
	case EPlayerInputTestCase::AttackOrder: return TEXT("attack_order");
	case EPlayerInputTestCase::ShiftQueue: return TEXT("shift_queue");
	case EPlayerInputTestCase::Stop: return TEXT("stop");
	case EPlayerInputTestCase::AbilityArmCancel: return TEXT("ability_arm_cancel");
	case EPlayerInputTestCase::ControlGroup: return TEXT("control_group");
	case EPlayerInputTestCase::MultiSelectMove: return TEXT("multi_select_move");
	case EPlayerInputTestCase::TrainAndCancel: return TEXT("train_and_cancel");
	case EPlayerInputTestCase::RallyPoint: return TEXT("rally_point");
	case EPlayerInputTestCase::Research: return TEXT("research");
	case EPlayerInputTestCase::Sell: return TEXT("sell");
	default: return GetOrderCaseName();
	}
}

FVector UPlayerInputTestSubsystem::GetCaseCameraFocus() const
{
	switch (M_Case)
	{
	case EPlayerInputTestCase::TrainAndCancel:
	case EPlayerInputTestCase::RallyPoint:
	case EPlayerInputTestCase::Research:
		return M_Anchor;
	case EPlayerInputTestCase::Sell:
		return M_FactorySpot;
	default:
		return M_UnitField;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Player input
// ---------------------------------------------------------------------------------------------------------------

bool UPlayerInputTestSubsystem::CallControllerFunction(const TCHAR* FunctionName) const
{
	ACPPController* Controller = GetController();
	UFunction* Function = IsValid(Controller) ? Controller->FindFunction(FName(FunctionName)) : nullptr;
	if (Function == nullptr || Function->ParmsSize != 0)
	{
		return false;
	}
	Controller->ProcessEvent(Function, nullptr);
	return true;
}

bool UPlayerInputTestSubsystem::CallControllerFunctionWithIndex(const TCHAR* FunctionName, const int32 Index) const
{
	struct FIndexParameters
	{
		int32 Index;
	};
	ACPPController* Controller = GetController();
	UFunction* Function = IsValid(Controller) ? Controller->FindFunction(FName(FunctionName)) : nullptr;
	if (Function == nullptr || Function->ParmsSize != sizeof(FIndexParameters))
	{
		return false;
	}
	FIndexParameters Parameters{Index};
	Controller->ProcessEvent(Function, &Parameters);
	return true;
}

bool UPlayerInputTestSubsystem::SetModifierHeld(const TCHAR* PropertyName, const bool bHeld) const
{
	ACPPController* Controller = GetController();
	const FBoolProperty* HeldProperty = FindFProperty<FBoolProperty>(ACPPController::StaticClass(), FName(PropertyName));
	if (not IsValid(Controller) || HeldProperty == nullptr)
	{
		return false;
	}
	HeldProperty->SetPropertyValue_InContainer(Controller, bHeld);
	return true;
}

bool UPlayerInputTestSubsystem::MoveViewportCursorTo(const FVector& WorldLocation, FString& OutReason)
{
	const ACPPController* Controller = GetController();
	UGameViewportClient* ViewportClient = GEngine != nullptr ? GEngine->GameViewport.Get() : nullptr;
	FSceneViewport* SceneViewport = IsValid(ViewportClient) ? ViewportClient->GetGameViewport() : nullptr;
	const TSharedPtr<SViewport> ViewportWidget = IsValid(ViewportClient)
		                                             ? ViewportClient->GetGameViewportWidget()
		                                             : nullptr;
	if (not IsValid(Controller) || SceneViewport == nullptr || not ViewportWidget.IsValid()
		|| not FSlateApplication::IsInitialized())
	{
		OutReason = TEXT("no game viewport to put a cursor in (run with -RenderOffscreen, not -nullrhi)");
		return false;
	}
	// A viewport that holds the mouse (a visible window) would put the machine's cursor back; never touch it then.
	if (ViewportWidget->HasMouseCapture())
	{
		OutReason = TEXT("the game window holds the machine's mouse (run with -RenderOffscreen)");
		return false;
	}
	FVector2D ViewportPosition;
	const FIntPoint ViewportSize = SceneViewport->GetSizeXY();
	if (not Controller->ProjectWorldLocationToScreen(WorldLocation, ViewportPosition, false)
		|| ViewportPosition.X < 0.0 || ViewportPosition.Y < 0.0
		|| ViewportPosition.X >= ViewportSize.X || ViewportPosition.Y >= ViewportSize.Y)
	{
		OutReason = FString::Printf(TEXT("world location %s is not on screen (pixel=%s viewport=%s)"),
		                            *WorldLocation.ToCompactString(), *ViewportPosition.ToString(),
		                            *ViewportSize.ToString());
		return false;
	}
	// The event goes straight to the game's viewport, which keeps its own cursor; the machine's cursor stays put.
	const FGeometry& ViewportGeometry = SceneViewport->GetCachedGeometry();
	M_CursorAbsolutePosition = FVector2D(ViewportGeometry.LocalToAbsolute(ViewportPosition / ViewportGeometry.Scale));
	const FPointerEvent MouseMove(
		FSlateApplication::Get().GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex,
		M_CursorAbsolutePosition, M_CursorAbsolutePosition, TSet<FKey>(), EKeys::Invalid, 0, FModifierKeysState());
	(void)SceneViewport->OnMouseMove(ViewportGeometry, MouseMove);
	return true;
}

bool UPlayerInputTestSubsystem::PointCursorAt(const FVector& WorldLocation, const AActor* ExpectedActor,
                                              FVector& OutHitLocation, FString& OutReason)
{
	using namespace PlayerInputTestPrivate;
	if (not MoveViewportCursorTo(WorldLocation, OutReason))
	{
		return false;
	}
	// Clicks take the unit of a health bar under the machine's cursor, which this test cannot move.
	const AActor* HealthBarUnit = FHealthBarCursorPick::GetUnitOfHealthBarUnderCursor();
	if (IsValid(HealthBarUnit))
	{
		OutReason = TEXT("the machine's cursor is on the health bar of ") + HealthBarUnit->GetName();
		return false;
	}
	const ACPPController* Controller = GetController();
	FHitResult Hit;
	bool bHit = IsValid(Controller) && Controller->GetHitResultUnderCursor(ECC_Visibility, false, Hit);
	// The map's own aircraft fly between the camera and the ground now and then. No case clicks an aircraft, so
	// one that passes under the cursor is taken out of the cursor trace instead of failing the case by chance.
	constexpr int32 MaxAircraftPassedOver = 4;
	for (int32 Passed = 0; bHit && Passed < MaxAircraftPassedOver; ++Passed)
	{
		AAircraftMaster* PassingAircraft = Cast<AAircraftMaster>(Hit.GetActor());
		if (PassingAircraft == nullptr || GetIsActorPartOf(PassingAircraft, ExpectedActor))
		{
			break;
		}
		TInlineComponentArray<UPrimitiveComponent*> AircraftPrimitives(PassingAircraft);
		for (UPrimitiveComponent* EachPrimitive : AircraftPrimitives)
		{
			EachPrimitive->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		}
		UE_LOG(LogRTSPlayerInputTest, Display,
		       TEXT("RTS_PLAYER_INPUT_TEST NOTE aircraft %s passed under the cursor and was taken out of the cursor trace"),
		       *PassingAircraft->GetName());
		Hit = FHitResult();
		bHit = Controller->GetHitResultUnderCursor(ECC_Visibility, false, Hit);
	}
	const AActor* HitActor = Hit.GetActor();
	OutHitLocation = Hit.Location;
	const FString HitText = FString::Printf(TEXT("cursor hit=%s at %s, aimed at %s"), *GetNameSafe(HitActor),
	                                        *Hit.Location.ToCompactString(), *WorldLocation.ToCompactString());
	if (IsValid(ExpectedActor))
	{
		const bool bOnExpectedActor = bHit && GetIsActorPartOf(HitActor, ExpectedActor);
		// With the cursor in place, the only thing left that can fail a click is its controller function.
		OutReason = bOnExpectedActor
			            ? FString(ClickFunctionMissingReason)
			            : TEXT("the cursor is not on ") + ExpectedActor->GetName() + TEXT(": ") + HitText;
		return bOnExpectedActor;
	}
	// Open ground: nothing that a click would select, attack or enter.
	const bool bHitsUnit = GetIsActorPartOf(HitActor, M_FirstTank.Get()) || GetIsActorPartOf(HitActor, M_SecondTank.Get())
		|| GetIsActorPartOf(HitActor, M_Enemy.Get()) || GetIsActorPartOf(HitActor, M_Headquarters.Get())
		|| GetIsActorPartOf(HitActor, M_Factory.Get()) || Cast<APawn>(HitActor) != nullptr
		|| GetIsPartOfOrderUnit(HitActor);
	const bool bNearAim = FVector::Dist2D(Hit.Location, WorldLocation) <= GroundHitToleranceCm;
	const bool bOnOpenGround = bHit && not bHitsUnit && bNearAim;
	OutReason = bOnOpenGround
		            ? FString(ClickFunctionMissingReason)
		            : TEXT("the cursor is not on open ground: ") + HitText;
	return bOnOpenGround;
}

bool UPlayerInputTestSubsystem::PointCursorAtActor(const AActor* Actor, FVector& OutHitLocation, FString& OutReason)
{
	if (not IsValid(Actor))
	{
		OutReason = TEXT("the actor to click is gone");
		return false;
	}
	FVector BoundsOrigin;
	FVector BoundsExtent;
	Actor->GetActorBounds(true, BoundsOrigin, BoundsExtent);
	if (PointCursorAt(BoundsOrigin, Actor, OutHitLocation, OutReason))
	{
		return true;
	}
	// Wide trigger volumes can pull the bounds centre off the hull; the actor's own location is on it.
	return PointCursorAt(Actor->GetActorLocation(), Actor, OutHitLocation, OutReason);
}

bool UPlayerInputTestSubsystem::LeftClick() const
{
	return CallControllerFunction(PlayerInputTestPrivate::PrimaryClickFunction);
}

bool UPlayerInputTestSubsystem::RightClick() const
{
	using namespace PlayerInputTestPrivate;
	return CallControllerFunction(SecondaryClickStartFunction) && CallControllerFunction(SecondaryClickFunction);
}

void UPlayerInputTestSubsystem::ClearSelection() const
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return;
	}
	// What releasing an empty selection box does.
	Controller->SelectUnitsFromMarquee(TArray<ASquadUnit*>(), TArray<ASelectableActorObjectsMaster*>(),
	                                   TArray<ASelectablePawnMaster*>());
}

void UPlayerInputTestSubsystem::SelectUnit(AActor* Unit) const
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return;
	}
	// What the UI's unit buttons do: the selection becomes this unit, as after a click on it in the world.
	Controller->SelectSingleUnitFromUI(Unit);
}

void UPlayerInputTestSubsystem::SetSyntheticCursorMovesEnabled(const bool bEnabled)
{
	IConsoleVariable* SyntheticMoves = IConsoleManager::Get().FindConsoleVariable(
		PlayerInputTestPrivate::SyntheticCursorMovesCVar);
	if (SyntheticMoves != nullptr)
	{
		SyntheticMoves->Set(bEnabled);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// State the checks read
// ---------------------------------------------------------------------------------------------------------------

bool UPlayerInputTestSubsystem::GetIsSelectionExactly(const TArray<AActor*>& ExpectedUnits, FString& OutDetails) const
{
	const ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		OutDetails = TEXT("no controller");
		return false;
	}
	TArray<AActor*> SelectedUnits;
	for (ASelectablePawnMaster* EachPawn : Controller->TSelectedPawnMasters)
	{
		SelectedUnits.Add(EachPawn);
	}
	for (ASquadController* EachSquad : Controller->TSelectedSquadControllers)
	{
		SelectedUnits.Add(EachSquad);
	}
	for (ASelectableActorObjectsMaster* EachActor : Controller->TSelectedActorsMasters)
	{
		SelectedUnits.Add(EachActor);
	}
	OutDetails = TEXT("selected=[");
	bool bOnlyExpected = true;
	for (const AActor* SelectedUnit : SelectedUnits)
	{
		OutDetails += GetNameSafe(SelectedUnit) + TEXT(" ");
		bOnlyExpected &= ExpectedUnits.Contains(SelectedUnit);
	}
	OutDetails += FString::Printf(TEXT("] expected_count=%d"), ExpectedUnits.Num());
	return bOnlyExpected && SelectedUnits.Num() == ExpectedUnits.Num();
}

bool UPlayerInputTestSubsystem::GetIsUnitWithoutOrders(AActor* Unit, FString& OutDetails) const
{
	ICommands* Commands = Cast<ICommands>(Unit);
	TArray<FQueueCommand> QueuedCommands;
	if (Commands == nullptr || not PlayerInputTestPrivate::ReadQueuedCommands(Unit, QueuedCommands))
	{
		OutDetails = TEXT("command queue not readable");
		return false;
	}
	const EAbilityID ActiveCommand = Commands->GetActiveCommandID();
	OutDetails = FString::Printf(TEXT("active=%s queued=%d"), *UEnum::GetValueAsString(ActiveCommand),
	                             QueuedCommands.Num());
	return ActiveCommand == EAbilityID::IdIdle && QueuedCommands.IsEmpty();
}

bool UPlayerInputTestSubsystem::PickGroundSpotAwayFromUnits(const int32 Rank, FVector& OutSpot) const
{
	using namespace PlayerInputTestPrivate;
	// Tanks drift over the field from case to case; an order is clicked on the spot furthest from all of them.
	TArray<TPair<float, FVector>> ScoredSpots;
	for (const FVector& Offset : OrderSpotOffsets)
	{
		FVector Ground;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, M_UnitField + Offset, Ground))
		{
			continue;
		}
		float ClosestUnitDistance = TNumericLimits<float>::Max();
		for (const TWeakObjectPtr<AActor>& Unit : {M_FirstTank, M_SecondTank, M_Enemy})
		{
			if (Unit.IsValid())
			{
				ClosestUnitDistance = FMath::Min(
					ClosestUnitDistance, static_cast<float>(FVector::Dist2D(Unit->GetActorLocation(), Ground)));
			}
		}
		ScoredSpots.Emplace(ClosestUnitDistance, Ground);
	}
	ScoredSpots.Sort([](const TPair<float, FVector>& Left, const TPair<float, FVector>& Right)
	{
		return Left.Key > Right.Key;
	});
	if (not ScoredSpots.IsValidIndex(Rank) || ScoredSpots[Rank].Key < MinOrderSpotDistanceCm)
	{
		return false;
	}
	OutSpot = ScoredSpots[Rank].Value;
	return true;
}

bool UPlayerInputTestSubsystem::PickGroundSpotBesideUnit(const AActor& Unit, FVector& OutSpot) const
{
	using namespace PlayerInputTestPrivate;
	const FVector UnitLocation = Unit.GetActorLocation();
	const FVector UnitRight = Unit.GetActorRightVector().GetSafeNormal2D();
	float BestSideShare = -1.f;
	for (const FVector& Offset : OrderSpotOffsets)
	{
		FVector Ground;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, M_UnitField + Offset, Ground))
		{
			continue;
		}
		const bool bFreeOfTanks = FVector::Dist2D(Ground, UnitLocation) >= MinOrderSpotDistanceCm
			&& (not M_SecondTank.IsValid()
				|| FVector::Dist2D(Ground, M_SecondTank->GetActorLocation()) >= MinOrderSpotDistanceCm);
		const float SideShare = FMath::Abs(
			static_cast<float>(FVector::DotProduct((Ground - UnitLocation).GetSafeNormal2D(), UnitRight)));
		if (bFreeOfTanks && SideShare > BestSideShare)
		{
			BestSideShare = SideShare;
			OutSpot = Ground;
		}
	}
	return BestSideShare >= 0.f;
}

int32 UPlayerInputTestSubsystem::FindAbilityIndex(AActor* Unit, const EAbilityID AbilityId) const
{
	ICommands* Commands = Cast<ICommands>(Unit);
	if (Commands == nullptr)
	{
		return INDEX_NONE;
	}
	// The action buttons show the command card in this order, so the index is the button's.
	const TArray<FUnitAbilityEntry> Entries = Commands->GetUnitAbilityEntries();
	return Entries.IndexOfByPredicate([AbilityId](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == AbilityId;
	});
}

TMap<ERTSResourceType, int32> UPlayerInputTestSubsystem::ReadResources() const
{
	TMap<ERTSResourceType, int32> Amounts;
	const ACPPController* Controller = GetController();
	const UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return Amounts;
	}
	for (const ERTSResourceType ResourceType : PlayerInputTestPrivate::GetTestResourceTypes())
	{
		Amounts.Add(ResourceType, Resources->GetResourceAmount(ResourceType));
	}
	return Amounts;
}

#else

bool UPlayerInputTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UPlayerInputTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UPlayerInputTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlayerInputTestSubsystem, STATGROUP_Tickables);
}

#endif

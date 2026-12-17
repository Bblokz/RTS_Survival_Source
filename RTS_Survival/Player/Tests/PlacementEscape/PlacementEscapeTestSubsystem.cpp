// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlacementEscapeTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include <atomic>

#include "Misc/OutputDevice.h"

/**
 * @brief Counts the log lines that hold one text, whatever their category and verbosity. The test reads through it
 * whether the controller reported that a building expansion request was still open when a new one started: the
 * request state itself is private to the controller.
 */
class FPlacementEscapeTestLogCounter final : public FOutputDevice
{
public:
	explicit FPlacementEscapeTestLogCounter(const TCHAR* InCountedText)
		: M_CountedText(InCountedText)
	{
	}

	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if (Message != nullptr && FCString::Stristr(Message, *M_CountedText) != nullptr)
		{
			++M_Count;
		}
	}

	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

	int32 GetCount() const { return M_Count.load(); }

private:
	const FString M_CountedText;
	std::atomic<int32> M_Count{0};
};

#if RTS_WITH_MAP_TESTS

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/GameUI/BottomCenterUI/BuildingUI_ItemPanel/W_BuildingUI_ItemPanel.h"
#include "RTS_Survival/GameUI/BuildingExpansion/WidgetBxpOptionState/BxpOptionData.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Tests/MissionMapTestLibrary.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/BuildingPreviewMode/PlayerBuildingPreviewMode.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerFieldConstructionData/PlayerFieldConstructionCandidate.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSPlacementEscapeTest, Log, All);

namespace PlacementEscapeTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("PlacementEscapeValidate");

	// FParse::Value stops at commas, so the anchor comes as two values.
	const TCHAR* const AnchorXSwitch = TEXT("PlacementEscapeAnchorX=");
	const TCHAR* const AnchorYSwitch = TEXT("PlacementEscapeAnchorY=");

	// ---- The functions the player controller Blueprint binds to mouse and keyboard input ----
	const TCHAR* const SecondaryClickStartFunction = TEXT("SecondaryClickStart");
	const TCHAR* const SecondaryClickFunction = TEXT("SecondaryClick");
	const TCHAR* const EscapeFunction = TEXT("OnHitEscape");

	// What the building panel's buttons call on a click.
	const TCHAR* const CreateBuildingClickFunction = TEXT("OnClickedCreateBuildingButton");
	const TCHAR* const CancelBuildingClickFunction = TEXT("OnClickedCancelBuildingButton");

	// ---- State the controller and the building panel keep private ----
	const TCHAR* const PreviewModeProperty = TEXT("M_IsBuildingPreviewModeActive");
	const TCHAR* const TruckSelectedForBuildingProperty = TEXT("M_NomadicVehicleSelectedForBuilding");
	const TCHAR* const FieldConstructionCandidateProperty = TEXT("M_FieldConstructionCandidate");
	const TCHAR* const BuildingButtonSwitcherProperty = TEXT("WS_CreateCancelBuilding");

	// Part of the error the controller reports when an expansion placement starts while its request state still
	// holds an earlier request.
	const TCHAR* const RequestInProgressErrorText = TEXT("another expansion is in progress");

	constexpr uint8 HumanPlayer = 1;
	constexpr int32 HeadquartersSpawnId = 0;
	constexpr int32 TruckSpawnId = 1;
	constexpr int32 FirstSquadSpawnId = 2;
	constexpr float HeadquartersDeployYaw = 90.f;

	constexpr float StartDelayGameSeconds = 5.f;
	constexpr double StartTimeoutRealSeconds = 240.0;
	constexpr double BaseTimeoutRealSeconds = 90.0;

	// The unpack is fast-forwarded this long after the truck was told to unpack.
	constexpr double DeployFastForwardRealSeconds = 1.5;

	// Command cards are filled a frame after BeginPlay; a truck also has to settle on the ground.
	constexpr double UnitSettleRealSeconds = 3.0;
	constexpr double CaseTimeoutRealSeconds = 120.0;
	constexpr double StepSettleRealSeconds = 0.6;
	constexpr double BxpLoadTimeoutRealSeconds = 30.0;

	// Long enough for a building expansion whose class is already in memory to finish its async spawn.
	constexpr double BxpLoadSettleRealSeconds = 4.0;

	// A squad loads its soldiers asynchronously after it spawned.
	constexpr double SquadLoadTimeoutRealSeconds = 30.0;

	// IA_Escape counts a press on the frame after another one as the same key still held down.
	constexpr uint64 EscapeFramesApart = 3;
	constexpr int32 ExitFrames = 30;
	constexpr float CameraTraceLength = 500000.f;

	// The truck and the squads beside the HQ; both are free ground on RTS_ToCopySmall.
	inline const FVector TruckOffset(4500.f, 0.f, 0.f);
	inline const FVector SquadFieldOffset(0.f, 4500.f, 0.f);
	inline const FVector SquadSpacing(700.f, 0.f, 0.f);

	// Squads that carry a field construction component (the tech tree test reads it on the first two); the first
	// whose command card holds a field construction is used.
	constexpr ESquadSubtype FieldSquadSubtypes[] = {
		ESquadSubtype::Squad_Ger_SturmPionieren, ESquadSubtype::Squad_Ger_Scavengers,
		ESquadSubtype::Squad_Rus_HazmatEngineers
	};

	bool GetIsSkippedBxpType(const EBuildingExpansionType Type)
	{
		// Trenches and wire are dragged out from the trainer menu, not built as an owner's expansion; trench
		// positions are set onto a trench piece.
		return Type == EBuildingExpansionType::BXT_Invalid || Type == EBuildingExpansionType::BTX_GerFieldTrench
			|| Type == EBuildingExpansionType::BTX_GerBarbedWireLine || Type == EBuildingExpansionType::BTX_GerHedgehogLine
			|| Global_GetIsTrenchModificationBxpType(Type);
	}

	// The test map runs enemies; the test's own units must outlive every case.
	void MakeInvulnerable(const AActor* Actor)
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

	TArray<ASquadUnit*> GetLoadedSoldiers(ASquadController* Squad)
	{
		if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			return TArray<ASquadUnit*>();
		}
		return Squad->GetSquadUnitsChecked();
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Subsystem lifetime and bookkeeping
// ---------------------------------------------------------------------------------------------------------------

bool UPlacementEscapeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}

	return FParse::Param(FCommandLine::Get(), PlacementEscapeTestPrivate::ValidateSwitch);
}

void UPlacementEscapeTestSubsystem::Deinitialize()
{
	StopLogCounter();
	Super::Deinitialize();
}

TStatId UPlacementEscapeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlacementEscapeTestSubsystem, STATGROUP_Tickables);
}

void UPlacementEscapeTestSubsystem::Tick(const float DeltaTime)
{
	if (M_Stage == EPlacementEscapeTestStage::Finished)
	{
		return;
	}

	if (M_Stage == EPlacementEscapeTestStage::ExitPending)
	{
		TickExitPending();
		return;
	}

	const bool bHasController = KeepGameRunning();
	switch (M_Stage)
	{
	case EPlacementEscapeTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EPlacementEscapeTestStage::WaitingForBase:
		TickWaitingForBase();
		return;
	case EPlacementEscapeTestStage::RunningCases:
		if (bHasController)
		{
			TickRunningCases();
		}
		return;
	default:
		return;
	}
}

void UPlacementEscapeTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedChecks;
		UE_LOG(LogRTSPlacementEscapeTest, Display, TEXT("RTS_PLACEMENT_ESCAPE_TEST CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}

	++M_FailedChecks;
	UE_LOG(LogRTSPlacementEscapeTest, Error, TEXT("RTS_PLACEMENT_ESCAPE_TEST CHECK FAIL %s %s"), *Description,
	       *Details);
}

void UPlacementEscapeTestSubsystem::LogNote(const FString& Text) const
{
	UE_LOG(LogRTSPlacementEscapeTest, Display, TEXT("RTS_PLACEMENT_ESCAPE_TEST NOTE %s"), *Text);
}

void UPlacementEscapeTestSubsystem::EnterStage(const EPlacementEscapeTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageStartRealSeconds = GetRealSeconds();
}

void UPlacementEscapeTestSubsystem::Finish()
{
	UE_LOG(LogRTSPlacementEscapeTest, Display, TEXT("RTS_PLACEMENT_ESCAPE_TEST RESULT %s passed=%d failed=%d"),
	       M_FailedChecks == 0 && M_PassedChecks > 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedChecks, M_FailedChecks);
	StopLogCounter();
	M_ExitFramesLeft = PlacementEscapeTestPrivate::ExitFrames;
	M_Stage = EPlacementEscapeTestStage::ExitPending;
}

void UPlacementEscapeTestSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}

	M_Stage = EPlacementEscapeTestStage::Finished;
	FPlatformMisc::RequestExit(false, PlacementEscapeTestPrivate::ValidateSwitch);
}

void UPlacementEscapeTestSubsystem::StartLogCounter()
{
	if (M_LogCounter.IsValid())
	{
		return;
	}

	// Error dialogs are answered automatically in unattended runs, but each one stalls a frame; log them instead,
	// so the counter below sees their text.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	M_LogCounter = MakeShared<FPlacementEscapeTestLogCounter>(PlacementEscapeTestPrivate::RequestInProgressErrorText);
	if (GLog != nullptr)
	{
		GLog->AddOutputDevice(M_LogCounter.Get());
	}
}

void UPlacementEscapeTestSubsystem::StopLogCounter()
{
	if (M_LogCounter.IsValid() && GLog != nullptr)
	{
		GLog->RemoveOutputDevice(M_LogCounter.Get());
	}

	M_LogCounter.Reset();
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
}

int32 UPlacementEscapeTestSubsystem::GetRequestInProgressErrorCount() const
{
	if (not M_LogCounter.IsValid())
	{
		return 0;
	}

	if (GLog != nullptr)
	{
		// Lines logged off the game thread wait in a buffer until the next flush.
		GLog->FlushThreadedLogs();
	}

	return M_LogCounter->GetCount();
}

ACPPController* UPlacementEscapeTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(this);
}

double UPlacementEscapeTestSubsystem::GetRealSeconds() const
{
	return FPlatformTime::Seconds();
}

double UPlacementEscapeTestSubsystem::GetStepRealSeconds() const
{
	return GetRealSeconds() - M_StepStartRealSeconds;
}

void UPlacementEscapeTestSubsystem::AdvanceStep()
{
	++M_Step;
	M_StepStartRealSeconds = GetRealSeconds();
}

void UPlacementEscapeTestSubsystem::FinishCase()
{
	M_Case = static_cast<EPlacementEscapeTestCase>(static_cast<uint8>(M_Case) + 1);
	M_Step = 1;
	M_CaseStartRealSeconds = GetRealSeconds();
	M_StepStartRealSeconds = M_CaseStartRealSeconds;
	M_CaseEndState.Reset();
	M_Expansion = nullptr;
	bM_DidSecondBxpPlacementStart = false;
}

void UPlacementEscapeTestSubsystem::FailCaseSetup(const FString& Reason)
{
	Check(false, GetCaseName() + TEXT("_setup"), Reason);
	FinishCase();
}

FString UPlacementEscapeTestSubsystem::GetCaseName() const
{
	switch (M_Case)
	{
	case EPlacementEscapeTestCase::BxpRightClick: return TEXT("bxp_right_click");
	case EPlacementEscapeTestCase::BxpEscape: return TEXT("bxp_escape");
	case EPlacementEscapeTestCase::BxpEscapeWhileLoading: return TEXT("bxp_escape_while_loading");
	case EPlacementEscapeTestCase::NomadicRightClick: return TEXT("nomadic_right_click");
	case EPlacementEscapeTestCase::NomadicEscape: return TEXT("nomadic_escape");
	case EPlacementEscapeTestCase::FieldConstructionRightClick: return TEXT("field_construction_right_click");
	case EPlacementEscapeTestCase::FieldConstructionEscape: return TEXT("field_construction_escape");
	case EPlacementEscapeTestCase::AbilityAimRightClick: return TEXT("ability_aim_right_click");
	case EPlacementEscapeTestCase::AbilityAimEscape: return TEXT("ability_aim_escape");
	case EPlacementEscapeTestCase::IdleEscape: return TEXT("idle_escape");
	default: return TEXT("done");
	}
}

bool UPlacementEscapeTestSubsystem::GetIsEscapeCase() const
{
	return M_Case == EPlacementEscapeTestCase::BxpEscape || M_Case == EPlacementEscapeTestCase::BxpEscapeWhileLoading
		|| M_Case == EPlacementEscapeTestCase::NomadicEscape
		|| M_Case == EPlacementEscapeTestCase::FieldConstructionEscape
		|| M_Case == EPlacementEscapeTestCase::AbilityAimEscape
		|| M_Case == EPlacementEscapeTestCase::IdleEscape;
}

// ---------------------------------------------------------------------------------------------------------------
// Start and world setup
// ---------------------------------------------------------------------------------------------------------------

bool UPlacementEscapeTestSubsystem::KeepGameRunning() const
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

	if (Controller->GetIsGameOnPause() && not bM_IsEscapeMenuExpected)
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}

	return true;
}

void UPlacementEscapeTestSubsystem::TickWaitingForStart()
{
	using namespace PlacementEscapeTestPrivate;
	if (M_StageStartRealSeconds <= 0.0)
	{
		M_StageStartRealSeconds = GetRealSeconds();
		StartLogCounter();
	}

	if (GetRealSeconds() - M_StageStartRealSeconds > StartTimeoutRealSeconds)
	{
		Check(false, TEXT("game_started"), TEXT("no running game with a player controller in time"));
		Finish();
		return;
	}

	const UWorld* World = GetWorld();
	const ACPPController* Controller = GetController();
	if (not IsValid(World) || not IsValid(Controller) || World->GetTimeSeconds() < StartDelayGameSeconds)
	{
		return;
	}

	const bool bHasSpawner = IsValid(FRTS_Statics::GetAsyncSpawner(this));
	const bool bHasAnchor = FindAnchor(M_Anchor);
	Check(bHasSpawner && bHasAnchor, TEXT("spawner_and_test_ground_found"),
	      FString::Printf(TEXT("spawner=%d anchor=%s"), bHasSpawner ? 1 : 0, *M_Anchor.ToCompactString()));
	if (not bHasSpawner || not bHasAnchor)
	{
		Finish();
		return;
	}

	RequestSpawns();
}

bool UPlacementEscapeTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace PlacementEscapeTestPrivate;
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

void UPlacementEscapeTestSubsystem::RequestSpawns()
{
	using namespace PlacementEscapeTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	TWeakObjectPtr<UPlacementEscapeTestSubsystem> WeakThis(this);
	const auto OnUnitSpawned = [WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnId)
	{
		UPlacementEscapeTestSubsystem* Test = WeakThis.Get();
		if (Test == nullptr || not IsValid(SpawnedActor))
		{
			return;
		}
		PlacementEscapeTestPrivate::MakeInvulnerable(SpawnedActor);
		if (SpawnId == HeadquartersSpawnId)
		{
			Test->M_Headquarters = Cast<ANomadicVehicle>(SpawnedActor);
			return;
		}
		if (SpawnId == TruckSpawnId)
		{
			Test->M_Truck = Cast<ANomadicVehicle>(SpawnedActor);
			return;
		}
		const int32 SquadIndex = SpawnId - FirstSquadSpawnId;
		if (Test->M_FieldSquadCandidates.IsValidIndex(SquadIndex))
		{
			Test->M_FieldSquadCandidates[SquadIndex] = Cast<ASquadController>(SpawnedActor);
		}
	};
	FVector TruckSpot = M_Anchor + TruckOffset;
	(void)GlobalAbilityHelpers::TryFindGroundLocation(this, M_Anchor + TruckOffset, TruckSpot);
	const bool bHeadquartersRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq)), M_Anchor,
		this, HeadquartersSpawnId, OnUnitSpawned, FRotator(0.f, HeadquartersDeployYaw, 0.f));
	const bool bTruckRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMedTankFactory)),
		TruckSpot, this, TruckSpawnId, OnUnitSpawned, FRotator::ZeroRotator, HumanPlayer);
	Check(bHeadquartersRequested && bTruckRequested, TEXT("truck_spawns_requested"));
	for (const ESquadSubtype SquadSubtype : FieldSquadSubtypes)
	{
		const FTrainingOption SquadOption(EAllUnitType::UNType_Squad, static_cast<uint8>(SquadSubtype));
		if (not Spawner->GetHasClassForTrainingOption(SquadOption))
		{
			continue;
		}
		// The slot is taken before the request: an empty slot is a squad that still loads.
		const int32 SquadIndex = M_FieldSquadCandidates.AddDefaulted();
		FVector SquadSpot = M_Anchor + SquadFieldOffset + SquadSpacing * static_cast<float>(SquadIndex);
		(void)GlobalAbilityHelpers::TryFindGroundLocation(this, SquadSpot, SquadSpot);
		(void)Spawner->AsyncSpawnOptionAtLocation(SquadOption, SquadSpot, this, FirstSquadSpawnId + SquadIndex,
		                                          OnUnitSpawned, FRotator::ZeroRotator, HumanPlayer);
	}

	EnterStage(EPlacementEscapeTestStage::WaitingForBase);
}

void UPlacementEscapeTestSubsystem::TickWaitingForBase()
{
	using namespace PlacementEscapeTestPrivate;
	const bool bHeadquartersBuilt = TickDeployAndGetIsBuilding(M_Headquarters.Get());
	const bool bHasTruck = M_Truck.IsValid();
	const double StageSeconds = GetRealSeconds() - M_StageStartRealSeconds;
	const bool bTimedOut = StageSeconds > BaseTimeoutRealSeconds;
	if (not (bHeadquartersBuilt && bHasTruck) && not bTimedOut)
	{
		return;
	}

	if (not bTimedOut && GetRealSeconds() - M_DeployOrderedRealSeconds < DeployFastForwardRealSeconds + UnitSettleRealSeconds)
	{
		return;
	}

	// A missing building or truck fails here and again in the setup of the cases that need it; the others still run.
	Check(bHeadquartersBuilt, TEXT("headquarters_unpacked"));
	Check(bHasTruck, TEXT("truck_spawned"));
	M_Case = EPlacementEscapeTestCase::BxpRightClick;
	M_Step = 1;
	M_CaseStartRealSeconds = GetRealSeconds();
	M_StepStartRealSeconds = M_CaseStartRealSeconds;
	EnterStage(EPlacementEscapeTestStage::RunningCases);
}

bool UPlacementEscapeTestSubsystem::TickDeployAndGetIsBuilding(ANomadicVehicle* Truck)
{
	if (not IsValid(Truck))
	{
		return false;
	}

	if (Truck->GetNomadicStatus() == ENomadStatus::Building)
	{
		return true;
	}

	if (not bM_HeadquartersDeployOrdered)
	{
		if (Truck->GetNomadicStatus() != ENomadStatus::Truck)
		{
			return false;
		}
		// The convert order of the command card, on the truck's own spot.
		const ECommandQueueError Error = Truck->CreateBuildingAtLocation(
			Truck->GetActorLocation(), FRotator(0.f, PlacementEscapeTestPrivate::HeadquartersDeployYaw, 0.f), true);
		bM_HeadquartersDeployOrdered = Error == ECommandQueueError::NoError;
		M_DeployOrderedRealSeconds = GetRealSeconds();
		return false;
	}

	if (GetRealSeconds() - M_DeployOrderedRealSeconds < PlacementEscapeTestPrivate::DeployFastForwardRealSeconds)
	{
		return false;
	}

	// Skips the truck rotation, the truck montage and the deploy animation, which wait on rendering headless.
	return Truck->ShippingTest_ForceFinishConversionToBuilding();
}

void UPlacementEscapeTestSubsystem::TickRunningCases()
{
	if (M_Case == EPlacementEscapeTestCase::Done)
	{
		Finish();
		return;
	}

	if (GetRealSeconds() - M_CaseStartRealSeconds > PlacementEscapeTestPrivate::CaseTimeoutRealSeconds)
	{
		Check(false, GetCaseName() + TEXT("_timeout"), FString::Printf(TEXT("step=%d"), M_Step));
		CleanUpAfterTimeout();
		FinishCase();
		return;
	}

	switch (M_Case)
	{
	case EPlacementEscapeTestCase::BxpRightClick:
	case EPlacementEscapeTestCase::BxpEscape:
		TickCase_Bxp();
		return;
	case EPlacementEscapeTestCase::BxpEscapeWhileLoading:
		TickCase_BxpEscapeWhileLoading();
		return;
	case EPlacementEscapeTestCase::NomadicRightClick:
	case EPlacementEscapeTestCase::NomadicEscape:
		TickCase_Nomadic();
		return;
	case EPlacementEscapeTestCase::FieldConstructionRightClick:
	case EPlacementEscapeTestCase::FieldConstructionEscape:
		TickCase_FieldConstruction();
		return;
	case EPlacementEscapeTestCase::AbilityAimRightClick:
	case EPlacementEscapeTestCase::AbilityAimEscape:
		TickCase_AbilityAim();
		return;
	case EPlacementEscapeTestCase::IdleEscape:
		TickCase_IdleEscape();
		return;
	default:
		return;
	}
}

void UPlacementEscapeTestSubsystem::CleanUpAfterTimeout()
{
	bM_IsEscapeMenuExpected = false;
	AbilityAim_CleanUp();
	if (not GetIsPreviewOff())
	{
		(void)RightClick();
	}

	Bxp_RemoveLeftover();
}

// ---------------------------------------------------------------------------------------------------------------
// Player input
// ---------------------------------------------------------------------------------------------------------------

bool UPlacementEscapeTestSubsystem::CallControllerFunction(const TCHAR* FunctionName) const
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

bool UPlacementEscapeTestSubsystem::RightClick() const
{
	using namespace PlacementEscapeTestPrivate;
	// The press and the release of the button, as the input actions fire them.
	return CallControllerFunction(SecondaryClickStartFunction) && CallControllerFunction(SecondaryClickFunction);
}

bool UPlacementEscapeTestSubsystem::GetCanPressEscape() const
{
	return GFrameCounter >= M_LastEscapeFrame + PlacementEscapeTestPrivate::EscapeFramesApart;
}

bool UPlacementEscapeTestSubsystem::PressEscape()
{
	M_LastEscapeFrame = GFrameCounter;
	return CallControllerFunction(PlacementEscapeTestPrivate::EscapeFunction);
}

bool UPlacementEscapeTestSubsystem::CancelPlacementOfCase()
{
	return GetIsEscapeCase() ? PressEscape() : RightClick();
}

void UPlacementEscapeTestSubsystem::SelectUnit(AActor* Unit) const
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return;
	}

	// What the UI's unit buttons do: the selection becomes this unit, as after a click on it in the world.
	Controller->SelectSingleUnitFromUI(Unit);
}

// ---------------------------------------------------------------------------------------------------------------
// State the checks read
// ---------------------------------------------------------------------------------------------------------------

bool UPlacementEscapeTestSubsystem::ReadPreviewMode(EPlayerBuildingPreviewMode& OutMode) const
{
	const ACPPController* Controller = GetController();
	const FProperty* ModeProperty = IsValid(Controller)
		                                ? FindFProperty<FProperty>(
			                                Controller->GetClass(),
			                                FName(PlacementEscapeTestPrivate::PreviewModeProperty))
		                                : nullptr;
	if (ModeProperty == nullptr || ModeProperty->GetSize() != static_cast<int32>(sizeof(EPlayerBuildingPreviewMode)))
	{
		return false;
	}

	OutMode = *ModeProperty->ContainerPtrToValuePtr<EPlayerBuildingPreviewMode>(Controller);
	return true;
}

bool UPlacementEscapeTestSubsystem::GetIsPreviewOff() const
{
	EPlayerBuildingPreviewMode Mode = EPlayerBuildingPreviewMode::BuildingPreviewModeOFF;
	return ReadPreviewMode(Mode) && Mode == EPlayerBuildingPreviewMode::BuildingPreviewModeOFF;
}

void UPlacementEscapeTestSubsystem::RecordOrCompareEndState(const FString& EndState, FString& InOutReferenceEndState)
{
	if (not GetIsEscapeCase())
	{
		InOutReferenceEndState = EndState;
		LogNote(GetCaseName() + TEXT("_end_state ") + EndState);
		return;
	}

	Check(not InOutReferenceEndState.IsEmpty() && EndState == InOutReferenceEndState,
	      GetCaseName() + TEXT("_end_state_equals_right_click"),
	      FString::Printf(TEXT("escape=[%s] right_click=[%s]"), *EndState, *InOutReferenceEndState));
}

void UPlacementEscapeTestSubsystem::CheckEscapeOpenedNoMenu()
{
	const ACPPController* Controller = GetController();
	// Escape with nothing to cancel opens the escape menu, which pauses the game.
	const bool bMenuOpened = IsValid(Controller) && Controller->GetIsGameOnPause();
	Check(not bMenuOpened, GetCaseName() + TEXT("_opens_no_escape_menu"));
}

// ---------------------------------------------------------------------------------------------------------------
// bxp_right_click, bxp_escape: the expansion spawned for placement is destroyed, its slot on the owner is free
// again and the controller holds no request when the next placement starts
// ---------------------------------------------------------------------------------------------------------------

void UPlacementEscapeTestSubsystem::TickCase_Bxp()
{
	using namespace PlacementEscapeTestPrivate;
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not IsValid(Headquarters) || Headquarters->GetNomadicStatus() != ENomadStatus::Building)
	{
		FailCaseSetup(TEXT("the headquarters is no deployed building"));
		return;
	}

	if (M_Step == 1)
	{
		SelectUnit(Headquarters);
		if (not Bxp_StartPlacement())
		{
			FailCaseSetup(TEXT("no expansion placement could start on the headquarters"));
			return;
		}
		AdvanceStep();
		return;
	}

	if (M_Step == 2)
	{
		Bxp_WaitUntilSpawned();
		return;
	}

	if (M_Step == 5)
	{
		Bxp_CleanUp();
		return;
	}

	if (GetStepRealSeconds() < StepSettleRealSeconds || not GetCanPressEscape())
	{
		return;
	}

	if (M_Step == 3)
	{
		Bxp_CancelAndCheck();
		return;
	}

	Bxp_StartSecondPlacementAndCheck();
}

bool UPlacementEscapeTestSubsystem::Bxp_StartPlacement()
{
	using namespace PlacementEscapeTestPrivate;
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not IsValid(Headquarters) || not GetIsPreviewOff() || GetHasBxpLookingForPlacement())
	{
		// An earlier case left a placement open.
		Bxp_RemoveLeftover();
		return false;
	}

	const TArray<FBxpOptionData> Options = Headquarters->GetUnlockedBuildingExpansionTypes();
	// Socket and origin expansions first: the pack-up and redeploy test places those on this HQ.
	const FBxpOptionData* Option = Options.FindByPredicate([](const FBxpOptionData& Candidate)
	{
		const EBxpConstructionType ConstructionType = Candidate.BxpConstructionRules.ConstructionType;
		return not PlacementEscapeTestPrivate::GetIsSkippedBxpType(Candidate.ExpansionType)
			&& (ConstructionType == EBxpConstructionType::Socket
				|| ConstructionType == EBxpConstructionType::AtBuildingOrigin);
	});
	if (Option == nullptr)
	{
		Option = Options.FindByPredicate([](const FBxpOptionData& Candidate)
		{
			return not PlacementEscapeTestPrivate::GetIsSkippedBxpType(Candidate.ExpansionType);
		});
	}

	// The slot the option button fills: the first free one.
	const int32 FreeSlotIndex = Headquarters->GetBuildingExpansions().IndexOfByPredicate(
		[](const FBuildingExpansionItem& Item)
		{
			return Item.Expansion == nullptr && Item.ExpansionStatus == EBuildingExpansionStatus::BXS_UnlockedButNotBuild;
		});
	if (Option == nullptr || FreeSlotIndex == INDEX_NONE)
	{
		return false;
	}

	M_BxpSlotIndex = FreeSlotIndex;
	M_BxpTypeValue = static_cast<uint8>(Option->ExpansionType);
	// What the option button does when the player clicks it.
	return UMissionMapTestLibrary::MapTest_StartBxpPlacement(Headquarters, Option->ExpansionType);
}

void UPlacementEscapeTestSubsystem::Bxp_WaitUntilSpawned()
{
	using namespace PlacementEscapeTestPrivate;
	const ACPPController* Controller = GetController();
	const ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not Controller->MapTest_GetIsBxpWaitingForPlacement())
	{
		if (GetStepRealSeconds() > BxpLoadTimeoutRealSeconds)
		{
			(void)RightClick();
			Bxp_RemoveLeftover();
			FailCaseSetup(TEXT("the expansion did not spawn for placement in time"));
		}
		return;
	}

	const TArray<FBuildingExpansionItem>& Slots = Headquarters->GetBuildingExpansions();
	const bool bHasSlot = Slots.IsValidIndex(M_BxpSlotIndex);
	M_Expansion = bHasSlot ? Slots[M_BxpSlotIndex].Expansion : nullptr;
	const EBuildingExpansionStatus Status = bHasSlot
		                                        ? Slots[M_BxpSlotIndex].ExpansionStatus
		                                        : EBuildingExpansionStatus::BXS_NotUnlocked;
	const bool bIsLookingForPlacement = M_Expansion.IsValid()
		&& Status == EBuildingExpansionStatus::BXS_LookingForPlacement;
	Check(bIsLookingForPlacement, GetCaseName() + TEXT("_placement_spawns_expansion_on_owner_slot"),
	      FString::Printf(TEXT("slot=%d expansion=%s status=%d"), M_BxpSlotIndex, *GetNameSafe(M_Expansion.Get()),
	                      static_cast<int32>(Status)));
	if (not bIsLookingForPlacement)
	{
		(void)RightClick();
		Bxp_RemoveLeftover();
		FinishCase();
		return;
	}

	AdvanceStep();
}

void UPlacementEscapeTestSubsystem::Bxp_CancelAndCheck()
{
	if (not CancelPlacementOfCase())
	{
		(void)RightClick();
		Bxp_RemoveLeftover();
		FailCaseSetup(TEXT("the controller lacks OnHitEscape, SecondaryClickStart or SecondaryClick"));
		return;
	}

	const bool bIsPreviewOff = GetIsPreviewOff();
	const bool bIsExpansionGone = not M_Expansion.IsValid();
	FString SlotDetails;
	const bool bIsSlotFree = GetIsBxpSlotFree(SlotDetails);
	const bool bIsNoneLookingForPlacement = not GetHasBxpLookingForPlacement();
	Check(bIsPreviewOff, GetCaseName() + TEXT("_ends_the_preview"));
	if (GetIsEscapeCase())
	{
		CheckEscapeOpenedNoMenu();
	}

	Check(bIsExpansionGone, GetCaseName() + TEXT("_destroys_the_spawned_expansion"),
	      FString::Printf(TEXT("expansion=%s"), *GetNameSafe(M_Expansion.Get())));
	Check(bIsSlotFree && bIsNoneLookingForPlacement, GetCaseName() + TEXT("_frees_the_owner_slot"),
	      SlotDetails + FString::Printf(TEXT(" none_looking_for_placement=%d"), bIsNoneLookingForPlacement ? 1 : 0));
	M_CaseEndState = FString::Printf(
		TEXT("preview_off=%d expansion_gone=%d slot_free=%d none_looking_for_placement=%d"), bIsPreviewOff ? 1 : 0,
		bIsExpansionGone ? 1 : 0, bIsSlotFree ? 1 : 0, bIsNoneLookingForPlacement ? 1 : 0);
	AdvanceStep();
}

void UPlacementEscapeTestSubsystem::Bxp_StartSecondPlacementAndCheck()
{
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	const int32 ErrorsBefore = GetRequestInProgressErrorCount();
	// A request the cancel left open is ended here by the controller, which reports it as an error.
	bM_DidSecondBxpPlacementStart = UMissionMapTestLibrary::MapTest_StartBxpPlacement(
		Headquarters, static_cast<EBuildingExpansionType>(M_BxpTypeValue));
	const int32 NewErrors = GetRequestInProgressErrorCount() - ErrorsBefore;
	Check(bM_DidSecondBxpPlacementStart && NewErrors == 0,
	      GetCaseName() + TEXT("_leaves_no_request_open_for_the_next_placement"),
	      FString::Printf(TEXT("second_placement_started=%d open_request_errors=%d"),
	                      bM_DidSecondBxpPlacementStart ? 1 : 0, NewErrors));
	M_CaseEndState += FString::Printf(TEXT(" open_request_errors=%d"), NewErrors);
	RecordOrCompareEndState(M_CaseEndState, M_BxpReferenceEndState);
	AdvanceStep();
}

void UPlacementEscapeTestSubsystem::Bxp_CleanUp()
{
	const ACPPController* Controller = GetController();
	const bool bIsWaitingForLoad = bM_DidSecondBxpPlacementStart
		&& not Controller->MapTest_GetIsBxpWaitingForPlacement()
		&& GetStepRealSeconds() < PlacementEscapeTestPrivate::BxpLoadTimeoutRealSeconds;
	if (bIsWaitingForLoad)
	{
		return;
	}

	// The right click is the reference cancel: it ends the second placement whatever the first cancel was.
	if (not GetIsPreviewOff())
	{
		(void)RightClick();
	}

	Bxp_RemoveLeftover();
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// bxp_escape_while_loading: Escape right after the option click, while the expansion still loads, also stops the
// load, so no expansion appears on the owner afterwards
// ---------------------------------------------------------------------------------------------------------------

void UPlacementEscapeTestSubsystem::TickCase_BxpEscapeWhileLoading()
{
	using namespace PlacementEscapeTestPrivate;
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	const ACPPController* Controller = GetController();
	if (not IsValid(Headquarters) || Headquarters->GetNomadicStatus() != ENomadStatus::Building)
	{
		FailCaseSetup(TEXT("the headquarters is no deployed building"));
		return;
	}

	if (M_Step == 1)
	{
		if (GetStepRealSeconds() < StepSettleRealSeconds || not GetCanPressEscape())
		{
			return;
		}
		SelectUnit(Headquarters);
		if (not Bxp_StartPlacement())
		{
			FailCaseSetup(TEXT("no expansion placement could start on the headquarters"));
			return;
		}
		bM_WasBxpSpawnedAtEscape = Controller->MapTest_GetIsBxpWaitingForPlacement();
		if (not PressEscape())
		{
			(void)RightClick();
			FailCaseSetup(TEXT("the controller has no OnHitEscape function"));
			return;
		}
		Check(GetIsPreviewOff(), GetCaseName() + TEXT("_ends_the_preview"));
		CheckEscapeOpenedNoMenu();
		AdvanceStep();
		return;
	}

	if (GetStepRealSeconds() < BxpLoadSettleRealSeconds)
	{
		return;
	}

	FString SlotDetails;
	const bool bIsSlotFree = GetIsBxpSlotFree(SlotDetails);
	const bool bIsNoneLookingForPlacement = not GetHasBxpLookingForPlacement();
	Check(bIsSlotFree && bIsNoneLookingForPlacement, GetCaseName() + TEXT("_leaves_no_expansion_on_the_owner"),
	      SlotDetails + FString::Printf(TEXT(" none_looking_for_placement=%d spawned_at_escape=%d"),
	                                    bIsNoneLookingForPlacement ? 1 : 0, bM_WasBxpSpawnedAtEscape ? 1 : 0));
	Bxp_RemoveLeftover();
	FinishCase();
}

bool UPlacementEscapeTestSubsystem::GetIsBxpSlotFree(FString& OutDetails) const
{
	const ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not IsValid(Headquarters) || not Headquarters->GetBuildingExpansions().IsValidIndex(M_BxpSlotIndex))
	{
		OutDetails = FString::Printf(TEXT("slot=%d unreadable"), M_BxpSlotIndex);
		return false;
	}

	const FBuildingExpansionItem& Item = Headquarters->GetBuildingExpansions()[M_BxpSlotIndex];
	OutDetails = FString::Printf(TEXT("slot=%d slot_expansion=%s status=%d"), M_BxpSlotIndex,
	                             Item.Expansion != nullptr ? TEXT("set") : TEXT("none"),
	                             static_cast<int32>(Item.ExpansionStatus));
	return Item.Expansion == nullptr && Item.ExpansionStatus == EBuildingExpansionStatus::BXS_UnlockedButNotBuild;
}

bool UPlacementEscapeTestSubsystem::GetHasBxpLookingForPlacement() const
{
	const ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not IsValid(Headquarters))
	{
		return false;
	}

	bool bIsLookingToUnpack = false;
	return Headquarters->GetTypeOfBxpLookingForPlacement(bIsLookingToUnpack) != EBuildingExpansionType::BXT_Invalid;
}

void UPlacementEscapeTestSubsystem::Bxp_RemoveLeftover() const
{
	ACPPController* Controller = GetController();
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not IsValid(Controller) || not IsValid(Headquarters) || not GetHasBxpLookingForPlacement())
	{
		return;
	}

	TScriptInterface<IBuildingExpansionOwner> Owner;
	Owner.SetObject(Headquarters);
	Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Headquarters));
	// The cancel button of the expansion's slot.
	Controller->OnClickedCancelBxpPlacement(Owner, false, static_cast<EBuildingExpansionType>(M_BxpTypeValue));
}

// ---------------------------------------------------------------------------------------------------------------
// nomadic_right_click, nomadic_escape: the controller forgets the truck it picked for building and the building
// panel shows the construct button again
// ---------------------------------------------------------------------------------------------------------------

void UPlacementEscapeTestSubsystem::TickCase_Nomadic()
{
	using namespace PlacementEscapeTestPrivate;
	ANomadicVehicle* Truck = M_Truck.Get();
	if (not IsValid(Truck) || Truck->GetNomadicStatus() != ENomadStatus::Truck)
	{
		FailCaseSetup(TEXT("the second truck is gone or no packed truck"));
		return;
	}

	if (M_Step == 1)
	{
		if (not GetIsPreviewOff())
		{
			(void)RightClick();
			FailCaseSetup(TEXT("an earlier case left a placement open"));
			return;
		}
		SelectUnit(Truck);
		AdvanceStep();
		return;
	}

	if (GetStepRealSeconds() < StepSettleRealSeconds || not GetCanPressEscape())
	{
		return;
	}

	if (M_Step == 2)
	{
		Nomadic_PressCreateBuilding();
		return;
	}

	Nomadic_CancelAndCheck();
}

void UPlacementEscapeTestSubsystem::Nomadic_PressCreateBuilding()
{
	using namespace PlacementEscapeTestPrivate;
	M_ConstructButtonIndex = ReadBuildingPanelButtonIndex();
	if (M_ConstructButtonIndex == INDEX_NONE || not CallBuildingPanelFunction(CreateBuildingClickFunction))
	{
		FailCaseSetup(TEXT("the building panel's button switcher or OnClickedCreateBuildingButton() is missing"));
		return;
	}

	EPlayerBuildingPreviewMode Mode = EPlayerBuildingPreviewMode::BuildingPreviewModeOFF;
	(void)ReadPreviewMode(Mode);
	const UObject* TruckSelectedForBuilding = nullptr;
	const bool bCouldReadTruck = ReadTruckSelectedForBuilding(TruckSelectedForBuilding);
	const int32 ButtonIndex = ReadBuildingPanelButtonIndex();
	const bool bIsPlacementActive = Mode == EPlayerBuildingPreviewMode::NomadicPreviewMode;
	const bool bIsTruckRemembered = bCouldReadTruck && TruckSelectedForBuilding == M_Truck.Get();
	const bool bIsCancelButtonShown = ButtonIndex != M_ConstructButtonIndex;
	Check(bIsPlacementActive && bIsTruckRemembered && bIsCancelButtonShown,
	      GetCaseName() + TEXT("_create_building_button_starts_the_placement"),
	      FString::Printf(TEXT("nomadic_placement_active=%d truck_remembered=%d button_index=%d construct_index=%d"),
	                      bIsPlacementActive ? 1 : 0, bIsTruckRemembered ? 1 : 0, ButtonIndex, M_ConstructButtonIndex));
	if (not (bIsPlacementActive && bIsTruckRemembered && bIsCancelButtonShown))
	{
		if (not GetIsPreviewOff())
		{
			(void)RightClick();
		}
		FinishCase();
		return;
	}

	AdvanceStep();
}

void UPlacementEscapeTestSubsystem::Nomadic_CancelAndCheck()
{
	using namespace PlacementEscapeTestPrivate;
	if (not CancelPlacementOfCase())
	{
		(void)RightClick();
		FailCaseSetup(TEXT("the controller lacks OnHitEscape, SecondaryClickStart or SecondaryClick"));
		return;
	}

	const bool bIsPreviewOff = GetIsPreviewOff();
	const UObject* TruckSelectedForBuilding = nullptr;
	const bool bCouldReadTruck = ReadTruckSelectedForBuilding(TruckSelectedForBuilding);
	const bool bIsTruckForgotten = bCouldReadTruck && TruckSelectedForBuilding == nullptr;
	const int32 ButtonIndex = ReadBuildingPanelButtonIndex();
	const bool bIsConstructButtonShown = ButtonIndex == M_ConstructButtonIndex;
	const bool bIsStillTruck = M_Truck.IsValid() && M_Truck->GetNomadicStatus() == ENomadStatus::Truck;
	Check(bIsPreviewOff, GetCaseName() + TEXT("_ends_the_preview"));
	if (GetIsEscapeCase())
	{
		CheckEscapeOpenedNoMenu();
	}

	Check(bIsTruckForgotten, GetCaseName() + TEXT("_forgets_the_truck_picked_for_building"),
	      FString::Printf(TEXT("readable=%d remembered=%s"), bCouldReadTruck ? 1 : 0,
	                      TruckSelectedForBuilding != nullptr ? TEXT("set") : TEXT("none")));
	Check(bIsConstructButtonShown, GetCaseName() + TEXT("_shows_the_construct_button_again"),
	      FString::Printf(TEXT("button_index=%d construct_index=%d"), ButtonIndex, M_ConstructButtonIndex));
	const FString EndState = FString::Printf(
		TEXT("preview_off=%d truck_forgotten=%d construct_button_shown=%d still_truck=%d"), bIsPreviewOff ? 1 : 0,
		bIsTruckForgotten ? 1 : 0, bIsConstructButtonShown ? 1 : 0, bIsStillTruck ? 1 : 0);
	RecordOrCompareEndState(EndState, M_NomadicReferenceEndState);
	if (not bIsConstructButtonShown)
	{
		// The cancel button is still up; its click puts the construct button back for the next case.
		(void)CallBuildingPanelFunction(CancelBuildingClickFunction);
	}

	FinishCase();
}

UW_BuildingUI_ItemPanel* UPlacementEscapeTestSubsystem::GetBuildingPanel() const
{
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Widgets, UW_BuildingUI_ItemPanel::StaticClass(), false);
	for (UUserWidget* Widget : Widgets)
	{
		if (IsValid(Widget))
		{
			return Cast<UW_BuildingUI_ItemPanel>(Widget);
		}
	}

	return nullptr;
}

bool UPlacementEscapeTestSubsystem::CallBuildingPanelFunction(const TCHAR* FunctionName) const
{
	UW_BuildingUI_ItemPanel* Panel = GetBuildingPanel();
	// What the panel's button calls when the player clicks it.
	UFunction* ClickFunction = IsValid(Panel) ? Panel->FindFunction(FName(FunctionName)) : nullptr;
	if (ClickFunction == nullptr || ClickFunction->ParmsSize != 0)
	{
		return false;
	}

	Panel->ProcessEvent(ClickFunction, nullptr);
	return true;
}

int32 UPlacementEscapeTestSubsystem::ReadBuildingPanelButtonIndex() const
{
	const UW_BuildingUI_ItemPanel* Panel = GetBuildingPanel();
	const FObjectProperty* SwitcherProperty = FindFProperty<FObjectProperty>(
		UW_BuildingUI_ItemPanel::StaticClass(), FName(PlacementEscapeTestPrivate::BuildingButtonSwitcherProperty));
	if (not IsValid(Panel) || SwitcherProperty == nullptr)
	{
		return INDEX_NONE;
	}

	const UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(SwitcherProperty->GetObjectPropertyValue_InContainer(Panel));
	return IsValid(Switcher) ? Switcher->GetActiveWidgetIndex() : INDEX_NONE;
}

bool UPlacementEscapeTestSubsystem::ReadTruckSelectedForBuilding(const UObject*& OutTruck) const
{
	const ACPPController* Controller = GetController();
	const FObjectProperty* TruckProperty = FindFProperty<FObjectProperty>(
		ACPPController::StaticClass(), FName(PlacementEscapeTestPrivate::TruckSelectedForBuildingProperty));
	if (not IsValid(Controller) || TruckProperty == nullptr)
	{
		return false;
	}

	OutTruck = TruckProperty->GetObjectPropertyValue_InContainer(Controller);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// field_construction_right_click, field_construction_escape: the controller drops the squad it picked to build
// ---------------------------------------------------------------------------------------------------------------

void UPlacementEscapeTestSubsystem::TickCase_FieldConstruction()
{
	using namespace PlacementEscapeTestPrivate;
	if (M_Step == 1)
	{
		const bool bIsSearchDone = bM_IsFieldSquadSearchDone || FieldConstruction_TryPickSquad()
			|| GetStepRealSeconds() > SquadLoadTimeoutRealSeconds;
		if (not bIsSearchDone)
		{
			return;
		}
		bM_IsFieldSquadSearchDone = true;
		const TArray<ASquadUnit*> Soldiers = PlacementEscapeTestPrivate::GetLoadedSoldiers(M_FieldSquad.Get());
		if (Soldiers.IsEmpty())
		{
			LogNote(GetCaseName() + TEXT("_skipped no spawned squad has a field construction on its command card"));
			FinishCase();
			return;
		}
		if (not GetIsPreviewOff())
		{
			(void)RightClick();
			FailCaseSetup(TEXT("an earlier case left a placement open"));
			return;
		}
		// The UI's unit buttons select a squad through one of its soldiers, like a click on that soldier.
		SelectUnit(Soldiers[0]);
		AdvanceStep();
		return;
	}

	if (GetStepRealSeconds() < StepSettleRealSeconds || not GetCanPressEscape())
	{
		return;
	}

	if (M_Step == 2)
	{
		FieldConstruction_PressButton();
		return;
	}

	FieldConstruction_CancelAndCheck();
}

bool UPlacementEscapeTestSubsystem::FieldConstruction_TryPickSquad()
{
	if (M_FieldSquad.IsValid())
	{
		return true;
	}

	bool bIsAnySquadLoading = false;
	for (const TWeakObjectPtr<ASquadController>& Candidate : M_FieldSquadCandidates)
	{
		ASquadController* Squad = Candidate.Get();
		if (PlacementEscapeTestPrivate::GetLoadedSoldiers(Squad).IsEmpty())
		{
			bIsAnySquadLoading = true;
			continue;
		}
		// The action buttons show the command card in this order, so the index is the button's.
		const TArray<FUnitAbilityEntry> Entries = Squad->GetUnitAbilityEntries();
		const int32 ButtonIndex = Entries.IndexOfByPredicate([](const FUnitAbilityEntry& Entry)
		{
			return Entry.AbilityId == EAbilityID::IdFieldConstruction;
		});
		if (ButtonIndex == INDEX_NONE)
		{
			continue;
		}
		for (const ASquadUnit* Soldier : PlacementEscapeTestPrivate::GetLoadedSoldiers(Squad))
		{
			PlacementEscapeTestPrivate::MakeInvulnerable(Soldier);
		}

		M_FieldSquad = Squad;
		M_FieldAbilityIndex = ButtonIndex;
		return true;
	}

	return not bIsAnySquadLoading;
}

void UPlacementEscapeTestSubsystem::FieldConstruction_PressButton()
{
	ACPPController* Controller = GetController();
	// What a click on the action button does.
	Controller->ActivateActionButton(M_FieldAbilityIndex);
	EPlayerBuildingPreviewMode Mode = EPlayerBuildingPreviewMode::BuildingPreviewModeOFF;
	(void)ReadPreviewMode(Mode);
	bool bIsCandidateSet = false;
	FString CandidateDetails;
	const bool bCouldReadCandidate = ReadIsFieldConstructionCandidateSet(bIsCandidateSet, CandidateDetails);
	const bool bIsPlacementActive = Mode == EPlayerBuildingPreviewMode::FieldConstructionPreviewMode;
	const bool bDidStart = bIsPlacementActive && bCouldReadCandidate && bIsCandidateSet;
	Check(bDidStart, GetCaseName() + TEXT("_button_starts_the_placement"),
	      FString::Printf(TEXT("squad=%s button=%d field_construction_placement_active=%d %s"),
	                      *GetNameSafe(M_FieldSquad.Get()), M_FieldAbilityIndex, bIsPlacementActive ? 1 : 0,
	                      *CandidateDetails));
	if (not bDidStart)
	{
		if (not GetIsPreviewOff())
		{
			(void)RightClick();
		}
		FinishCase();
		return;
	}

	AdvanceStep();
}

void UPlacementEscapeTestSubsystem::FieldConstruction_CancelAndCheck()
{
	if (not CancelPlacementOfCase())
	{
		(void)RightClick();
		FailCaseSetup(TEXT("the controller lacks OnHitEscape, SecondaryClickStart or SecondaryClick"));
		return;
	}

	const bool bIsPreviewOff = GetIsPreviewOff();
	bool bIsCandidateSet = true;
	FString CandidateDetails;
	const bool bCouldReadCandidate = ReadIsFieldConstructionCandidateSet(bIsCandidateSet, CandidateDetails);
	const bool bIsCandidateReset = bCouldReadCandidate && not bIsCandidateSet;
	Check(bIsPreviewOff, GetCaseName() + TEXT("_ends_the_preview"));
	if (GetIsEscapeCase())
	{
		CheckEscapeOpenedNoMenu();
	}

	Check(bIsCandidateReset, GetCaseName() + TEXT("_resets_the_construction_candidate"), CandidateDetails);
	const FString EndState = FString::Printf(TEXT("preview_off=%d candidate_reset=%d"), bIsPreviewOff ? 1 : 0,
	                                         bIsCandidateReset ? 1 : 0);
	RecordOrCompareEndState(EndState, M_FieldConstructionReferenceEndState);
	FinishCase();
}

bool UPlacementEscapeTestSubsystem::ReadIsFieldConstructionCandidateSet(bool& bOutIsSet, FString& OutDetails) const
{
	const ACPPController* Controller = GetController();
	const FStructProperty* CandidateProperty = FindFProperty<FStructProperty>(
		ACPPController::StaticClass(), FName(PlacementEscapeTestPrivate::FieldConstructionCandidateProperty));
	if (not IsValid(Controller) || CandidateProperty == nullptr
		|| CandidateProperty->Struct != FFieldConstructionCandidate::StaticStruct())
	{
		OutDetails = TEXT("candidate unreadable");
		return false;
	}

	const FFieldConstructionCandidate* Candidate =
		CandidateProperty->ContainerPtrToValuePtr<FFieldConstructionCandidate>(Controller);
	const bool bHasActor = Candidate->FieldConstructionActor.IsValid();
	const bool bHasComponent = Candidate->FieldConstructionAbilityComponent.IsValid();
	const int32 ExcludedCount = Candidate->ExcludedCandidateActors.Num();
	OutDetails = FString::Printf(TEXT("candidate_actor=%d candidate_component=%d excluded=%d"), bHasActor ? 1 : 0,
	                             bHasComponent ? 1 : 0, ExcludedCount);
	bOutIsSet = bHasActor || bHasComponent || ExcludedCount > 0;
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// idle_escape: with no placement active Escape opens the escape menu, which pauses the game, and a second Escape
// closes it
// ---------------------------------------------------------------------------------------------------------------

void UPlacementEscapeTestSubsystem::TickCase_IdleEscape()
{
	using namespace PlacementEscapeTestPrivate;
	const ACPPController* Controller = GetController();
	if (GetStepRealSeconds() < StepSettleRealSeconds || not GetCanPressEscape())
	{
		return;
	}

	if (M_Step == 1)
	{
		if (not GetIsPreviewOff() || Controller->GetIsGameOnPause())
		{
			FailCaseSetup(TEXT("a placement is still active or the game is paused"));
			return;
		}
		// The menu pauses the game; the test leaves that pause alone until the second Escape.
		bM_IsEscapeMenuExpected = true;
		if (not PressEscape())
		{
			bM_IsEscapeMenuExpected = false;
			FailCaseSetup(TEXT("the controller has no OnHitEscape function"));
			return;
		}
		Check(Controller->GetIsGameOnPause(), GetCaseName() + TEXT("_opens_the_escape_menu"));
		AdvanceStep();
		return;
	}

	(void)PressEscape();
	Check(not Controller->GetIsGameOnPause(), GetCaseName() + TEXT("_second_press_closes_the_menu"));
	bM_IsEscapeMenuExpected = false;
	FinishCase();
}

#else

bool UPlacementEscapeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UPlacementEscapeTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UPlacementEscapeTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UPlacementEscapeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlacementEscapeTestSubsystem, STATGROUP_Tickables);
}

#endif

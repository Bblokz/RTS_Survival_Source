// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldDefenseTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Algo/Find.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "FieldDefenseFootprintTestSubsystem.h"
#include "RTS_Survival/Player/ConstructionPreview/PreviewToGridHelpers/MeshFootprintMask.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpConstructionRulesHelpers.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/W_PlacementPanel.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/W_TrainingItem.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Slate/SceneViewport.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "RenderingThread.h"
#include "Serialization/BufferArchive.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFieldDefenseTest, Log, All);

namespace FieldDefenseTestPrivate
{
	constexpr float StartDelaySeconds = 3.f;
	// After the start delay the HQ is looked for this much longer before the test gives up on it.
	constexpr float HQWaitSeconds = 30.f;
	constexpr float ExpandTimeoutSeconds = 400.f;
	constexpr float ConversionFastForwardSeconds = 30.f;
	constexpr float UnitTrainingTimeoutSeconds = 400.f;
	constexpr float ConstructionTimeoutSeconds = 200.f;
	constexpr float DeathCheckDelaySeconds = 3.f;
	// How long the pit builds before its bar is compared with the queue item and the queue is paused.
	constexpr float BuildBeforePauseSeconds = 4.f;
	constexpr float PauseSeconds = 3.f;
	// The queue ticks once a second; the pit's bar is synced on every tick.
	constexpr float BarToQueueTolerance = 1.25f;
	constexpr float PausedProgressTolerance = 0.05f;
	constexpr float SpotMatchDistance = 60.f;
	constexpr float InclineTolerance = 0.5f;
	constexpr float SteepSlabDegrees = 10.f;
	constexpr float GentleSlabDegrees = 2.f;
	constexpr float SlabSize = 3000.f;
	constexpr float SlabLift = 300.f;
	constexpr float SpotSearchMinRadius = 1600.f;
	constexpr float SpotSearchMaxRadius = 4200.f;
	constexpr float SpotSearchRadiusStep = 400.f;
	constexpr float SpotSearchAngleStep = 20.f;
	constexpr float GroundTraceHalfHeight = 5000.f;
	constexpr int32 TestResourceAmount = 1000000;
	// Pits planned ahead after the first: the most allowed at once.
	constexpr int32 PitsToPlanAhead = DeveloperSettings::GamePlay::Training::MaxPlannedFieldDefenses;

	// Building time the cancelled pit gets before it is cancelled, so it has paid for a few seconds.
	constexpr float BuildBeforeCancelSeconds = 4.f;
	constexpr float TierTwoBuildingDistance = 3500.f;
	// The HQ layout's second tab.
	constexpr int32 FieldDefenseTabIndex = 1;
	// The preview snaps to the building grid, so it may stand up to a tile from the ground under the cursor.
	constexpr float CursorToPreviewTolerance = 250.f;
	// How long the viewport click may take to reach the controller through the input stack.
	constexpr float ClickSettleSeconds = 1.f;
	// How long the preview may take to follow the cursor while the camera still glides to the spot.
	constexpr float CursorSettleSeconds = 2.f;
	// Slate moves the viewport cursor back to the machine's cursor after input unless this is off.
	const TCHAR* const SyntheticCursorMovesCVar = TEXT("Slate.EnableSyntheticCursorMoves");
	// The mouse phase's step that checks the selection and right clicks the item, after the pit is planned.
	constexpr int32 MousePhaseRightClickStep = 5;
	// Hold phase: how long a held or released item is watched, how long a stall needs to show, and how long the
	// off screen item gets to load its icon before it is rendered.
	constexpr float HoldObserveSeconds = 3.f;
	constexpr float ShortageObserveSeconds = 2.5f;
	constexpr float SnapshotSettleSeconds = 1.f;
	// A running clock may read the same value twice in a frame; anything larger going up is a visible step back.
	constexpr float ClockStepBackToleranceSeconds = 0.01f;
	// The released pit and the harvester train for several seconds, so a 30 fps run reads far more frames than this.
	constexpr int32 MinClockFramesSampled = 60;
	constexpr int32 TierTwoSpawnId = 1;
	const FTrainingOption CommunicationCenterOption(EAllUnitType::UNType_Nomadic,
	                                               static_cast<uint8>(ENomadicSubtype::Nomadic_GerCommunicationCenter));
	const FTrainingOption LeFHPitOption(EAllUnitType::UNType_BuildingExpansion,
	                                    static_cast<uint8>(EBuildingExpansionType::BTX_GerLeFH18Pit));
	const FTrainingOption SFHPitOption(EAllUnitType::UNType_BuildingExpansion,
	                                   static_cast<uint8>(EBuildingExpansionType::BTX_GerSFH18Pit));
	const FTrainingOption FieldTrenchOption(EAllUnitType::UNType_BuildingExpansion,
	                                        static_cast<uint8>(EBuildingExpansionType::BTX_GerFieldTrench));
	// The HQ layout's fourth tab.
	constexpr int32 BarriersTabIndex = 3;
	constexpr float TrenchTimeoutSeconds = 150.f;
	// The cursor moves this far along the trench path every frame while the trench follows it.
	constexpr float TrenchCursorStep = 100.f;
	// The trench path: a straight run away from the HQ, then a turn of 45 degrees.
	constexpr float TrenchStartDistanceFromHQ = 1500.f;
	constexpr float TrenchFirstLegLength = 1000.f;
	constexpr float TrenchSecondLegLength = 600.f;
	// Low enough that the first piece cannot be paid for.
	constexpr int32 TrenchShortfallRadixite = 5;
	constexpr float TrenchWaitForResourcesSeconds = 3.f;
	// Building the pit and digging two trenches.
	constexpr float AnchorTrenchTimeoutSeconds = 400.f;
	// TrenchPort_Rear of SM_GerPit_Flak, in the pit's space. The anchor tests use the Flak 37 pit since the Pak 40
	// pit was raised onto a concrete drum (2026-12-15) and lost its trench port. The Flak pit stands on a 1 m concrete
	// plinth since the same day; its port is at ground level on the plinth's rear face, where the trench enters a cut.
	const FVector AnchorPitRearSocket(-645.f, 0.f, 0.f);
	// How far a click lands from the anchor; inside the snap radius.
	constexpr float AnchorClickOffset = 200.f;
	// The end-snapped drag runs across in front of the pit and stops beside its anchor, as a player hunting for
	// the snap does; before 2026-11-30 the trench folded into a knot of corners there. Out of the anchor, then
	// sideways (towards the HQ side for the start).
	constexpr float CrossingDragStartOut = 400.f;
	constexpr float CrossingDragStartSide = 900.f;
	constexpr float CrossingDragPassOut = 250.f;
	constexpr float CrossingDragEndOut = 150.f;
	constexpr float CrossingDragEndSide = -250.f;
	// Pieces this many apart in the trench lie at least FoldBackMinimumGapCm apart, unless it folds back on itself.
	constexpr int32 FoldBackPieceGap = 4;
	constexpr float FoldBackMinimumGapCm = 150.f;
	constexpr float AnchorTolerance = 1.f;
	// Time for a capture before the scene changes.
	constexpr float AnchorCaptureSeconds = 2.f;
	// The Breakthrough bunkers are not in the build menu: placed as in a level, with their trench sockets.
	struct FTestBunkerPort
	{
		const TCHAR* SocketName;
		FVector Location;
		float Yaw;
	};
	struct FTestBunker
	{
		const TCHAR* ClassPath;
		FTestBunkerPort Ports[2];
	};
	const FTestBunker TestBunkers[] = {
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/Flak88Bunker/Ger_BXP_Flak88Bunker.Ger_BXP_Flak88Bunker_C"),
			{{TEXT("TrenchPort_Doors"), FVector(460.f, 135.f, 0.f), 0.f}, {TEXT("TrenchPort_Stairs"), FVector(535.f, -650.f, 0.f), 0.f}}
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/FlakvierlingBunker/Ger_BXP_FlakvierlingBunker.Ger_BXP_FlakvierlingBunker_C"),
			{{TEXT("TrenchPort_Passage"), FVector(260.f, -80.f, 0.f), 0.f}, {TEXT("TrenchPort_Rear"), FVector(-390.f, -150.f, 0.f), 180.f}}
		}
	};
	constexpr float BunkerSpacingTowardsHQ = 1200.f;
	constexpr float BunkerSpacingSideways = 2200.f;
	constexpr float BunkerTrenchLength = 900.f;
	constexpr float AnchorBunkerSettleSeconds = 1.f;
	// The Soviet pits are not in any player's build menu: placed as player 1's, as in a level. Sockets from
	// Docs/Units/SovPitTrenchAnchors.md; each pit has one anchor, at its crew entrance.
	struct FSovietTestPit
	{
		const TCHAR* ClassPath;
		const TCHAR* SocketName;
		FVector SocketLocation;
		float SocketYaw;
	};
	const FSovietTestPit SovietTestPits[] = {
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/Rus53KPit/Rus_BXP_53KPit.Rus_BXP_53KPit_C"),
			TEXT("TrenchPort_Rear"), FVector(-625.f, 0.f, 0.f), 180.f
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/Rus53KPit/Rus_BXP_53KSectorPit.Rus_BXP_53KSectorPit_C"),
			TEXT("TrenchPort_Rear"), FVector(-500.f, 0.f, 0.f), 180.f
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBS3Pit/Rus_BXP_BS3Pit.Rus_BXP_BS3Pit_C"),
			TEXT("TrenchPort_Rear"), FVector(-662.5f, 0.f, 0.f), 180.f
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Rus_BXP_DShKPit.Rus_BXP_DShKPit_C"),
			TEXT("TrenchPort_Rear"), FVector(-285.f, 0.f, 0.f), 180.f
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusAmpulometPit/Rus_BXP_AmpulometPit.Rus_BXP_AmpulometPit_C"),
			TEXT("TrenchPort_Rear"), FVector(-335.f, 0.f, 0.f), 180.f
		},
		{
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusMortarPit/Rus_BXP_120MortarPit.Rus_BXP_120MortarPit_C"),
			TEXT("TrenchPort_Left"), FVector(-5.f, -540.f, 0.f), -90.f
		}
	};
	// The test base stands this far from the HQ (the first distance with flat ground), out of the pits' gun range.
	const float EnemyBaseDistancesFromHQ[] = {15000.f, 12000.f, 9000.f};
	constexpr float EnemyBaseGroundCheckRadius = 5500.f;
	constexpr float EnemyBaseMaxHeightDifference = 150.f;
	// The pits' anchors stand on a ring round the base centre, facing it; the pits face out.
	constexpr float SovietAnchorRingRadius = 2600.f;
	// Clear of the pits, which reach about 3.9 m beyond the anchor ring.
	constexpr float EnemyBasePerimeterRadius = 5000.f;
	constexpr int32 MinimumEnemyArcTrenches = 3;
	constexpr float EnemyTrenchThinkSeconds = 0.5f;
	constexpr float EnemyTrenchCooldownSeconds = 0.25f;
	constexpr float EnemyTrenchDigSecondsPerMetre = 0.2f;
	constexpr float EnemyTrenchMetresPerBase = 300.f;
	constexpr int32 EnemyTrenchesPerBase = 14;
	constexpr float EnemyTrenchTimeoutSeconds = 150.f;
	constexpr int32 EnemyTestPlayer = 2;
	const TCHAR* const SovietKitMeshFolder = TEXT("/SovFieldTrench/Meshes/SM_SovFieldTrench_");
	const TCHAR* const GermanKitMeshFolder = TEXT("/FieldTrench/Meshes/SM_FieldTrench_");
	const FTrainingOption HarvesterOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzI_Harvester));
	const FTrainingOption Pak40PitOption(EAllUnitType::UNType_BuildingExpansion,
	                                     static_cast<uint8>(EBuildingExpansionType::BTX_GerPak40Pit));
	// The pit the trench anchor tests build: it has a TrenchPort_Rear (the raised Pak 40 pit has none).
	const FTrainingOption AnchorPitOption(EAllUnitType::UNType_BuildingExpansion,
	                                      static_cast<uint8>(EBuildingExpansionType::BTX_GerFlak37Pit));
	const TArray<EBuildingExpansionType> GermanPits = {
		EBuildingExpansionType::BTX_GerPak40Pit,
		EBuildingExpansionType::BTX_GerFlak37Pit,
		EBuildingExpansionType::BTX_GerLeFH18Pit,
		EBuildingExpansionType::BTX_GerSFH18Pit
	};
}

bool UFieldDefenseTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidate"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrench"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchAnchor"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchEndJoin"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchSideJoin"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchLink"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchJunction"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchCrossing"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateEnemyTrenches"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchMouse"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateSupplyCrane"))
			|| FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateMGTower")));
}

TStatId UFieldDefenseTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldDefenseTestSubsystem, STATGROUP_Tickables);
}

void UFieldDefenseTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (bM_IsExitPending)
	{
		TickExitPending();
		return;
	}
	if (M_Phase == EFieldDefenseTestPhase::Inactive || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	TakeDueCapture();
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = World->GetTimeSeconds();
		FParse::Value(FCommandLine::Get(), TEXT("FieldDefenseCapture="), M_CaptureDirectory);
		UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST started map=%s"), *World->GetName());
	}
	if (M_PhaseTimeoutSeconds > 0.f && GetPhaseSeconds() > M_PhaseTimeoutSeconds)
	{
		Check(false, TEXT("phase_timeout"), FString::Printf(TEXT("phase=%d step=%d"),
		                                                     static_cast<int32>(M_Phase), M_PhaseStep));
		Finish();
		return;
	}
	KeepHQAnimating();
	HoldCameraStill();
	switch (M_Phase)
	{
	case EFieldDefenseTestPhase::Inactive:
		return;
	case EFieldDefenseTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldDefenseTestPhase::ExpandingHQ:
		TickExpandingHQ();
		return;
	case EFieldDefenseTestPhase::PlanningFirstPit:
		TickPlanningFirstPit();
		return;
	case EFieldDefenseTestPhase::WaitingBehindUnit:
		TickWaitingBehindUnit();
		return;
	case EFieldDefenseTestPhase::Constructing:
		TickConstructing();
		return;
	case EFieldDefenseTestPhase::WaitingForFinish:
		TickWaitingForFinish();
		return;
	case EFieldDefenseTestPhase::CancellingPlanned:
		TickCancellingPlanned();
		return;
	case EFieldDefenseTestPhase::HoldingOptions:
		TickHoldingOptions();
		return;
	case EFieldDefenseTestPhase::CancellingConstructing:
		TickCancellingConstructing();
		return;
	case EFieldDefenseTestPhase::LosingConstruction:
		TickLosingConstruction();
		return;
	case EFieldDefenseTestPhase::CheckingTierTwo:
		TickCheckingTierTwo();
		return;
	case EFieldDefenseTestPhase::PlacingWithMouse:
		TickPlacingWithMouse();
		return;
	case EFieldDefenseTestPhase::PlanningAhead:
		TickPlanningAhead();
		return;
	case EFieldDefenseTestPhase::WaitingForNextConstruction:
		TickWaitingForNextConstruction();
		return;
	case EFieldDefenseTestPhase::CheckingOwnerDeath:
		TickCheckingOwnerDeath();
		return;
	case EFieldDefenseTestPhase::LayingTrench:
		TickLayingTrench();
		return;
	case EFieldDefenseTestPhase::LayingAnchoredTrench:
		TickLayingAnchoredTrench();
		return;
	case EFieldDefenseTestPhase::LayingJoinedTrenches:
		TickLayingJoinedTrenches();
		return;
	case EFieldDefenseTestPhase::LayingSideJoinedTrenches:
		TickLayingSideJoinedTrenches();
		return;
	case EFieldDefenseTestPhase::LayingLinkedTrenches:
		TickLayingLinkedTrenches();
		return;
	case EFieldDefenseTestPhase::LayingTrenchJunctions:
		TickLayingTrenchJunctions();
		return;
	case EFieldDefenseTestPhase::LayingCrossingTrenches:
		TickLayingCrossingTrenches();
		return;
	case EFieldDefenseTestPhase::DiggingEnemyBaseTrenches:
		TickDiggingEnemyBaseTrenches();
		return;
	case EFieldDefenseTestPhase::LayingTrenchWithMouse:
		TickLayingTrenchWithMouse();
		return;
	case EFieldDefenseTestPhase::BuildingSupplyCrane:
		TickBuildingSupplyCrane();
		return;
	case EFieldDefenseTestPhase::BuildingMGTower:
		TickBuildingMGTower();
		return;
	}
}

void UFieldDefenseTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UFieldDefenseTestSubsystem::EnterPhase(const EFieldDefenseTestPhase NewPhase, const float TimeoutSeconds)
{
	M_Phase = NewPhase;
	M_PhaseStep = 0;
	bM_SentPlacementConfirmClick = false;
	M_PhaseTimeoutSeconds = TimeoutSeconds;
	M_PhaseStartSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

float UFieldDefenseTestSubsystem::GetPhaseSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_PhaseStartSeconds : 0.f;
}

void UFieldDefenseTestSubsystem::Finish()
{
	M_Phase = EFieldDefenseTestPhase::Inactive;
	UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	// A screenshot is written a frame after it is requested.
	constexpr int32 FramesToWriteLastCapture = 3;
	bM_IsExitPending = true;
	M_ExitFramesLeft = FramesToWriteLastCapture;
}

void UFieldDefenseTestSubsystem::TickExitPending()
{
	if (not M_PendingCaptures.IsEmpty())
	{
		TakeDueCapture();
		return;
	}
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	bM_IsExitPending = false;
	FPlatformMisc::RequestExit(false, TEXT("FieldDefenseValidate"));
}

void UFieldDefenseTestSubsystem::ScheduleCapture(const FString& MomentName, const FVector& FocusLocation,
                                                 const float DelaySeconds, const bool bFocusCamera)
{
	if (M_CaptureDirectory.IsEmpty() || not IsValid(GetWorld()))
	{
		return;
	}
	ACPPController* Controller = GetController();
	if (bFocusCamera && IsValid(Controller))
	{
		Controller->FocusCameraOnLocation(FocusLocation);
	}
	M_PendingCaptures.Add(TPair<float, FString>(GetWorld()->GetTimeSeconds() + DelaySeconds, MomentName));
}

void UFieldDefenseTestSubsystem::HoldCameraStill() const
{
	if (M_Phase == EFieldDefenseTestPhase::WaitingForStart)
	{
		return;
	}
	// Edge scrolling reads the machine's cursor even offscreen, so it would move the camera off the spots the
	// scenario aims it at. Held every tick because starting the game turns camera movement back on.
	const ACPPController* Controller = GetController();
	if (IsValid(Controller))
	{
		Controller->SetCameraMovementDisabled(true);
	}
}

void UFieldDefenseTestSubsystem::TakeDueCapture()
{
	if (M_PendingCaptures.IsEmpty() || not IsValid(GetWorld()))
	{
		return;
	}
	// One request per frame: the engine keeps only the last screenshot request of a frame.
	const int32 DueIndex = M_PendingCaptures.IndexOfByPredicate([Now = GetWorld()->GetTimeSeconds()](
		const TPair<float, FString>& PendingCapture)
		{
			return Now >= PendingCapture.Key;
		});
	if (DueIndex == INDEX_NONE)
	{
		return;
	}
	const FString CapturePath = FPaths::Combine(M_CaptureDirectory, M_PendingCaptures[DueIndex].Value + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(CapturePath, true, false);
	UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST capture %s"), *CapturePath);
	M_PendingCaptures.RemoveAt(DueIndex);
}

void UFieldDefenseTestSubsystem::TickWaitingForStart()
{
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	ACPPController* Controller = GetController();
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
	}
	if (GetPhaseSeconds() < FieldDefenseTestPrivate::StartDelaySeconds)
	{
		return;
	}
	if (not FindHQ())
	{
		// The HQ comes with the player profile after an async load; on a busy machine that takes longer.
		if (GetPhaseSeconds() < FieldDefenseTestPrivate::StartDelaySeconds + FieldDefenseTestPrivate::HQWaitSeconds)
		{
			return;
		}
		Check(false, TEXT("hq_found"));
		Finish();
		return;
	}
	GivePlayerResources();
	ANomadicVehicle* HQ = M_HQ.Get();
	UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST hq=%s status=%d location=%s"),
	       *HQ->GetName(), static_cast<int32>(HQ->GetNomadicStatus()), *HQ->GetActorLocation().ToString());
	if (HQ->GetIsInTruckMode())
	{
		const ECommandQueueError Error = HQ->CreateBuildingAtLocation(
			HQ->GetActorLocation(), HQ->GetActorRotation(), true);
		Check(Error == ECommandQueueError::NoError, TEXT("hq_expand_ordered"));
	}
	EnterPhase(EFieldDefenseTestPhase::ExpandingHQ, FieldDefenseTestPrivate::ExpandTimeoutSeconds);
}

void UFieldDefenseTestSubsystem::TickExpandingHQ()
{
	ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(HQ))
	{
		Check(false, TEXT("hq_alive_while_expanding"));
		Finish();
		return;
	}
	UTrainerComponent* Trainer = HQ->GetTrainerComponent();
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain())
	{
		LogHQStatus(*HQ, Trainer);
		// Headless runs never draw the truck, so its expansion montage may never finish on its own.
		if (GetPhaseSeconds() >= FieldDefenseTestPrivate::ConversionFastForwardSeconds)
		{
			(void)HQ->ShippingTest_ForceFinishConversionToBuilding();
		}
		return;
	}
	M_Trainer = Trainer;
	UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST hq_expanded after=%.1fs"),
	       GetPhaseSeconds());
	CheckLayoutAndRequirements();
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateEnemyTrenches")))
	{
		EnterPhase(EFieldDefenseTestPhase::DiggingEnemyBaseTrenches, FieldDefenseTestPrivate::EnemyTrenchTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateMGTower")))
	{
		// 18 s build, a pause and a cancelled second tower.
		constexpr float MGTowerTimeoutSeconds = 150.f;
		EnterPhase(EFieldDefenseTestPhase::BuildingMGTower, MGTowerTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateSupplyCrane")))
	{
		// The crane, then a pit from its own queue: two constructions one after the other.
		constexpr float SupplyCraneTimeoutSeconds = 700.f;
		EnterPhase(EFieldDefenseTestPhase::BuildingSupplyCrane, SupplyCraneTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchMouse")))
	{
		constexpr float MouseTrenchTimeoutSeconds = 400.f;
		EnterPhase(EFieldDefenseTestPhase::LayingTrenchWithMouse, MouseTrenchTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchEndJoin")))
	{
		constexpr float EndJoinTimeoutSeconds = 200.f;
		EnterPhase(EFieldDefenseTestPhase::LayingJoinedTrenches, EndJoinTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchLink")))
	{
		constexpr float LinkTimeoutSeconds = 300.f;
		EnterPhase(EFieldDefenseTestPhase::LayingLinkedTrenches, LinkTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchJunction")))
	{
		constexpr float JunctionTimeoutSeconds = 300.f;
		EnterPhase(EFieldDefenseTestPhase::LayingTrenchJunctions, JunctionTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchCrossing")))
	{
		constexpr float CrossingTimeoutSeconds = 300.f;
		EnterPhase(EFieldDefenseTestPhase::LayingCrossingTrenches, CrossingTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchSideJoin")))
	{
		constexpr float SideJoinTimeoutSeconds = 300.f;
		EnterPhase(EFieldDefenseTestPhase::LayingSideJoinedTrenches, SideJoinTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrenchAnchor")))
	{
		EnterPhase(EFieldDefenseTestPhase::LayingAnchoredTrench, FieldDefenseTestPrivate::AnchorTrenchTimeoutSeconds);
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseValidateTrench")))
	{
		EnterPhase(EFieldDefenseTestPhase::LayingTrench, FieldDefenseTestPrivate::TrenchTimeoutSeconds);
		return;
	}
	EnterPhase(EFieldDefenseTestPhase::PlanningFirstPit, FieldDefenseTestPrivate::UnitTrainingTimeoutSeconds);
}

void UFieldDefenseTestSubsystem::LogHQStatus(const ANomadicVehicle& HQ, const UTrainerComponent* Trainer)
{
	constexpr float StatusIntervalSeconds = 10.f;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < M_NextStatusSeconds)
	{
		return;
	}
	M_NextStatusSeconds = Now + StatusIntervalSeconds;
	UE_LOG(LogRTSFieldDefenseTest, Display,
	       TEXT("RTS_FIELD_DEFENSE_TEST waiting_for_hq status=%d trainer=%d able_to_train=%d after=%.0fs"),
	       static_cast<int32>(HQ.GetNomadicStatus()), IsValid(Trainer) ? 1 : 0,
	       IsValid(Trainer) && Trainer->GetIsAbleToTrain() ? 1 : 0, GetPhaseSeconds());
}

void UFieldDefenseTestSubsystem::CheckLayoutAndRequirements()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	const FTrainingSubSectionState* FieldDefenseSection = Trainer->GetTrainingSubSections().FindByPredicate(
		[](const FTrainingSubSectionState& SubSection)
		{
			return SubSection.DisplayName.ToString() == TEXT("Field Defenses");
		});
	Check(FieldDefenseSection != nullptr, TEXT("hq_has_field_defense_tab"));
	for (const EBuildingExpansionType PitType : GermanPits)
	{
		const FTrainingOption PitOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(PitType));
		const bool bIsInTab = FieldDefenseSection && FieldDefenseSection->Options.Contains(PitOption);
		Check(bIsInTab, TEXT("pit_in_field_defense_tab"), Global_GetBxpTypeEnumAsString(PitType));
	}

	// The pits are no longer free expansions of the HQ.
	const IBuildingExpansionOwner* BxpOwner = Cast<IBuildingExpansionOwner>(M_HQ.Get());
	bool bHQStillOffersPit = false;
	if (BxpOwner)
	{
		for (const FBxpOptionData& Option : BxpOwner->GetUnlockedBuildingExpansionTypes())
		{
			bHQStillOffersPit |= GermanPits.Contains(Option.ExpansionType);
		}
	}
	Check(BxpOwner && not bHQStillOffersPit, TEXT("pits_removed_from_hq_expansions"));

	const FTrainingOption LeFHOption(EAllUnitType::UNType_BuildingExpansion,
	                                 static_cast<uint8>(EBuildingExpansionType::BTX_GerLeFH18Pit));
	const FTrainingOption SFHOption(EAllUnitType::UNType_BuildingExpansion,
	                                static_cast<uint8>(EBuildingExpansionType::BTX_GerSFH18Pit));
	URTSRequirement* LeFHRequirement = GetRequirementTemplate(LeFHOption);
	URTSRequirement* SFHRequirement = GetRequirementTemplate(SFHOption);
	const FTrainingOption RequiredUnit = IsValid(LeFHRequirement) ? LeFHRequirement->GetRequiredUnit() : FTrainingOption();
	Check(RequiredUnit == FTrainingOption(EAllUnitType::UNType_Nomadic,
	                                      static_cast<uint8>(ENomadicSubtype::Nomadic_GerCommunicationCenter)),
	      TEXT("lefh_requires_communication_center"), RequiredUnit.GetTrainingName());
	Check(IsValid(SFHRequirement), TEXT("sfh_has_requirement"));
	Check(not IsValid(GetRequirementTemplate(Pak40PitOption)), TEXT("pak40_has_no_requirement"));
	constexpr bool bIsCheckingForQueuedItem = false;
	const bool bLeFHUnlocked = IsValid(LeFHRequirement)
		&& LeFHRequirement->CheckIsRequirementMet(Trainer, bIsCheckingForQueuedItem);
	Check(not bLeFHUnlocked, TEXT("lefh_locked_without_communication_center"));
}

void UFieldDefenseTestSubsystem::TickPlanningFirstPit()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer))
	{
		Check(false, TEXT("trainer_valid"));
		Finish();
		return;
	}
	switch (M_PhaseStep++)
	{
	case 0:
		{
			// A unit trains first so that the pit has to wait for its turn.
			Trainer->AddToQueue(MakeQueueItem(HarvesterOption));
			Check(GetQueuedCount(HarvesterOption) == 1, TEXT("unit_queued_first"));
			const bool bFirstPitPlaced = PlacePitAtValidSpot(M_FirstPitSpot, Pak40PitOption);
			Check(bFirstPitPlaced, TEXT("first_pit_placed"), M_FirstPitSpot.ToString());
			Check(GetQueuedCount(Pak40PitOption) == 1, TEXT("first_pit_queued"));
			Check(Trainer->GetPlannedFieldDefenseCount() == 1, TEXT("first_pit_planned"));
			const AStaticPreviewMesh* FirstPreview = FindPreviewNear(M_FirstPitSpot);
			Check(IsValid(FirstPreview), TEXT("first_pit_preview_at_spot"));
			if (IsValid(FirstPreview))
			{
				M_FirstPitPlannedTiles = FirstPreview->GetReservedTiles().TileCenters;
				M_FirstPitTileStep = FirstPreview->GetReservedTiles().TileStep;
				M_FirstPitTileHeight = FirstPreview->GetReservedTiles().CenterHeight;
			}
			Check(M_FirstPitPlannedTiles.Num() > 0, TEXT("first_pit_reserves_tiles"));
			ScheduleCapture(TEXT("1_planned_pit_waits_behind_unit"), M_FirstPitSpot, 1.f);
			return;
		}
	case 1:
		{
			// The planned footprint blocks the spot and the tiles around it for the next placement.
			Check(StartPlacing(Pak40PitOption), TEXT("second_placement_started"));
			float InclineDegrees = 0.f;
			ACPPController* Controller = GetController();
			const bool bSameSpotValid = Controller->CPPConstructionPreviewRef->MapTest_EvaluateFieldDefensePlacement(
				M_FirstPitSpot, InclineDegrees);
			Check(not bSameSpotValid, TEXT("planned_spot_blocked"));
			const FBuildingFootprint Footprint = BxpConstructionRules::TGameBxpConstructionRules.FindRef(
				EBuildingExpansionType::BTX_GerPak40Pit).Footprint;
			// Half a footprint over: the two footprints overlap by half.
			const FVector HalfOver = M_FirstPitSpot + FVector(Footprint.SizeX * 0.5f, 0.f, 0.f);
			const bool bHalfOverValid = Controller->CPPConstructionPreviewRef->MapTest_EvaluateFieldDefensePlacement(
				HalfOver, InclineDegrees);
			Check(not bHalfOverValid, TEXT("overlapping_footprint_blocked"));
			CheckFootprintFitsMesh(M_FirstPitSpot, TEXT("footprint_fits_mesh"));
			return;
		}
	case 2:
		{
			FVector SlopeSpot;
			Check(FindValidSpot(SlopeSpot), TEXT("slope_test_spot_found"));
			CheckInclineOnSlab(SlopeSpot);
			EnterPhase(EFieldDefenseTestPhase::WaitingBehindUnit, UnitTrainingTimeoutSeconds);
			return;
		}
	default:
		return;
	}
}

void UFieldDefenseTestSubsystem::CheckInclineOnSlab(const FVector& Spot)
{
	using namespace FieldDefenseTestPrivate;
	UWorld* World = GetWorld();
	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	ACPPController* Controller = GetController();
	if (not IsValid(World) || not IsValid(CubeMesh) || not IsValid(Controller))
	{
		Check(false, TEXT("slab_setup"));
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector SlabCenter = Spot + FVector(0.f, 0.f, SlabLift);
	AStaticMeshActor* Slab = World->SpawnActor<AStaticMeshActor>(SlabCenter, FRotator::ZeroRotator, SpawnParameters);
	if (not IsValid(Slab))
	{
		Check(false, TEXT("slab_spawned"));
		return;
	}
	UStaticMeshComponent* SlabMesh = Slab->GetStaticMeshComponent();
	SlabMesh->SetMobility(EComponentMobility::Movable);
	SlabMesh->SetStaticMesh(CubeMesh);
	// The engine cube is 100 cm a side.
	SlabMesh->SetWorldScale3D(FVector(SlabSize / 100.f, SlabSize / 100.f, 1.f));
	SlabMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SlabMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Only ground for the incline traces; the placement grid does not see it.
	SlabMesh->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, ECR_Block);

	auto EvaluateOnSlab = [&](const float PitchDegrees, float& OutInclineDegrees)
	{
		Slab->SetActorRotation(FRotator(PitchDegrees, 0.f, 0.f));
		return Controller->CPPConstructionPreviewRef->MapTest_EvaluateFieldDefensePlacement(SlabCenter,
			OutInclineDegrees);
	};
	float SteepIncline = 0.f;
	const bool bSteepValid = EvaluateOnSlab(SteepSlabDegrees, SteepIncline);
	Check(not bSteepValid, TEXT("steep_slope_refused"), FString::Printf(TEXT("incline=%.2f"), SteepIncline));
	Check(FMath::Abs(SteepIncline - SteepSlabDegrees) < InclineTolerance, TEXT("steep_slope_measured"),
	      FString::Printf(TEXT("incline=%.2f"), SteepIncline));
	float GentleIncline = 0.f;
	const bool bGentleValid = EvaluateOnSlab(GentleSlabDegrees, GentleIncline);
	Check(bGentleValid, TEXT("gentle_slope_accepted"), FString::Printf(TEXT("incline=%.2f"), GentleIncline));
	Check(FMath::Abs(GentleIncline - GentleSlabDegrees) < InclineTolerance, TEXT("gentle_slope_measured"),
	      FString::Printf(TEXT("incline=%.2f"), GentleIncline));
	Slab->Destroy();
}

void UFieldDefenseTestSubsystem::TickWaitingBehindUnit()
{
	using namespace FieldDefenseTestPrivate;
	const UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer))
	{
		Check(false, TEXT("trainer_valid"));
		Finish();
		return;
	}
	ABuildingExpansion* Pit = FindPitNear(M_FirstPitSpot);
	if (GetQueuedCount(HarvesterOption) > 0)
	{
		// The unit ahead of the pit is still in training: the pit must not be built yet.
		bM_SawPitBeforeItsTurn |= IsValid(Pit) || Trainer->GetPlannedFieldDefenseCount() != 1;
		return;
	}
	if (not IsValid(Pit))
	{
		return;
	}
	Check(not bM_SawPitBeforeItsTurn, TEXT("pit_waited_for_unit_ahead"));
	Check(Pit->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild,
	      TEXT("pit_building_at_its_turn"));
	Check(FVector::Dist2D(Pit->GetActorLocation(), M_FirstPitSpot) < SpotMatchDistance, TEXT("pit_at_planned_spot"),
	      FString::Printf(TEXT("pit=%s planned=%s"), *Pit->GetActorLocation().ToString(), *M_FirstPitSpot.ToString()));
	Check(not IsValid(FindPreviewNear(M_FirstPitSpot)), TEXT("preview_replaced_by_pit"));
	Check(Trainer->GetPlannedFieldDefenseCount() == 0, TEXT("started_pit_not_planned"));
	M_FirstPit = Pit;
	M_ConstructionStartSeconds = GetWorld()->GetTimeSeconds();
	ScheduleCapture(TEXT("2_pit_building_at_its_turn"), M_FirstPitSpot, 2.f);
	EnterPhase(EFieldDefenseTestPhase::Constructing, ConstructionTimeoutSeconds);
}

void UFieldDefenseTestSubsystem::TickConstructing()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	const ABuildingExpansion* Pit = M_FirstPit.Get();
	if (not IsValid(Trainer) || not IsValid(Pit))
	{
		Check(false, TEXT("pit_and_trainer_valid_while_building"));
		Finish();
		return;
	}
	float Progress = 0.f;
	(void)Trainer->GetActiveTrainingProgress(Progress);
	const float TotalTime = MakeQueueItem(Pak40PitOption).TotalTrainingTime;
	const float TrainedSeconds = Progress * TotalTime;
	const float BarElapsed = Pit->MapTest_GetConstructionBarElapsedTime();
	if (M_PhaseStep == 0 && GetPhaseSeconds() >= BuildBeforePauseSeconds)
	{
		Check(FMath::Abs(BarElapsed - TrainedSeconds) <= BarToQueueTolerance, TEXT("pit_bar_follows_queue"),
		      FString::Printf(TEXT("bar=%.2f queue=%.2f"), BarElapsed, TrainedSeconds));
		// The pit Blueprints arm their gun in BeginPlay; an unfinished pit must not search for targets.
		CheckPitWeaponSearch(*Pit, false, TEXT("pit_gun_idle_while_building"));
		Trainer->SetPauseQueue(true);
		M_PausedTrainedSeconds = TrainedSeconds;
		// Pausing puts the bar exactly at the queue's progress; from then on it must hold.
		M_PausedBarElapsedSeconds = Pit->MapTest_GetConstructionBarElapsedTime();
		Check(FMath::Abs(M_PausedBarElapsedSeconds - TrainedSeconds) <= PausedProgressTolerance,
		      TEXT("paused_pit_bar_at_queue_progress"),
		      FString::Printf(TEXT("bar=%.2f queue=%.2f"), M_PausedBarElapsedSeconds, TrainedSeconds));
		++M_PhaseStep;
		return;
	}
	if (M_PhaseStep == 1 && GetPhaseSeconds() >= BuildBeforePauseSeconds + PauseSeconds)
	{
		Check(FMath::IsNearlyEqual(TrainedSeconds, M_PausedTrainedSeconds), TEXT("queue_held_during_pause"),
		      FString::Printf(TEXT("before=%.2f after=%.2f"), M_PausedTrainedSeconds, TrainedSeconds));
		Check(FMath::Abs(BarElapsed - M_PausedBarElapsedSeconds) <= PausedProgressTolerance,
		      TEXT("pit_bar_held_during_pause"),
		      FString::Printf(TEXT("before=%.2f after=%.2f"), M_PausedBarElapsedSeconds, BarElapsed));
		Check(Pit->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild,
		      TEXT("pit_still_building_while_paused"));
		Trainer->SetPauseQueue(false);
		EnterPhase(EFieldDefenseTestPhase::WaitingForFinish, ConstructionTimeoutSeconds);
	}
}

void UFieldDefenseTestSubsystem::CheckPitWeaponSearch(
	const ABuildingExpansion& Pit,
	const bool bExpectSearching,
	const FString& Description)
{
	const TArray<ACPPTurretsMaster*> Turrets = Pit.GetTurrets();
	int32 SearchingTurrets = 0;
	for (const ACPPTurretsMaster* EachTurret : Turrets)
	{
		if (IsValid(EachTurret) && EachTurret->MapTest_GetIsWeaponSearchActive())
		{
			++SearchingTurrets;
		}
	}
	const bool bAllMatch = bExpectSearching
		                       ? Turrets.Num() > 0 && SearchingTurrets == Turrets.Num()
		                       : SearchingTurrets == 0;
	Check(bAllMatch, Description, FString::Printf(TEXT("turrets=%d searching=%d status=%d"),
	                                              Turrets.Num(), SearchingTurrets,
	                                              static_cast<int32>(Pit.GetBuildingExpansionStatus())));
}

void UFieldDefenseTestSubsystem::TickWaitingForFinish()
{
	using namespace FieldDefenseTestPrivate;
	const ABuildingExpansion* Pit = M_FirstPit.Get();
	if (not IsValid(Pit))
	{
		Check(false, TEXT("pit_valid_until_built"));
		Finish();
		return;
	}
	if (Pit->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
	{
		return;
	}
	const float BuildSeconds = GetWorld()->GetTimeSeconds() - M_ConstructionStartSeconds;
	const float ExpectedSeconds = MakeQueueItem(Pak40PitOption).TotalTrainingTime + PauseSeconds;
	Check(FMath::Abs(BuildSeconds - ExpectedSeconds) <= 2.f * BarToQueueTolerance, TEXT("pit_built_in_training_time"),
	      FString::Printf(TEXT("took=%.1f expected=%.1f"), BuildSeconds, ExpectedSeconds));
	Check(GetQueuedCount(Pak40PitOption) == 0, TEXT("finished_pit_left_queue"));
	Check(Pit->GetIsFieldDefense(), TEXT("pit_marked_field_defense"));
	CheckPitWeaponSearch(*Pit, true, TEXT("built_pit_gun_searches_for_targets"));
	CheckBuiltPitTakesUpPlannedTiles(*Pit);
	ScheduleCapture(TEXT("3_pit_built"), M_FirstPitSpot, 1.f);
	EnterPhase(EFieldDefenseTestPhase::CancellingPlanned, UnitTrainingTimeoutSeconds);
}

void UFieldDefenseTestSubsystem::CheckBuiltPitTakesUpPlannedTiles(const ABuildingExpansion& Pit)
{
	if (M_FirstPitPlannedTiles.Num() == 0 || M_FirstPitTileStep <= KINDA_SMALL_NUMBER)
	{
		Check(false, TEXT("built_pit_takes_up_planned_tiles"), TEXT("no planned tiles recorded"));
		return;
	}
	// Offsets from the first planned tile, for the planned set and for what the built pit takes up.
	const FVector2D Anchor = M_FirstPitPlannedTiles[0];
	TSet<FIntPoint> PlannedTiles;
	for (const FVector2D& TileCenter : M_FirstPitPlannedTiles)
	{
		PlannedTiles.Add(FIntPoint(FMath::RoundToInt((TileCenter.X - Anchor.X) / M_FirstPitTileStep),
		                           FMath::RoundToInt((TileCenter.Y - Anchor.Y) / M_FirstPitTileStep)));
	}
	// The footprint test's tile query sits a little above the given height, around the planned tiles' height.
	const FVector TileOrigin(Anchor.X, Anchor.Y, M_FirstPitTileHeight);
	const TSet<FIntPoint> TakenUpTiles = UFieldDefenseFootprintTestSubsystem::GetTilesTakenUpForPlacement(
		*GetWorld(), Pit, TileOrigin, M_FirstPitTileStep);
	const TSet<FIntPoint> Missing = PlannedTiles.Difference(TakenUpTiles);
	const TSet<FIntPoint> Extra = TakenUpTiles.Difference(PlannedTiles);
	auto ToText = [](const TSet<FIntPoint>& Tiles)
	{
		FString Text;
		for (const FIntPoint& Tile : Tiles)
		{
			Text += FString::Printf(TEXT("%d:%d,"), Tile.X, Tile.Y);
		}
		return Text;
	};
	Check(Missing.Num() == 0 && Extra.Num() == 0, TEXT("built_pit_takes_up_planned_tiles"),
	      FString::Printf(TEXT("planned=%d taken_up=%d missing=%s extra=%s"), PlannedTiles.Num(), TakenUpTiles.Num(),
	                      *ToText(Missing), *ToText(Extra)));
}

void UFieldDefenseTestSubsystem::TickCancellingPlanned()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	ACPPController* Controller = GetController();
	if (not IsValid(Trainer) || not IsValid(Controller))
	{
		Check(false, TEXT("trainer_valid"));
		Finish();
		return;
	}
	switch (M_PhaseStep)
	{
	case 0:
		{
			// Cancelling happens from the training menu, so the HQ is selected as it would be.
			Controller->SelectSingleUnitFromUI(M_HQ.Get());
			Trainer->AddToQueue(MakeQueueItem(HarvesterOption));
			Check(PlacePitAtValidSpot(M_PhaseSpot, Pak40PitOption), TEXT("pit_placed_to_cancel"));
			++M_PhaseStep;
			return;
		}
	case 1:
		{
			// The queue is paused around the cancel, so nothing is paid between the two readings.
			Trainer->SetPauseQueue(true);
			const int32 RadixiteBefore = GetResourceAmount(ERTSResourceType::Resource_Radixite);
			const int32 MetalBefore = GetResourceAmount(ERTSResourceType::Resource_Metal);
			const bool bRemoved = Trainer->RemoveLastInstanceOfTypeFromQueue(Pak40PitOption);
			const int32 RadixiteAfter = GetResourceAmount(ERTSResourceType::Resource_Radixite);
			const int32 MetalAfter = GetResourceAmount(ERTSResourceType::Resource_Metal);
			Trainer->SetPauseQueue(false);
			Check(bRemoved, TEXT("planned_pit_cancelled"));
			Check(GetQueuedCount(Pak40PitOption) == 0 && Trainer->GetPlannedFieldDefenseCount() == 0,
			      TEXT("cancelled_pit_left_queue"));
			Check(RadixiteAfter == RadixiteBefore && MetalAfter == MetalBefore, TEXT("unstarted_pit_refunds_nothing"),
			      FString::Printf(TEXT("radixite %d->%d metal %d->%d"), RadixiteBefore, RadixiteAfter, MetalBefore,
			                      MetalAfter));
			Check(not IsValid(FindPreviewNear(M_PhaseSpot)), TEXT("cancelled_preview_destroyed"));
			++M_PhaseStep;
			return;
		}
	default:
		// The next pit must start right away, so the harvester ahead finishes first.
		if (GetQueuedCount(HarvesterOption) == 0)
		{
			EnterPhase(EFieldDefenseTestPhase::HoldingOptions, UnitTrainingTimeoutSeconds);
		}
		return;
	}
}

void UFieldDefenseTestSubsystem::TickHoldingOptions()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	ACPPController* Controller = GetController();
	if (not IsValid(Trainer) || not IsValid(Controller))
	{
		Check(false, TEXT("trainer_valid"));
		Finish();
		return;
	}
	const float SecondsSinceMark = GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds;
	switch (M_PhaseStep)
	{
	case 0:
		// The pit starts at once on the empty queue; the harvester waits behind it.
		Controller->SelectSingleUnitFromUI(M_HQ.Get());
		Check(PlacePitAtValidSpot(M_PhaseSpot, Pak40PitOption), TEXT("hold_pit_placed"));
		Trainer->AddToQueue(MakeQueueItem(HarvesterOption));
		M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
		++M_PhaseStep;
		return;
	case 1:
		{
			ABuildingExpansion* Pit = FindPitNear(M_PhaseSpot);
			if (not IsValid(Pit) || SecondsSinceMark < BuildBeforePauseSeconds)
			{
				return;
			}
			M_PhasePit = Pit;
			TickHoldingOptions_HoldPit(*Trainer);
			return;
		}
	case 2:
		if (SecondsSinceMark >= HoldObserveSeconds)
		{
			const ABuildingExpansion* Pit = M_PhasePit.Get();
			float HarvesterProgress = 0.f;
			(void)Trainer->GetActiveTrainingProgress(HarvesterProgress);
			const float PitBarElapsed = IsValid(Pit) ? Pit->MapTest_GetConstructionBarElapsedTime() : -1.f;
			Check(FMath::Abs(PitBarElapsed - M_HoldMarkPitBarElapsed) <= PausedProgressTolerance,
			      TEXT("held_pit_bar_stands_still"),
			      FString::Printf(TEXT("before=%.2f after=%.2f"), M_HoldMarkPitBarElapsed, PitBarElapsed));
			Check(IsValid(Pit) && Pit->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild,
			      TEXT("held_pit_still_under_construction"));
			Check(GetActiveOption() == HarvesterOption && HarvesterProgress > 0.f,
			      TEXT("harvester_trains_while_pit_held"), FString::Printf(TEXT("progress=%.2f"), HarvesterProgress));
			constexpr bool bFocusCamera = false;
			ScheduleCapture(TEXT("7_pit_on_hold_harvester_trains"), M_PhaseSpot, 0.f, bFocusCamera);
			// Takes every resource the harvester pays with, so its next queue second cannot be paid.
			UPlayerResourceManager* ResourceManager = Controller->GetPlayerResourceManager();
			M_HoldDrainedResources.Reset();
			for (const TPair<ERTSResourceType, int32>& Cost : MakeQueueItem(HarvesterOption).TotalResourceCosts)
			{
				const int32 Owned = GetResourceAmount(Cost.Key);
				if (IsValid(ResourceManager) && Cost.Value > 0 && Owned > 0)
				{
					ResourceManager->SubtractResource(Cost.Key, Owned);
					M_HoldDrainedResources.Add(Cost.Key, Owned);
				}
			}
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
			++M_PhaseStep;
		}
		return;
	case 3:
		if (SecondsSinceMark >= ShortageObserveSeconds)
		{
			TickHoldingOptions_CheckShortage(*Trainer);
		}
		return;
	case 4:
		if (SecondsSinceMark >= SnapshotSettleSeconds)
		{
			WriteTrainingItemLookSnapshots(HarvesterOption);
			CancelHoldResourceDrain();
			TickHoldingOptions_HoldAll(*Trainer);
		}
		return;
	case 5:
		if (SecondsSinceMark >= HoldObserveSeconds)
		{
			TickHoldingOptions_ReleasePit(*Trainer);
		}
		return;
	case 6:
		SampleActiveItemClock();
		if (SecondsSinceMark >= HoldObserveSeconds)
		{
			const ABuildingExpansion* Pit = M_PhasePit.Get();
			const float PitBarElapsed = IsValid(Pit) ? Pit->MapTest_GetConstructionBarElapsedTime() : -1.f;
			Check(PitBarElapsed > M_HoldMarkPitBarElapsed + PausedProgressTolerance, TEXT("released_pit_builds_again"),
			      FString::Printf(TEXT("before=%.2f after=%.2f"), M_HoldMarkPitBarElapsed, PitBarElapsed));
			Check(ShowTabOfOption(HarvesterOption) && ClickTrainingItemWidget(HarvesterOption, true),
			      TEXT("harvester_item_left_clicked"));
			Check(not Trainer->GetIsOptionOnHold(HarvesterOption) && GetQueuedCount(HarvesterOption) == 1,
			      TEXT("left_click_releases_harvester_without_queueing"));
			++M_PhaseStep;
		}
		return;
	default:
		SampleActiveItemClock();
		// The next phase starts a pit on an empty queue.
		if (GetQueuedCount(HarvesterOption) == 0 && GetQueuedCount(Pak40PitOption) == 0)
		{
			CheckActiveItemClockRanSmoothly();
			EnterPhase(EFieldDefenseTestPhase::CancellingConstructing, ConstructionTimeoutSeconds);
		}
		return;
	}
}

void UFieldDefenseTestSubsystem::SampleActiveItemClock()
{
	using namespace FieldDefenseTestPrivate;
	const FTrainingOption ActiveOption = GetActiveOption();
	const UW_TrainingItem* ActiveItem = ActiveOption.IsNone() ? nullptr : FindTrainingItemWidget(ActiveOption);
	if (not IsValid(ActiveItem))
	{
		// No item trains, or it trains in a tab that is not on screen: nothing to read.
		M_ClockSamples.LastSecondsLeft = -1.f;
		return;
	}
	const int32 QueuedCount = GetQueuedCount(ActiveOption);
	const float SecondsLeft = ActiveItem->GetClockSecondsLeftShown();
	const bool bSameItem = ActiveOption == M_ClockSamples.Option && QueuedCount == M_ClockSamples.QueuedCountOfOption;
	if (bSameItem && M_ClockSamples.LastSecondsLeft >= 0.f && SecondsLeft > 0.f)
	{
		const float StepBack = SecondsLeft - M_ClockSamples.LastSecondsLeft;
		if (StepBack > ClockStepBackToleranceSeconds)
		{
			++M_ClockSamples.StepsBack;
			if (StepBack > M_ClockSamples.LargestStepBackSeconds)
			{
				M_ClockSamples.LargestStepBackSeconds = StepBack;
				M_ClockSamples.LargestStepBackDetails = FString::Printf(
					TEXT("option=%s from=%.3f to=%.3f"), *ActiveOption.GetTrainingName(),
					M_ClockSamples.LastSecondsLeft, SecondsLeft);
			}
		}
		++M_ClockSamples.FramesSampled;
	}
	M_ClockSamples.Option = ActiveOption;
	M_ClockSamples.QueuedCountOfOption = QueuedCount;
	M_ClockSamples.LastSecondsLeft = SecondsLeft;
}

void UFieldDefenseTestSubsystem::CheckActiveItemClockRanSmoothly()
{
	using namespace FieldDefenseTestPrivate;
	Check(M_ClockSamples.FramesSampled >= MinClockFramesSampled, TEXT("active_clock_sampled"),
	      FString::Printf(TEXT("frames=%d"), M_ClockSamples.FramesSampled));
	Check(M_ClockSamples.StepsBack == 0, TEXT("active_clock_never_steps_back"),
	      FString::Printf(TEXT("steps_back=%d largest=%.3f frames=%d %s"), M_ClockSamples.StepsBack,
	                      M_ClockSamples.LargestStepBackSeconds, M_ClockSamples.FramesSampled,
	                      *M_ClockSamples.LargestStepBackDetails));
	M_ClockSamples = FFieldDefenseTestClockSamples();
}

void UFieldDefenseTestSubsystem::TickHoldingOptions_HoldPit(UTrainerComponent& Trainer)
{
	using namespace FieldDefenseTestPrivate;
	CheckReleasedOptionBehindOtherShowsWaiting();
	Check(ShowTabOfOption(Pak40PitOption) && ClickTrainingItemWidget(Pak40PitOption, false),
	      TEXT("pit_item_right_clicked"));
	Check(Trainer.GetIsOptionOnHold(Pak40PitOption) && not Trainer.GetIsOptionOnHold(HarvesterOption),
	      TEXT("right_click_holds_only_that_option"));
	Check(GetActiveOption() == HarvesterOption, TEXT("next_option_trains_while_pit_held"),
	      GetActiveOption().GetTrainingName());
	const UW_TrainingItem* PitItem = FindTrainingItemWidget(Pak40PitOption);
	Check(IsValid(PitItem) && PitItem->GetTrainingItemState().QueueStatus == ETrainingItemQueueStatus::QS_OnHold,
	      TEXT("held_item_shows_on_hold"));
	const ABuildingExpansion* Pit = M_PhasePit.Get();
	M_HoldMarkPitBarElapsed = IsValid(Pit) ? Pit->MapTest_GetConstructionBarElapsedTime() : -1.f;
	M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::CheckReleasedOptionBehindOtherShowsWaiting()
{
	using namespace FieldDefenseTestPrivate;
	const FTrainingOption ActiveOption = GetActiveOption();
	const bool bPitTrains = ActiveOption == Pak40PitOption;
	if (not bPitTrains && not (ActiveOption == HarvesterOption))
	{
		Check(false, TEXT("pit_or_harvester_trains_before_hold"), ActiveOption.GetTrainingName());
		return;
	}
	const FTrainingOption& WaitingOption = bPitTrains ? HarvesterOption : Pak40PitOption;
	if (GetQueuedCount(WaitingOption) <= 0)
	{
		Check(false, TEXT("other_option_queued_before_hold"), WaitingOption.GetTrainingName());
		return;
	}
	const bool bShowsWaitingOption = ShowTabOfOption(WaitingOption);
	const UW_TrainingItem* WaitingItem = FindTrainingItemWidget(WaitingOption);
	const ETrainingItemQueueStatus WaitingStatus = IsValid(WaitingItem)
		                                               ? WaitingItem->GetTrainingItemState().QueueStatus
		                                               : ETrainingItemQueueStatus::QS_Normal;
	Check(bShowsWaitingOption && WaitingStatus == ETrainingItemQueueStatus::QS_Waiting,
	      TEXT("queued_item_behind_other_option_shows_waiting"),
	      FString::Printf(TEXT("option=%s status=%d"), *WaitingOption.GetTrainingName(),
	                      static_cast<int32>(WaitingStatus)));
	const bool bShowsActiveOption = ShowTabOfOption(ActiveOption);
	const UW_TrainingItem* ActiveItem = FindTrainingItemWidget(ActiveOption);
	Check(bShowsActiveOption && IsValid(ActiveItem)
	      && ActiveItem->GetTrainingItemState().QueueStatus != ETrainingItemQueueStatus::QS_Waiting,
	      TEXT("training_item_never_shows_waiting"));
}

void UFieldDefenseTestSubsystem::TickHoldingOptions_CheckShortage(UTrainerComponent& Trainer)
{
	using namespace FieldDefenseTestPrivate;
	const EPlayerError Shortfall = Trainer.GetActiveItemShortfall();
	Check(Shortfall != EPlayerError::Error_None, TEXT("harvester_stalls_without_resources"),
	      FString::FromInt(static_cast<int32>(Shortfall)));
	const bool bShowsHarvester = ShowTabOfOption(HarvesterOption);
	const UW_TrainingItem* HarvesterItem = FindTrainingItemWidget(HarvesterOption);
	const FTrainingWidgetState ItemState = IsValid(HarvesterItem)
		                                       ? HarvesterItem->GetTrainingItemState()
		                                       : FTrainingWidgetState();
	Check(bShowsHarvester && ItemState.QueueStatus == ETrainingItemQueueStatus::QS_ShortOfResources
	      && ItemState.ShortResource == UPlayerResourceManager::GetShortResourceOfPlayerError(Shortfall)
	      && ItemState.ShortResource != ERTSResourceType::Resource_None,
	      TEXT("stalled_item_shows_short_resource"),
	      FString::Printf(TEXT("status=%d resource=%d"), static_cast<int32>(ItemState.QueueStatus),
	                      static_cast<int32>(ItemState.ShortResource)));
	constexpr bool bFocusCamera = false;
	ScheduleCapture(TEXT("8_harvester_short_of_resources"), M_PhaseSpot, 0.f, bFocusCamera);
	PrepareTrainingItemLookSnapshots(HarvesterOption);
	M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickHoldingOptions_HoldAll(UTrainerComponent& Trainer)
{
	using namespace FieldDefenseTestPrivate;
	Check(ShowTabOfOption(HarvesterOption) && ClickTrainingItemWidget(HarvesterOption, false),
	      TEXT("harvester_item_right_clicked"));
	Check(Trainer.GetIsOptionOnHold(HarvesterOption) && Trainer.GetIsActiveItemWaitingOnHold(),
	      TEXT("everything_held_nothing_trains"));
	const UW_TrainingItem* HarvesterItem = FindTrainingItemWidget(HarvesterOption);
	Check(IsValid(HarvesterItem)
	      && HarvesterItem->GetTrainingItemState().QueueStatus == ETrainingItemQueueStatus::QS_OnHold,
	      TEXT("held_harvester_shows_hold_not_shortage"));
	(void)Trainer.GetActiveTrainingProgress(M_HoldMarkActiveProgress);
	const ABuildingExpansion* Pit = M_PhasePit.Get();
	M_HoldMarkPitBarElapsed = IsValid(Pit) ? Pit->MapTest_GetConstructionBarElapsedTime() : -1.f;
	M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickHoldingOptions_ReleasePit(UTrainerComponent& Trainer)
{
	using namespace FieldDefenseTestPrivate;
	float ActiveProgress = 0.f;
	(void)Trainer.GetActiveTrainingProgress(ActiveProgress);
	Check(FMath::IsNearlyEqual(ActiveProgress, M_HoldMarkActiveProgress), TEXT("all_held_queue_stands_still"),
	      FString::Printf(TEXT("before=%.3f after=%.3f"), M_HoldMarkActiveProgress, ActiveProgress));
	const int32 QueuedPits = GetQueuedCount(Pak40PitOption);
	Check(ShowTabOfOption(Pak40PitOption) && ClickTrainingItemWidget(Pak40PitOption, true),
	      TEXT("pit_item_left_clicked"));
	Check(not Trainer.GetIsOptionOnHold(Pak40PitOption) && GetQueuedCount(Pak40PitOption) == QueuedPits,
	      TEXT("left_click_releases_pit_without_queueing"));
	Check(GetActiveOption() == Pak40PitOption, TEXT("released_pit_trains_while_harvester_held"),
	      GetActiveOption().GetTrainingName());
	const UW_TrainingItem* PitItem = FindTrainingItemWidget(Pak40PitOption);
	Check(IsValid(PitItem) && PitItem->GetTrainingItemState().QueueStatus == ETrainingItemQueueStatus::QS_Normal,
	      TEXT("released_item_drops_hold_look"));
	const ABuildingExpansion* Pit = M_PhasePit.Get();
	M_HoldMarkPitBarElapsed = IsValid(Pit) ? Pit->MapTest_GetConstructionBarElapsedTime() : -1.f;
	M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
	++M_PhaseStep;
}

bool UFieldDefenseTestSubsystem::ShowTabOfOption(const FTrainingOption& Option) const
{
	const UTrainerComponent* Trainer = M_Trainer.Get();
	const ACPPController* Controller = GetController();
	const UMainGameUI* MainGameUI = IsValid(Controller) ? Controller->GetMainMenuUI() : nullptr;
	UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
	if (not IsValid(Trainer) || not IsValid(MenuManager))
	{
		return false;
	}
	const TArray<FTrainingSubSectionState>& SubSections = Trainer->GetTrainingSubSections();
	for (int32 SubSectionIndex = 0; SubSectionIndex < SubSections.Num(); ++SubSectionIndex)
	{
		if (SubSections[SubSectionIndex].Options.Contains(Option))
		{
			MenuManager->OnSubSectionTabClicked(SubSectionIndex);
			return IsValid(FindTrainingItemWidget(Option));
		}
	}
	return false;
}

FTrainingOption UFieldDefenseTestSubsystem::GetActiveOption() const
{
	const UTrainerComponent* Trainer = M_Trainer.Get();
	FTrainingOption ActiveOption;
	float Progress = 0.f;
	int32 TotalTime = 0;
	if (IsValid(Trainer))
	{
		(void)Trainer->GetActiveTrainingProgressDetails(ActiveOption, Progress, TotalTime);
	}
	return ActiveOption;
}

void UFieldDefenseTestSubsystem::CancelHoldResourceDrain()
{
	const ACPPController* Controller = GetController();
	UPlayerResourceManager* ResourceManager = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (IsValid(ResourceManager))
	{
		for (const TPair<ERTSResourceType, int32>& Drained : M_HoldDrainedResources)
		{
			ResourceManager->AddResource(Drained.Key, Drained.Value);
		}
	}
	M_HoldDrainedResources.Reset();
}

void UFieldDefenseTestSubsystem::PrepareTrainingItemLookSnapshots(const FTrainingOption& Option)
{
	if (M_CaptureDirectory.IsEmpty())
	{
		return;
	}
	const UW_TrainingItem* LiveItem = FindTrainingItemWidget(Option);
	ACPPController* Controller = GetController();
	if (not IsValid(LiveItem) || not IsValid(Controller))
	{
		Check(false, TEXT("item_found_for_look_snapshots"));
		return;
	}
	M_LookSnapshotSize = LiveItem->GetCachedGeometry().GetLocalSize();
	M_LookSnapshotScreenScale = LiveItem->GetCachedGeometry().Scale;
	M_LookSnapshotItem = CreateWidget<UW_TrainingItem>(Controller, LiveItem->GetClass());
	if (not IsValid(M_LookSnapshotItem))
	{
		Check(false, TEXT("look_snapshot_item_created"));
		return;
	}
	// Building the Slate widget runs the Blueprint's construction; the state then loads the option's icon.
	(void)M_LookSnapshotItem->TakeWidget();
	FTrainingWidgetState SnapshotState = LiveItem->GetTrainingItemState();
	SnapshotState.QueueStatus = ETrainingItemQueueStatus::QS_Normal;
	M_LookSnapshotItem->UpdateTrainingItem(SnapshotState);
}

void UFieldDefenseTestSubsystem::WriteTrainingItemLookSnapshots(const FTrainingOption& Option)
{
	if (M_CaptureDirectory.IsEmpty() || not IsValid(M_LookSnapshotItem))
	{
		return;
	}
	struct FItemLook
	{
		const TCHAR* Name;
		ETrainingItemQueueStatus Status;
		ERTSResourceType Resource;
		int32 Count;
		bool bClockMidway;
	};
	const FItemLook Looks[] = {
		{TEXT("normal"), ETrainingItemQueueStatus::QS_Normal, ERTSResourceType::Resource_None, 1, true},
		{TEXT("on_hold"), ETrainingItemQueueStatus::QS_OnHold, ERTSResourceType::Resource_None, 1, false},
		{TEXT("on_hold_count12"), ETrainingItemQueueStatus::QS_OnHold, ERTSResourceType::Resource_None, 12, true},
		{TEXT("waiting"), ETrainingItemQueueStatus::QS_Waiting, ERTSResourceType::Resource_None, 1, false},
		{TEXT("no_radixite"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Resource_Radixite, 1, true},
		{TEXT("no_metal"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Resource_Metal, 1, true},
		{TEXT("no_parts"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Resource_VehicleParts, 1,
		 true},
		{TEXT("no_fuel"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Resource_Fuel, 3, true},
		{TEXT("no_radixite_count12"), ETrainingItemQueueStatus::QS_ShortOfResources,
		 ERTSResourceType::Resource_Radixite, 12, true},
		{TEXT("no_ammo"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Resource_Ammo, 1, true},
		{TEXT("no_intel"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Resource_Intel, 1, true},
		{TEXT("no_plans"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Blueprint_Vehicle, 1,
		 true},
		{TEXT("no_funds"), ETrainingItemQueueStatus::QS_ShortOfResources, ERTSResourceType::Resource_None, 1, true},
	};
	const FVector2D DrawSize = M_LookSnapshotSize.X > 1.f && M_LookSnapshotSize.Y > 1.f
		                           ? M_LookSnapshotSize
		                           : M_LookSnapshotItem->TakeWidget()->GetDesiredSize();
	const int32 TotalTime = FMath::Max(M_LookSnapshotItem->GetTrainingItemState().TotalTrainingTime, 2);
	// "real" is the size the player sees at the run's resolution; x1 and x3 are for reading the layout.
	constexpr int32 ScaleCount = 3;
	const TCHAR* const ScaleNames[ScaleCount] = {TEXT("real"), TEXT("x1"), TEXT("x3")};
	constexpr float MinRenderScale = 0.1f;
	const float Scales[ScaleCount] = {FMath::Max(M_LookSnapshotScreenScale, MinRenderScale), 1.f, 3.f};
	int32 Written = 0;
	for (const FItemLook& Look : Looks)
	{
		M_LookSnapshotItem->OnUpdateCountItem(Look.Count);
		if (Look.bClockMidway)
		{
			M_LookSnapshotItem->StartClock(TotalTime / 2, TotalTime, true);
		}
		else
		{
			M_LookSnapshotItem->StopClock();
		}
		M_LookSnapshotItem->SetQueueStatus(Look.Status, Look.Resource);
		for (int32 ScaleIndex = 0; ScaleIndex < ScaleCount; ++ScaleIndex)
		{
			const float Scale = Scales[ScaleIndex];
			const FVector2D TargetSize = DrawSize * Scale;
			UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(TargetSize, TF_Bilinear, false);
			if (not IsValid(Target))
			{
				continue;
			}
			Target->ClearColor = FLinearColor(0.08f, 0.08f, 0.08f, 1.f);
			FWidgetRenderer Renderer(true, false);
			// A DPI scaler lays the item out at its menu size and draws it Scale times larger, like a larger screen.
			const TSharedRef<SWidget> ScaledItem = SNew(SDPIScaler)
				.DPIScale(Scale)
				[
					M_LookSnapshotItem->TakeWidget()
				];
			// The first passes lay the item out at the new scale (the scale box needs the label's size from the pass
			// before), the last draws it with that layout.
			constexpr int32 LayoutPasses = 3;
			for (int32 Pass = 0; Pass < LayoutPasses; ++Pass)
			{
				Renderer.DrawWidget(Target, ScaledItem, TargetSize, 0.f);
			}
			FlushRenderingCommands();
			FBufferArchive PngBytes;
			const FString FilePath = FPaths::Combine(M_CaptureDirectory, TEXT("TrainingItemLooks"),
			                                         FString::Printf(TEXT("%s_%s.png"), Look.Name,
			                                                         ScaleNames[ScaleIndex]));
			if (FImageUtils::ExportRenderTarget2DAsPNG(Target, PngBytes) && FFileHelper::SaveArrayToFile(PngBytes, *FilePath))
			{
				++Written;
			}
		}
	}
	UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST item_looks written=%d size=%.0fx%.0f option=%s"),
	       Written, DrawSize.X, DrawSize.Y, *Option.GetTrainingName());
	// Kept referenced (and skipped by FindTrainingItemWidget) so the menu lookups never pick it up before GC.
}

void UFieldDefenseTestSubsystem::TickCancellingConstructing()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer))
	{
		Check(false, TEXT("trainer_valid"));
		Finish();
		return;
	}
	if (M_PhaseStep == 0)
	{
		Check(PlacePitAtValidSpot(M_PhaseSpot, Pak40PitOption), TEXT("pit_placed_on_empty_queue"));
		++M_PhaseStep;
		return;
	}
	if (M_PhaseStep == 1)
	{
		ABuildingExpansion* Pit = FindPitNear(M_PhaseSpot);
		if (not IsValid(Pit))
		{
			return;
		}
		// The queue was empty: the pit starts at once, with no unit or queue tick in between.
		Check(GetPhaseSeconds() <= BarToQueueTolerance, TEXT("pit_starts_at_once_on_empty_queue"),
		      FString::Printf(TEXT("after=%.2f"), GetPhaseSeconds()));
		M_PhasePit = Pit;
		M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
		++M_PhaseStep;
		return;
	}
	if (M_PhaseStep == 2 && GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds >= BuildBeforeCancelSeconds)
	{
		const FTrainingQueueItem PitItem = MakeQueueItem(Pak40PitOption);
		// Cancelling is only reachable from the HQ's own training menu, so the HQ is the selected unit.
		GetController()->SelectSingleUnitFromUI(M_HQ.Get());
		Trainer->SetPauseQueue(true);
		float Progress = 0.f;
		(void)Trainer->GetActiveTrainingProgress(Progress);
		const int32 TrainedTicks = FMath::RoundToInt32(Progress * PitItem.TotalTrainingTime);
		const int32 RadixiteBefore = GetResourceAmount(ERTSResourceType::Resource_Radixite);
		const int32 MetalBefore = GetResourceAmount(ERTSResourceType::Resource_Metal);
		const bool bRemoved = Trainer->RemoveLastInstanceOfTypeFromQueue(Pak40PitOption);
		const int32 RadixiteRefund = GetResourceAmount(ERTSResourceType::Resource_Radixite) - RadixiteBefore;
		const int32 MetalRefund = GetResourceAmount(ERTSResourceType::Resource_Metal) - MetalBefore;
		Trainer->SetPauseQueue(false);
		// Each tick pays its share of the total, so after N ticks N * cost / time (rounded down) was paid.
		const int32 ExpectedRadixite = TrainedTicks * PitItem.TotalResourceCosts.FindRef(
			ERTSResourceType::Resource_Radixite) / PitItem.TotalTrainingTime;
		const int32 ExpectedMetal = TrainedTicks * PitItem.TotalResourceCosts.FindRef(
			ERTSResourceType::Resource_Metal) / PitItem.TotalTrainingTime;
		Check(bRemoved, TEXT("building_pit_cancelled"));
		Check(RadixiteRefund == ExpectedRadixite && MetalRefund == ExpectedMetal && ExpectedRadixite > 0,
		      TEXT("building_pit_refunds_paid_part"),
		      FString::Printf(TEXT("ticks=%d radixite=%d/%d metal=%d/%d"), TrainedTicks, RadixiteRefund,
		                      ExpectedRadixite, MetalRefund, ExpectedMetal));
		++M_PhaseStep;
		return;
	}
	if (M_PhaseStep == 3)
	{
		Check(not RTSFunctionLibrary::RTSIsValid(M_PhasePit.Get()), TEXT("cancelled_construction_destroyed"));
		Check(GetQueuedCount(Pak40PitOption) == 0, TEXT("cancelled_construction_left_queue"));
		EnterPhase(EFieldDefenseTestPhase::LosingConstruction, ConstructionTimeoutSeconds);
	}
}

void UFieldDefenseTestSubsystem::TickLosingConstruction()
{
	using namespace FieldDefenseTestPrivate;
	switch (M_PhaseStep)
	{
	case 0:
		Check(PlacePitAtValidSpot(M_PhaseSpot, Pak40PitOption), TEXT("pit_placed_to_lose"));
		++M_PhaseStep;
		return;
	case 1:
		Check(PlacePitAtValidSpot(M_SecondPhaseSpot, Pak40PitOption), TEXT("pit_planned_behind_lost_pit"));
		++M_PhaseStep;
		return;
	case 2:
		{
			ABuildingExpansion* Pit = FindPitNear(M_PhaseSpot);
			if (not IsValid(Pit))
			{
				return;
			}
			M_PhasePit = Pit;
			// The enemy destroys the pit while it is being built.
			Pit->TakeFatalDamage();
			++M_PhaseStep;
			return;
		}
	case 3:
		{
			// The one second requirement check takes the lost pit out; the planned one behind it starts.
			const ABuildingExpansion* NextPit = FindPitNear(M_SecondPhaseSpot);
			if (GetQueuedCount(Pak40PitOption) != 1 || not IsValid(NextPit))
			{
				return;
			}
			Check(NextPit->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild,
			      TEXT("next_pit_starts_after_loss"), FString::Printf(TEXT("after=%.1fs"), GetPhaseSeconds()));
			Check(CancelLastQueuedPit(Pak40PitOption), TEXT("next_pit_cancelled_for_cleanup"));
			++M_PhaseStep;
			return;
		}
	default:
		Check(GetQueuedCount(Pak40PitOption) == 0, TEXT("loss_phase_left_empty_queue"));
		EnterPhase(EFieldDefenseTestPhase::CheckingTierTwo, UnitTrainingTimeoutSeconds);
		return;
	}
}

void UFieldDefenseTestSubsystem::SpawnTierTwoBuilding()
{
	using namespace FieldDefenseTestPrivate;
	const ACPPController* Controller = GetController();
	ARTSAsyncSpawner* Spawner = IsValid(Controller) ? Controller->GetRTSAsyncSpawner() : nullptr;
	const ANomadicVehicle* HQ = M_HQ.Get();
	FVector Ground;
	if (not IsValid(Spawner) || not IsValid(HQ)
		|| not GetGroundAt(FVector2D(HQ->GetActorLocation()) + FVector2D(0.f, -TierTwoBuildingDistance), Ground))
	{
		Check(false, TEXT("tier_two_spawn_setup"));
		return;
	}
	TWeakObjectPtr<UFieldDefenseTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		CommunicationCenterOption, Ground, this, TierTwoSpawnId,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_TierTwoBuilding = SpawnedActor;
			}
		},
		FRotator::ZeroRotator);
	Check(bRequested, TEXT("tier_two_spawn_requested"));
}

void UFieldDefenseTestSubsystem::TickCheckingTierTwo()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	URTSRequirement* LeFHRequirement = GetRequirementTemplate(LeFHPitOption);
	URTSRequirement* SFHRequirement = GetRequirementTemplate(SFHPitOption);
	if (not IsValid(Trainer) || not IsValid(LeFHRequirement) || not IsValid(SFHRequirement))
	{
		Check(false, TEXT("trainer_and_requirements_valid"));
		Finish();
		return;
	}
	constexpr bool bIsCheckingForQueuedItem = false;
	switch (M_PhaseStep)
	{
	case 0:
		SpawnTierTwoBuilding();
		++M_PhaseStep;
		return;
	case 1:
		{
			if (not RTSFunctionLibrary::RTSIsValid(M_TierTwoBuilding.Get())
				|| not LeFHRequirement->CheckIsRequirementMet(Trainer, bIsCheckingForQueuedItem))
			{
				return;
			}
			Check(true, TEXT("lefh_unlocked_by_communication_center"));
			Check(SFHRequirement->CheckIsRequirementMet(Trainer, bIsCheckingForQueuedItem),
			      TEXT("sfh_unlocked_by_communication_center"));
			// A unit first, so the leFH pit stays planned while its requirement is taken away.
			Trainer->AddToQueue(MakeQueueItem(HarvesterOption));
			Check(PlacePitAtValidSpot(M_PhaseSpot, LeFHPitOption), TEXT("lefh_pit_planned"));
			CheckFootprintFitsMesh(M_PhaseSpot, TEXT("lefh_footprint_fits_mesh"));
			++M_PhaseStep;
			return;
		}
	case 2:
		{
			AHpPawnMaster* TierTwoBuilding = Cast<AHpPawnMaster>(M_TierTwoBuilding.Get());
			Check(IsValid(TierTwoBuilding), TEXT("tier_two_building_can_die"));
			if (IsValid(TierTwoBuilding))
			{
				TierTwoBuilding->TakeFatalDamage();
			}
			++M_PhaseStep;
			return;
		}
	case 3:
		if (GetQueuedCount(LeFHPitOption) != 0)
		{
			return;
		}
		Check(true, TEXT("lefh_pit_removed_when_tier_two_lost"),
		      FString::Printf(TEXT("after=%.1fs"), GetPhaseSeconds()));
		Check(not IsValid(FindPreviewNear(M_PhaseSpot)), TEXT("lefh_preview_destroyed_when_tier_two_lost"));
		Check(not LeFHRequirement->CheckIsRequirementMet(Trainer, bIsCheckingForQueuedItem),
		      TEXT("lefh_locked_again_without_tier_two"));
		EnterPhase(EFieldDefenseTestPhase::PlacingWithMouse, UnitTrainingTimeoutSeconds);
		return;
	default:
		return;
	}
}

void UFieldDefenseTestSubsystem::TickPlacingWithMouse()
{
	using namespace FieldDefenseTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Controller) || not IsValid(Trainer) || not IsValid(Controller->CPPConstructionPreviewRef))
	{
		Check(false, TEXT("controller_and_trainer_valid"));
		Finish();
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	switch (M_PhaseStep)
	{
	case 0:
		{
			// An empty queue, so the placed pit becomes the active item whose menu clock a right click pauses.
			if (GetQueuedCount(HarvesterOption) > 0)
			{
				return;
			}
			SetSyntheticCursorMovesEnabled(false);
			Controller->SelectSingleUnitFromUI(M_HQ.Get());
			const UMainGameUI* MainGameUI = Controller->GetMainMenuUI();
			UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
			Check(IsValid(MenuManager), TEXT("training_menu_found"));
			if (IsValid(MenuManager))
			{
				MenuManager->OnSubSectionTabClicked(FieldDefenseTabIndex);
			}
			M_QueuedBeforeMouse = GetQueuedCount(Pak40PitOption);
			++M_PhaseStep;
			return;
		}
	case 1:
		Check(ClickTrainingItemWidget(Pak40PitOption, true), TEXT("menu_item_clicked"));
		Check(Controller->MapTest_GetIsFieldDefensePreviewActive(), TEXT("menu_click_starts_placement"));
		Check(FindValidSpot(M_PhaseSpot), TEXT("mouse_spot_found"));
		Controller->FocusCameraOnLocation(M_PhaseSpot);
		M_PhaseMarkSeconds = 0.f;
		++M_PhaseStep;
		return;
	case 2:
		{
			if (GetIsCursorOwnedByVisibleWindow())
			{
				PlaceMousePhasePitWithoutCursor(*Controller, Now);
				return;
			}
			// The camera glides to the spot for a few frames; the cursor is kept on the spot until the preview,
			// which follows the viewport cursor in its own tick, stands there.
			if (M_PhaseMarkSeconds <= 0.f)
			{
				M_PhaseMarkSeconds = Now;
			}
			const bool bOnScreen = MoveViewportCursorTo(M_PhaseSpot);
			SamplePlacementPanel(*Controller);
			const FVector PreviewLocation = Controller->CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
			const bool bPreviewOnSpot = FVector::Dist2D(PreviewLocation, M_PhaseSpot) <= CursorToPreviewTolerance
				&& not Controller->CPPConstructionPreviewRef->GetIsBuildingPreviewBlocked();
			if (not bPreviewOnSpot && Now - M_PhaseMarkSeconds < CursorSettleSeconds)
			{
				return;
			}
			if (not M_CaptureDirectory.IsEmpty() && bPreviewOnSpot)
			{
				// A picture of the preview under the cursor with its placement panel, taken before the click.
				constexpr float PreviewCaptureWaitSeconds = 0.3f;
				if (M_PreviewCaptureSeconds < 0.f)
				{
					constexpr bool bFocusCameraForPicture = false;
					ScheduleCapture(TEXT("5a_preview_with_placement_panel"), M_PhaseSpot, 0.f, bFocusCameraForPicture);
					M_PreviewCaptureSeconds = Now;
					return;
				}
				if (Now - M_PreviewCaptureSeconds < PreviewCaptureWaitSeconds)
				{
					return;
				}
			}
			Check(bOnScreen, TEXT("mouse_spot_on_screen"), M_CursorAbsolutePosition.ToString());
			// The camera must not move while the cursor aims at the screen.
			constexpr bool bFocusCamera = false;
			ScheduleCapture(TEXT("5_preview_under_cursor_with_menu"), M_PhaseSpot, 0.f, bFocusCamera);
			Check(bPreviewOnSpot, TEXT("preview_follows_viewport_cursor"),
			      FString::Printf(TEXT("preview=%s spot=%s after=%.2fs"), *PreviewLocation.ToString(),
			                      *M_PhaseSpot.ToString(), Now - M_PhaseMarkSeconds));
			CheckPlacementPanelClear(*Controller, TEXT("preview"));
			// Press now and release on the next frame, as a player's click reaches the input stack.
			SendViewportLeftButton(true);
			M_PhaseStep = 3;
			return;
		}
	case 3:
		// The cursor stays where it was pressed, as a player's does; a moved cursor makes the release a box selection.
		SendViewportLeftButton(false);
		M_PhaseMarkSeconds = Now;
		++M_PhaseStep;
		return;
	case 4:
		{
			const bool bQueued = GetQueuedCount(Pak40PitOption) == M_QueuedBeforeMouse + 1;
			if (not bM_SentPlacementConfirmClick)
			{
				// A field defense can turn: the first click fixes its spot and the mouse aims its front until a
				// second click. The cursor stays on the spot, inside the dead zone, so the facing is kept.
				const bool bSpotFixed = Controller->CPPConstructionPreviewRef->GetIsChoosingPlacementRotation();
				if (not bSpotFixed && Now - M_PhaseMarkSeconds < ClickSettleSeconds)
				{
					return;
				}
				// A player's second click follows after a moment; a press on the frame right after the release does
				// not reach the tap trigger of the primary click.
				constexpr float ConfirmClickPauseSeconds = 0.35f;
				if (Now - M_PhaseMarkSeconds < ConfirmClickPauseSeconds)
				{
					return;
				}
				Check(bSpotFixed && not bQueued, TEXT("first_click_fixes_spot_for_aiming"));
				bM_SentPlacementConfirmClick = true;
				SendViewportLeftButton(true);
				M_PhaseStep = 3;
				return;
			}
			if (not bQueued && Now - M_PhaseMarkSeconds < ClickSettleSeconds)
			{
				return;
			}
			Check(bQueued, TEXT("viewport_click_places_pit"));
			Check(not Controller->MapTest_GetIsFieldDefensePreviewActive(), TEXT("placement_ends_after_click"));
			M_SecondPhaseSpot = Controller->CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
			Check(IsValid(FindPreviewNear(M_SecondPhaseSpot)) || IsValid(FindPitNear(M_SecondPhaseSpot)),
			      TEXT("clicked_pit_at_cursor_spot"), M_SecondPhaseSpot.ToString());
			++M_PhaseStep;
			return;
		}
	case MousePhaseRightClickStep:
		{
			// Frames after the click: a release counted as a box selection would have picked the new pit by now.
			if (Now - M_PhaseMarkSeconds < ClickSettleSeconds)
			{
				return;
			}
			const AActor* PrimaryAfterClick = Controller->GetPrimarySelectedUnit();
			Check(PrimaryAfterClick == M_HQ.Get(), TEXT("hq_stays_selected_after_placement"),
			      IsValid(PrimaryAfterClick) ? PrimaryAfterClick->GetName() : TEXT("none"));
		}
		// The first right click on the item puts that option on hold; the queue itself keeps running.
		Check(ClickTrainingItemWidget(Pak40PitOption, false), TEXT("menu_item_right_clicked"));
		Check(Trainer->GetIsOptionOnHold(Pak40PitOption) && not Trainer->GetIsPaused(),
		      TEXT("menu_right_click_holds_option"));
		++M_PhaseStep;
		return;
	case 6:
		// The second right click removes the last pit of that type.
		Check(ClickTrainingItemWidget(Pak40PitOption, false), TEXT("menu_item_right_clicked_again"));
		Check(GetQueuedCount(Pak40PitOption) == M_QueuedBeforeMouse, TEXT("menu_right_click_cancels_pit"));
		if (Trainer->GetIsOptionOnHold(Pak40PitOption))
		{
			// Pits placed before this phase stay queued; a left click releases them.
			Check(ClickTrainingItemWidget(Pak40PitOption, true), TEXT("menu_item_left_clicked_to_release"));
		}
		Check(not Trainer->GetIsOptionOnHold(Pak40PitOption), TEXT("menu_left_click_releases_hold"));
		Check(GetQueuedCount(Pak40PitOption) == M_QueuedBeforeMouse, TEXT("menu_release_click_queues_nothing"));
		++M_PhaseStep;
		return;
	default:
		Check(not IsValid(FindPreviewNear(M_SecondPhaseSpot))
		      && not RTSFunctionLibrary::RTSIsValid(FindPitNear(M_SecondPhaseSpot)),
		      TEXT("menu_cancel_removes_preview_or_pit"));
		SetSyntheticCursorMovesEnabled(true);
		EnterPhase(EFieldDefenseTestPhase::PlanningAhead, UnitTrainingTimeoutSeconds);
		return;
	}
}

void UFieldDefenseTestSubsystem::LogTrenchPathObstacles(const UFieldTrenchAnchorComponent& AnchorComponent,
                                                        const int32 AnchorIndex, const FString& Label) const
{
	// Every metre out of the anchor: what the trench's ground trace (landscape channel, owner ignored) lands on,
	// and how far from the HQ that is, so an unbuildable plan says whether the slope or the build radius refused it.
	constexpr float StepCm = 100.f;
	constexpr int32 StepCount = 10;
	constexpr float TraceHalfHeight = 5000.f;
	const FFieldTrenchOpenPort& Port = AnchorComponent.GetAnchorPort(AnchorIndex);
	const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Port.Yaw)), FMath::Sin(FMath::DegreesToRadians(Port.Yaw)));
	const float AnchorHeight = AnchorComponent.GetAnchorLocation(AnchorIndex).Z;
	const ANomadicVehicle* HQ = M_HQ.Get();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FieldDefenseTestTrenchObstacles), false, AnchorComponent.GetOwner());
	for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
	{
		const FVector2D Point = Port.Location + Out * (StepIndex * StepCm);
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, FVector(Point, AnchorHeight + TraceHalfHeight),
		                                                       FVector(Point, AnchorHeight - TraceHalfHeight),
		                                                       COLLISION_TRACE_LANDSCAPE, QueryParams);
		UE_LOG(LogRTSFieldDefenseTest, Display,
		       TEXT("RTS_FIELD_DEFENSE_TEST INFO trench_path %s at=%dcm ground_dz=%.0f hit=%s normal_z=%.2f hq_dist=%.0f"),
		       *Label, FMath::RoundToInt(StepIndex * StepCm), bHit ? Hit.ImpactPoint.Z - AnchorHeight : 0.f,
		       bHit ? *GetNameSafe(Hit.GetActor()) : TEXT("none"), bHit ? Hit.ImpactNormal.Z : 0.f,
		       IsValid(HQ) ? FVector2D::Distance(Point, FVector2D(HQ->GetActorLocation())) : -1.f);
	}
}

void UFieldDefenseTestSubsystem::CheckPlacementPanelClear(const ACPPController& Controller, const FString& Context)
{
	const ACPPConstructionPreview* Preview = Controller.CPPConstructionPreviewRef;
	const UW_PlacementPanel* Panel = IsValid(Preview) ? Preview->GetPlacementPanel() : nullptr;
	Check(IsValid(Panel) && Panel->GetIsPanelShown(), TEXT("placement_panel_shown_") + Context);
	if (not IsValid(Panel))
	{
		return;
	}
	const FBox2D PlacedRect = Panel->GetLastAvoidScreenRect();
	if (not PlacedRect.bIsValid)
	{
		UE_LOG(LogRTSFieldDefenseTest, Display,
		       TEXT("RTS_FIELD_DEFENSE_TEST SKIP placement_panel_clear_of_%s reason=nothing projected (no viewport)"),
		       *Context);
		return;
	}
	const float ViewportScale = UWidgetLayoutLibrary::GetViewportScale(Panel);
	const FVector2D ViewportSize = UWidgetLayoutLibrary::GetViewportSize(const_cast<UW_PlacementPanel*>(Panel)) /
		FMath::Max(ViewportScale, KINDA_SMALL_NUMBER);
	const FBox2D ScreenRect(FVector2D::ZeroVector, ViewportSize);
	if (not PlacementPanelDocking::GetDoRectsOverlap(PlacedRect, ScreenRect))
	{
		// Off screen there is nothing to keep clear of; a pass here would prove nothing.
		UE_LOG(LogRTSFieldDefenseTest, Display,
		       TEXT("RTS_FIELD_DEFENSE_TEST SKIP placement_panel_clear_of_%s reason=placed object off screen placed=%s"),
		       *Context, *PlacedRect.ToString());
		return;
	}
	const FBox2D PanelRect = Panel->GetPanelScreenRect();
	const FString Details = FString::Printf(TEXT("panel=%s placed=%s screen=%s"), *PanelRect.ToString(),
	                                        *PlacedRect.ToString(), *ViewportSize.ToString());
	Check(PanelRect.GetSize().X > 0.f && PanelRect.GetSize().Y > 0.f, TEXT("placement_panel_has_size_") + Context,
	      Details);
	Check(not PlacementPanelDocking::GetDoRectsOverlap(PanelRect, PlacedRect),
	      TEXT("placement_panel_clear_of_") + Context, Details);
	// Every frame the object moved on screen before this one, not only the last.
	Check(M_PlacementPanelSamples.FramesSampled > 0 && M_PlacementPanelSamples.FramesCovering == 0,
	      TEXT("placement_panel_clear_every_frame_") + Context,
	      FString::Printf(TEXT("frames=%d covering=%d first_covering=%s"), M_PlacementPanelSamples.FramesSampled,
	                      M_PlacementPanelSamples.FramesCovering, *M_PlacementPanelSamples.FirstCoveringDetails));
	M_PlacementPanelSamples = FFieldDefenseTestPanelSamples();
}

void UFieldDefenseTestSubsystem::SamplePlacementPanel(const ACPPController& Controller)
{
	const ACPPConstructionPreview* Preview = Controller.CPPConstructionPreviewRef;
	const UW_PlacementPanel* Panel = IsValid(Preview) ? Preview->GetPlacementPanel() : nullptr;
	if (not IsValid(Panel) || not Panel->GetIsPanelShown() || not Panel->GetLastAvoidScreenRect().bIsValid)
	{
		return;
	}
	// Both rectangles come from the same docking, in the owner's tick of this frame.
	const FBox2D PlacedRect = Panel->GetLastAvoidScreenRect();
	const FBox2D PanelRect = Panel->GetPanelScreenRect();
	++M_PlacementPanelSamples.FramesSampled;
	if (not PlacementPanelDocking::GetDoRectsOverlap(PanelRect, PlacedRect))
	{
		return;
	}
	if (M_PlacementPanelSamples.FramesCovering == 0)
	{
		M_PlacementPanelSamples.FirstCoveringDetails = FString::Printf(TEXT("panel=%s placed=%s"),
		                                                               *PanelRect.ToString(), *PlacedRect.ToString());
	}
	++M_PlacementPanelSamples.FramesCovering;
}

bool UFieldDefenseTestSubsystem::GetIsCursorOwnedByVisibleWindow()
{
	const TSharedPtr<SViewport> ViewportWidget = GEngine != nullptr && IsValid(GEngine->GameViewport)
		                                             ? GEngine->GameViewport->GetGameViewportWidget()
		                                             : nullptr;
	return ViewportWidget.IsValid() && ViewportWidget->HasMouseCapture();
}

void UFieldDefenseTestSubsystem::PlaceMousePhasePitWithoutCursor(ACPPController& Controller, const float Now)
{
	// Driving the viewport here would move the player's own cursor; the offscreen run checks the click itself.
	UE_LOG(LogRTSFieldDefenseTest, Display,
	       TEXT("RTS_FIELD_DEFENSE_TEST SKIP viewport_click_placement reason=visible window owns the cursor"
		       " (run with -RenderOffscreen to check it)"));
	float InclineDegrees = 0.f;
	const bool bAccepted = Controller.MapTest_PlaceFieldDefenseAt(M_PhaseSpot, InclineDegrees);
	Check(bAccepted && GetQueuedCount(FieldDefenseTestPrivate::Pak40PitOption) == M_QueuedBeforeMouse + 1,
	      TEXT("menu_started_placement_places_pit"));
	M_SecondPhaseSpot = Controller.CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
	constexpr bool bFocusCamera = false;
	constexpr float PlannedPitCaptureDelaySeconds = 0.5f;
	ScheduleCapture(TEXT("5_planned_pit_with_menu"), M_SecondPhaseSpot, PlannedPitCaptureDelaySeconds, bFocusCamera);
	// On to the selection and right click checks, which do not need the cursor.
	M_PhaseMarkSeconds = Now;
	M_PhaseStep = FieldDefenseTestPrivate::MousePhaseRightClickStep;
}

UW_TrainingItem* UFieldDefenseTestSubsystem::FindTrainingItemWidget(const FTrainingOption& Option) const
{
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Widgets, UW_TrainingItem::StaticClass(), false);
	for (UUserWidget* Widget : Widgets)
	{
		UW_TrainingItem* TrainingItem = Cast<UW_TrainingItem>(Widget);
		// The off screen copy rendered for -FieldDefenseCapture is not part of the menu.
		if (IsValid(TrainingItem) && TrainingItem != M_LookSnapshotItem
			&& TrainingItem->GetTrainingItemState().ItemID == Option)
		{
			return TrainingItem;
		}
	}
	return nullptr;
}

bool UFieldDefenseTestSubsystem::ClickTrainingItemWidget(const FTrainingOption& Option, const bool bIsLeftClick) const
{
	UW_TrainingItem* TrainingItem = FindTrainingItemWidget(Option);
	UFunction* ClickFunction = IsValid(TrainingItem)
		                           ? TrainingItem->FindFunction(TEXT("OnClickedTrainingItem"))
		                           : nullptr;
	if (ClickFunction == nullptr)
	{
		return false;
	}
	// What the item's button calls when the player clicks it.
	struct FClickParameters
	{
		bool bIsLeftClick;
	};
	FClickParameters Parameters{bIsLeftClick};
	TrainingItem->ProcessEvent(ClickFunction, &Parameters);
	return true;
}

bool UFieldDefenseTestSubsystem::MoveViewportCursorTo(const FVector& WorldLocation)
{
	const ACPPController* Controller = GetController();
	FSceneViewport* SceneViewport = GEngine != nullptr && IsValid(GEngine->GameViewport)
		                                ? GEngine->GameViewport->GetGameViewport()
		                                : nullptr;
	const TSharedPtr<SViewport> ViewportWidget = GEngine != nullptr && IsValid(GEngine->GameViewport)
		                                             ? GEngine->GameViewport->GetGameViewportWidget()
		                                             : nullptr;
	if (not IsValid(Controller) || SceneViewport == nullptr || not ViewportWidget.IsValid())
	{
		return false;
	}
	// A viewport that holds the mouse would put the machine's cursor back on every move; never touch it then.
	if (ViewportWidget->HasMouseCapture())
	{
		UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST viewport has mouse capture; no cursor"));
		return false;
	}
	FVector2D ViewportPosition;
	if (not Controller->ProjectWorldLocationToScreen(WorldLocation, ViewportPosition, false))
	{
		return false;
	}
	// The events go straight to the game's viewport, which keeps its own cursor; the machine's cursor stays put.
	const FGeometry& ViewportGeometry = SceneViewport->GetCachedGeometry();
	M_CursorAbsolutePosition = ViewportGeometry.LocalToAbsolute(ViewportPosition / ViewportGeometry.Scale);
	const FPointerEvent MouseMove(
		FSlateApplication::Get().GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex,
		M_CursorAbsolutePosition, M_CursorAbsolutePosition, TSet<FKey>(), EKeys::Invalid, 0, FModifierKeysState());
	(void)SceneViewport->OnMouseMove(ViewportGeometry, MouseMove);
	FIntPoint ViewportCursor;
	SceneViewport->GetMousePos(ViewportCursor);
	UE_LOG(LogRTSFieldDefenseTest, Display,
	       TEXT("RTS_FIELD_DEFENSE_TEST cursor pixel=%s viewport_cursor=%s size=%s scale=%.2f"),
	       *ViewportPosition.ToString(), *ViewportCursor.ToString(), *ViewportGeometry.GetLocalSize().ToString(),
	       ViewportGeometry.Scale);
	return true;
}

void UFieldDefenseTestSubsystem::SetSyntheticCursorMovesEnabled(const bool bEnabled)
{
	IConsoleVariable* SyntheticMoves = IConsoleManager::Get().FindConsoleVariable(
		FieldDefenseTestPrivate::SyntheticCursorMovesCVar);
	if (SyntheticMoves != nullptr)
	{
		SyntheticMoves->Set(bEnabled);
	}
}

void UFieldDefenseTestSubsystem::SendViewportLeftButton(const bool bIsPressed) const
{
	FSceneViewport* SceneViewport = GEngine != nullptr && IsValid(GEngine->GameViewport)
		                                ? GEngine->GameViewport->GetGameViewport()
		                                : nullptr;
	if (SceneViewport == nullptr || not FSlateApplication::IsInitialized())
	{
		return;
	}
	const FGeometry& ViewportGeometry = SceneViewport->GetCachedGeometry();
	const TSet<FKey> PressedButtons = bIsPressed ? TSet<FKey>({EKeys::LeftMouseButton}) : TSet<FKey>();
	const FPointerEvent ButtonEvent(FSlateApplication::Get().GetUserIndexForMouse(),
	                                FSlateApplication::CursorPointerIndex, M_CursorAbsolutePosition,
	                                M_CursorAbsolutePosition, PressedButtons, EKeys::LeftMouseButton, 0,
	                                FModifierKeysState());
	if (bIsPressed)
	{
		(void)SceneViewport->OnMouseButtonDown(ViewportGeometry, ButtonEvent);
		return;
	}
	(void)SceneViewport->OnMouseButtonUp(ViewportGeometry, ButtonEvent);
}

void UFieldDefenseTestSubsystem::TickPlanningAhead()
{
	using namespace FieldDefenseTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Controller) || not IsValid(Trainer))
	{
		Check(false, TEXT("trainer_valid"));
		Finish();
		return;
	}
	if (M_PhaseStep == 0)
	{
		// Another unit holds the pits back so that they all stay planned.
		Trainer->AddToQueue(MakeQueueItem(HarvesterOption));
		Controller->PauseGame(ERTSPauseGameOptions::ForcePause);
		Check(StartPlacing(Pak40PitOption), TEXT("start_pit_placement_during_pause"));
		++M_PhaseStep;
		return;
	}
	if (M_PhaseStep <= PitsToPlanAhead)
	{
		// Before FindValidSpot evaluates another candidate, the paused preview tick must have
		// noticed the previous click's reservation under the stationary cursor.
		if (not M_PlannedSpots.IsEmpty() && IsValid(Controller->CPPConstructionPreviewRef))
		{
			Check(Controller->CPPConstructionPreviewRef->GetIsBuildingPreviewBlocked(),
			      TEXT("paused_preview_rechecks_reserved_tiles"));
			Controller->CPPConstructionPreviewRef->MapTest_SetFixedCursorLocation(TOptional<FVector>());
		}
		FVector Spot;
		float InclineDegrees = 0.f;
		const bool bPlaced = FindValidSpot(Spot)
			&& Controller->MapTest_PlaceFieldDefenseAt(Spot, InclineDegrees, /*bHoldShift=*/true);
		Check(bPlaced && GetWorld()->IsPaused() && GetQueuedCount(Pak40PitOption) == M_PhaseStep,
		      TEXT("planned_pit_placed"), FString::Printf(TEXT("index=%d"), M_PhaseStep));
		Check(Controller->MapTest_GetIsFieldDefensePreviewActive() == (M_PhaseStep < PitsToPlanAhead),
		      TEXT("paused_shift_keeps_preview_until_limit"));
		if (not bPlaced)
		{
			Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
			Finish();
			return;
		}
		if (M_PhaseStep < PitsToPlanAhead)
		{
			Controller->CPPConstructionPreviewRef->MapTest_SetFixedCursorLocation(Spot);
		}
		Spot = Controller->CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
		M_PlannedSpots.Add(Spot);
		M_PlannedPreviews.Add(FindPreviewNear(Spot));
		++M_PhaseStep;
		return;
	}
	Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	if (not M_PlannedSpots.IsEmpty())
	{
		ScheduleCapture(TEXT("4_eight_pits_planned"), M_PlannedSpots[0], 1.f);
	}
	Check(Trainer->GetPlannedFieldDefenseCount() == PitsToPlanAhead, TEXT("eight_pits_planned"),
	      FString::Printf(TEXT("planned=%d"), Trainer->GetPlannedFieldDefenseCount()));
	// The ninth is refused before its preview starts.
	Check(not StartPlacing(Pak40PitOption), TEXT("ninth_pit_refused"));
	Check(Trainer->GetPlannedFieldDefenseCount() == PitsToPlanAhead, TEXT("refusal_keeps_eight_planned"));
	EnterPhase(EFieldDefenseTestPhase::WaitingForNextConstruction, UnitTrainingTimeoutSeconds);
}

void UFieldDefenseTestSubsystem::TickWaitingForNextConstruction()
{
	using namespace FieldDefenseTestPrivate;
	UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer))
	{
		Check(false, TEXT("trainer_valid"));
		Finish();
		return;
	}
	if (M_PhaseStep == 0)
	{
		if (GetQueuedCount(HarvesterOption) > 0 || M_PlannedSpots.IsEmpty())
		{
			return;
		}
		ABuildingExpansion* NextPit = FindPitNear(M_PlannedSpots[0]);
		if (not IsValid(NextPit))
		{
			return;
		}
		M_PitUnderConstructionAtDeath = NextPit;
		Check(Trainer->GetPlannedFieldDefenseCount() == PitsToPlanAhead - 1, TEXT("next_pit_left_planned_count"));
		++M_PhaseStep;
		return;
	}
	if (M_PhaseStep == 1)
	{
		// The pit under construction no longer counts: one more may be planned.
		FVector Spot;
		Check(PlacePitAtValidSpot(Spot, Pak40PitOption), TEXT("pit_planned_while_one_builds"));
		M_PlannedPreviews.Add(FindPreviewNear(Spot));
		++M_PhaseStep;
		return;
	}
	Check(not StartPlacing(Pak40PitOption), TEXT("limit_counts_only_planned_pits"));
	ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(HQ))
	{
		Check(false, TEXT("hq_alive_before_kill"));
		Finish();
		return;
	}
	if (not M_PlannedSpots.IsEmpty())
	{
		ScheduleCapture(TEXT("6_hq_destroyed_previews_gone"), M_PlannedSpots[0], DeathCheckDelaySeconds - 0.5f);
	}
	HQ->TakeFatalDamage();
	EnterPhase(EFieldDefenseTestPhase::CheckingOwnerDeath, ConstructionTimeoutSeconds);
}

void UFieldDefenseTestSubsystem::TickCheckingOwnerDeath()
{
	using namespace FieldDefenseTestPrivate;
	if (GetPhaseSeconds() < DeathCheckDelaySeconds)
	{
		return;
	}
	int32 PreviewsLeft = 0;
	for (const TWeakObjectPtr<AStaticPreviewMesh>& Preview : M_PlannedPreviews)
	{
		PreviewsLeft += Preview.IsValid() ? 1 : 0;
	}
	// The pits planned ahead plus the one planned while the first of them was being built.
	Check(M_PlannedPreviews.Num() == PitsToPlanAhead + 1, TEXT("previews_tracked"),
	      FString::Printf(TEXT("tracked=%d"), M_PlannedPreviews.Num()));
	Check(PreviewsLeft == 0, TEXT("previews_die_with_hq"), FString::Printf(TEXT("left=%d"), PreviewsLeft));
	Check(not RTSFunctionLibrary::RTSIsValid(M_PitUnderConstructionAtDeath.Get()),
	      TEXT("unfinished_pit_dies_with_hq"));
	const ABuildingExpansion* FirstPit = M_FirstPit.Get();
	Check(RTSFunctionLibrary::RTSIsValid(M_FirstPit.Get()) && FirstPit->GetBuildingExpansionStatus() ==
	      EBuildingExpansionStatus::BXS_Built, TEXT("finished_pit_outlives_hq"));
	Finish();
}

bool UFieldDefenseTestSubsystem::FindHQ()
{
	for (TActorIterator<ANomadicVehicle> NomadicIterator(GetWorld()); NomadicIterator; ++NomadicIterator)
	{
		ANomadicVehicle* Nomadic = *NomadicIterator;
		const URTSComponent* RTSComponent = IsValid(Nomadic) ? Nomadic->GetRTSComponent() : nullptr;
		const bool bIsPlayerHQ = IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == 1
			&& RTSComponent->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq;
		if (bIsPlayerHQ)
		{
			M_HQ = Nomadic;
			return true;
		}
	}
	return false;
}

void UFieldDefenseTestSubsystem::GivePlayerResources() const
{
	const ACPPController* Controller = GetController();
	UPlayerResourceManager* ResourceManager = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(ResourceManager))
	{
		return;
	}
	for (const ERTSResourceType Resource : {
		     ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		     ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel
	     })
	{
		ResourceManager->CheatAddStorage(Resource, FieldDefenseTestPrivate::TestResourceAmount);
	}
}

void UFieldDefenseTestSubsystem::KeepHQAnimating() const
{
	// Unattended runs never draw the HQ; its expansion montage would not play otherwise.
	const ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(HQ))
	{
		return;
	}
	TArray<USkeletalMeshComponent*> SkeletalMeshes;
	HQ->GetComponents(SkeletalMeshes);
	for (USkeletalMeshComponent* SkeletalMesh : SkeletalMeshes)
	{
		SkeletalMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
}

ACPPController* UFieldDefenseTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

URTSRequirement* UFieldDefenseTestSubsystem::GetRequirementTemplate(const FTrainingOption& Option) const
{
	const ACPPController* Controller = GetController();
	const UMainGameUI* MainGameUI = IsValid(Controller) ? Controller->GetMainMenuUI() : nullptr;
	const UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
	if (not IsValid(MenuManager))
	{
		return nullptr;
	}
	return MenuManager->GetTrainingOptionState(Option).RTSRequirement;
}

FTrainingQueueItem UFieldDefenseTestSubsystem::MakeQueueItem(const FTrainingOption& Option) const
{
	// Built as the training menu builds it for a click on the option.
	FTrainingQueueItem QueueItem;
	QueueItem.ItemID = Option;
	const ACPPController* Controller = GetController();
	const UMainGameUI* MainGameUI = IsValid(Controller) ? Controller->GetMainMenuUI() : nullptr;
	const UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
	if (IsValid(MenuManager))
	{
		QueueItem.TotalTrainingTime = MenuManager->GetTrainingOptionState(Option).TrainingTime;
		QueueItem.RemainingTrainingTime = QueueItem.TotalTrainingTime;
	}
	if (const UTrainerComponent* Trainer = M_Trainer.Get())
	{
		QueueItem.WidgetIndex = Trainer->GetTrainingOptions().IndexOfByKey(Option);
	}
	bool bIsValidCosts = false;
	QueueItem.TotalResourceCosts = FRTS_Statics::GetResourceCostsOfTrainingOption(Option, bIsValidCosts, GetWorld());
	QueueItem.RemainingResourceCosts = QueueItem.TotalResourceCosts;
	return QueueItem;
}

bool UFieldDefenseTestSubsystem::StartPlacing(const FTrainingOption& Option)
{
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Controller) || not IsValid(Trainer))
	{
		return false;
	}
	Controller->StartFieldDefensePlacement(Trainer, MakeQueueItem(Option), GetRequirementTemplate(Option));
	return Controller->MapTest_GetIsFieldDefensePreviewActive();
}

bool UFieldDefenseTestSubsystem::FindValidSpot(FVector& OutSpot) const
{
	using namespace FieldDefenseTestPrivate;
	const ACPPController* Controller = GetController();
	const ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(Controller) || not IsValid(HQ) || not IsValid(Controller->CPPConstructionPreviewRef))
	{
		return false;
	}
	const FVector2D Center(HQ->GetActorLocation());
	constexpr float FullCircleDegrees = 360.f;
	const int32 AnglesPerRing = FMath::RoundToInt32(FullCircleDegrees / SpotSearchAngleStep);
	const int32 RingCount = FMath::FloorToInt32((SpotSearchMaxRadius - SpotSearchMinRadius) / SpotSearchRadiusStep) + 1;
	// Rings from the inside out, a full circle of candidates on each.
	for (int32 CandidateIndex = 0; CandidateIndex < RingCount * AnglesPerRing; ++CandidateIndex)
	{
		const float Radius = SpotSearchMinRadius + (CandidateIndex / AnglesPerRing) * SpotSearchRadiusStep;
		const float AngleRadians = FMath::DegreesToRadians((CandidateIndex % AnglesPerRing) * SpotSearchAngleStep);
		const FVector2D Candidate = Center + FVector2D(FMath::Cos(AngleRadians), FMath::Sin(AngleRadians)) * Radius;
		FVector Ground;
		float InclineDegrees = 0.f;
		if (GetGroundAt(Candidate, Ground)
			&& Controller->CPPConstructionPreviewRef->MapTest_EvaluateFieldDefensePlacement(Ground, InclineDegrees))
		{
			OutSpot = Ground;
			return true;
		}
	}
	return false;
}

bool UFieldDefenseTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	const UWorld* World = GetWorld();
	const ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(World) || not IsValid(HQ))
	{
		return false;
	}
	const float Height = HQ->GetActorLocation().Z;
	FHitResult GroundHit;
	const FVector TraceStart(Location2D.X, Location2D.Y, Height + FieldDefenseTestPrivate::GroundTraceHalfHeight);
	const FVector TraceEnd(Location2D.X, Location2D.Y, Height - FieldDefenseTestPrivate::GroundTraceHalfHeight);
	if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE))
	{
		return false;
	}
	OutGround = GroundHit.ImpactPoint;
	return true;
}

bool UFieldDefenseTestSubsystem::PlacePitAtValidSpot(FVector& OutSpot, const FTrainingOption& Option)
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller) || not StartPlacing(Option))
	{
		return false;
	}
	if (not FindValidSpot(OutSpot))
	{
		return false;
	}
	float InclineDegrees = 0.f;
	const int32 QueuedBefore = GetQueuedCount(Option);
	const bool bAccepted = Controller->MapTest_PlaceFieldDefenseAt(OutSpot, InclineDegrees);
	// The pit is planned at the grid snapped spot the preview checked, not at the clicked ground.
	OutSpot = Controller->CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
	return bAccepted && GetQueuedCount(Option) == QueuedBefore + 1;
}

bool UFieldDefenseTestSubsystem::CancelLastQueuedPit(const FTrainingOption& Option) const
{
	UTrainerComponent* Trainer = M_Trainer.Get();
	ACPPController* Controller = GetController();
	if (not IsValid(Trainer) || not IsValid(Controller))
	{
		return false;
	}
	// Cancelling is only reachable from the HQ's own training menu, so the HQ is the selected unit.
	Controller->SelectSingleUnitFromUI(M_HQ.Get());
	// A right click only removes an item from a paused queue; the first right click pauses it.
	Trainer->SetPauseQueue(true);
	const bool bRemoved = Trainer->RemoveLastInstanceOfTypeFromQueue(Option);
	Trainer->SetPauseQueue(false);
	return bRemoved;
}

int32 UFieldDefenseTestSubsystem::GetResourceAmount(const ERTSResourceType Resource) const
{
	const ACPPController* Controller = GetController();
	const UPlayerResourceManager* ResourceManager = IsValid(Controller)
		                                                ? Controller->GetPlayerResourceManager()
		                                                : nullptr;
	return IsValid(ResourceManager) ? ResourceManager->GetResourceAmount(Resource) : INDEX_NONE;
}

int32 UFieldDefenseTestSubsystem::GetQueuedCount(const FTrainingOption& Option) const
{
	const UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer))
	{
		return 0;
	}
	int32 ActiveIndex = INDEX_NONE;
	int32 TimeRemaining = 0;
	bool bIsPausedByResources = false;
	return Trainer->GetCurrentTrainingQueueState(ActiveIndex, TimeRemaining, bIsPausedByResources).FindRef(Option);
}

ABuildingExpansion* UFieldDefenseTestSubsystem::FindPitNear(const FVector& Spot) const
{
	for (TActorIterator<ABuildingExpansion> ExpansionIterator(GetWorld()); ExpansionIterator; ++ExpansionIterator)
	{
		ABuildingExpansion* Expansion = *ExpansionIterator;
		if (IsValid(Expansion) && Expansion->GetIsFieldDefense()
			&& FVector::Dist2D(Expansion->GetActorLocation(), Spot) < FieldDefenseTestPrivate::SpotMatchDistance)
		{
			return Expansion;
		}
	}
	return nullptr;
}

void UFieldDefenseTestSubsystem::CheckFootprintFitsMesh(const FVector& Spot, const FString& Label)
{
	using namespace DeveloperSettings::GamePlay::Construction::FieldDefense;
	const ACPPController* Controller = GetController();
	const AStaticPreviewMesh* Planned = FindPreviewNear(Spot);
	const UStaticMeshComponent* PlannedMesh = IsValid(Planned) ? Planned->GetPreviewMeshComponent() : nullptr;
	if (not IsValid(Controller) || not IsValid(Controller->CPPConstructionPreviewRef) || not IsValid(PlannedMesh))
	{
		Check(false, Label, TEXT("no planned preview at the spot"));
		return;
	}
	// The planned preview's own tiles: the live construction preview may have been moved to another spot since.
	const FStaticPreviewReservedTiles& ReservedTiles = Planned->GetReservedTiles();
	const float GridStep = ReservedTiles.TileStep;
	FBox2D PlannedArea(ForceInit);
	for (const FVector2D& TileCenter : ReservedTiles.TileCenters)
	{
		PlannedArea += TileCenter;
	}
	PlannedArea = PlannedArea.bIsValid ? PlannedArea.ExpandBy(GridStep * 0.5f) : PlannedArea;
	// The mesh's visible top-down silhouette, as the footprint is made from it: its world bounds would also hold the
	// buried skirt that reaches past the rim under the ground.
	const TSharedPtr<const FMeshFootprintMask> Mask = FMeshFootprintMaskCache::GetOrBuild(PlannedMesh->GetStaticMesh());
	if (not Mask.IsValid() || Mask->CoveredCellCenters.Num() == 0)
	{
		Check(false, Label, TEXT("no footprint mask for the planned mesh"));
		return;
	}
	const FTransform MeshTransform = PlannedMesh->GetComponentTransform();
	FBox2D MeshArea(ForceInit);
	for (const FVector2f& CellCenter : Mask->CoveredCellCenters)
	{
		MeshArea += FVector2D(MeshTransform.TransformPosition(FVector(CellCenter.X, CellCenter.Y, 0.f)));
	}
	MeshArea = MeshArea.ExpandBy(Mask->CellSize * 0.5f);
	// A left out tile holds at most MinFootprintTileCoverage of the mesh: a corner of this size at the most.
	const float LeftOutCorner = FMath::Sqrt(MinFootprintTileCoverage) * GridStep;
	const bool bCoversMesh = PlannedArea.bIsValid && PlannedArea.ExpandBy(LeftOutCorner).IsInside(MeshArea);
	const bool bNoExtraRow = MeshArea.ExpandBy(GridStep).IsInside(PlannedArea);
	Check(bCoversMesh && bNoExtraRow, Label, FString::Printf(TEXT("area=%s mesh=%s"), *PlannedArea.ToString(),
	                                                         *MeshArea.ToString()));
}

AStaticPreviewMesh* UFieldDefenseTestSubsystem::FindPreviewNear(const FVector& Spot) const
{
	for (TActorIterator<AStaticPreviewMesh> PreviewIterator(GetWorld()); PreviewIterator; ++PreviewIterator)
	{
		AStaticPreviewMesh* Preview = *PreviewIterator;
		if (IsValid(Preview)
			&& FVector::Dist2D(Preview->GetActorLocation(), Spot) < FieldDefenseTestPrivate::SpotMatchDistance)
		{
			return Preview;
		}
	}
	return nullptr;
}

void UFieldDefenseTestSubsystem::TickLayingTrench()
{
	using namespace FieldDefenseTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	const ANomadicVehicle* HQ = M_HQ.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	UPlayerResourceManager* ResourceManager = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Trainer) || not IsValid(HQ) || not IsValid(Placement) || not IsValid(ResourceManager))
	{
		Check(false, TEXT("trench_setup"), TEXT("the HQ, its trainer, the trench placement or the resources are missing"));
		Finish();
		return;
	}
	const TMap<ERTSResourceType, int32> CostPerPiece = {
		{ERTSResourceType::Resource_Radixite, DeveloperSettings::GameBalance::UnitCosts::Bxps::GerFieldTrench_RadixitePerPiece}
	};
	// A straight run away from the HQ in the given direction, then a turn of 45 degrees; on the ground.
	auto MakePath = [HQ, this](const float DirectionYaw) -> TArray<FVector>
	{
		const FVector2D Forward(FMath::Cos(FMath::DegreesToRadians(DirectionYaw)),
		                        FMath::Sin(FMath::DegreesToRadians(DirectionYaw)));
		const FVector2D Turned(FMath::Cos(FMath::DegreesToRadians(DirectionYaw + 45.f)),
		                       FMath::Sin(FMath::DegreesToRadians(DirectionYaw + 45.f)));
		const FVector2D Start = FVector2D(HQ->GetActorLocation()) + Forward * TrenchStartDistanceFromHQ;
		const FVector2D Corner = Start + Forward * TrenchFirstLegLength;
		TArray<FVector> Path;
		for (const FVector2D& Point : {Start, Corner, Corner + Turned * TrenchSecondLegLength})
		{
			FVector Ground;
			Path.Add(GetGroundAt(Point, Ground) ? Ground : FVector(Point, HQ->GetActorLocation().Z));
		}
		return Path;
	};
	switch (M_PhaseStep)
	{
	case 0:
		{
			const FTrainingSubSectionState* BarriersSection = Trainer->GetTrainingSubSections().FindByPredicate(
				[](const FTrainingSubSectionState& SubSection) { return SubSection.Options.Contains(FieldTrenchOption); });
			Check(BarriersSection != nullptr, TEXT("trench_in_hq_layout"),
			      BarriersSection != nullptr
				      ? BarriersSection->DisplayName.ToString()
				      : FString(TEXT("no sub section has the trench")));
			Controller->SelectSingleUnitFromUI(M_HQ.Get());
			const UMainGameUI* MainGameUI = Controller->GetMainMenuUI();
			UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
			if (IsValid(MenuManager))
			{
				MenuManager->OnSubSectionTabClicked(BarriersTabIndex);
			}
			++M_PhaseStep;
			return;
		}
	case 1:
		{
			M_TrenchPath = MakePath(HQ->GetActorRotation().Yaw);
			M_TrenchCursorDistance = 0.f;
			// The trench is on screen while it is drawn, as for a player, so the placement panel check sees it.
			Controller->FocusCameraOnLocation(GetPointAlongPath(M_TrenchPath, GetPathLength(M_TrenchPath) * 0.5f));
			Controller->PauseGame(ERTSPauseGameOptions::ForcePause);
			// The mouse is on the start before the trench is picked, so the short trench shows from the start.
			Placement->MapTest_SetCursorOverride(M_TrenchPath[0]);
			const bool bClicked = ClickTrainingItemWidget(FieldTrenchOption, true);
			Check(bClicked && Placement->GetIsPlacing(), TEXT("trench_menu_click_starts_placement"),
			      FString::Printf(TEXT("item_widget_found=%d placing=%d"), bClicked ? 1 : 0,
			                      Placement->GetIsPlacing() ? 1 : 0));
			if (not Placement->GetIsPlacing())
			{
				// Without the widget the rest of the trench is still tested through the controller.
				Controller->StartFieldTrenchPlacement(Trainer, CostPerPiece);
			}
			const int32 HoverPieceCount = Placement->MapTest_GetPlannedPieces().Num();
			Check(not Placement->GetIsDrawing() && HoverPieceCount >= 3 && IsValid(Placement->MapTest_GetPreviewTrench()),
			      TEXT("trench_shows_short_trench_before_first_click"),
			      FString::Printf(TEXT("pieces=%d drawing=%d"), HoverPieceCount, Placement->GetIsDrawing() ? 1 : 0));
			Check(not Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath[0]) && Placement->GetIsDrawing(),
			      TEXT("trench_first_click_starts_drawing"), M_TrenchPath[0].ToCompactString());
			// The mouse has not moved from the start: the short trench stays up instead of vanishing.
			const int32 FirstClickPieceCount = Placement->MapTest_GetPlannedPieces().Num();
			Check(FirstClickPieceCount >= 3, TEXT("trench_short_trench_stays_after_first_click"),
			      FString::Printf(TEXT("pieces=%d"), FirstClickPieceCount));
			++M_PhaseStep;
			return;
		}
	case 2:
		{
			// The trench follows the cursor along the path, a step every frame.
			SamplePlacementPanel(*Controller);
			const float HalfPathLength = GetPathLength(M_TrenchPath) * 0.5f;
			const bool bWasBeforeHalf = M_TrenchCursorDistance < HalfPathLength;
			M_TrenchCursorDistance = FMath::Min(M_TrenchCursorDistance + TrenchCursorStep, GetPathLength(M_TrenchPath));
			if (bWasBeforeHalf && M_TrenchCursorDistance >= HalfPathLength)
			{
				// Halfway the trench is still being drawn: the placement panel shows beside it.
				constexpr bool bFocusCamera = false;
				ScheduleCapture(TEXT("7_trench_drawn_with_placement_panel"),
				                GetPointAlongPath(M_TrenchPath, M_TrenchCursorDistance), 0.f, bFocusCamera);
			}
			Placement->MapTest_SetCursorOverride(GetPointAlongPath(M_TrenchPath, M_TrenchCursorDistance));
			if (M_TrenchCursorDistance >= GetPathLength(M_TrenchPath))
			{
				++M_PhaseStep;
			}
			return;
		}
	case 3:
		{
			const TArray<FFieldTrenchPiecePlacement> Plan = Placement->MapTest_GetPlannedPieces();
			const bool bHasBend = Plan.ContainsByPredicate([](const FFieldTrenchPiecePlacement& Piece)
			{
				return Piece.Piece == EFieldTrenchPiece::Bend_15 || Piece.Piece == EFieldTrenchPiece::Bend_30 ||
					Piece.Piece == EFieldTrenchPiece::Bend_45 || Piece.Piece == EFieldTrenchPiece::Corner_90;
			});
			const bool bCapped = Plan.Num() >= 4 && Plan[0].Piece == EFieldTrenchPiece::End &&
				Plan.Last().Piece == EFieldTrenchPiece::End;
			Check(GetWorld()->IsPaused(), TEXT("trench_drawn_during_game_pause"));
			Check(bCapped && bHasBend, TEXT("trench_follows_the_cursor_with_caps_and_a_bend"),
			      FString::Printf(TEXT("pieces=%d length_cm=%.0f bend=%d"), Plan.Num(),
			                      FieldTrenchLayout::GetTotalLengthCm(Plan), bHasBend ? 1 : 0));
			M_ExpectedTrenchRadixite = Plan.Num() * CostPerPiece.FindRef(ERTSResourceType::Resource_Radixite);
			M_RadixiteBeforeTrench = GetResourceAmount(ERTSResourceType::Resource_Radixite);
			CheckPlacementPanelClear(*Controller, TEXT("trench"));
			const bool bConfirmed = Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath.Last());
			M_TestTrench = Placement->MapTest_GetLastConfirmedTrench();
			Check(bConfirmed && M_TestTrench.IsValid() && not Placement->GetIsPlacing(),
			      TEXT("trench_second_click_confirms"));
			Placement->MapTest_SetCursorOverride(TOptional<FVector>());
			if (not M_TestTrench.IsValid())
			{
				Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
				Finish();
				return;
			}
			M_PhaseMarkSeconds = GetWorld()->GetRealTimeSeconds();
			++M_PhaseStep;
			return;
		}
	case 4:
		{
			const ARTSFieldTrench* Trench = M_TestTrench.Get();
			if (Controller->GetIsGameOnPause())
			{
				if (GetWorld()->GetRealTimeSeconds() - M_PhaseMarkSeconds < PauseSeconds)
				{
					return;
				}
				Check(GetWorld()->IsPaused() && IsValid(Trench) && Trench->GetBuiltPieceCount() == 0
				      && GetResourceAmount(ERTSResourceType::Resource_Radixite) == M_RadixiteBeforeTrench,
				      TEXT("paused_trench_waits_to_dig_and_charge"));
				Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
				ScheduleCapture(TEXT("FieldTrench_Digging"), M_TrenchPath[1], 2.f);
				return;
			}
			if (not IsValid(Trench) || Trench->GetBuiltPieceCount() < Trench->GetPieceCount())
			{
				return;
			}
			const int32 Spent = M_RadixiteBeforeTrench - GetResourceAmount(ERTSResourceType::Resource_Radixite);
			Check(Spent == M_ExpectedTrenchRadixite, TEXT("trench_dug_and_paid_per_piece"),
			      FString::Printf(TEXT("pieces=%d spent=%d expected=%d after=%.1fs"), Trench->GetPieceCount(), Spent,
			                      M_ExpectedTrenchRadixite, GetPhaseSeconds()));
			// The HQ's trench is always the German kit: pallets, never the Soviet logs.
			Check(Trench->GetKit() == EFieldTrenchKit::German && GetAreAllPiecesGermanKit(*Trench),
			      TEXT("player_trench_lays_german_sm_fieldtrench_pieces"),
			      FString::Printf(TEXT("pieces=%d"), Trench->GetPieceCount()));
			ScheduleCapture(TEXT("FieldTrench_Built"), M_TrenchPath[1], 1.f);
			// Almost nothing left: the next trench has to wait for resources.
			const int32 Radixite = GetResourceAmount(ERTSResourceType::Resource_Radixite);
			ResourceManager->PayForCostsNoCheck({{ERTSResourceType::Resource_Radixite, Radixite - TrenchShortfallRadixite}});
			Controller->StartFieldTrenchPlacement(Trainer, CostPerPiece);
			M_TrenchPath = MakePath(HQ->GetActorRotation().Yaw + 180.f);
			Placement->MapTest_SetCursorOverride(M_TrenchPath[0]);
			(void)Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath[0]);
			Placement->MapTest_SetCursorOverride(M_TrenchPath[1]);
			++M_PhaseStep;
			return;
		}
	case 5:
		{
			// One frame later the trench has followed the cursor to the end of the first leg.
			Check(Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath[1]), TEXT("trench_without_resources_confirmed"));
			M_TestTrench = Placement->MapTest_GetLastConfirmedTrench();
			Placement->MapTest_SetCursorOverride(TOptional<FVector>());
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
			++M_PhaseStep;
			return;
		}
	case 6:
		{
			if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < TrenchWaitForResourcesSeconds)
			{
				return;
			}
			const ARTSFieldTrench* Trench = M_TestTrench.Get();
			Check(IsValid(Trench) && Trench->GetIsWaitingForResources() && Trench->GetBuiltPieceCount() == 0,
			      TEXT("trench_waits_while_the_player_cannot_pay"),
			      FString::Printf(TEXT("built=%d radixite=%d"), IsValid(Trench) ? Trench->GetBuiltPieceCount() : -1,
			                      GetResourceAmount(ERTSResourceType::Resource_Radixite)));
			GivePlayerResources();
			++M_PhaseStep;
			return;
		}
	case 7:
		{
			const ARTSFieldTrench* Trench = M_TestTrench.Get();
			if (IsValid(Trench) && Trench->GetBuiltPieceCount() == 0)
			{
				return;
			}
			Check(IsValid(Trench) && not Trench->GetIsWaitingForResources(), TEXT("trench_digs_on_once_resources_come_in"));
			// A trench that is never confirmed goes with the placement.
			M_TrenchCountBeforeCancel = CountFieldTrenches();
			Controller->StartFieldTrenchPlacement(Trainer, CostPerPiece);
			M_TrenchPath = MakePath(HQ->GetActorRotation().Yaw + 90.f);
			Placement->MapTest_SetCursorOverride(M_TrenchPath[0]);
			(void)Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath[0]);
			Placement->MapTest_SetCursorOverride(M_TrenchPath[1]);
			++M_PhaseStep;
			return;
		}
	case 8:
		{
			Check(CountFieldTrenches() == M_TrenchCountBeforeCancel + 1, TEXT("trench_preview_while_drawing"));
			Controller->StopFieldTrenchPlacement();
			Placement->MapTest_SetCursorOverride(TOptional<FVector>());
			++M_PhaseStep;
			return;
		}
	default:
		Check(CountFieldTrenches() == M_TrenchCountBeforeCancel && not Placement->GetIsPlacing(),
		      TEXT("trench_cancel_removes_only_the_unconfirmed_trench"),
		      FString::Printf(TEXT("trenches=%d expected=%d"), CountFieldTrenches(), M_TrenchCountBeforeCancel));
		Finish();
		return;
	}
}

void UFieldDefenseTestSubsystem::CheckPlanStartsOnAnchor(
	const FFieldTrenchAnchorHandle& Anchor,
	const TArray<FFieldTrenchPiecePlacement>& Plan,
	const FString& Description)
{
	using namespace FieldDefenseTestPrivate;
	const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	if (not IsValid(AnchorComponent) || Plan.Num() < 2)
	{
		Check(false, Description, FString::Printf(TEXT("anchor=%d pieces=%d"), IsValid(AnchorComponent) ? 1 : 0,
		                                          Plan.Num()));
		return;
	}
	// The first piece joins the anchor's port with one of its ports, lying on it and facing back into the anchor.
	// A straight or a bend turning to a smaller yaw enters by its first port; a bend turning the other way by its
	// second, whose origin is then at the far end.
	const FFieldTrenchOpenPort& Port = AnchorComponent->GetAnchorPort(Anchor.AnchorIndex);
	float LocationError = TNumericLimits<float>::Max();
	float YawError = TNumericLimits<float>::Max();
	for (int32 PortIndex = 0; PortIndex < FieldTrenchLayout::GetPieceDefinition(Plan[0].Piece).Ports.Num(); ++PortIndex)
	{
		const TOptional<FFieldTrenchOpenPort> PiecePort = FieldTrenchLayout::GetPlacedPort(Plan[0], PortIndex);
		const float PortLocationError = PiecePort.IsSet()
			? static_cast<float>(FVector2D::Distance(PiecePort->Location, Port.Location))
			: TNumericLimits<float>::Max();
		if (PortLocationError < LocationError)
		{
			LocationError = PortLocationError;
			YawError = FMath::Abs(FRotator::NormalizeAxis(PiecePort->Yaw - FieldTrenchLayout::GetReversedPort(Port).Yaw));
		}
	}
	const bool bJoined = Plan[0].Piece != EFieldTrenchPiece::End && Plan.Last().Piece == EFieldTrenchPiece::End &&
		LocationError < AnchorTolerance && YawError < AnchorTolerance;
	Check(bJoined, Description, FString::Printf(
		      TEXT("pieces=%d first=%s last=%s location_error=%.2f yaw_error=%.2f"), Plan.Num(),
		      *UEnum::GetValueAsString(Plan[0].Piece), *UEnum::GetValueAsString(Plan.Last().Piece), LocationError,
		      YawError));
}

void UFieldDefenseTestSubsystem::CheckPlanDoesNotFoldBack(
	const TArray<FFieldTrenchPiecePlacement>& Plan,
	const FString& Description)
{
	using namespace FieldDefenseTestPrivate;
	const int32 CornerCount = Plan.FilterByPredicate([](const FFieldTrenchPiecePlacement& Piece)
	{
		return Piece.Piece == EFieldTrenchPiece::Corner_90;
	}).Num();
	float ClosestGapCm = TNumericLimits<float>::Max();
	for (int32 PieceIndex = 0; PieceIndex < Plan.Num(); ++PieceIndex)
	{
		for (int32 LaterIndex = PieceIndex + FoldBackPieceGap; LaterIndex < Plan.Num(); ++LaterIndex)
		{
			ClosestGapCm = FMath::Min(ClosestGapCm, static_cast<float>(
				FVector::Dist2D(Plan[PieceIndex].Location, Plan[LaterIndex].Location)));
		}
	}
	Check(Plan.Num() >= 2 && CornerCount == 0 && ClosestGapCm >= FoldBackMinimumGapCm, Description,
	      FString::Printf(TEXT("pieces=%d corners=%d closest_gap=%.0f"), Plan.Num(), CornerCount,
	                      ClosestGapCm == TNumericLimits<float>::Max() ? -1.f : ClosestGapCm));
}

void UFieldDefenseTestSubsystem::CheckAnchorMarker(
	const UFieldTrenchPlacementComponent& Placement,
	const FFieldTrenchAnchorHandle& Anchor,
	const bool bIsJoinedExpected,
	const FString& Description)
{
	using namespace FieldDefenseTestPrivate;
	const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	const TArray<FFieldTrenchAnchorMarker>& Markers = Placement.MapTest_GetAnchorMarkers();
	const FVector AnchorLocation = IsValid(AnchorComponent)
		? AnchorComponent->GetAnchorLocation(Anchor.AnchorIndex)
		: FVector::ZeroVector;
	const FFieldTrenchAnchorMarker* Marker = IsValid(AnchorComponent)
		? Markers.FindByPredicate([&AnchorLocation](const FFieldTrenchAnchorMarker& Candidate)
		{
			return FVector::Dist2D(Candidate.Location, AnchorLocation) < AnchorTolerance;
		})
		: nullptr;
	const int32 JoinedCount = Markers.FilterByPredicate([](const FFieldTrenchAnchorMarker& Candidate)
	{
		return Candidate.bIsJoined;
	}).Num();
	const int32 VisibleCount = Placement.MapTest_GetVisibleAnchorMarkerCount();
	const bool bIsAboveAnchor = Marker != nullptr && Marker->Location.Z > AnchorLocation.Z;
	const bool bIsJoinedRight = Marker != nullptr && Marker->bIsJoined == bIsJoinedExpected &&
		JoinedCount == (bIsJoinedExpected ? 1 : 0);
	Check(bIsAboveAnchor && bIsJoinedRight && VisibleCount == Markers.Num(), Description,
	      FString::Printf(TEXT("markers=%d visible=%d joined=%d found=%d above=%d"), Markers.Num(), VisibleCount,
	                      JoinedCount, Marker != nullptr ? 1 : 0, bIsAboveAnchor ? 1 : 0));
}

void UFieldDefenseTestSubsystem::CheckSellingAnchoredPiece()
{
	ARTSFieldTrench* Trench = M_TestTrench.Get();
	if (not IsValid(Trench) || Trench->GetPieces().IsEmpty())
	{
		Check(false, TEXT("anchored_trench_there_to_sell_from"));
		return;
	}
	// The first piece is the one on the pit's anchor.
	FFieldTrenchPieceSale Plan;
	const bool bPlanned = Trench->PlanPieceSale(0, Plan);
	const int32 PiecesBefore = Trench->GetPieceCount();
	FRTSSellQuote Quote;
	const bool bSold = bPlanned && RTSSellRules::ExecuteSale(RTSSellRules::ResolveSellTarget(Trench),
	                                                         Trench->GetPieces()[0].Component.Get(), Quote);
	Check(bSold && Quote.Kind == ERTSSellTargetKind::FieldTrenchPiece, TEXT("anchored_trench_piece_sold"),
	      FString::Printf(TEXT("planned=%d refusal=%d"), bPlanned ? 1 : 0, static_cast<int32>(Quote.Refusal)));
	const UFieldTrenchAnchorComponent* Anchor = M_TestAnchor.Get();
	Check(IsValid(Anchor) && Anchor->GetIsAnchorFree(0) && not Anchor->GetIsAnchorJoined(0) && not GetIsNeckShown(),
	      TEXT("sold_anchored_piece_frees_the_anchor_and_hides_the_neck"));
	const ARTSFieldTrench* Rest = M_TestTrench.Get();
	const int32 ExpectedPieces = PiecesBefore - Plan.GetRemovedPieceCount() + Plan.NewCaps.Num();
	const bool bRestCapped = Plan.bRemovesWholeTrench
		                         ? not IsValid(Rest) || Rest->IsActorBeingDestroyed()
		                         : IsValid(Rest) && Rest->GetPieceCount() == ExpectedPieces && Plan.NewCaps.Num() == 1 &&
		                         not Rest->GetStartAnchor().IsSet() && Rest->GetBuiltPieceCount() == Rest->GetPieceCount();
	Check(bRestCapped, TEXT("sold_anchored_piece_caps_the_rest"),
	      FString::Printf(TEXT("whole=%d pieces=%d expected=%d caps=%d"), Plan.bRemovesWholeTrench ? 1 : 0,
	                      IsValid(Rest) ? Rest->GetPieceCount() : -1, ExpectedPieces, Plan.NewCaps.Num()));
}

bool UFieldDefenseTestSubsystem::GetIsNeckShown() const
{
	const UFieldTrenchAnchorComponent* Anchor = M_TestAnchor.Get();
	return GetIsNeckShownOn(IsValid(Anchor) ? Anchor->GetOwner() : nullptr);
}

bool UFieldDefenseTestSubsystem::GetIsNeckShownOn(const AActor* AnchorOwner)
{
	if (not IsValid(AnchorOwner))
	{
		return false;
	}
	TArray<UStaticMeshComponent*> MeshComponents;
	AnchorOwner->GetComponents(MeshComponents);
	return MeshComponents.ContainsByPredicate([](const UStaticMeshComponent* MeshComponent)
	{
		return IsValid(MeshComponent) && IsValid(MeshComponent->GetStaticMesh()) && MeshComponent->IsVisible() &&
			MeshComponent->GetStaticMesh()->GetName().Contains(TEXT("TrenchNeck"));
	});
}

void UFieldDefenseTestSubsystem::TickLayingAnchoredTrench()
{
	using namespace FieldDefenseTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	const ANomadicVehicle* HQ = M_HQ.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (not IsValid(Trainer) || not IsValid(HQ) || not IsValid(Placement))
	{
		Check(false, TEXT("anchor_trench_setup"), TEXT("the HQ, its trainer or the trench placement is missing"));
		Finish();
		return;
	}
	const TMap<ERTSResourceType, int32> CostPerPiece = {
		{ERTSResourceType::Resource_Radixite, DeveloperSettings::GameBalance::UnitCosts::Bxps::GerFieldTrench_RadixitePerPiece}
	};
	auto OnGround = [this, HQ](const FVector2D& Point)
	{
		FVector Ground;
		return GetGroundAt(Point, Ground) ? Ground : FVector(Point, HQ->GetActorLocation().Z);
	};
	auto MoveCursorAlongPath = [this, Placement]()
	{
		M_TrenchCursorDistance = FMath::Min(M_TrenchCursorDistance + TrenchCursorStep, GetPathLength(M_TrenchPath));
		Placement->MapTest_SetCursorOverride(GetPointAlongPath(M_TrenchPath, M_TrenchCursorDistance));
		return M_TrenchCursorDistance >= GetPathLength(M_TrenchPath);
	};
	const UFieldTrenchAnchorComponent* Anchor = M_TestAnchor.Get();
	switch (M_PhaseStep)
	{
	case 0:
		{
			const bool bPlaced = PlacePitAtValidSpot(M_PhaseSpot, AnchorPitOption);
			Check(bPlaced, TEXT("anchor_pit_planned"), M_PhaseSpot.ToCompactString());
			if (not bPlaced)
			{
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	case 1:
		{
			ABuildingExpansion* Pit = FindPitNear(M_PhaseSpot);
			if (not IsValid(Pit) || Pit->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
			{
				return;
			}
			M_PhasePit = Pit;
			UFieldTrenchAnchorComponent* PitAnchor = Pit->FindComponentByClass<UFieldTrenchAnchorComponent>();
			M_TestAnchor = PitAnchor;
			const bool bHasAnchor = IsValid(PitAnchor) && PitAnchor->GetAreAnchorsAvailable() &&
				PitAnchor->GetAnchorCount() == 1;
			Check(bHasAnchor, TEXT("built_anchor_pit_offers_its_rear_anchor"),
			      FString::Printf(TEXT("component=%d anchors=%d"), IsValid(PitAnchor) ? 1 : 0,
			                      IsValid(PitAnchor) ? PitAnchor->GetAnchorCount() : 0));
			if (not bHasAnchor)
			{
				Finish();
				return;
			}
			const FVector ExpectedSocket = Pit->GetActorTransform().TransformPosition(AnchorPitRearSocket);
			const float SocketError = FVector::Dist2D(PitAnchor->GetAnchorLocation(0), ExpectedSocket);
			Check(SocketError < AnchorTolerance && PitAnchor->GetOwningPlayer() == 1 &&
			      PitAnchor->GetAnchorSocketName(0) == FName(TEXT("TrenchPort_Rear")) && not GetIsNeckShown(),
			      TEXT("anchor_on_the_rear_socket_with_its_neck_hidden"),
			      FString::Printf(TEXT("socket_error=%.2f player=%d neck_shown=%d"), SocketError,
			                      PitAnchor->GetOwningPlayer(), GetIsNeckShown() ? 1 : 0));
			// Out of the pit's rear, then over to the HQ, where the player may build.
			const FFieldTrenchOpenPort& Port = PitAnchor->GetAnchorPort(0);
			const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Port.Yaw)), FMath::Sin(FMath::DegreesToRadians(Port.Yaw)));
			const FVector2D Clicked = Port.Location + Out * AnchorClickOffset;
			const FVector2D Bend = Port.Location + Out * TrenchFirstLegLength;
			const FVector2D TowardsHQ = Bend + (FVector2D(HQ->GetActorLocation()) - Bend).GetSafeNormal() *
				TrenchSecondLegLength;
			M_TrenchPath = {OnGround(Clicked), OnGround(Bend), OnGround(TowardsHQ)};
			M_TrenchCursorDistance = 0.f;
			Controller->StartFieldTrenchPlacement(Trainer, CostPerPiece);
			Placement->MapTest_SetCursorOverride(M_TrenchPath[0]);
			Check(not Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath[0]) && Placement->GetIsDrawing(),
			      TEXT("anchor_trench_first_click_near_anchor"));
			// First over the pit itself, behind the anchor.
			Placement->MapTest_SetCursorOverride(OnGround(Port.Location - Out * AnchorClickOffset));
			++M_PhaseStep;
			return;
		}
	case 2:
		{
			if (M_TrenchCursorDistance == 0.f && IsValid(Anchor))
			{
				const FFieldTrenchOpenPort& Port = Anchor->GetAnchorPort(0);
				const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Port.Yaw)),
				                    FMath::Sin(FMath::DegreesToRadians(Port.Yaw)));
				const TArray<FFieldTrenchPiecePlacement> Plan = Placement->MapTest_GetPlannedPieces();
				const bool bIntoPit = Plan.ContainsByPredicate([&Port, &Out](const FFieldTrenchPiecePlacement& Piece)
				{
					return FVector2D::DotProduct(FVector2D(Piece.Location) - Port.Location, Out) < -AnchorTolerance;
				});
				Check(not bIntoPit, TEXT("mouse_behind_the_anchor_plans_nothing_into_the_pit"),
				      FString::Printf(TEXT("pieces=%d"), Plan.Num()));
			}
			if (MoveCursorAlongPath())
			{
				++M_PhaseStep;
			}
			return;
		}
	case 3:
		{
			Check(Placement->MapTest_GetPlanAnchor().Get() == Anchor, TEXT("first_click_near_anchor_snaps_start"));
			CheckAnchorMarker(*Placement, {M_TestAnchor, 0}, true, TEXT("start_anchor_shows_the_joined_sphere"));
			Check(Placement->MapTest_GetAnchorMarkers().Num() == 1, TEXT("trench_from_the_only_anchor_shows_one_sphere"),
			      FString::Printf(TEXT("markers=%d"), Placement->MapTest_GetAnchorMarkers().Num()));
			CheckPlanStartsOnAnchor({M_TestAnchor, 0}, Placement->MapTest_GetPlannedPieces(),
			                        TEXT("start_snapped_plan_leaves_the_anchor"));
			const bool bConfirmed = Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath.Last());
			M_TestTrench = Placement->MapTest_GetLastConfirmedTrench();
			Placement->MapTest_SetCursorOverride(TOptional<FVector>());
			Check(bConfirmed && M_TestTrench.IsValid() && IsValid(Anchor) && not Anchor->GetIsAnchorFree(0) &&
			      not Anchor->GetIsAnchorJoined(0), TEXT("confirmed_trench_claims_the_anchor"));
			if (not M_TestTrench.IsValid())
			{
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	case 4:
		{
			const ARTSFieldTrench* Trench = M_TestTrench.Get();
			if (IsValid(Trench) && Trench->GetBuiltPieceCount() == 0)
			{
				return;
			}
			Check(IsValid(Anchor) && Anchor->GetIsAnchorJoined(0) && GetIsNeckShown(),
			      TEXT("neck_shows_once_the_first_piece_is_dug"));
			if (IsValid(Trench))
			{
				// Until 2026-11-27 the German pieces had empty LODs 1-3 and were invisible from the RTS camera.
				CheckTrenchPiecesDrawable(*Trench, TEXT("anchored"));
			}
			if (IsValid(Anchor))
			{
				ScheduleCapture(TEXT("TrenchAnchor_Joined"), Anchor->GetAnchorLocation(0), 1.f);
			}
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
			++M_PhaseStep;
			return;
		}
	case 5:
		{
			// Leaves time for the capture before the trench goes; only a fully dug trench is sold from.
			const ARTSFieldTrench* DugTrench = M_TestTrench.Get();
			if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < AnchorCaptureSeconds ||
				(IsValid(DugTrench) && DugTrench->GetBuiltPieceCount() < DugTrench->GetPieceCount()))
			{
				return;
			}
			CheckSellingAnchoredPiece();
			if (ARTSFieldTrench* Trench = M_TestTrench.Get())
			{
				Trench->Destroy();
			}
			++M_PhaseStep;
			return;
		}
	case 6:
		{
			Check(IsValid(Anchor) && Anchor->GetIsAnchorFree(0) && not GetIsNeckShown(),
			      TEXT("removed_trench_frees_the_anchor_and_hides_the_neck"));
			if (not IsValid(Anchor))
			{
				Finish();
				return;
			}
			// A trench started away from the pit, drawn across in front of it and stopped beside its anchor.
			const FFieldTrenchOpenPort& Port = Anchor->GetAnchorPort(0);
			const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Port.Yaw)), FMath::Sin(FMath::DegreesToRadians(Port.Yaw)));
			const FVector2D LeftOfOut(-Out.Y, Out.X);
			const bool bIsHQOnTheLeft = FVector2D::DotProduct(FVector2D(HQ->GetActorLocation()) - Port.Location,
			                                                  LeftOfOut) >= 0.f;
			const FVector2D Side = bIsHQOnTheLeft ? LeftOfOut : -LeftOfOut;
			const FVector2D Start = Port.Location + Out * CrossingDragStartOut + Side * CrossingDragStartSide;
			const FVector2D Pass = Port.Location + Out * CrossingDragPassOut;
			const FVector2D End = Port.Location + Out * CrossingDragEndOut + Side * CrossingDragEndSide;
			M_TrenchPath = {OnGround(Start), OnGround(Pass), OnGround(End)};
			M_TrenchCursorDistance = 0.f;
			Controller->StartFieldTrenchPlacement(Trainer, CostPerPiece);
			Placement->MapTest_SetCursorOverride(M_TrenchPath[0]);
			Check(not Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath[0]) && Placement->GetIsDrawing() &&
			      not Placement->MapTest_GetPlanAnchor().IsSet(), TEXT("free_start_away_from_anchor"));
			CheckAnchorMarker(*Placement, {M_TestAnchor, 0}, false, TEXT("anchor_in_range_shows_a_sphere_before_the_snap"));
			++M_PhaseStep;
			return;
		}
	case 7:
		{
			if (MoveCursorAlongPath())
			{
				++M_PhaseStep;
			}
			return;
		}
	case 8:
		{
			Check(Placement->MapTest_GetPlanAnchor().Get() == Anchor, TEXT("mouse_near_anchor_snaps_the_end"));
			CheckAnchorMarker(*Placement, {M_TestAnchor, 0}, true, TEXT("snapped_end_anchor_shows_the_joined_sphere"));
			// Planned from the anchor out: the anchor end comes first and the free start gets the cap.
			const TArray<FFieldTrenchPiecePlacement> Plan = Placement->MapTest_GetPlannedPieces();
			CheckPlanStartsOnAnchor({M_TestAnchor, 0}, Plan, TEXT("end_snapped_plan_is_laid_from_the_anchor"));
			CheckPlanDoesNotFoldBack(Plan, TEXT("end_snapped_plan_curves_into_the_anchor_without_a_knot"));
			if (not Plan.IsEmpty())
			{
				const float CapToClick = FVector::Dist2D(Plan.Last().Location, M_TrenchPath[0]);
				Check(CapToClick < TrenchFirstLegLength * 0.5f, TEXT("free_end_cap_near_the_first_click"),
				      FString::Printf(TEXT("cap_to_click=%.0f"), CapToClick));
			}
			const bool bConfirmed = Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath.Last());
			M_TestTrench = Placement->MapTest_GetLastConfirmedTrench();
			Placement->MapTest_SetCursorOverride(TOptional<FVector>());
			Check(bConfirmed && M_TestTrench.IsValid() && IsValid(Anchor) && not Anchor->GetIsAnchorFree(0),
			      TEXT("end_snapped_trench_claims_the_anchor"));
			Check(Placement->MapTest_GetAnchorMarkers().IsEmpty() && Placement->MapTest_GetVisibleAnchorMarkerCount() == 0,
			      TEXT("anchor_spheres_hide_once_the_trench_is_placed"),
			      FString::Printf(TEXT("markers=%d visible=%d"), Placement->MapTest_GetAnchorMarkers().Num(),
			                      Placement->MapTest_GetVisibleAnchorMarkerCount()));
			if (not M_TestTrench.IsValid())
			{
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	case 9:
		{
			const ARTSFieldTrench* Trench = M_TestTrench.Get();
			if (IsValid(Trench) && Trench->GetBuiltPieceCount() == 0)
			{
				return;
			}
			Check(IsValid(Anchor) && Anchor->GetIsAnchorJoined(0) && GetIsNeckShown(),
			      TEXT("end_snapped_trench_opens_the_neck"));
			if (IsValid(Anchor))
			{
				ScheduleCapture(TEXT("TrenchAnchor_EndJoined"), Anchor->GetAnchorLocation(0), 1.f);
			}
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
			++M_PhaseStep;
			return;
		}
	case 10:
		{
			if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < AnchorCaptureSeconds)
			{
				return;
			}
			const ARTSFieldTrench* Trench = M_TestTrench.Get();
			M_TrenchPieceCountBeforePitLoss = IsValid(Trench) ? Trench->GetPieceCount() : 0;
			// Sold the way the sell mode sells it: the trench joined to it must close its end as for a lost pit.
			FRTSSellQuote PaidQuote;
			const bool bSold = M_PhasePit.IsValid() && RTSSellRules::ExecuteSale(M_PhasePit.Get(), PaidQuote);
			Check(bSold && PaidQuote.Kind == ERTSSellTargetKind::FieldDefense, TEXT("anchor_pit_sold"),
			      FString::Printf(TEXT("refusal=%d"), static_cast<int32>(PaidQuote.Refusal)));
			if (not bSold)
			{
				if (ABuildingExpansion* Pit = M_PhasePit.Get())
				{
					Pit->Destroy();
				}
			}
			++M_PhaseStep;
			return;
		}
	case 11:
		{
			const ARTSFieldTrench* Trench = M_TestTrench.Get();
			const bool bCapped = IsValid(Trench) && Trench->GetPieceCount() == M_TrenchPieceCountBeforePitLoss + 1 &&
				Trench->GetPieces().Last().Placement.Piece == EFieldTrenchPiece::End &&
				Trench->GetPieces().Last().State == EFieldTrenchPieceState::Built &&
				not Trench->GetStartAnchor().IsSet();
			Check(bCapped, TEXT("sold_pit_caps_the_joined_end"),
			      FString::Printf(TEXT("pieces=%d before=%d"), IsValid(Trench) ? Trench->GetPieceCount() : -1,
			                      M_TrenchPieceCountBeforePitLoss));
			// The bunkers stand where the pit stood, facing the HQ. Since the kit was widened (2026-11-09) the pit's
			// capped trench runs right across the Flak 88 bunker's door anchor, and a trench is never laid over
			// another one; it has been checked, so it goes.
			if (ARTSFieldTrench* CappedTrench = M_TestTrench.Get())
			{
				CappedTrench->Destroy();
			}
			SpawnTestBunkers();
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
			++M_PhaseStep;
			return;
		}
	case 12:
		{
			// Placed in the level, a bunker offers its anchors from the tick after its BeginPlay.
			if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < AnchorBunkerSettleSeconds)
			{
				return;
			}
			CollectBunkerAnchors();
			M_BunkerAnchorIndex = 0;
			if (M_BunkerAnchors.IsEmpty())
			{
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	case 13:
		{
			const UFieldTrenchAnchorComponent* BunkerAnchor = M_BunkerAnchors[M_BunkerAnchorIndex].Get();
			if (not IsValid(BunkerAnchor))
			{
				Check(false, TEXT("bunker_anchor_still_there"));
				Finish();
				return;
			}
			// Out of the anchor, straight away from the bunker.
			const FFieldTrenchOpenPort& Port = BunkerAnchor->GetAnchorPort(M_BunkerAnchors[M_BunkerAnchorIndex].AnchorIndex);
			const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Port.Yaw)), FMath::Sin(FMath::DegreesToRadians(Port.Yaw)));
			M_TrenchPath = {OnGround(Port.Location + Out * AnchorClickOffset), OnGround(Port.Location + Out * BunkerTrenchLength)};
			M_TrenchCursorDistance = 0.f;
			Controller->StartFieldTrenchPlacement(Trainer, CostPerPiece);
			Placement->MapTest_SetCursorOverride(M_TrenchPath[0]);
			(void)Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath[0]);
			++M_PhaseStep;
			return;
		}
	case 14:
		{
			if (MoveCursorAlongPath())
			{
				++M_PhaseStep;
			}
			return;
		}
	case 15:
		{
			const FFieldTrenchAnchorHandle& BunkerAnchor = M_BunkerAnchors[M_BunkerAnchorIndex];
			const UFieldTrenchAnchorComponent* AnchorComponent = BunkerAnchor.Get();
			const FString Label = IsValid(AnchorComponent)
				? AnchorComponent->GetOwner()->GetClass()->GetName() + TEXT("_") +
				AnchorComponent->GetAnchorSocketName(BunkerAnchor.AnchorIndex).ToString()
				: FString(TEXT("gone"));
			Check(Placement->MapTest_GetPlanAnchor() == BunkerAnchor, TEXT("bunker_click_snaps_start"), Label);
			CheckPlanStartsOnAnchor(BunkerAnchor, Placement->MapTest_GetPlannedPieces(),
			                        TEXT("bunker_plan_leaves_the_anchor ") + Label);
			if (Placement->MapTest_GetPlannedPieces().IsEmpty() && IsValid(AnchorComponent))
			{
				LogTrenchPathObstacles(*AnchorComponent, BunkerAnchor.AnchorIndex, Label);
			}
			(void)Controller->MapTest_ClickFieldTrenchAt(M_TrenchPath.Last());
			M_BunkerTrenches.Add(Placement->MapTest_GetLastConfirmedTrench());
			Placement->MapTest_SetCursorOverride(TOptional<FVector>());
			++M_BunkerAnchorIndex;
			M_PhaseStep = M_BunkerAnchorIndex < M_BunkerAnchors.Num() ? 13 : 16;
			return;
		}
	case 16:
		{
			const bool bAllDug = not M_BunkerTrenches.ContainsByPredicate([](const TWeakObjectPtr<ARTSFieldTrench>& Trench)
			{
				return Trench.IsValid() && Trench->GetBuiltPieceCount() < Trench->GetPieceCount();
			});
			if (not bAllDug)
			{
				return;
			}
			int32 ClaimedAnchors = 0;
			for (const FFieldTrenchAnchorHandle& BunkerAnchor : M_BunkerAnchors)
			{
				const UFieldTrenchAnchorComponent* AnchorComponent = BunkerAnchor.Get();
				ClaimedAnchors += IsValid(AnchorComponent) && not AnchorComponent->GetIsAnchorFree(BunkerAnchor.AnchorIndex)
					? 1
					: 0;
			}
			Check(ClaimedAnchors == M_BunkerAnchors.Num() && M_BunkerTrenches.Num() == M_BunkerAnchors.Num(),
			      TEXT("every_bunker_anchor_has_its_dug_trench"),
			      FString::Printf(TEXT("claimed=%d anchors=%d trenches=%d"), ClaimedAnchors, M_BunkerAnchors.Num(),
			                      M_BunkerTrenches.Num()));
			// Reused to take the bunkers' pictures one after the other: the camera moves when one is asked for.
			M_BunkerAnchorIndex = 0;
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds() - AnchorCaptureSeconds;
			++M_PhaseStep;
			return;
		}
	default:
		{
			if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < AnchorCaptureSeconds)
			{
				return;
			}
			if (not M_TestBunkers.IsValidIndex(M_BunkerAnchorIndex))
			{
				Finish();
				return;
			}
			if (const AActor* Bunker = M_TestBunkers[M_BunkerAnchorIndex].Get())
			{
				ScheduleCapture(TEXT("TrenchAnchor_") + Bunker->GetClass()->GetName(), Bunker->GetActorLocation(), 1.f);
			}
			++M_BunkerAnchorIndex;
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
			return;
		}
	}
}

void UFieldDefenseTestSubsystem::SpawnTestBunkers()
{
	using namespace FieldDefenseTestPrivate;
	const ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(HQ))
	{
		return;
	}
	// Facing the HQ, so the front anchors lead into the build radius; the second bunker beside and ahead of the first.
	const FVector2D Spot(M_PhaseSpot);
	const FVector2D ToHQ = (FVector2D(HQ->GetActorLocation()) - Spot).GetSafeNormal();
	const FVector2D Side(-ToHQ.Y, ToHQ.X);
	const FRotator FacingHQ(0.f, FMath::RadiansToDegrees(FMath::Atan2(ToHQ.Y, ToHQ.X)), 0.f);
	const FVector2D Spots[] = {Spot, Spot + ToHQ * BunkerSpacingTowardsHQ + Side * BunkerSpacingSideways};
	for (int32 BunkerIndex = 0; BunkerIndex < UE_ARRAY_COUNT(TestBunkers); ++BunkerIndex)
	{
		UClass* BunkerClass = LoadClass<AActor>(nullptr, TestBunkers[BunkerIndex].ClassPath);
		FVector Ground;
		if (not IsValid(BunkerClass) || not GetGroundAt(Spots[BunkerIndex], Ground))
		{
			Check(false, TEXT("bunker_spawned"), TestBunkers[BunkerIndex].ClassPath);
			continue;
		}
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Bunker = GetWorld()->SpawnActor<AActor>(BunkerClass, FTransform(FacingHQ, Ground), SpawnParameters);
		Check(IsValid(Bunker), TEXT("bunker_spawned"), TestBunkers[BunkerIndex].ClassPath);
		M_TestBunkers.Add(Bunker);
	}
}

void UFieldDefenseTestSubsystem::CollectBunkerAnchors()
{
	using namespace FieldDefenseTestPrivate;
	M_BunkerAnchors.Reset();
	for (int32 BunkerIndex = 0; BunkerIndex < M_TestBunkers.Num(); ++BunkerIndex)
	{
		const AActor* Bunker = M_TestBunkers[BunkerIndex].Get();
		UFieldTrenchAnchorComponent* Anchors = IsValid(Bunker)
			? Bunker->FindComponentByClass<UFieldTrenchAnchorComponent>()
			: nullptr;
		const FTestBunker& Expected = TestBunkers[BunkerIndex];
		const bool bOffersAnchors = IsValid(Anchors) && Anchors->GetAreAnchorsAvailable() &&
			Anchors->GetAnchorCount() == UE_ARRAY_COUNT(Expected.Ports) && Anchors->GetOwningPlayer() == 1;
		Check(bOffersAnchors, TEXT("placed_bunker_offers_its_anchors"),
		      FString::Printf(TEXT("%s component=%d available=%d anchors=%d player=%d"), Expected.ClassPath,
		                      IsValid(Anchors) ? 1 : 0, IsValid(Anchors) && Anchors->GetAreAnchorsAvailable() ? 1 : 0,
		                      IsValid(Anchors) ? Anchors->GetAnchorCount() : 0,
		                      IsValid(Anchors) ? Anchors->GetOwningPlayer() : -1));
		if (not bOffersAnchors)
		{
			continue;
		}
		for (int32 AnchorIndex = 0; AnchorIndex < Anchors->GetAnchorCount(); ++AnchorIndex)
		{
			const FName SocketName = Anchors->GetAnchorSocketName(AnchorIndex);
			const FTestBunkerPort* Port = Algo::FindByPredicate(Expected.Ports, [SocketName](const FTestBunkerPort& Candidate)
			{
				return SocketName == Candidate.SocketName;
			});
			const FVector ExpectedLocation = Port != nullptr
				? Bunker->GetActorTransform().TransformPosition(Port->Location)
				: FVector::ZeroVector;
			const float LocationError = FVector::Dist2D(Anchors->GetAnchorLocation(AnchorIndex), ExpectedLocation);
			const float YawError = Port != nullptr
				? FMath::Abs(FRotator::NormalizeAxis(Anchors->GetAnchorPort(AnchorIndex).Yaw -
					(Bunker->GetActorRotation().Yaw + Port->Yaw)))
				: 180.f;
			Check(Port != nullptr && LocationError < AnchorTolerance && YawError < AnchorTolerance,
			      TEXT("bunker_anchor_on_its_socket"),
			      FString::Printf(TEXT("%s %s location_error=%.2f yaw_error=%.2f"), Expected.ClassPath,
			                      *SocketName.ToString(), LocationError, YawError));
			M_BunkerAnchors.Add({Anchors, AnchorIndex});
		}
	}
}

void UFieldDefenseTestSubsystem::TickDiggingEnemyBaseTrenches()
{
	using namespace FieldDefenseTestPrivate;
	switch (M_PhaseStep)
	{
	case 0:
		if (not FindEnemyTestBaseCentre())
		{
			Check(false, TEXT("enemy_base_ground_found"), TEXT("no flat ground away from the HQ"));
			Finish();
			return;
		}
		SpawnSovietTestPits();
		M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
		++M_PhaseStep;
		return;
	case 1:
		// Placed in the level, a pit offers its anchor from the tick after its BeginPlay.
		if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < AnchorBunkerSettleSeconds)
		{
			return;
		}
		CollectSovietPitAnchors();
		StartEnemyBaseTrenches();
		++M_PhaseStep;
		return;
	case 2:
		WatchHiddenPlannedPieces();
		if (GetAreEnemyTrenchesDug())
		{
			CheckEnemyBaseTrenches();
			M_SovietPitIndex = 0;
			M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds() - AnchorCaptureSeconds;
			++M_PhaseStep;
		}
		return;
	default:
		break;
	}
	// One picture per pit, then one of the whole base; the camera moves when one is asked for.
	if (GetWorld()->GetTimeSeconds() - M_PhaseMarkSeconds < AnchorCaptureSeconds)
	{
		return;
	}
	if (M_SovietPitIndex > M_SovietPits.Num())
	{
		Finish();
		return;
	}
	const AActor* Pit = M_SovietPits.IsValidIndex(M_SovietPitIndex) ? M_SovietPits[M_SovietPitIndex].Get() : nullptr;
	if (IsValid(Pit))
	{
		ScheduleCapture(TEXT("EnemyTrench_") + Pit->GetClass()->GetName(), Pit->GetActorLocation(), 1.f);
	}
	else if (M_SovietPitIndex == M_SovietPits.Num())
	{
		ScheduleCapture(TEXT("EnemyTrench_Base"), M_EnemyBaseCentre, 1.f);
	}
	++M_SovietPitIndex;
	M_PhaseMarkSeconds = GetWorld()->GetTimeSeconds();
}

bool UFieldDefenseTestSubsystem::FindEnemyTestBaseCentre()
{
	using namespace FieldDefenseTestPrivate;
	const ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(HQ))
	{
		return false;
	}
	const FVector2D HQLocation(HQ->GetActorLocation());
	constexpr int32 DirectionCount = 8;
	constexpr int32 RingSamples = 8;
	for (const float Distance : EnemyBaseDistancesFromHQ)
	{
		for (int32 DirectionIndex = 0; DirectionIndex < DirectionCount; ++DirectionIndex)
		{
			const float Angle = 2.f * PI * DirectionIndex / DirectionCount;
			const FVector2D Centre = HQLocation + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance;
			FVector CentreGround;
			bool bAllGround = GetGroundAt(Centre, CentreGround);
			// The arc's ground and its height, which must stay near the centre's for a flat test base.
			for (int32 SampleIndex = 0; bAllGround && SampleIndex < RingSamples; ++SampleIndex)
			{
				const float SampleAngle = 2.f * PI * SampleIndex / RingSamples;
				FVector SampleGround;
				bAllGround = GetGroundAt(Centre + FVector2D(FMath::Cos(SampleAngle), FMath::Sin(SampleAngle)) *
				                         EnemyBaseGroundCheckRadius, SampleGround) &&
					FMath::Abs(SampleGround.Z - CentreGround.Z) < EnemyBaseMaxHeightDifference;
			}
			if (bAllGround)
			{
				M_EnemyBaseCentre = CentreGround;
				UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST enemy_base at=%s distance=%.0f"),
				       *M_EnemyBaseCentre.ToCompactString(), Distance);
				return true;
			}
		}
	}
	return false;
}

void UFieldDefenseTestSubsystem::SpawnSovietTestPits()
{
	using namespace FieldDefenseTestPrivate;
	const FVector2D BaseCentre(M_EnemyBaseCentre);
	const float AngleStepDegrees = 360.f / UE_ARRAY_COUNT(SovietTestPits);
	for (int32 PitIndex = 0; PitIndex < UE_ARRAY_COUNT(SovietTestPits); ++PitIndex)
	{
		const FSovietTestPit& TestPit = SovietTestPits[PitIndex];
		const float AngleRadians = FMath::DegreesToRadians(AngleStepDegrees * PitIndex);
		const FVector2D AnchorSpot = BaseCentre + FVector2D(FMath::Cos(AngleRadians), FMath::Sin(AngleRadians)) *
			SovietAnchorRingRadius;
		// The anchor's port points at the base centre, so its trench runs into the base; the pit faces out.
		const FVector2D ToCentre = BaseCentre - AnchorSpot;
		const float PortYaw = FMath::RadiansToDegrees(FMath::Atan2(ToCentre.Y, ToCentre.X));
		const FRotator PitRotation(0.f, PortYaw - TestPit.SocketYaw, 0.f);
		const FVector2D PitSpot = AnchorSpot - FVector2D(PitRotation.RotateVector(TestPit.SocketLocation));
		UClass* PitClass = LoadClass<AActor>(nullptr, TestPit.ClassPath);
		FVector Ground;
		if (not IsValid(PitClass) || not GetGroundAt(PitSpot, Ground))
		{
			Check(false, TEXT("sov_pit_spawned"), TestPit.ClassPath);
			M_SovietPits.Add(nullptr);
			continue;
		}
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Pit = GetWorld()->SpawnActor<AActor>(PitClass, FTransform(PitRotation, Ground), SpawnParameters);
		Check(IsValid(Pit), TEXT("sov_pit_spawned"), TestPit.ClassPath);
		M_SovietPits.Add(Pit);
	}
}

void UFieldDefenseTestSubsystem::CollectSovietPitAnchors()
{
	using namespace FieldDefenseTestPrivate;
	M_SovietPitAnchors.Reset();
	for (int32 PitIndex = 0; PitIndex < M_SovietPits.Num(); ++PitIndex)
	{
		const AActor* Pit = M_SovietPits[PitIndex].Get();
		UFieldTrenchAnchorComponent* Anchors = IsValid(Pit) ? Pit->FindComponentByClass<UFieldTrenchAnchorComponent>() : nullptr;
		const FSovietTestPit& Expected = SovietTestPits[PitIndex];
		// The pits keep their Blueprint owner: the enemy AI.
		const bool bOffersAnchor = IsValid(Anchors) && Anchors->GetAreAnchorsAvailable() &&
			Anchors->GetAnchorCount() == 1 && Anchors->GetOwningPlayer() == EnemyTestPlayer &&
			Anchors->GetAnchorSocketName(0) == FName(Expected.SocketName);
		Check(bOffersAnchor, TEXT("enemy_pit_offers_its_anchor"),
		      FString::Printf(TEXT("%s component=%d available=%d anchors=%d player=%d"), Expected.ClassPath,
		                      IsValid(Anchors) ? 1 : 0, IsValid(Anchors) && Anchors->GetAreAnchorsAvailable() ? 1 : 0,
		                      IsValid(Anchors) ? Anchors->GetAnchorCount() : 0,
		                      IsValid(Anchors) ? Anchors->GetOwningPlayer() : -1));
		if (not bOffersAnchor)
		{
			continue;
		}
		const FVector ExpectedLocation = Pit->GetActorTransform().TransformPosition(Expected.SocketLocation);
		const float LocationError = FVector::Dist2D(Anchors->GetAnchorLocation(0), ExpectedLocation);
		Check(LocationError < AnchorTolerance && not GetIsNeckShownOn(Pit),
		      TEXT("enemy_pit_anchor_on_its_socket_with_its_neck_hidden"),
		      FString::Printf(TEXT("%s location_error=%.2f"), Expected.ClassPath, LocationError));
		M_SovietPitAnchors.Add({Anchors, 0});
	}
}

void UFieldDefenseTestSubsystem::StartEnemyBaseTrenches()
{
	using namespace FieldDefenseTestPrivate;
	AEnemyController* EnemyController = FRTS_Statics::GetEnemyController(this);
	UEnemyBaseTrenchComponent* BaseTrenches = IsValid(EnemyController)
		? EnemyController->GetEnemyBaseTrenchComponent()
		: nullptr;
	UEnemyStrategicAIComponent* StrategicAI = IsValid(EnemyController)
		? EnemyController->GetEnemyStrategicAIComponent()
		: nullptr;
	Check(IsValid(BaseTrenches) && IsValid(StrategicAI), TEXT("enemy_controller_has_base_trenches"));
	if (not IsValid(BaseTrenches) || not IsValid(StrategicAI))
	{
		Finish();
		return;
	}
	// UT_Nomadics starts its strategic AI at BeginPlay, so the AI may dig already; the pits it saw before the test
	// base was added are then fortified alone until AddFortifiedBase takes them in.
	const bool bWasDigging = BaseTrenches->GetIsDigging();
	// Restarted so the faster think interval applies.
	BaseTrenches->StopBaseTrenchDigging();
	// The default caps and shape, only faster, and a base budget that fits the six pits and the whole arc.
	FEnemyBaseTrenchSettings TestSettings = BaseTrenches->MapTest_GetSettings();
	TestSettings.ThinkIntervalSeconds = EnemyTrenchThinkSeconds;
	TestSettings.DigCooldownSeconds = EnemyTrenchCooldownSeconds;
	TestSettings.DigSecondsPerMetre = EnemyTrenchDigSecondsPerMetre;
	TestSettings.MaxTrenchMetresPerBase = EnemyTrenchMetresPerBase;
	TestSettings.MaxTrenchesPerBase = EnemyTrenchesPerBase;
	BaseTrenches->MapTest_SetSettings(TestSettings);
	// The AI only digs trenches while it may build.
	StrategicAI->GetEditableStrategicAIBlackboard().StrategicAIMissionSettings.bAllowBuilding = true;
	const ANomadicVehicle* HQ = M_HQ.Get();
	const FVector2D TowardsHQ = IsValid(HQ)
		                            ? (FVector2D(HQ->GetActorLocation()) - FVector2D(M_EnemyBaseCentre)).GetSafeNormal()
		                            : FVector2D(1.f, 0.f);
	BaseTrenches->AddFortifiedBase(M_EnemyBaseCentre, EnemyBasePerimeterRadius, TowardsHQ);
	if (bWasDigging)
	{
		BaseTrenches->StartBaseTrenchDigging();
	}
	else
	{
		// The way a match starts it: with the strategic AI's thinking.
		StrategicAI->StartStrategicAIThinkingTimer();
	}
	Check(BaseTrenches->GetIsDigging(), TEXT("strategic_ai_start_starts_base_trenches"),
	      FString::Printf(TEXT("already_digging=%d"), bWasDigging ? 1 : 0));
}

bool UFieldDefenseTestSubsystem::GetAreAllPiecesSovietKit(const ARTSFieldTrench& Trench)
{
	using namespace FieldDefenseTestPrivate;
	if (Trench.GetPieceCount() == 0)
	{
		return false;
	}
	return not Trench.GetPieces().ContainsByPredicate([](const FFieldTrenchPieceRuntime& Piece)
	{
		const UStaticMesh* PieceMesh = IsValid(Piece.Component) ? Piece.Component->GetStaticMesh() : nullptr;
		return not IsValid(PieceMesh) || not PieceMesh->GetPathName().Contains(SovietKitMeshFolder);
	});
}

void UFieldDefenseTestSubsystem::WatchHiddenPlannedPieces()
{
	const AEnemyController* EnemyController = FRTS_Statics::GetEnemyController(this);
	const UEnemyBaseTrenchComponent* BaseTrenches = IsValid(EnemyController)
		? EnemyController->GetEnemyBaseTrenchComponent()
		: nullptr;
	if (not IsValid(BaseTrenches))
	{
		return;
	}
	for (const TWeakObjectPtr<ARTSFieldTrench>& Trench : BaseTrenches->GetDugTrenches())
	{
		if (not Trench.IsValid())
		{
			continue;
		}
		for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
		{
			if (Piece.State != EFieldTrenchPieceState::Planned)
			{
				continue;
			}
			++M_EnemyPlannedPiecesSeen;
			M_EnemyPlannedPiecesShown += IsValid(Piece.Component) && Piece.Component->IsVisible() ? 1 : 0;
		}
	}
}

bool UFieldDefenseTestSubsystem::GetAreEnemyTrenchesDug() const
{
	const AEnemyController* EnemyController = FRTS_Statics::GetEnemyController(this);
	const UEnemyBaseTrenchComponent* BaseTrenches = IsValid(EnemyController)
		? EnemyController->GetEnemyBaseTrenchComponent()
		: nullptr;
	if (not IsValid(BaseTrenches) || BaseTrenches->GetDugTrenches().Num() <= M_SovietPitAnchors.Num())
	{
		return false;
	}
	const bool bEveryAnchorClaimed = not M_SovietPitAnchors.ContainsByPredicate([](const FFieldTrenchAnchorHandle& Anchor)
	{
		const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
		return IsValid(AnchorComponent) && AnchorComponent->GetIsAnchorFree(Anchor.AnchorIndex);
	});
	const bool bEveryTrenchDug = not BaseTrenches->GetDugTrenches().ContainsByPredicate(
		[](const TWeakObjectPtr<ARTSFieldTrench>& Trench)
		{
			return Trench.IsValid() && Trench->GetBuiltPieceCount() < Trench->GetPieceCount();
		});
	// The arc is planned after the pits; it is done when no base has a section left to try.
	const bool bEveryArcTried = not BaseTrenches->GetBases().ContainsByPredicate([](const FEnemyTrenchBase& Base)
	{
		return Base.PerimeterRadius > 0.f &&
			(Base.PerimeterSections.IsEmpty() || Base.NextPerimeterSection < Base.PerimeterSections.Num());
	});
	return bEveryAnchorClaimed && bEveryTrenchDug && bEveryArcTried;
}

void UFieldDefenseTestSubsystem::CheckEnemyBaseTrenches()
{
	using namespace FieldDefenseTestPrivate;
	const AEnemyController* EnemyController = FRTS_Statics::GetEnemyController(this);
	const UEnemyBaseTrenchComponent* BaseTrenches = EnemyController->GetEnemyBaseTrenchComponent();
	for (const FFieldTrenchAnchorHandle& PitAnchor : M_SovietPitAnchors)
	{
		const UFieldTrenchAnchorComponent* AnchorComponent = PitAnchor.Get();
		const AActor* Pit = IsValid(AnchorComponent) ? AnchorComponent->GetOwner() : nullptr;
		const TWeakObjectPtr<ARTSFieldTrench>* PitTrench = BaseTrenches->GetDugTrenches().FindByPredicate(
			[&PitAnchor](const TWeakObjectPtr<ARTSFieldTrench>& Trench)
			{
				return Trench.IsValid() && Trench->GetStartAnchor() == PitAnchor;
			});
		const bool bJoinedWithNeck = PitTrench != nullptr && GetAreAllPiecesSovietKit(*PitTrench->Get()) &&
			IsValid(Pit) && AnchorComponent->GetIsAnchorJoined(PitAnchor.AnchorIndex) && GetIsNeckShownOn(Pit);
		Check(bJoinedWithNeck, TEXT("enemy_dug_soviet_trench_out_of_pit_and_neck_shows"),
		      FString::Printf(TEXT("%s trench=%d pieces=%d"), IsValid(Pit) ? *Pit->GetClass()->GetName() : TEXT("gone"),
		                      PitTrench != nullptr ? 1 : 0,
		                      PitTrench != nullptr ? (*PitTrench)->GetPieceCount() : -1));
	}
	int32 ArcTrenches = 0;
	int32 SovietArcTrenches = 0;
	float FarthestArcPiece = 0.f;
	for (const TWeakObjectPtr<ARTSFieldTrench>& Trench : BaseTrenches->GetDugTrenches())
	{
		if (not Trench.IsValid() || Trench->GetStartAnchor().IsSet())
		{
			continue;
		}
		++ArcTrenches;
		SovietArcTrenches += GetAreAllPiecesSovietKit(*Trench.Get()) ? 1 : 0;
		for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
		{
			FarthestArcPiece = FMath::Max(FarthestArcPiece,
			                              FVector::Dist2D(Piece.GroundTransform.GetLocation(), M_EnemyBaseCentre));
		}
	}
	const FEnemyBaseTrenchSettings& TrenchSettings = BaseTrenches->MapTest_GetSettings();
	Check(ArcTrenches >= MinimumEnemyArcTrenches && SovietArcTrenches == ArcTrenches &&
	      FarthestArcPiece <= EnemyBasePerimeterRadius + TrenchSettings.BuildRadiusMargin,
	      TEXT("enemy_dug_soviet_fire_trenches_on_the_arc"),
	      FString::Printf(TEXT("arc_trenches=%d soviet=%d farthest=%.0f"), ArcTrenches, SovietArcTrenches,
	                      FarthestArcPiece));
	const FEnemyTrenchBase* TestBase = BaseTrenches->GetBases().FindByPredicate([](const FEnemyTrenchBase& Base)
	{
		return Base.bIsAddedByDesigner;
	});
	Check(TestBase != nullptr && TestBase->TrenchCount <= TrenchSettings.MaxTrenchesPerBase &&
	      TestBase->DugMetres <= TrenchSettings.MaxTrenchMetresPerBase &&
	      TestBase->TrenchCount == M_SovietPitAnchors.Num() + ArcTrenches,
	      TEXT("enemy_base_stays_within_its_caps"),
	      FString::Printf(TEXT("trenches=%d metres=%.1f bases=%d"), TestBase != nullptr ? TestBase->TrenchCount : -1,
	                      TestBase != nullptr ? TestBase->DugMetres : -1.f, BaseTrenches->GetBases().Num()));
	Check(M_EnemyPlannedPiecesSeen > 0 && M_EnemyPlannedPiecesShown == 0,
	      TEXT("enemy_planned_pieces_stay_hidden_until_dug"),
	      FString::Printf(TEXT("planned_seen=%d shown=%d"), M_EnemyPlannedPiecesSeen, M_EnemyPlannedPiecesShown));
	UE_LOG(LogRTSFieldDefenseTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST enemy_trenches total=%d arc=%d metres=%.1f"),
	       BaseTrenches->GetDugTrenches().Num(), ArcTrenches, TestBase != nullptr ? TestBase->DugMetres : -1.f);
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (IsValid(Controller) && IsValid(Trainer) && IsValid(Placement))
	{
		CheckDefaultKitIsGerman(*Controller, *Trainer, *Placement);
	}
}

void UFieldDefenseTestSubsystem::CheckDefaultKitIsGerman(
	ACPPController& Controller,
	UTrainerComponent& Trainer,
	UFieldTrenchPlacementComponent& Placement)
{
	using namespace FieldDefenseTestPrivate;
	const TMap<ERTSResourceType, int32> CostPerPiece = {
		{ERTSResourceType::Resource_Radixite, DeveloperSettings::GameBalance::UnitCosts::Bxps::GerFieldTrench_RadixitePerPiece}
	};
	// Near the HQ, so the trench shown before the first click is laid out at once.
	const ANomadicVehicle* HQ = M_HQ.Get();
	const FVector2D Spot = IsValid(HQ)
		                       ? FVector2D(HQ->GetActorLocation()) + FVector2D(TrenchStartDistanceFromHQ, 0.f)
		                       : FVector2D::ZeroVector;
	FVector Ground;
	Placement.MapTest_SetCursorOverride(GetGroundAt(Spot, Ground) ? Ground : FVector(Spot, 0.f));
	Controller.StartFieldTrenchPlacement(&Trainer, CostPerPiece);
	const ARTSFieldTrench* PreviewTrench = Placement.MapTest_GetPreviewTrench();
	Check(IsValid(PreviewTrench) && PreviewTrench->GetKit() == EFieldTrenchKit::German &&
	      GetAreAllPiecesGermanKit(*PreviewTrench), TEXT("player_hq_trench_stays_german_beside_the_ai"),
	      FString::Printf(TEXT("preview=%d pieces=%d"), IsValid(PreviewTrench) ? 1 : 0,
	                      IsValid(PreviewTrench) ? PreviewTrench->GetPieceCount() : 0));
	Controller.StopFieldTrenchPlacement();
	Placement.MapTest_SetCursorOverride(TOptional<FVector>());
}

bool UFieldDefenseTestSubsystem::GetAreAllPiecesGermanKit(const ARTSFieldTrench& Trench)
{
	using namespace FieldDefenseTestPrivate;
	if (Trench.GetPieceCount() == 0)
	{
		return false;
	}
	return not Trench.GetPieces().ContainsByPredicate([](const FFieldTrenchPieceRuntime& Piece)
	{
		const UStaticMesh* PieceMesh = IsValid(Piece.Component) ? Piece.Component->GetStaticMesh() : nullptr;
		return not IsValid(PieceMesh) || not PieceMesh->GetPathName().Contains(GermanKitMeshFolder);
	});
}

FVector UFieldDefenseTestSubsystem::GetPointAlongPath(const TArray<FVector>& Path, const float Distance)
{
	float Remaining = Distance;
	for (int32 PointIndex = 1; PointIndex < Path.Num(); ++PointIndex)
	{
		const float SegmentLength = FVector::Dist2D(Path[PointIndex - 1], Path[PointIndex]);
		if (Remaining <= SegmentLength)
		{
			return FMath::Lerp(Path[PointIndex - 1], Path[PointIndex], SegmentLength > 0.f ? Remaining / SegmentLength : 1.f);
		}
		Remaining -= SegmentLength;
	}
	return Path.IsEmpty() ? FVector::ZeroVector : Path.Last();
}

float UFieldDefenseTestSubsystem::GetPathLength(const TArray<FVector>& Path)
{
	float Length = 0.f;
	for (int32 PointIndex = 1; PointIndex < Path.Num(); ++PointIndex)
	{
		Length += FVector::Dist2D(Path[PointIndex - 1], Path[PointIndex]);
	}
	return Length;
}

int32 UFieldDefenseTestSubsystem::CountFieldTrenches() const
{
	int32 TrenchCount = 0;
	for (TActorIterator<ARTSFieldTrench> TrenchIterator(GetWorld()); TrenchIterator; ++TrenchIterator)
	{
		TrenchCount += IsValid(*TrenchIterator) && not TrenchIterator->IsActorBeingDestroyed() ? 1 : 0;
	}
	return TrenchCount;
}

#else

bool UFieldDefenseTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldDefenseTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldDefenseTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldDefenseTestSubsystem, STATGROUP_Tickables);
}

#endif

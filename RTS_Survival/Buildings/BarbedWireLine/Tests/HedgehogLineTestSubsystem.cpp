// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HedgehogLineTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavModifierComponent.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Character.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSHedgehogLine.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/W_TrainingItem.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Navigation/NavQueryFilterSettings/RTSNavQueryFilterSettings.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePlanner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/RTSComponents/NavCollision/NavCollisionEnvObstacle/RTSNavCollisionEnvObstacle.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogRTSHedgehogLineTest, Log, All);

#if RTS_WITH_MAP_TESTS
namespace HedgehogLineTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("HedgehogLineValidate");
	constexpr float StartDelaySeconds = 3.0f;
	constexpr float HQWaitSeconds = 30.0f;
	constexpr float ConversionFastForwardSeconds = 30.0f;
	constexpr float TestTimeoutSeconds = 600.0f;
	constexpr int32 TestResourceAmount = 1000000;
	constexpr float GroundTraceHalfHeight = 5000.0f;
	constexpr int32 FramesBeforeExit = 5;
	// The HQ layout's fourth tab.
	constexpr int32 BarriersTabIndex = 3;
	const FTrainingOption HedgehogOption(EAllUnitType::UNType_BuildingExpansion,
	                                     static_cast<uint8>(EBuildingExpansionType::BTX_GerHedgehogLine));
	const FTrainingOption WireOption(EAllUnitType::UNType_BuildingExpansion,
	                                 static_cast<uint8>(EBuildingExpansionType::BTX_GerBarbedWireLine));
	// The row crosses the way out of the HQ this far in front of it, this far to either side.
	constexpr float RowDistanceFromHQ = 1500.0f;
	constexpr float RowHalfLength = 1200.0f;
	constexpr float CursorStep = 100.0f;
	constexpr int32 MinimumHedgehogs = 7;
	// A hedgehog's mesh footprint is centred on its span within this much.
	constexpr float CentreTolerance = 20.0f;
	// The lightest vehicle navmesh's agent radius: hull gaps narrower than twice this are closed for every vehicle.
	constexpr float LightTankAgentRadius = 120.0f;
	// Paths are probed this far in front of and behind the row's middle.
	constexpr float NavProbeHalfWidth = 700.0f;
	constexpr float NavProjectionExtent = 400.0f;
	constexpr float NavSettleSeconds = 2.0f;
	constexpr float NavMaximumWaitSeconds = 20.0f;
	// A blocked row sends a vehicle round its end, much longer than straight across; an open one barely bends.
	constexpr float BlockedDetourFactor = 1.6f;
	constexpr float OpenPathFactor = 1.3f;
	// The lone hedgehog stands this far behind the row, clear of its cover points.
	constexpr float LoneHedgehogDistance = 1200.0f;
	constexpr float CoverSearchRadius = 250.0f;
	constexpr float CoverMaximumWaitSeconds = 40.0f;
	// Stacking drags, at distances from the HQ along the way out: a control that ends in front of the row, the same
	// drag on across the row, and a row on from the row's end back towards the HQ. Each plans this many hedgehogs.
	constexpr int32 StackDragCount = 3;
	constexpr float StackDragStartForward = 700.0f;
	constexpr float StackControlEndForward = 1300.0f;
	constexpr float StackCrossingEndForward = 1900.0f;
	constexpr float StackContinuationLength = 600.0f;
	constexpr int32 StackControlHedgehogs = 2;
	constexpr int32 StackCrossingUnstackedHedgehogs = 4;
	// The probe span beside the lone hedgehog stands this far to its side.
	constexpr float LoneProbeSideOffset = 800.0f;
	const TCHAR* const HedgehogClassName = TEXT("Ger_Hedgehog_FieldConstruction");
	const TCHAR* const HedgehogClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/FieldConstructions/Ger_Hedgehog_FieldConstruction."
		"Ger_Hedgehog_FieldConstruction_C");
	const TCHAR* const DesignerHedgehogClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/Barricades/BP_Military_Dest_Hedgehog."
		"BP_Military_Dest_Hedgehog_C");
	// Cover points this close to a hedgehog's middle are counted as its own in the diagnostics.
	constexpr float OwnCoverRadius = 200.0f;
	// A hedgehog's socket cover is looked for this far from its origin; only points it provides count.
	constexpr float SocketCoverSearchRadius = 400.0f;
	// The move preview check: a squad this far out on one side, the cursor this far out from the middle hedgehog.
	constexpr int32 PreviewSoldierCount = 4;
	constexpr float PreviewSquadDistance = 800.0f;
	constexpr float PreviewSoldierSpacing = 100.0f;
	constexpr float PreviewCursorDistance = 150.0f;
	// A scanned point is walked to from this far out from the hedgehog on its own side.
	constexpr float ScannedPointWalkDistance = 400.0f;
	const TCHAR* const HeavyOnlyAreaName = TEXT("LightMedium");
	const TCHAR* const LightTankClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T."
		"Ger_Vehicle_Panzer38T_C");
	const TCHAR* const MediumTankClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H."
		"Ger_Vehicle_PanzerIV_H_C");
	const TCHAR* const HeavyTankClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerE."
		"Ger_Vehicle_TigerE_C");
	// Light and medium tanks stand on these hedgehogs, the heavy one on HeavyCrushIndex.
	constexpr int32 LightTankPieceIndex = 1;
	constexpr int32 MediumTankPieceIndex = 3;
	constexpr int32 HeavyCrushIndex = 6;
	constexpr float VehicleSpawnDistance = 1500.0f;
	constexpr float VehicleDropHeight = 60.0f;
	constexpr float VehicleSettleSeconds = 2.0f;
	constexpr float CrushWaitSeconds = 3.0f;
	// The ways from the HQ the row may go, first clear one wins; the area runs this far out and to either side.
	constexpr float TestYawOffsets[] = {0.0f, 45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f};
	constexpr float TestAreaNear = 500.0f;
	constexpr float TestAreaFar = 3200.0f;
	constexpr float TestAreaHalfWidth = 1700.0f;
	constexpr float TestAreaHalfHeight = 400.0f;
	constexpr float NomadicBuildingRadius = 1500.0f;
	// The closing-fit check: a path this long, closed, in pieces of this length.
	constexpr float ClosingPathLength = 1000.0f;
	constexpr float ClosingPieceLength = 300.0f;
}
#endif

bool UHedgehogLineTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), HedgehogLineTestPrivate::TestSwitch);
#else
	return false;
#endif
}

TStatId UHedgehogLineTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHedgehogLineTestSubsystem, STATGROUP_Tickables);
}

void UHedgehogLineTestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = GetWorld();
	if (bM_IsFinished)
	{
		if (M_ExitFramesLeft > 0 && --M_ExitFramesLeft == 0)
		{
			FPlatformMisc::RequestExit(false, TEXT("HedgehogLineValidate"));
		}
		return;
	}
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_TestStartSeconds < 0.0f)
	{
		M_TestStartSeconds = World->GetTimeSeconds();
		M_StepStartSeconds = M_TestStartSeconds;
		UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST started map=%s"), *World->GetName());
	}
	if (World->GetTimeSeconds() - M_TestStartSeconds > HedgehogLineTestPrivate::TestTimeoutSeconds)
	{
		Check(false, TEXT("test_timeout"), FString::Printf(TEXT("step=%s"), *UEnum::GetValueAsString(M_Step)));
		Finish();
		return;
	}
	KeepHQAnimating();
	TickStep();
#endif
}

#if RTS_WITH_MAP_TESTS
void UHedgehogLineTestSubsystem::TickStep()
{
	switch (M_Step)
	{
	case EHedgehogLineTestStep::WaitingForStart: TickWaitingForStart(); return;
	case EHedgehogLineTestStep::ExpandingHQ: TickExpandingHQ(); return;
	case EHedgehogLineTestStep::OpeningBarriersTab: TickOpeningBarriersTab(); return;
	case EHedgehogLineTestStep::PickingHedgehogs: TickPickingHedgehogs(); return;
	case EHedgehogLineTestStep::Drawing: TickDrawing(); return;
	case EHedgehogLineTestStep::Confirming: TickConfirming(); return;
	case EHedgehogLineTestStep::WaitingForBuild: TickWaitingForBuild(); return;
	case EHedgehogLineTestStep::CheckingNav: TickCheckingNav(); return;
	case EHedgehogLineTestStep::CheckingCover: TickCheckingCover(); return;
	case EHedgehogLineTestStep::CheckingStacking: TickCheckingStacking(); return;
	case EHedgehogLineTestStep::SpawningVehicles: TickSpawningVehicles(); return;
	case EHedgehogLineTestStep::DrivingOntoHedgehogs: TickDrivingOntoHedgehogs(); return;
	case EHedgehogLineTestStep::CheckingCrush: TickCheckingCrush(); return;
	case EHedgehogLineTestStep::Done:
	default:
		Finish();
		return;
	}
}

void UHedgehogLineTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UHedgehogLineTestSubsystem::EnterStep(const EHedgehogLineTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.0f;
}

float UHedgehogLineTestSubsystem::GetStepSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_StepStartSeconds : 0.0f;
}

void UHedgehogLineTestSubsystem::Finish()
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	M_ExitFramesLeft = HedgehogLineTestPrivate::FramesBeforeExit;
	UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
}

void UHedgehogLineTestSubsystem::TickWaitingForStart()
{
	using namespace HedgehogLineTestPrivate;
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
	if (GetStepSeconds() < StartDelaySeconds)
	{
		return;
	}
	if (not FindHQ())
	{
		if (GetStepSeconds() < StartDelaySeconds + HQWaitSeconds)
		{
			return;
		}
		Check(false, TEXT("hq_found"));
		Finish();
		return;
	}
	GivePlayerResources();
	CheckClosingFit();
	ANomadicVehicle* HQ = M_HQ.Get();
	if (HQ->GetIsInTruckMode())
	{
		const ECommandQueueError Error = HQ->CreateBuildingAtLocation(
			HQ->GetActorLocation(), HQ->GetActorRotation(), true);
		Check(Error == ECommandQueueError::NoError, TEXT("hq_expand_ordered"));
	}
	EnterStep(EHedgehogLineTestStep::ExpandingHQ);
}

void UHedgehogLineTestSubsystem::CheckClosingFit()
{
	using namespace HedgehogLineTestPrivate;
	const TArray<FVector2D> Path = {FVector2D::ZeroVector, FVector2D(ClosingPathLength, 0.0f)};
	const TArray<FBarbedWireSpan> Even = ARTSBarbedWireLine::PlanAlongPath(
		Path, ClosingPieceLength, ClosingPathLength * 2.0f, true, EBarrierLineClosingFit::SpreadEvenly);
	const TArray<FBarbedWireSpan> Overlapping = ARTSBarbedWireLine::PlanAlongPath(
		Path, ClosingPieceLength, ClosingPathLength * 2.0f, true, EBarrierLineClosingFit::OverlapLastPiece);
	const bool bEvenFits = Even.Num() == 3 && Even.Last().End.Equals(Path.Last(), 1.0f) &&
		not Even.ContainsByPredicate([&Even](const FBarbedWireSpan& Span)
		{
			return not FMath::IsNearlyEqual(Span.GetLength(), Even[0].GetLength(), 1.0f);
		});
	Check(bEvenFits, TEXT("closing_hedgehog_row_is_spread_evenly"),
	      FString::Printf(TEXT("pieces=%d first_length=%.0f"), Even.Num(), Even.IsEmpty() ? 0.0f : Even[0].GetLength()));
	Check(Overlapping.Num() == 4 && Overlapping.Last().End.Equals(Path.Last(), 1.0f),
	      TEXT("closing_wire_keeps_overlapping_last_piece"), FString::Printf(TEXT("pieces=%d"), Overlapping.Num()));
}

void UHedgehogLineTestSubsystem::TickExpandingHQ()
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
		// Headless runs never draw the truck, so its expansion montage may never finish on its own.
		if (GetStepSeconds() >= HedgehogLineTestPrivate::ConversionFastForwardSeconds)
		{
			(void)HQ->ShippingTest_ForceFinishConversionToBuilding();
		}
		return;
	}
	M_Trainer = Trainer;
	EnterStep(EHedgehogLineTestStep::OpeningBarriersTab);
}

void UHedgehogLineTestSubsystem::TickOpeningBarriersTab()
{
	using namespace HedgehogLineTestPrivate;
	ACPPController* Controller = GetController();
	const UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Controller) || not IsValid(Trainer))
	{
		Check(false, TEXT("hedgehog_setup"), TEXT("controller or trainer missing"));
		Finish();
		return;
	}
	const FTrainingSubSectionState* BarriersSection = Trainer->GetTrainingSubSections().FindByPredicate(
		[](const FTrainingSubSectionState& SubSection) { return SubSection.Options.Contains(HedgehogOption); });
	const int32 HedgehogIndex = BarriersSection != nullptr ? BarriersSection->Options.IndexOfByKey(HedgehogOption) : -1;
	const int32 WireIndex = BarriersSection != nullptr ? BarriersSection->Options.IndexOfByKey(WireOption) : -1;
	Check(BarriersSection != nullptr && BarriersSection->DisplayName.ToString() == TEXT("Barriers"),
	      TEXT("hedgehogs_in_hq_barriers_tab"),
	      BarriersSection != nullptr ? BarriersSection->DisplayName.ToString() : FString(TEXT("no sub section has it")));
	Check(WireIndex >= 0 && HedgehogIndex == WireIndex + 1, TEXT("hedgehogs_next_to_the_barbed_wire"),
	      FString::Printf(TEXT("wire_slot=%d hedgehog_slot=%d"), WireIndex, HedgehogIndex));
	ChooseClearTestYaw();
	Controller->SelectSingleUnitFromUI(M_HQ.Get());
	const UMainGameUI* MainGameUI = Controller->GetMainMenuUI();
	UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
	if (IsValid(MenuManager))
	{
		MenuManager->OnSubSectionTabClicked(BarriersTabIndex);
	}
	EnterStep(EHedgehogLineTestStep::PickingHedgehogs);
}

void UHedgehogLineTestSubsystem::TickPickingHedgehogs()
{
	ACPPController* Controller = GetController();
	UBarbedWirePlacementComponent* Placement = GetPlacement();
	if (not IsValid(Placement))
	{
		Check(false, TEXT("hedgehog_placement_component"));
		Finish();
		return;
	}
	MakePath();
	M_CursorDistance = 0.0f;
	Placement->MapTest_SetCursorOverride(M_Path[0]);
	const bool bClicked = ClickHedgehogMenuItem();
	Check(bClicked && Placement->GetIsPlacing(), TEXT("hedgehog_menu_click_starts_placement"),
	      FString::Printf(TEXT("item_widget_found=%d placing=%d"), bClicked ? 1 : 0, Placement->GetIsPlacing() ? 1 : 0));
	if (not Placement->GetIsPlacing())
	{
		// Without the widget the rest is still tested through the controller.
		Controller->StartBarbedWirePlacement(M_Trainer.Get(), GetCostPerHedgehog(), EBarrierLineKind::Hedgehogs);
	}
	const ARTSBarbedWireLine* PreviewLine = Placement->MapTest_GetPreviewLine();
	Check(Placement->GetLineKind() == EBarrierLineKind::Hedgehogs && IsValid(PreviewLine) &&
	      PreviewLine->IsA<ARTSHedgehogLine>(), TEXT("hedgehog_menu_lays_a_hedgehog_row"),
	      IsValid(PreviewLine) ? PreviewLine->GetClass()->GetName() : FString(TEXT("no preview line")));
	Check(not Controller->MapTest_ClickBarbedWireAt(M_Path[0]) && Placement->GetIsDrawing(),
	      TEXT("hedgehog_first_click_starts_drawing"), M_Path[0].ToCompactString());
	EnterStep(EHedgehogLineTestStep::Drawing);
}

void UHedgehogLineTestSubsystem::TickDrawing()
{
	UBarbedWirePlacementComponent* Placement = GetPlacement();
	const float PathLength = FVector::Dist2D(M_Path[0], M_Path.Last());
	M_CursorDistance = FMath::Min(M_CursorDistance + HedgehogLineTestPrivate::CursorStep, PathLength);
	if (IsValid(Placement))
	{
		Placement->MapTest_SetCursorOverride(FMath::Lerp(M_Path[0], M_Path.Last(), M_CursorDistance / PathLength));
	}
	if (M_CursorDistance >= PathLength)
	{
		EnterStep(EHedgehogLineTestStep::Confirming);
	}
}

void UHedgehogLineTestSubsystem::TickConfirming()
{
	using namespace HedgehogLineTestPrivate;
	ACPPController* Controller = GetController();
	UBarbedWirePlacementComponent* Placement = GetPlacement();
	const TArray<FBarbedWireSpan> Plan = Placement->MapTest_GetPlannedSpans();
	Check(Plan.Num() >= MinimumHedgehogs, TEXT("hedgehog_row_follows_the_cursor"),
	      FString::Printf(TEXT("hedgehogs=%d"), Plan.Num()));
	M_ExpectedRadixite = Plan.Num() * GetCostPerHedgehog().FindRef(ERTSResourceType::Resource_Radixite);
	M_RadixiteBefore = GetRadixite();
	const bool bConfirmed = Controller->MapTest_ClickBarbedWireAt(M_Path.Last());
	M_Line = Placement->MapTest_GetLastConfirmedLine();
	Check(bConfirmed && M_Line.IsValid() && not Placement->GetIsPlacing(), TEXT("hedgehog_second_click_confirms"));
	Placement->MapTest_SetCursorOverride(TOptional<FVector>());
	if (not M_Line.IsValid())
	{
		Finish();
		return;
	}
	EnterStep(EHedgehogLineTestStep::WaitingForBuild);
}

void UHedgehogLineTestSubsystem::TickWaitingForBuild()
{
	const ARTSBarbedWireLine* Line = M_Line.Get();
	if (not GetIsLineDone(Line))
	{
		return;
	}
	const int32 Spent = M_RadixiteBefore - GetRadixite();
	Check(Spent == M_ExpectedRadixite && Line->GetBuiltPieceCount() == Line->GetPieceCount(),
	      TEXT("hedgehogs_set_and_paid_one_by_one"),
	      FString::Printf(TEXT("hedgehogs=%d built=%d spent=%d expected=%d after=%.1fs"), Line->GetPieceCount(),
	                      Line->GetBuiltPieceCount(), Spent, M_ExpectedRadixite, GetStepSeconds()));
	CheckBuiltHedgehogs(*Line);
	CheckSnapsOnlyToHedgehogs(*Line);
	EnterStep(EHedgehogLineTestStep::CheckingNav);
}

void UHedgehogLineTestSubsystem::CheckBuiltHedgehogs(const ARTSBarbedWireLine& Line)
{
	using namespace HedgehogLineTestPrivate;
	int32 HedgehogActors = 0;
	int32 HeavyOnlyModifiers = 0;
	int32 CentredHedgehogs = 0;
	float WidestHullGap = 0.0f;
	FString AreaName;
	FBox PreviousHull(ForceInit);
	const FClassProperty* AreaProperty = FindFProperty<FClassProperty>(
		UNavModifierComponent::StaticClass(), TEXT("AreaClass"));
	for (const FBarbedWirePieceRuntime& Piece : Line.GetPieces())
	{
		const AFieldConstruction* Hedgehog = Piece.WireActor.Get();
		if (not IsValid(Hedgehog) || not Hedgehog->GetClass()->GetName().Contains(HedgehogClassName))
		{
			continue;
		}
		++HedgehogActors;
		const URTSNavCollisionEnvObstacle* NavModifier = Hedgehog->FindComponentByClass<URTSNavCollisionEnvObstacle>();
		const UClass* AreaClass = IsValid(NavModifier) && AreaProperty != nullptr
			                          ? Cast<UClass>(AreaProperty->GetObjectPropertyValue_InContainer(NavModifier))
			                          : nullptr;
		AreaName = IsValid(AreaClass) ? AreaClass->GetName() : FString(TEXT("none"));
		HeavyOnlyModifiers += AreaName.Contains(HeavyOnlyAreaName) ? 1 : 0;
		const UStaticMeshComponent* Mesh = Hedgehog->FindComponentByClass<UStaticMeshComponent>();
		if (not IsValid(Mesh))
		{
			continue;
		}
		const FBox Hull = Mesh->Bounds.GetBox();
		CentredHedgehogs += FVector2D::Distance(FVector2D(Hull.GetCenter()), Piece.Span.GetCentre()) <= CentreTolerance
			                    ? 1
			                    : 0;
		if (PreviousHull.IsValid && IsValid(Mesh->GetStaticMesh()))
		{
			// Along the row: centre to centre less the mesh's own length along the row (its local X).
			const float CentreDistance = FVector2D::Distance(FVector2D(Hull.GetCenter()),
			                                                 FVector2D(PreviousHull.GetCenter()));
			WidestHullGap = FMath::Max(WidestHullGap,
			                           CentreDistance - Mesh->GetStaticMesh()->GetBoundingBox().GetSize().X);
		}
		PreviousHull = Hull;
	}
	const int32 PieceCount = Line.GetPieceCount();
	Check(HedgehogActors == PieceCount, TEXT("every_piece_is_a_squad_hedgehog"),
	      FString::Printf(TEXT("hedgehogs=%d pieces=%d"), HedgehogActors, PieceCount));
	Check(HeavyOnlyModifiers == PieceCount, TEXT("every_hedgehog_keeps_light_and_medium_out"),
	      FString::Printf(TEXT("modifiers=%d pieces=%d area=%s"), HeavyOnlyModifiers, PieceCount, *AreaName));
	Check(CentredHedgehogs == PieceCount, TEXT("every_hedgehog_centred_on_the_drawn_row"),
	      FString::Printf(TEXT("centred=%d pieces=%d"), CentredHedgehogs, PieceCount));
	Check(WidestHullGap < LightTankAgentRadius * 2.0f, TEXT("hedgehog_gaps_narrower_than_a_light_tank"),
	      FString::Printf(TEXT("widest_gap_cm=%.0f"), WidestHullGap));
}

void UHedgehogLineTestSubsystem::CheckSnapsOnlyToHedgehogs(const ARTSBarbedWireLine& Line)
{
	FVector OpenEnd;
	const FVector2D RowEnd = Line.GetPieces().Last().Span.End;
	const bool bHedgehogSnap = ARTSBarbedWireLine::FindOpenEndNear(
		GetWorld(), RowEnd, 100.0f, Line.GetOwningPlayer(), nullptr, OpenEnd, ARTSHedgehogLine::StaticClass());
	const bool bWireSnap = ARTSBarbedWireLine::FindOpenEndNear(
		GetWorld(), RowEnd, 100.0f, Line.GetOwningPlayer(), nullptr, OpenEnd, ARTSBarbedWireLine::StaticClass());
	Check(bHedgehogSnap && not bWireSnap, TEXT("hedgehog_rows_snap_only_to_hedgehog_rows"),
	      FString::Printf(TEXT("hedgehog_snap=%d wire_snap=%d"), bHedgehogSnap ? 1 : 0, bWireSnap ? 1 : 0));
}

void UHedgehogLineTestSubsystem::TickCheckingNav()
{
	using namespace HedgehogLineTestPrivate;
	if (GetStepSeconds() < NavSettleSeconds)
	{
		return;
	}
	const float StraightLength = NavProbeHalfWidth * 2.0f;
	const float LightPath = MeasurePathAcrossRow(ERTSNavAgents::LightTank, NavProbeHalfWidth);
	const float MediumPath = MeasurePathAcrossRow(ERTSNavAgents::MediumTank, NavProbeHalfWidth);
	const float HeavyPath = MeasurePathAcrossRow(ERTSNavAgents::HeavyTank, NavProbeHalfWidth);
	const float InfantryPath = MeasurePathAcrossRow(ERTSNavAgents::Character, NavProbeHalfWidth);
	auto IsBlocked = [StraightLength](const float PathLength)
	{
		return PathLength < 0.0f || PathLength > StraightLength * BlockedDetourFactor;
	};
	const bool bIsSettled = IsBlocked(LightPath) && IsBlocked(MediumPath);
	if (not bIsSettled && GetStepSeconds() < NavMaximumWaitSeconds)
	{
		return;
	}
	const FString Lengths = FString::Printf(
		TEXT("light_cm=%.0f medium_cm=%.0f heavy_cm=%.0f infantry_cm=%.0f straight_cm=%.0f after=%.1fs"), LightPath,
		MediumPath, HeavyPath, InfantryPath, StraightLength, GetStepSeconds());
	Check(IsBlocked(LightPath), TEXT("row_blocks_light_tank_paths"), Lengths);
	Check(IsBlocked(MediumPath), TEXT("row_blocks_medium_tank_paths"), Lengths);
	Check(HeavyPath > 0.0f && HeavyPath < StraightLength * OpenPathFactor, TEXT("heavy_tank_path_goes_through_the_row"),
	      Lengths);
	EnterStep(EHedgehogLineTestStep::CheckingCover);
}

void UHedgehogLineTestSubsystem::TickCheckingCover()
{
	using namespace HedgehogLineTestPrivate;
	const ARTSBarbedWireLine* Line = M_Line.Get();
	URTSCoverFinderWorldSubsystem* CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not IsValid(Line) || not IsValid(CoverFinder))
	{
		Check(false, TEXT("cover_setup"), FString::Printf(TEXT("cover_finder=%d"), IsValid(CoverFinder) ? 1 : 0));
		EnterStep(EHedgehogLineTestStep::CheckingStacking);
		return;
	}
	if (not bM_HasForcedCoverRescan)
	{
		bM_HasForcedCoverRescan = true;
		// A hedgehog as a squad builds it, behind the row, to compare.
		const FVector RowMiddle = FMath::Lerp(M_Path[0], M_Path.Last(), 0.5f);
		FVector Ground;
		const FVector LoneSpot = GetGroundAt(FVector2D(RowMiddle + GetForward() * LoneHedgehogDistance), Ground)
			                         ? Ground
			                         : RowMiddle + GetForward() * LoneHedgehogDistance;
		UClass* HedgehogClass = LoadClass<AActor>(nullptr, HedgehogClassPath);
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		M_LoneHedgehog = IsValid(HedgehogClass)
			                 ? GetWorld()->SpawnActor<AActor>(HedgehogClass, LoneSpot, GetRight().Rotation(),
			                                                  SpawnParameters)
			                 : nullptr;
		// A map hedgehog as a designer places it, further along behind the row, to compare as well.
		const FVector DesignerFlatSpot = RowMiddle + GetForward() * LoneHedgehogDistance + GetRight() * LoneProbeSideOffset;
		FVector DesignerGround;
		const FVector DesignerSpot = GetGroundAt(FVector2D(DesignerFlatSpot), DesignerGround) ? DesignerGround : DesignerFlatSpot;
		UClass* DesignerHedgehogClass = LoadClass<AActor>(nullptr, DesignerHedgehogClassPath);
		M_DesignerHedgehog = IsValid(DesignerHedgehogClass)
			                     ? GetWorld()->SpawnActor<AActor>(DesignerHedgehogClass, DesignerSpot,
			                                                      GetRight().Rotation(), SpawnParameters)
			                     : nullptr;
		CoverFinder->ForceRescan();
		return;
	}
	int32 HedgehogsWithCover = 0;
	int32 HedgehogsWithSocketCoverOnBothSides = 0;
	int32 SocketPointCount = 0;
	int32 ReachableSocketPointCount = 0;
	TArray<FString> PointsPerHedgehog;
	for (const FBarbedWirePieceRuntime& Piece : Line->GetPieces())
	{
		const AActor* Hedgehog = Piece.WireActor.Get();
		const int32 Points = IsValid(Hedgehog)
			                     ? CountCoverPointsNear(Hedgehog->GetActorLocation(), CoverSearchRadius)
			                     : 0;
		HedgehogsWithCover += Points > 0 ? 1 : 0;
		const FHedgehogSocketCover SocketCover = IsValid(Hedgehog)
			                                         ? GetSocketCoverOf(*Hedgehog, *CoverFinder)
			                                         : FHedgehogSocketCover();
		HedgehogsWithSocketCoverOnBothSides += SocketCover.FrontCount > 0 && SocketCover.BackCount > 0 ? 1 : 0;
		SocketPointCount += SocketCover.FrontCount + SocketCover.BackCount;
		ReachableSocketPointCount += SocketCover.ReachableCount;
		PointsPerHedgehog.Add(FString::Printf(TEXT("%d(sockets %d+%d, scanned reachable %d/%d)"), Points,
		                                      SocketCover.FrontCount, SocketCover.BackCount,
		                                      SocketCover.ScannedReachableCount, SocketCover.ScannedCount));
	}
	const AActor* LoneHedgehog = M_LoneHedgehog.Get();
	const int32 LonePoints = IsValid(LoneHedgehog)
		                         ? CountCoverPointsNear(LoneHedgehog->GetActorLocation(), CoverSearchRadius)
		                         : 0;
	const bool bAllHaveCover = HedgehogsWithSocketCoverOnBothSides == Line->GetPieceCount() &&
		ReachableSocketPointCount == SocketPointCount && LonePoints > 0;
	if (not bAllHaveCover && GetStepSeconds() < CoverMaximumWaitSeconds)
	{
		return;
	}
	const FString Details = FString::Printf(
		TEXT("row_points=[%s] socket_points=%d reachable=%d lone_points=%d after=%.1fs"),
		*FString::Join(PointsPerHedgehog, TEXT(",")), SocketPointCount, ReachableSocketPointCount, LonePoints,
		GetStepSeconds());
	LogCoverDiagnostics(*Line, *CoverFinder);
	Check(LonePoints > 0, TEXT("lone_squad_hedgehog_has_cover"), Details);
	Check(HedgehogsWithCover == Line->GetPieceCount(), TEXT("every_row_hedgehog_has_cover_points"), Details);
	Check(HedgehogsWithSocketCoverOnBothSides == Line->GetPieceCount(),
	      TEXT("every_row_hedgehog_has_socket_cover_on_both_sides"), Details);
	Check(SocketPointCount > 0 && ReachableSocketPointCount == SocketPointCount,
	      TEXT("infantry_can_walk_to_every_socket_cover_point"), Details);
	int32 FrontOnSockets = 0;
	int32 BackOnSockets = 0;
	int32 FrontReachable = 0;
	int32 BackReachable = 0;
	const int32 FrontInCover = CountPreviewSoldiersInRowCover(*Line, *CoverFinder, 1.0f, FrontOnSockets, FrontReachable);
	const int32 BackInCover = CountPreviewSoldiersInRowCover(*Line, *CoverFinder, -1.0f, BackOnSockets, BackReachable);
	const FString PreviewDetails = FString::Printf(
		TEXT("soldiers=%d front_in_cover=%d (on_sockets=%d reachable=%d) back_in_cover=%d (on_sockets=%d reachable=%d)"),
		PreviewSoldierCount, FrontInCover, FrontOnSockets, FrontReachable, BackInCover, BackOnSockets, BackReachable);
	Check(FrontInCover == PreviewSoldierCount && BackInCover == PreviewSoldierCount,
	      TEXT("move_preview_puts_soldiers_in_row_hedgehog_cover_on_both_sides"), PreviewDetails);
	Check(FrontOnSockets > 0 && BackOnSockets > 0 && FrontReachable == FrontOnSockets && BackReachable == BackOnSockets,
	      TEXT("infantry_can_walk_to_every_previewed_socket_position"), PreviewDetails);
	for (const TWeakObjectPtr<AActor>& Compared : {M_LoneHedgehog, M_DesignerHedgehog})
	{
		if (const AActor* ComparedHedgehog = Compared.Get())
		{
			const FHedgehogSocketCover ComparedCover = GetSocketCoverOf(*ComparedHedgehog, *CoverFinder);
			UE_LOG(LogRTSHedgehogLineTest, Display,
			       TEXT("RTS_HEDGEHOG_LINE_TEST compare %s scanned reachable %d/%d"), *ComparedHedgehog->GetName(),
			       ComparedCover.ScannedReachableCount, ComparedCover.ScannedCount);
		}
	}
	EnterStep(EHedgehogLineTestStep::CheckingStacking);
}

void UHedgehogLineTestSubsystem::TickCheckingStacking()
{
	using namespace HedgehogLineTestPrivate;
	ACPPController* Controller = GetController();
	UBarbedWirePlacementComponent* Placement = GetPlacement();
	if (not IsValid(Controller) || not IsValid(Placement) || not M_Line.IsValid())
	{
		Check(false, TEXT("stacking_setup"));
		EnterStep(EHedgehogLineTestStep::SpawningVehicles);
		return;
	}
	if (M_StackDragIndex >= StackDragCount)
	{
		CheckStackDrags();
		CheckLoneHedgehogBlocksRows();
		EnterStep(EHedgehogLineTestStep::SpawningVehicles);
		return;
	}
	if (not bM_IsStackDragStarted)
	{
		StartStackDrag(*Controller, *Placement);
		return;
	}
	if (AdvanceStackDragCursor(*Placement))
	{
		return;
	}
	M_StackDragPlanCounts.Add(Placement->MapTest_GetPlannedSpans().Num());
	if (M_StackDragIndex == StackDragCount - 1)
	{
		bM_StackContinuationStartSnapped = Placement->MapTest_GetIsStartSnapped();
	}
	// Through the controller, which also leaves its barbed wire preview mode; the unconfirmed row is removed.
	Controller->StopBarbedWirePlacement();
	Placement->MapTest_SetCursorOverride(TOptional<FVector>());
	bM_IsStackDragStarted = false;
	++M_StackDragIndex;
}

void UHedgehogLineTestSubsystem::StartStackDrag(ACPPController& Controller, UBarbedWirePlacementComponent& Placement)
{
	GetStackDrag(M_StackDragIndex, M_StackDragStart, M_StackDragEnd);
	M_CursorDistance = 0.0f;
	Placement.MapTest_SetCursorOverride(M_StackDragStart);
	Controller.StartBarbedWirePlacement(M_Trainer.Get(), GetCostPerHedgehog(), EBarrierLineKind::Hedgehogs);
	Controller.MapTest_ClickBarbedWireAt(M_StackDragStart);
	bM_IsStackDragStarted = true;
}

bool UHedgehogLineTestSubsystem::AdvanceStackDragCursor(UBarbedWirePlacementComponent& Placement)
{
	const float DragLength = FVector::Dist2D(M_StackDragStart, M_StackDragEnd);
	if (M_CursorDistance >= DragLength)
	{
		return false;
	}
	M_CursorDistance = FMath::Min(M_CursorDistance + HedgehogLineTestPrivate::CursorStep, DragLength);
	Placement.MapTest_SetCursorOverride(FMath::Lerp(M_StackDragStart, M_StackDragEnd, M_CursorDistance / DragLength));
	return true;
}

void UHedgehogLineTestSubsystem::GetStackDrag(const int32 DragIndex, FVector& OutStart, FVector& OutEnd) const
{
	using namespace HedgehogLineTestPrivate;
	if (DragIndex < StackDragCount - 1)
	{
		const float EndForward = DragIndex == 0 ? StackControlEndForward : StackCrossingEndForward;
		OutStart = GetGroundInFrontOfHQ(StackDragStartForward, 0.0f);
		OutEnd = GetGroundInFrontOfHQ(EndForward, 0.0f);
		return;
	}
	// From the row's open end back towards the HQ, square to the row.
	const ARTSBarbedWireLine* Line = M_Line.Get();
	const FVector2D RowEnd = IsValid(Line) && Line->GetPieceCount() > 0
		                         ? Line->GetPieces().Last().Span.End
		                         : FVector2D(M_Path.Last());
	const FVector2D DragEnd = RowEnd - FVector2D(GetForward()) * StackContinuationLength;
	FVector Ground;
	OutStart = GetGroundAt(RowEnd, Ground) ? Ground : FVector(RowEnd, M_Path.Last().Z);
	OutEnd = GetGroundAt(DragEnd, Ground) ? Ground : FVector(DragEnd, M_Path.Last().Z);
}

FVector UHedgehogLineTestSubsystem::GetGroundInFrontOfHQ(const float ForwardDistance, const float RightDistance) const
{
	const ANomadicVehicle* HQ = M_HQ.Get();
	const FVector HQLocation = IsValid(HQ) ? HQ->GetActorLocation() : M_Path[0];
	const FVector2D Point = FVector2D(HQLocation) + FVector2D(GetForward()) * ForwardDistance +
		FVector2D(GetRight()) * RightDistance;
	FVector Ground;
	return GetGroundAt(Point, Ground) ? Ground : FVector(Point, HQLocation.Z);
}

void UHedgehogLineTestSubsystem::CheckStackDrags()
{
	using namespace HedgehogLineTestPrivate;
	const int32 ControlCount = M_StackDragPlanCounts.IsValidIndex(0) ? M_StackDragPlanCounts[0] : -1;
	const int32 CrossingCount = M_StackDragPlanCounts.IsValidIndex(1) ? M_StackDragPlanCounts[1] : -1;
	const int32 ContinuationCount = M_StackDragPlanCounts.IsValidIndex(2) ? M_StackDragPlanCounts[2] : -1;
	const FString Details = FString::Printf(
		TEXT("control=%d crossing=%d (unstacked %d) continuation=%d continuation_start_snapped=%d"), ControlCount,
		CrossingCount, StackCrossingUnstackedHedgehogs, ContinuationCount, bM_StackContinuationStartSnapped ? 1 : 0);
	Check(ControlCount == StackControlHedgehogs, TEXT("row_in_front_of_a_row_keeps_its_hedgehogs"), Details);
	// The same drag on across the row keeps only the hedgehogs in front of it.
	Check(CrossingCount == ControlCount, TEXT("row_drawn_across_a_row_stops_before_it"), Details);
	Check(ContinuationCount == StackControlHedgehogs && bM_StackContinuationStartSnapped,
	      TEXT("row_continued_from_a_row_end_keeps_its_hedgehogs"), Details);
}

void UHedgehogLineTestSubsystem::CheckLoneHedgehogBlocksRows()
{
	using namespace HedgehogLineTestPrivate;
	const AActor* LoneHedgehog = M_LoneHedgehog.Get();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSHedgehogLine* ProbeRow = IsValid(LoneHedgehog)
		                             ? GetWorld()->SpawnActor<ARTSHedgehogLine>(
			                             ARTSHedgehogLine::StaticClass(), FTransform::Identity, SpawnParameters)
		                             : nullptr;
	if (not IsValid(ProbeRow))
	{
		Check(false, TEXT("row_stops_before_a_lone_squad_hedgehog"), TEXT("no lone hedgehog or probe row"));
		return;
	}
	// One hedgehog planned square across the lone one, one well beside it.
	const FVector2D LoneCentre(LoneHedgehog->GetActorLocation());
	const FVector2D HalfSpan = FVector2D(GetForward()) * (ProbeRow->GetPieceLength() * 0.5f);
	const FVector2D Aside = FVector2D(GetRight()) * LoneProbeSideOffset;
	FBarbedWireSpan OnLone;
	OnLone.Start = LoneCentre - HalfSpan;
	OnLone.End = LoneCentre + HalfSpan;
	FBarbedWireSpan BesideLone;
	BesideLone.Start = OnLone.Start + Aside;
	BesideLone.End = OnLone.End + Aside;
	ProbeRow->SetPlannedPieces({OnLone, BesideLone}, LoneHedgehog->GetActorLocation().Z);
	const bool bOnLoneStacked = ProbeRow->GetIsPieceStackedOnOwnKind(0);
	const bool bBesideLoneStacked = ProbeRow->GetIsPieceStackedOnOwnKind(1);
	ProbeRow->Destroy();
	Check(bOnLoneStacked && not bBesideLoneStacked, TEXT("row_stops_before_a_lone_squad_hedgehog"),
	      FString::Printf(TEXT("on_lone=%d beside_lone=%d"), bOnLoneStacked ? 1 : 0, bBesideLoneStacked ? 1 : 0));
}

void UHedgehogLineTestSubsystem::TickSpawningVehicles()
{
	using namespace HedgehogLineTestPrivate;
	const ARTSBarbedWireLine* Line = M_Line.Get();
	if (not IsValid(Line) || not Line->GetPieces().IsValidIndex(HeavyCrushIndex + 1))
	{
		Check(false, TEXT("crush_setup"), TEXT("row too short"));
		EnterStep(EHedgehogLineTestStep::Done);
		return;
	}
	const FVector Behind = Line->GetPieces()[0].GroundTransform.GetLocation() - GetForward() * VehicleSpawnDistance;
	M_LightTank = SpawnVehicle(LightTankClassPath, Behind);
	M_MediumTank = SpawnVehicle(MediumTankClassPath, Behind - GetRight() * VehicleSpawnDistance);
	M_HeavyTank = SpawnVehicle(HeavyTankClassPath, Behind + GetRight() * VehicleSpawnDistance);
	Check(GetNavAgentOf(M_LightTank.Get()) == ERTSNavAgents::LightTank &&
	      GetNavAgentOf(M_MediumTank.Get()) == ERTSNavAgents::MediumTank &&
	      GetNavAgentOf(M_HeavyTank.Get()) == ERTSNavAgents::HeavyTank, TEXT("crush_vehicles_spawned"),
	      FString::Printf(TEXT("light=%s medium=%s heavy=%s"),
	                      *Global_GetRTSNavAgentName(GetNavAgentOf(M_LightTank.Get())),
	                      *Global_GetRTSNavAgentName(GetNavAgentOf(M_MediumTank.Get())),
	                      *Global_GetRTSNavAgentName(GetNavAgentOf(M_HeavyTank.Get()))));
	EnterStep(EHedgehogLineTestStep::DrivingOntoHedgehogs);
}

void UHedgehogLineTestSubsystem::TickDrivingOntoHedgehogs()
{
	using namespace HedgehogLineTestPrivate;
	if (GetStepSeconds() < VehicleSettleSeconds)
	{
		return;
	}
	PlaceVehicleOnHedgehog(M_LightTank.Get(), LightTankPieceIndex);
	PlaceVehicleOnHedgehog(M_MediumTank.Get(), MediumTankPieceIndex);
	PlaceVehicleOnHedgehog(M_HeavyTank.Get(), HeavyCrushIndex);
	EnterStep(EHedgehogLineTestStep::CheckingCrush);
}

void UHedgehogLineTestSubsystem::TickCheckingCrush()
{
	using namespace HedgehogLineTestPrivate;
	const ARTSBarbedWireLine* Line = M_Line.Get();
	if (not IsValid(Line))
	{
		Check(false, TEXT("row_alive_for_crush"));
		EnterStep(EHedgehogLineTestStep::Done);
		return;
	}
	const TArray<FBarbedWirePieceRuntime>& Pieces = Line->GetPieces();
	// The full wait for every tank: light and medium ones must show they crush nothing.
	if (GetStepSeconds() < CrushWaitSeconds)
	{
		return;
	}
	const bool bHeavyCrushed = Pieces[HeavyCrushIndex].State == EBarbedWirePieceState::Destroyed;
	TArray<FString> Destroyed;
	int32 DestroyedAwayFromHeavy = 0;
	for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
	{
		if (Pieces[PieceIndex].State != EBarbedWirePieceState::Destroyed)
		{
			continue;
		}
		Destroyed.Add(FString::FromInt(PieceIndex));
		DestroyedAwayFromHeavy += FMath::Abs(PieceIndex - HeavyCrushIndex) > 1 ? 1 : 0;
	}
	const FString Details = FString::Printf(TEXT("destroyed=[%s]"), *FString::Join(Destroyed, TEXT(",")));
	Check(Pieces[LightTankPieceIndex].State == EBarbedWirePieceState::Built, TEXT("light_tank_does_not_crush_a_hedgehog"),
	      Details);
	Check(Pieces[MediumTankPieceIndex].State == EBarbedWirePieceState::Built,
	      TEXT("medium_tank_does_not_crush_a_hedgehog"), Details);
	Check(bHeavyCrushed, TEXT("heavy_tank_crushes_the_hedgehog_it_drives_over"), Details);
	Check(DestroyedAwayFromHeavy == 0, TEXT("only_hedgehogs_under_the_heavy_tank_go"), Details);
	EnterStep(EHedgehogLineTestStep::Done);
}

float UHedgehogLineTestSubsystem::MeasurePathAcrossRow(const ERTSNavAgents Agent, const float ProbeHalfWidth) const
{
	if (M_Path.Num() < 2)
	{
		return -1.0f;
	}
	const FVector RowMiddle = FMath::Lerp(M_Path[0], M_Path.Last(), 0.5f);
	return MeasureAgentPath(Agent, RowMiddle - GetForward() * ProbeHalfWidth, RowMiddle + GetForward() * ProbeHalfWidth);
}

ANavigationData* UHedgehogLineTestSubsystem::FindAgentNavData(const ERTSNavAgents Agent) const
{
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(NavigationSystem))
	{
		return nullptr;
	}
	const FString AgentName = Global_GetRTSNavAgentName(Agent);
	for (ANavigationData* NavData : NavigationSystem->NavDataSet)
	{
		if (IsValid(NavData) && NavData->GetConfig().Name.ToString() == AgentName)
		{
			return NavData;
		}
	}
	return nullptr;
}

float UHedgehogLineTestSubsystem::MeasureAgentPath(const ERTSNavAgents Agent, const FVector& Start,
                                                   const FVector& End) const
{
	using namespace HedgehogLineTestPrivate;
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(NavigationSystem))
	{
		return -1.0f;
	}
	ANavigationData* AgentNavData = FindAgentNavData(Agent);
	const FString AgentName = Global_GetRTSNavAgentName(Agent);
	FNavLocation ProjectedStart;
	FNavLocation ProjectedEnd;
	const FVector Extent(NavProjectionExtent);
	if (not IsValid(AgentNavData) ||
		not NavigationSystem->ProjectPointToNavigation(Start, ProjectedStart, Extent, AgentNavData) ||
		not NavigationSystem->ProjectPointToNavigation(End, ProjectedEnd, Extent, AgentNavData))
	{
		UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST nav_probe %s: no navdata or projection"),
		       *AgentName);
		return -1.0f;
	}
	// Units plan with the RTS filter of their agent, which decides which areas they may cross.
	const URTSNavQueryFilterSettings* FilterSettings = URTSNavQueryFilterSettings::Get();
	const TSubclassOf<UNavigationQueryFilter> FilterClass = IsValid(FilterSettings)
		                                                        ? FilterSettings->ResolveFilterClassForAgent(Agent)
		                                                        : nullptr;
	FPathFindingQuery Query(nullptr, *AgentNavData, ProjectedStart.Location, ProjectedEnd.Location,
	                        UNavigationQueryFilter::GetQueryFilter(*AgentNavData, nullptr, FilterClass));
	const FPathFindingResult Result = NavigationSystem->FindPathSync(Query);
	if (not Result.IsSuccessful() || not Result.Path.IsValid() || Result.IsPartial())
	{
		return -1.0f;
	}
	return Result.Path->GetLength();
}

UHedgehogLineTestSubsystem::FHedgehogSocketCover UHedgehogLineTestSubsystem::GetSocketCoverOf(
	const AActor& Hedgehog,
	const URTSCoverFinderWorldSubsystem& CoverFinder) const
{
	using namespace HedgehogLineTestPrivate;
	FHedgehogSocketCover SocketCover;
	if (M_Path.Num() < 2)
	{
		return SocketCover;
	}
	const FVector RowMiddle = FMath::Lerp(M_Path[0], M_Path.Last(), 0.5f);
	const FVector HedgehogLocation = Hedgehog.GetActorLocation();
	for (const FRTSCoverPoint& CoverPoint : CoverFinder.FindCoverPointsInRadius(HedgehogLocation, SocketCoverSearchRadius))
	{
		if (CoverPoint.ProviderRegistrationId == 0 &&
			FVector::Dist2D(CoverPoint.Location, HedgehogLocation) <= OwnCoverRadius)
		{
			// Walk in from further out on the point's own side of the hedgehog.
			const FVector OutFromHedgehog = (CoverPoint.Location - HedgehogLocation).GetSafeNormal2D();
			++SocketCover.ScannedCount;
			SocketCover.ScannedReachableCount += MeasureAgentPath(ERTSNavAgents::Character,
			                                                      CoverPoint.Location + OutFromHedgehog *
			                                                      ScannedPointWalkDistance,
			                                                      CoverPoint.Location) > 0.0f
				                                     ? 1
				                                     : 0;
			continue;
		}
		// Socket cover is authored and names this hedgehog as what the soldier hides behind.
		if (CoverPoint.ProviderRegistrationId == 0 || CoverFinder.ResolveBlockingProvider(CoverPoint) != &Hedgehog)
		{
			continue;
		}
		const bool bIsInFront = FVector::DotProduct(CoverPoint.Location - HedgehogLocation, GetForward()) > 0.0f;
		SocketCover.FrontCount += bIsInFront ? 1 : 0;
		SocketCover.BackCount += bIsInFront ? 0 : 1;
		// A soldier must be able to walk there from his own side of the row.
		const FVector WalkStart = RowMiddle + GetForward() * (bIsInFront ? NavProbeHalfWidth : -NavProbeHalfWidth);
		const bool bIsReachable = MeasureAgentPath(ERTSNavAgents::Character, WalkStart, CoverPoint.Location) > 0.0f;
		SocketCover.ReachableCount += bIsReachable ? 1 : 0;
		if (not bIsReachable)
		{
			UE_LOG(LogRTSHedgehogLineTest, Display,
			       TEXT("RTS_HEDGEHOG_LINE_TEST unreachable socket point of %s at %s, %.0f cm %s the hedgehog"),
			       *Hedgehog.GetName(), *CoverPoint.Location.ToCompactString(),
			       FMath::Abs(FVector::DotProduct(CoverPoint.Location - HedgehogLocation, GetForward())),
			       bIsInFront ? TEXT("in front of") : TEXT("behind"));
		}
	}
	return SocketCover;
}

FString UHedgehogLineTestSubsystem::DescribeCoverAround(const AActor& Hedgehog,
                                                       const URTSCoverFinderWorldSubsystem& CoverFinder)
{
	using namespace HedgehogLineTestPrivate;
	// Actor bounds are no use here: a component of the hedgehog sits at the world origin.
	const FVector Origin = Hedgehog.GetActorLocation();
	TMap<FString, int32> CountPerType;
	TSet<uint32> ThinObstacleIds;
	int32 AuthoredCount = 0;
	for (const FRTSCoverPoint& CoverPoint : CoverFinder.FindCoverPointsInRadius(Origin, OwnCoverRadius))
	{
		++CountPerType.FindOrAdd(UEnum::GetDisplayValueAsText(CoverPoint.CoverType).ToString());
		ThinObstacleIds.Add(CoverPoint.ThinObstacleId);
		AuthoredCount += CoverPoint.ProviderRegistrationId != 0 ? 1 : 0;
	}
	TArray<FString> TypeTexts;
	for (const TPair<FString, int32>& TypeCount : CountPerType)
	{
		TypeTexts.Add(FString::Printf(TEXT("%s=%d"), *TypeCount.Key, TypeCount.Value));
	}
	return FString::Printf(TEXT("%s at %s: [%s] thin_ids=%d authored=%d"), *Hedgehog.GetName(),
	                       *Origin.ToCompactString(),
	                       *FString::Join(TypeTexts, TEXT(" ")), ThinObstacleIds.Num(), AuthoredCount);
}

void UHedgehogLineTestSubsystem::LogCoverDiagnostics(const ARTSBarbedWireLine& Line,
                                                     URTSCoverFinderWorldSubsystem& CoverFinder) const
{
	const TArray<FBarbedWirePieceRuntime>& Pieces = Line.GetPieces();
	for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
	{
		if (const AActor* Hedgehog = Pieces[PieceIndex].WireActor.Get())
		{
			UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST cover row[%d] %s"), PieceIndex,
			       *DescribeCoverAround(*Hedgehog, CoverFinder));
		}
	}
	TArray<const AActor*> Explained;
	if (const AActor* LoneHedgehog = M_LoneHedgehog.Get())
	{
		UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST cover lone %s"),
		       *DescribeCoverAround(*LoneHedgehog, CoverFinder));
		Explained.Add(LoneHedgehog);
	}
	if (const AActor* DesignerHedgehog = M_DesignerHedgehog.Get())
	{
		UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST cover designer %s"),
		       *DescribeCoverAround(*DesignerHedgehog, CoverFinder));
		Explained.Add(DesignerHedgehog);
	}
	if (Pieces.IsValidIndex(Pieces.Num() / 2))
	{
		Explained.Add(Pieces[Pieces.Num() / 2].WireActor.Get());
	}
	for (const AActor* Hedgehog : Explained)
	{
		if (not IsValid(Hedgehog))
		{
			continue;
		}
		UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST explain %s"), *Hedgehog->GetName());
		CoverFinder.ExplainCoverAtLocation(Hedgehog->GetActorLocation());
	}
	if (Pieces.IsValidIndex(Pieces.Num() / 2) && IsValid(Pieces[Pieces.Num() / 2].WireActor.Get()))
	{
		LogHedgehogNavFootprint(*Pieces[Pieces.Num() / 2].WireActor.Get());
	}
}

int32 UHedgehogLineTestSubsystem::CountPreviewSoldiersInRowCover(const ARTSBarbedWireLine& Line,
                                                                const URTSCoverFinderWorldSubsystem& CoverFinder,
                                                                const float SideSign,
                                                                int32& OutOnSocketCover,
                                                                int32& OutReachable) const
{
	using namespace HedgehogLineTestPrivate;
	OutOnSocketCover = 0;
	OutReachable = 0;
	const TArray<FBarbedWirePieceRuntime>& Pieces = Line.GetPieces();
	if (not Pieces.IsValidIndex(Pieces.Num() / 2) || not IsValid(Pieces[Pieces.Num() / 2].WireActor.Get()))
	{
		return 0;
	}
	TSet<const AActor*> RowHedgehogs;
	for (const FBarbedWirePieceRuntime& Piece : Pieces)
	{
		RowHedgehogs.Add(Piece.WireActor.Get());
	}
	const FVector MiddleHedgehog = Pieces[Pieces.Num() / 2].WireActor->GetActorLocation();
	const FVector OutToTheSide = GetForward() * SideSign;
	FSquadMovePlanRequest Request;
	Request.Anchor = MiddleHedgehog + OutToTheSide * PreviewCursorDistance;
	// The squad faces across the row, so the cover it wants is on its own side of the hedgehogs.
	Request.Facing = -OutToTheSide;
	Request.bFacingChosenByPlayer = true;
	Request.SquadCount = 1;
	for (int32 SoldierIndex = 0; SoldierIndex < PreviewSoldierCount; ++SoldierIndex)
	{
		FSquadMovePlannerUnit& Soldier = Request.Units.AddDefaulted_GetRef();
		Soldier.SquadIndex = 0;
		Soldier.Location = MiddleHedgehog + OutToTheSide * PreviewSquadDistance + GetRight() * (SoldierIndex *
			PreviewSoldierSpacing);
	}
	Request.CoverPoints = CoverFinder.FindCoverPointsInRadius(Request.Anchor,
	                                                          FSquadMovePlanner::GetCoverQueryRadius(Request));
	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	int32 InRowCover = 0;
	const FVector SquadStart = MiddleHedgehog + OutToTheSide * PreviewSquadDistance;
	for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
	{
		if (not Position.GetIsCover())
		{
			continue;
		}
		const bool bIsSocketPoint = Position.CoverPoint.ProviderRegistrationId != 0;
		const bool bIsReachable = MeasureAgentPath(ERTSNavAgents::Character, SquadStart, Position.Location) > 0.0f;
		// Scanned hedgehog points stand in the hedgehog's frame, inside the area that keeps infantry out, for every
		// hedgehog alike; only the sockets this row adds are held to being reachable.
		OutReachable += bIsSocketPoint && bIsReachable ? 1 : 0;
		UE_LOG(LogRTSHedgehogLineTest, Display,
		       TEXT("RTS_HEDGEHOG_LINE_TEST preview side=%.0f cover at %s socket=%d reachable=%d %.0f cm across from the middle hedgehog"),
		       SideSign, *Position.Location.ToCompactString(), Position.CoverPoint.ProviderRegistrationId != 0 ? 1 : 0,
		       bIsReachable ? 1 : 0, FVector::DotProduct(Position.Location - MiddleHedgehog, GetForward()));
		if (not RowHedgehogs.Contains(CoverFinder.ResolveBlockingProvider(Position.CoverPoint)))
		{
			continue;
		}
		++InRowCover;
		OutOnSocketCover += Position.CoverPoint.ProviderRegistrationId != 0 ? 1 : 0;
	}
	return InRowCover;
}

void UHedgehogLineTestSubsystem::LogHedgehogNavFootprint(const AActor& Hedgehog) const
{
	const FVector HedgehogLocation = Hedgehog.GetActorLocation();
	const FVector Across = GetForward();
	TArray<UPrimitiveComponent*> Primitives;
	Hedgehog.GetComponents<UPrimitiveComponent>(Primitives);
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		const FVector BoundsOffset = Primitive->Bounds.Origin - HedgehogLocation;
		const FVector BoxExtent = Primitive->Bounds.BoxExtent;
		const float HalfWidthAcross = FMath::Abs(BoxExtent.X * Across.X) + FMath::Abs(BoxExtent.Y * Across.Y);
		const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Primitive);
		const FString MeshName = IsValid(MeshComponent) && IsValid(MeshComponent->GetStaticMesh())
			                         ? MeshComponent->GetStaticMesh()->GetName()
			                         : FString(TEXT("-"));
		UE_LOG(LogRTSHedgehogLineTest, Display,
		       TEXT("RTS_HEDGEHOG_LINE_TEST footprint %s %s (%s): centre_across=%.0f half_width_across=%.0f offset=%s ")
		       TEXT("affects_nav=%d collision=%d visible=%d mesh=%s"),
		       *Hedgehog.GetName(), *Primitive->GetName(), *Primitive->GetClass()->GetName(),
		       FVector::DotProduct(BoundsOffset, Across), HalfWidthAcross, *BoundsOffset.ToCompactString(),
		       Primitive->CanEverAffectNavigation() ? 1 : 0, Primitive->IsCollisionEnabled() ? 1 : 0,
		       Primitive->IsVisible() && not Primitive->bHiddenInGame ? 1 : 0, *MeshName);
	}
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	ANavigationData* CharacterNavData = FindAgentNavData(ERTSNavAgents::Character);
	const URTSNavQueryFilterSettings* FilterSettings = URTSNavQueryFilterSettings::Get();
	if (not IsValid(NavigationSystem) || not IsValid(CharacterNavData) || not IsValid(FilterSettings))
	{
		return;
	}
	const FSharedConstNavQueryFilter InfantryFilter = UNavigationQueryFilter::GetQueryFilter(
		*CharacterNavData, nullptr, FilterSettings->ResolveFilterClassForAgent(ERTSNavAgents::Character));
	// One character per step across the hedgehog: '.' infantry may stand there, '#' it may not.
	constexpr float ScanHalfWidth = 400.0f;
	constexpr float ScanStep = 10.0f;
	const FVector ScanExtent(2.0f, 2.0f, 200.0f);
	FString Strip;
	for (float Distance = -ScanHalfWidth; Distance <= ScanHalfWidth; Distance += ScanStep)
	{
		FNavLocation Projected;
		const bool bOnNavigation = NavigationSystem->ProjectPointToNavigation(
			HedgehogLocation + Across * Distance, Projected, ScanExtent, CharacterNavData, InfantryFilter);
		Strip.AppendChar(bOnNavigation ? TEXT('.') : TEXT('#'));
	}
	UE_LOG(LogRTSHedgehogLineTest, Display,
	       TEXT("RTS_HEDGEHOG_LINE_TEST nav_strip %s from -%.0f to +%.0f cm across, %.0f cm a step: %s"),
	       *Hedgehog.GetName(), ScanHalfWidth, ScanHalfWidth, ScanStep, *Strip);
}

int32 UHedgehogLineTestSubsystem::CountCoverPointsNear(const FVector& Location, const float Radius) const
{
	const URTSCoverFinderWorldSubsystem* CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	return IsValid(CoverFinder) ? CoverFinder->FindCoverPointsInRadius(Location, Radius).Num() : 0;
}

AActor* UHedgehogLineTestSubsystem::SpawnVehicle(const TCHAR* ClassPath, const FVector& Location)
{
	UClass* VehicleClass = LoadClass<AActor>(nullptr, ClassPath);
	if (not IsValid(VehicleClass))
	{
		UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST no vehicle class %s"), ClassPath);
		return nullptr;
	}
	FVector Ground;
	const FVector SpawnLocation = GetGroundAt(FVector2D(Location), Ground) ? Ground : Location;
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return GetWorld()->SpawnActor<AActor>(
		VehicleClass, SpawnLocation + FVector(0.0f, 0.0f, HedgehogLineTestPrivate::VehicleDropHeight),
		GetForward().Rotation(), SpawnParameters);
}

void UHedgehogLineTestSubsystem::PlaceVehicleOnHedgehog(AActor* Vehicle, const int32 PieceIndex) const
{
	const ARTSBarbedWireLine* Line = M_Line.Get();
	if (not IsValid(Vehicle) || not IsValid(Line) || not Line->GetPieces().IsValidIndex(PieceIndex))
	{
		return;
	}
	const FVector PieceCentre = Line->GetPieces()[PieceIndex].GroundTransform.GetLocation();
	Vehicle->SetActorLocationAndRotation(PieceCentre + FVector(0.0f, 0.0f, HedgehogLineTestPrivate::VehicleDropHeight),
	                                     GetForward().Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
}

ERTSNavAgents UHedgehogLineTestSubsystem::GetNavAgentOf(const AActor* Actor)
{
	const IRTSNavAgentInterface* NavAgent = Cast<IRTSNavAgentInterface>(Actor);
	return NavAgent != nullptr ? NavAgent->GetRTSNavAgentType() : ERTSNavAgents::NONE;
}

ACPPController* UHedgehogLineTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

UBarbedWirePlacementComponent* UHedgehogLineTestSubsystem::GetPlacement() const
{
	const ACPPController* Controller = GetController();
	return IsValid(Controller) ? Controller->MapTest_GetBarbedWirePlacement() : nullptr;
}

bool UHedgehogLineTestSubsystem::FindHQ()
{
	for (TActorIterator<ANomadicVehicle> NomadicIterator(GetWorld()); NomadicIterator; ++NomadicIterator)
	{
		ANomadicVehicle* Nomadic = *NomadicIterator;
		const URTSComponent* RTSComponent = IsValid(Nomadic) ? Nomadic->GetRTSComponent() : nullptr;
		if (IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == 1 &&
			RTSComponent->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq)
		{
			M_HQ = Nomadic;
			return true;
		}
	}
	return false;
}

void UHedgehogLineTestSubsystem::GivePlayerResources() const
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
		ResourceManager->CheatAddStorage(Resource, HedgehogLineTestPrivate::TestResourceAmount);
	}
}

void UHedgehogLineTestSubsystem::KeepHQAnimating() const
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

TMap<ERTSResourceType, int32> UHedgehogLineTestSubsystem::GetCostPerHedgehog() const
{
	return {{
		ERTSResourceType::Resource_Radixite,
		DeveloperSettings::GameBalance::UnitCosts::Bxps::GerHedgehogLine_RadixitePerPiece
	}};
}

int32 UHedgehogLineTestSubsystem::GetRadixite() const
{
	const ACPPController* Controller = GetController();
	const UPlayerResourceManager* ResourceManager = IsValid(Controller)
		                                                ? Controller->GetPlayerResourceManager()
		                                                : nullptr;
	return IsValid(ResourceManager) ? ResourceManager->GetResourceAmount(ERTSResourceType::Resource_Radixite) : 0;
}

bool UHedgehogLineTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	const UWorld* World = GetWorld();
	const ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(World) || not IsValid(HQ))
	{
		return false;
	}
	const float Height = HQ->GetActorLocation().Z;
	FHitResult GroundHit;
	const FVector TraceStart(Location2D, Height + HedgehogLineTestPrivate::GroundTraceHalfHeight);
	const FVector TraceEnd(Location2D, Height - HedgehogLineTestPrivate::GroundTraceHalfHeight);
	if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE))
	{
		return false;
	}
	OutGround = GroundHit.ImpactPoint;
	return true;
}

FVector UHedgehogLineTestSubsystem::GetForward() const
{
	return FRotator(0.0f, M_TestYaw, 0.0f).Vector();
}

FVector UHedgehogLineTestSubsystem::GetRight() const
{
	return FRotator(0.0f, M_TestYaw + 90.0f, 0.0f).Vector();
}

void UHedgehogLineTestSubsystem::ChooseClearTestYaw()
{
	using namespace HedgehogLineTestPrivate;
	const ANomadicVehicle* HQ = M_HQ.Get();
	if (not IsValid(HQ))
	{
		return;
	}
	const float HQYaw = HQ->GetActorRotation().Yaw;
	M_TestYaw = HQYaw;
	for (const float YawOffset : TestYawOffsets)
	{
		const float CandidateYaw = HQYaw + YawOffset;
		const FVector Forward = FRotator(0.0f, CandidateYaw, 0.0f).Vector();
		const FVector AreaCentre = HQ->GetActorLocation() + Forward * ((TestAreaNear + TestAreaFar) * 0.5f) +
			FVector(0.0f, 0.0f, TestAreaHalfHeight);
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HedgehogLineTestArea), false, HQ);
		GetWorld()->OverlapMultiByChannel(
			Overlaps, AreaCentre, FRotator(0.0f, CandidateYaw, 0.0f).Quaternion(), COLLISION_OBJ_BUILDING_PLACEMENT,
			FCollisionShape::MakeBox(FVector((TestAreaFar - TestAreaNear) * 0.5f, TestAreaHalfWidth,
			                                 TestAreaHalfHeight)), QueryParams);
		int32 Obstacles = Overlaps.FilterByPredicate([](const FOverlapResult& Overlap)
		{
			return IsValid(Overlap.GetActor()) && not Overlap.GetActor()->IsA<ACharacter>();
		}).Num();
		const FTransform AreaFrame(FRotator(0.0f, CandidateYaw, 0.0f), AreaCentre);
		for (TActorIterator<ANomadicVehicle> NomadicIterator(GetWorld()); NomadicIterator; ++NomadicIterator)
		{
			const ANomadicVehicle* Nomadic = *NomadicIterator;
			if (not IsValid(Nomadic) || Nomadic == HQ)
			{
				continue;
			}
			const FVector Local = AreaFrame.InverseTransformPosition(Nomadic->GetActorLocation());
			const bool bIsInArea = FMath::Abs(Local.X) <= (TestAreaFar - TestAreaNear) * 0.5f + NomadicBuildingRadius &&
				FMath::Abs(Local.Y) <= TestAreaHalfWidth + NomadicBuildingRadius;
			Obstacles += bIsInArea ? 1 : 0;
		}
		UE_LOG(LogRTSHedgehogLineTest, Display, TEXT("RTS_HEDGEHOG_LINE_TEST test_area yaw_offset=%.0f obstacles=%d"),
		       YawOffset, Obstacles);
		if (Obstacles == 0)
		{
			M_TestYaw = CandidateYaw;
			return;
		}
	}
}

void UHedgehogLineTestSubsystem::MakePath()
{
	using namespace HedgehogLineTestPrivate;
	const ANomadicVehicle* HQ = M_HQ.Get();
	const FVector2D Forward(GetForward());
	const FVector2D Right(GetRight());
	const FVector2D Middle = FVector2D(HQ->GetActorLocation()) + Forward * RowDistanceFromHQ;
	M_Path.Reset();
	for (const FVector2D& Point : {Middle - Right * RowHalfLength, Middle + Right * RowHalfLength})
	{
		FVector Ground;
		M_Path.Add(GetGroundAt(Point, Ground) ? Ground : FVector(Point, HQ->GetActorLocation().Z));
	}
}

bool UHedgehogLineTestSubsystem::ClickHedgehogMenuItem() const
{
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Widgets, UW_TrainingItem::StaticClass(), false);
	for (UUserWidget* Widget : Widgets)
	{
		UW_TrainingItem* TrainingItem = Cast<UW_TrainingItem>(Widget);
		if (not IsValid(TrainingItem) || not (TrainingItem->GetTrainingItemState().ItemID ==
			HedgehogLineTestPrivate::HedgehogOption))
		{
			continue;
		}
		UFunction* ClickFunction = TrainingItem->FindFunction(TEXT("OnClickedTrainingItem"));
		if (ClickFunction == nullptr)
		{
			return false;
		}
		// What the item's button calls when the player clicks it.
		struct FClickParameters
		{
			bool bIsLeftClick;
		};
		FClickParameters Parameters{true};
		TrainingItem->ProcessEvent(ClickFunction, &Parameters);
		return true;
	}
	return false;
}

bool UHedgehogLineTestSubsystem::GetIsLineDone(const ARTSBarbedWireLine* Line)
{
	if (not IsValid(Line) || Line->GetPieceCount() == 0)
	{
		return false;
	}
	return not Line->GetPieces().ContainsByPredicate([](const FBarbedWirePieceRuntime& Piece)
	{
		return Piece.State == EBarbedWirePieceState::Planned || Piece.State == EBarbedWirePieceState::Building;
	});
}
#endif

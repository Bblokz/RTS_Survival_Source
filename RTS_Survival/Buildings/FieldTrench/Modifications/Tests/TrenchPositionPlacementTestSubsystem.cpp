// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchPositionPlacementTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/Tests/TrenchPositionTestHelpers.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/W_TrainingItem.h"
#include "RTS_Survival/Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTrenchPositionPlacementTest, Log, All);

#if RTS_WITH_MAP_TESTS
namespace TrenchPositionPlacementTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("TrenchPositionPlacementValidate");
	const TCHAR* const CaptureSwitch = TEXT("TrenchPositionCapture=");
	const TCHAR* const MenuCaptureName = TEXT("TrenchPosition_Menu_BarriersTabAndGhost.png");
	constexpr float MenuCaptureSettleSeconds = 1.5f;
	constexpr int32 MenuCaptureStraightNumber = 2;
	constexpr float StartDelaySeconds = 3.0f;
	constexpr float HQWaitSeconds = 30.0f;
	constexpr float ConversionFastForwardSeconds = 30.0f;
	constexpr float DigTimeoutSeconds = 60.0f;
	constexpr float TestTimeoutSeconds = 300.0f;
	constexpr int32 TestResourceAmount = 1000000;
	constexpr int32 FramesBeforeExit = 5;
	// The HQ layout's fourth tab.
	constexpr int32 BarriersTabIndex = 3;
	constexpr int32 OtherPlayer = RTSPlayers::FirstAIPlayer;
	// The trenches lie across the way out of the HQ: this far in front of it, each one this much further out.
	constexpr float TrenchDistanceFromHQ = 2000.0f;
	constexpr float TrenchRowSpacing = 800.0f;
	constexpr int32 TrenchStraights = 7;
	constexpr int32 UndugTrenchStraights = 3;
	// Slow enough that the third trench is still undug when the test ends.
	constexpr float UndugDigSecondsPerMetre = 600.0f;
	constexpr float CandidateYaws[] = {0.0f, 90.0f, 180.0f, 270.0f, 45.0f, 135.0f, 225.0f, 315.0f};
	// The cursor rests this far beside the trench's centreline; the ghost must jump the rest.
	constexpr float CursorBesideTrenchCm = 200.0f;
	constexpr float CursorOffTrenchCm = 1300.0f;
	constexpr float SameSpotToleranceCm = 5.0f;
	// The post of a position stands on the centreline of its piece.
	constexpr float CentrelineToleranceCm = 10.0f;
	// A fake spot this close to a post is refused, one this far from it is not.
	constexpr float PostAgainstPostCm = 100.0f;
	constexpr int32 MG42Radixite = 100;
	constexpr int32 PanzerschreckRadixite = 200;
	constexpr int32 MortarRadixite = 150;
	constexpr int32 ObservationRadixite = 75;

	FTrainingOption MakeOption(const EBuildingExpansionType Type)
	{
		return FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type));
	}

	FVector GetAxis(const float Yaw)
	{
		return FRotator(0.0f, Yaw, 0.0f).Vector();
	}

	int32 GetExpectedRadixite(const EBuildingExpansionType Type)
	{
		switch (Type)
		{
		case EBuildingExpansionType::BTX_GerTrenchMG42: return MG42Radixite;
		case EBuildingExpansionType::BTX_GerTrenchPanzerschreck: return PanzerschreckRadixite;
		case EBuildingExpansionType::BTX_GerTrenchMortar: return MortarRadixite;
		default: return ObservationRadixite;
		}
	}
}
#endif

bool UTrenchPositionPlacementTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), TrenchPositionPlacementTestPrivate::TestSwitch);
#else
	return false;
#endif
}

TStatId UTrenchPositionPlacementTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTrenchPositionPlacementTestSubsystem, STATGROUP_Tickables);
}

void UTrenchPositionPlacementTestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = GetWorld();
	if (bM_IsFinished)
	{
		if (M_ExitFramesLeft > 0 && --M_ExitFramesLeft == 0)
		{
			FPlatformMisc::RequestExit(false, TEXT("TrenchPositionPlacementValidate"));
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
		FParse::Value(FCommandLine::Get(), TrenchPositionPlacementTestPrivate::CaptureSwitch, M_CaptureDirectory);
		UE_LOG(LogRTSTrenchPositionPlacementTest, Display, TEXT("RTS_TRENCH_POSITION_PLACEMENT_TEST started map=%s"),
		       *World->GetName());
	}
	if (World->GetTimeSeconds() - M_TestStartSeconds > TrenchPositionPlacementTestPrivate::TestTimeoutSeconds)
	{
		Check(false, TEXT("test_timeout"), FString::Printf(TEXT("step=%s"), *UEnum::GetValueAsString(M_Step)));
		Finish();
		return;
	}
	KeepHQAnimating();
	switch (M_Step)
	{
	case ETrenchPositionPlacementTestStep::WaitingForStart: TickWaitingForStart(); return;
	case ETrenchPositionPlacementTestStep::ExpandingHQ: TickExpandingHQ(); return;
	case ETrenchPositionPlacementTestStep::DiggingTrenches: TickDiggingTrenches(); return;
	case ETrenchPositionPlacementTestStep::ShowingMenu: TickShowingMenu(); return;
	case ETrenchPositionPlacementTestStep::Placing: TickPlacing(); return;
	default: Finish(); return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
void UTrenchPositionPlacementTestSubsystem::Check(const bool bCondition, const FString& Description,
                                                  const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSTrenchPositionPlacementTest, Display, TEXT("RTS_TRENCH_POSITION_PLACEMENT_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UTrenchPositionPlacementTestSubsystem::EnterStep(const ETrenchPositionPlacementTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = GetWorld()->GetTimeSeconds();
}

float UTrenchPositionPlacementTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartSeconds;
}

void UTrenchPositionPlacementTestSubsystem::Finish()
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	M_ExitFramesLeft = TrenchPositionPlacementTestPrivate::FramesBeforeExit;
	UE_LOG(LogRTSTrenchPositionPlacementTest, Display,
	       TEXT("RTS_TRENCH_POSITION_PLACEMENT_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
}

void UTrenchPositionPlacementTestSubsystem::TickWaitingForStart()
{
	using namespace TrenchPositionPlacementTestPrivate;
	TrenchPositionTestHelpers::StartGameIfWaiting(*GetWorld());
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
	ANomadicVehicle* HQ = M_HQ.Get();
	if (HQ->GetIsInTruckMode())
	{
		const ECommandQueueError Error = HQ->CreateBuildingAtLocation(
			HQ->GetActorLocation(), HQ->GetActorRotation(), true);
		Check(Error == ECommandQueueError::NoError, TEXT("hq_expand_ordered"));
	}
	EnterStep(ETrenchPositionPlacementTestStep::ExpandingHQ);
}

void UTrenchPositionPlacementTestSubsystem::TickExpandingHQ()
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
		if (GetStepSeconds() >= TrenchPositionPlacementTestPrivate::ConversionFastForwardSeconds)
		{
			(void)HQ->ShippingTest_ForceFinishConversionToBuilding();
		}
		return;
	}
	M_Trainer = Trainer;
	CheckBarriersTab();
	if (not SpawnTrenches())
	{
		Check(false, TEXT("ground_for_the_trenches_found"));
		Finish();
		return;
	}
	EnterStep(ETrenchPositionPlacementTestStep::DiggingTrenches);
}

void UTrenchPositionPlacementTestSubsystem::CheckBarriersTab()
{
	using namespace TrenchPositionPlacementTestPrivate;
	const UTrainerComponent* Trainer = M_Trainer.Get();
	const FTrainingOption HedgehogOption = MakeOption(EBuildingExpansionType::BTX_GerHedgehogLine);
	const FTrainingSubSectionState* Barriers = Trainer->GetTrainingSubSections().FindByPredicate(
		[&HedgehogOption](const FTrainingSubSectionState& SubSection)
		{
			return SubSection.Options.Contains(HedgehogOption);
		});
	Check(Barriers != nullptr && Barriers->DisplayName.ToString() == TEXT("Barriers"),
	      TEXT("hq_has_barriers_tab_with_hedgehogs"));
	if (Barriers == nullptr)
	{
		return;
	}
	const int32 HedgehogIndex = Barriers->Options.IndexOfByKey(HedgehogOption);
	int32 ExpectedIndex = HedgehogIndex + 1;
	for (const EBuildingExpansionType Type : TrenchModifications::GetPlayerTypes())
	{
		const int32 OptionIndex = Barriers->Options.IndexOfByKey(MakeOption(Type));
		Check(OptionIndex == ExpectedIndex, TEXT("position_in_barriers_tab_after_the_hedgehogs"),
		      FString::Printf(TEXT("%s slot=%d expected=%d"), *Global_GetBxpTypeEnumAsString(Type), OptionIndex,
		                      ExpectedIndex));
		++ExpectedIndex;
	}
	Check(TrenchModifications::GetPlayerTypes().Num() == 4, TEXT("four_positions_for_the_player"),
	      FString::Printf(TEXT("types=%d"), TrenchModifications::GetPlayerTypes().Num()));
}

bool UTrenchPositionPlacementTestSubsystem::SpawnTrenches()
{
	using namespace TrenchPositionPlacementTestPrivate;
	using namespace TrenchPositionTestHelpers;
	UWorld& World = *GetWorld();
	const FVector HQLocation = M_HQ->GetActorLocation();
	const float TrenchLength = TrenchStraights * StraightLengthCm;
	for (const float Yaw : CandidateYaws)
	{
		const FVector OutOfHQ = GetAxis(Yaw);
		const float TrenchYaw = FRotator::NormalizeAxis(Yaw + 90.0f);
		const FVector Start = HQLocation + OutOfHQ * TrenchDistanceFromHQ - GetAxis(TrenchYaw) * TrenchLength * 0.5f;
		if (not GetIsGroundFreeForTrench(World, Start, TrenchYaw, TrenchLength, M_TrenchStart) ||
			not GetIsGroundFreeForTrench(World, Start + OutOfHQ * TrenchRowSpacing, TrenchYaw, TrenchLength,
			                             M_ForeignTrenchStart) ||
			not GetIsGroundFreeForTrench(World, Start + OutOfHQ * TrenchRowSpacing * 2.0f, TrenchYaw,
			                             UndugTrenchStraights * StraightLengthCm, M_UndugTrenchStart))
		{
			continue;
		}
		M_TrenchYaw = TrenchYaw;
		M_Trench = SpawnStraightTrench(World, M_TrenchStart, TrenchYaw, TrenchStraights, RTSPlayers::HumanPlayer,
		                               FastDigSecondsPerMetre);
		M_ForeignTrench = SpawnStraightTrench(World, M_ForeignTrenchStart, TrenchYaw, TrenchStraights, OtherPlayer,
		                                      FastDigSecondsPerMetre);
		M_UndugTrench = SpawnStraightTrench(World, M_UndugTrenchStart, TrenchYaw, UndugTrenchStraights,
		                                    RTSPlayers::HumanPlayer, UndugDigSecondsPerMetre);
		UE_LOG(LogRTSTrenchPositionPlacementTest, Display,
		       TEXT("RTS_TRENCH_POSITION_PLACEMENT_TEST trenches at %s yaw=%.0f"), *M_TrenchStart.ToCompactString(),
		       TrenchYaw);
		return M_Trench.IsValid() && M_ForeignTrench.IsValid() && M_UndugTrench.IsValid();
	}
	return false;
}

void UTrenchPositionPlacementTestSubsystem::TickDiggingTrenches()
{
	using namespace TrenchPositionPlacementTestPrivate;
	if (not TrenchPositionTestHelpers::GetIsFullyDug(M_Trench.Get()) ||
		not TrenchPositionTestHelpers::GetIsFullyDug(M_ForeignTrench.Get()))
	{
		if (GetStepSeconds() > DigTimeoutSeconds)
		{
			Check(false, TEXT("trenches_dug_in_time"));
			Finish();
		}
		return;
	}
	ACPPController* Controller = GetController();
	Controller->SelectSingleUnitFromUI(M_HQ.Get());
	const UMainGameUI* MainGameUI = Controller->GetMainMenuUI();
	UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr;
	if (IsValid(MenuManager))
	{
		MenuManager->OnSubSectionTabClicked(BarriersTabIndex);
	}
	EnterStep(M_CaptureDirectory.IsEmpty()
		? ETrenchPositionPlacementTestStep::Placing
		: ETrenchPositionPlacementTestStep::ShowingMenu);
}

void UTrenchPositionPlacementTestSubsystem::TickShowingMenu()
{
	using namespace TrenchPositionPlacementTestPrivate;
	UTrenchModificationPlacementComponent* Placement = GetPlacement();
	ACPPController* Controller = GetController();
	if (not IsValid(Placement) || not IsValid(Controller))
	{
		EnterStep(ETrenchPositionPlacementTestStep::Placing);
		return;
	}
	if (bM_RequestedMenuCapture)
	{
		// The picture was written at the end of the last frame; the checks pick their positions themselves.
		Placement->CancelPlacement();
		EnterStep(ETrenchPositionPlacementTestStep::Placing);
		return;
	}
	if (not bM_PickedPositionForCapture)
	{
		bM_PickedPositionForCapture = true;
		PickPosition(EBuildingExpansionType::BTX_GerTrenchMG42);
		// The camera only moves while unlocked; it is locked again so the machine's cursor does not scroll it away.
		Controller->SetCameraMovementDisabled(false);
		Controller->FocusCameraOnLocation(
			TrenchPositionTestHelpers::GetStraightCentre(M_TrenchStart, M_TrenchYaw, MenuCaptureStraightNumber));
		Controller->SetCameraMovementDisabled(true);
	}
	// Every tick: the ghost follows the machine's cursor otherwise.
	Placement->MapTest_SetCursorOverride(GetCursorBesideStraight(M_TrenchStart, MenuCaptureStraightNumber));
	Placement->MapTest_UpdatePreview();
	if (GetStepSeconds() < MenuCaptureSettleSeconds)
	{
		return;
	}
	const FString CapturePath = FPaths::Combine(M_CaptureDirectory, MenuCaptureName);
	FScreenshotRequest::RequestScreenshot(CapturePath, true, false);
	UE_LOG(LogRTSTrenchPositionPlacementTest, Display, TEXT("RTS_TRENCH_POSITION_PLACEMENT_TEST capture %s"),
	       *CapturePath);
	bM_RequestedMenuCapture = true;
}

void UTrenchPositionPlacementTestSubsystem::TickPlacing()
{
	using namespace TrenchPositionPlacementTestPrivate;
	if (not IsValid(GetPlacement()) || not M_Trench.IsValid())
	{
		Check(false, TEXT("placement_component_and_trench"));
		Finish();
		return;
	}
	CheckRefusedClicks();
	CheckGhostSnapsOntoPiece(2);
	const ARTSTrenchModification* MG42 = PlaceAndCheck(EBuildingExpansionType::BTX_GerTrenchMG42, 2, MG42Radixite);
	if (IsValid(MG42))
	{
		CheckOnePerPieceAndSpacing(*MG42, 2);
	}
	ARTSTrenchModification* Panzerschreck = PlaceAndCheck(
		EBuildingExpansionType::BTX_GerTrenchPanzerschreck, 4, PanzerschreckRadixite);
	(void)PlaceAndCheck(EBuildingExpansionType::BTX_GerTrenchMortar, 6, MortarRadixite);
	(void)PlaceAndCheck(EBuildingExpansionType::BTX_GerTrenchObservation, 7, ObservationRadixite);
	Check(M_Trench->GetModificationCount() == 4, TEXT("four_positions_on_the_trench"),
	      FString::Printf(TEXT("positions=%d"), M_Trench->GetModificationCount()));
	if (IsValid(Panzerschreck))
	{
		CheckSaleRefundsPosition(*Panzerschreck, PanzerschreckRadixite);
	}
	EnterStep(ETrenchPositionPlacementTestStep::Done);
}

void UTrenchPositionPlacementTestSubsystem::CheckRefusedClicks()
{
	using namespace TrenchPositionPlacementTestPrivate;
	UTrenchModificationPlacementComponent* Placement = GetPlacement();
	PickPosition(EBuildingExpansionType::BTX_GerTrenchMG42);
	Check(Placement->GetIsPlacing() && Placement->GetPlacedType() == EBuildingExpansionType::BTX_GerTrenchMG42,
	      TEXT("menu_pick_starts_placing_the_mg42"));
	const int32 RadixiteBefore = TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld());
	const FVector AcrossTrench = GetAxis(M_TrenchYaw - 90.0f);

	// Off every trench: the ghost stays under the cursor and cannot be set.
	const FVector OffTrench = TrenchPositionTestHelpers::GetStraightCentre(M_TrenchStart, M_TrenchYaw, 3) -
		AcrossTrench * CursorOffTrenchCm;
	const bool bSetOffTrench = ClickAt(OffTrench);
	const FTrenchModificationPlacementTarget OffTarget = Placement->MapTest_GetTarget();
	const ARTSTrenchModification* Ghost = Placement->MapTest_GetPreview();
	Check(not bSetOffTrench && not OffTarget.GetIsOnTrench() && Placement->GetIsPlacing(),
	      TEXT("click_off_the_trench_sets_nothing"),
	      FString::Printf(TEXT("refusal=%d"), static_cast<int32>(OffTarget.Refusal)));
	Check(IsValid(Ghost) && FVector::Dist2D(Ghost->GetActorLocation(), OffTrench) < SameSpotToleranceCm,
	      TEXT("ghost_follows_the_cursor_off_the_trench"));
	const FLongestWeaponRange& ShownRange = Placement->MapTest_GetShownWeaponRange();
	Check(Placement->MapTest_GetIsWeaponRangeRingShown() && IsValid(Ghost) && IsValid(Ghost->GetGun()) &&
	      FMath::IsNearlyEqual(ShownRange.Range, Ghost->GetGun()->GetMaxWeaponRange(), SameSpotToleranceCm),
	      TEXT("ghost_shows_the_range_of_its_gun"), FString::Printf(TEXT("range=%.0f"), ShownRange.Range));

	// Another player's trench.
	const bool bSetOnForeign = ClickAt(GetCursorBesideStraight(M_ForeignTrenchStart, 2));
	const FTrenchModificationPlacementTarget ForeignTarget = Placement->MapTest_GetTarget();
	Check(not bSetOnForeign && ForeignTarget.Trench == M_ForeignTrench &&
	      ForeignTarget.Refusal == ETrenchModificationRefusal::NotOwnTrench && M_ForeignTrench->GetModificationCount() == 0,
	      TEXT("click_on_another_players_trench_sets_nothing"),
	      FString::Printf(TEXT("refusal=%d"), static_cast<int32>(ForeignTarget.Refusal)));

	// The player's own trench that is not dug yet.
	const bool bSetOnUndug = ClickAt(GetCursorBesideStraight(M_UndugTrenchStart, 2));
	const FTrenchModificationPlacementTarget UndugTarget = Placement->MapTest_GetTarget();
	const int32 UndugPieces = M_UndugTrench->GetPieceCount() - M_UndugTrench->GetBuiltPieceCount();
	Check(not bSetOnUndug && not UndugTarget.GetCanBeSet() && M_UndugTrench->GetModificationCount() == 0 &&
	      UndugPieces > 0 && M_UndugTrench->GetModificationRefusal(M_UndugTrench->GetPieceCount() - 2,
	                                                             RTSPlayers::HumanPlayer) ==
	      ETrenchModificationRefusal::PieceNotBuilt,
	      TEXT("click_on_an_undug_trench_sets_nothing"),
	      FString::Printf(TEXT("refusal=%d undug_pieces=%d"), static_cast<int32>(UndugTarget.Refusal), UndugPieces));
	Check(TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld()) == RadixiteBefore,
	      TEXT("refused_clicks_cost_nothing"));
}

void UTrenchPositionPlacementTestSubsystem::CheckGhostSnapsOntoPiece(const int32 StraightNumber)
{
	using namespace TrenchPositionPlacementTestPrivate;
	UTrenchModificationPlacementComponent* Placement = GetPlacement();
	const FVector Cursor = GetCursorBesideStraight(M_TrenchStart, StraightNumber);
	Placement->MapTest_SetCursorOverride(Cursor);
	Placement->MapTest_UpdatePreview();
	const FTrenchModificationPlacementTarget Target = Placement->MapTest_GetTarget();
	const ARTSTrenchModification* Ghost = Placement->MapTest_GetPreview();
	const FVector StraightCentre = TrenchPositionTestHelpers::GetStraightCentre(M_TrenchStart, M_TrenchYaw, StraightNumber);
	const FVector GhostLocation = IsValid(Ghost) ? Ghost->GetActorLocation() : FVector::ZeroVector;
	const float AcrossTrenchCm = FMath::Abs(FVector::DotProduct(GhostLocation - StraightCentre, GetAxis(M_TrenchYaw - 90.0f)));
	const float AlongTrenchCm = FMath::Abs(FVector::DotProduct(GhostLocation - StraightCentre, GetAxis(M_TrenchYaw)));
	Check(Target.Trench == M_Trench && Target.GetCanBeSet(), TEXT("ghost_picks_the_trench_piece_beside_the_cursor"),
	      FString::Printf(TEXT("piece=%d refusal=%d"), Target.PieceIndex, static_cast<int32>(Target.Refusal)));
	Check(IsValid(Ghost) && Ghost->GetIsPreview() && AcrossTrenchCm < CentrelineToleranceCm &&
	      AlongTrenchCm < TrenchPositionTestHelpers::StraightLengthCm * 0.5f &&
	      FVector::Dist2D(GhostLocation, Target.Slot.PivotLocation) < SameSpotToleranceCm,
	      TEXT("ghost_snaps_from_the_cursor_onto_the_piece"),
	      FString::Printf(TEXT("cursor_to_ghost=%.0f across=%.1f along=%.1f"), FVector::Dist2D(GhostLocation, Cursor),
	                      AcrossTrenchCm, AlongTrenchCm));
	CheckGhostFacesCursorSide(StraightNumber);
}

void UTrenchPositionPlacementTestSubsystem::CheckGhostFacesCursorSide(const int32 StraightNumber)
{
	using namespace TrenchPositionPlacementTestPrivate;
	UTrenchModificationPlacementComponent* Placement = GetPlacement();
	const FVector StraightCentre = TrenchPositionTestHelpers::GetStraightCentre(M_TrenchStart, M_TrenchYaw, StraightNumber);
	const FVector Across = GetAxis(M_TrenchYaw - 90.0f);
	// Positive: the gun looks toward the cursor's side of the trench.
	const auto GetFacingTowardCursor = [&](const float Side) -> float
	{
		Placement->MapTest_SetCursorOverride(StraightCentre + Across * Side * CursorBesideTrenchCm);
		Placement->MapTest_UpdatePreview();
		const float FacingYaw = Placement->MapTest_GetTarget().Slot.FacingYaw;
		return FVector::DotProduct(FRotator(0.0f, FacingYaw, 0.0f).Vector(), Across * Side);
	};
	const float NearSide = GetFacingTowardCursor(1.0f);
	const float FarSide = GetFacingTowardCursor(-1.0f);
	Check(NearSide > 0.7f && FarSide > 0.7f, TEXT("ghost_turns_to_face_the_side_of_the_cursor"),
	      FString::Printf(TEXT("facing_cursor near=%.2f far=%.2f"), NearSide, FarSide));
	// Back where the rest of the suite expects the cursor.
	Placement->MapTest_SetCursorOverride(StraightCentre + Across * CursorBesideTrenchCm);
	Placement->MapTest_UpdatePreview();
}

ARTSTrenchModification* UTrenchPositionPlacementTestSubsystem::PlaceAndCheck(
	const EBuildingExpansionType Type, const int32 StraightNumber, const int32 ExpectedRadixite)
{
	using namespace TrenchPositionPlacementTestPrivate;
	UTrenchModificationPlacementComponent* Placement = GetPlacement();
	const FString TypeName = Global_GetBxpTypeEnumAsString(Type);
	if (not Placement->GetIsPlacing() || Placement->GetPlacedType() != Type)
	{
		PickPosition(Type);
	}
	const int32 RadixiteBefore = TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld());
	const int32 PositionsBefore = M_Trench->GetModificationCount();
	const bool bSet = ClickAt(GetCursorBesideStraight(M_TrenchStart, StraightNumber));
	ARTSTrenchModification* Position = Placement->MapTest_GetLastPlaced();
	const int32 Paid = RadixiteBefore - TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld());
	Check(bSet && IsValid(Position) && Position->GetModificationType() == Type && not Position->GetIsPreview() &&
	      M_Trench->GetModificationCount() == PositionsBefore + 1, TEXT("click_sets_the_position"), TypeName);
	Check(Paid == ExpectedRadixite, TEXT("position_costs_its_radixite_once"),
	      FString::Printf(TEXT("%s paid=%d expected=%d"), *TypeName, Paid, ExpectedRadixite));
	Check(not Placement->GetIsPlacing() && not IsValid(Placement->MapTest_GetPreview()),
	      TEXT("placing_ends_after_the_position_is_set"), TypeName);
	if (not IsValid(Position))
	{
		return nullptr;
	}
	const FTrenchModificationDefinition* Definition = TrenchModifications::FindDefinition(Type);
	const UStaticMeshComponent* Post = Position->FindComponentByClass<UStaticMeshComponent>();
	const bool bHasGunAsDefined = Definition != nullptr && IsValid(Position->GetGun()) == Definition->GetHasGun();
	Check(IsValid(Post) && IsValid(Post->GetStaticMesh()) && bHasGunAsDefined &&
	      Position->GetOwningPlayerOfPosition() == RTSPlayers::HumanPlayer &&
	      Position->GetPaidCost().FindRef(ERTSResourceType::Resource_Radixite) == ExpectedRadixite &&
	      not Position->GetIsManned(), TEXT("position_stands_with_post_and_gun_unmanned"),
	      FString::Printf(TEXT("%s post=%s gun=%s"), *TypeName,
	                      IsValid(Post) ? *GetNameSafe(Post->GetStaticMesh()) : TEXT("none"),
	                      *GetNameSafe(Position->GetGun())));
	return Position;
}

void UTrenchPositionPlacementTestSubsystem::CheckOnePerPieceAndSpacing(const ARTSTrenchModification& Position,
                                                                       const int32 StraightNumber)
{
	using namespace TrenchPositionPlacementTestPrivate;
	UTrenchModificationPlacementComponent* Placement = GetPlacement();
	PickPosition(EBuildingExpansionType::BTX_GerTrenchMG42);
	const int32 RadixiteBefore = TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld());
	const bool bSetAgain = ClickAt(GetCursorBesideStraight(M_TrenchStart, StraightNumber));
	const FTrenchModificationPlacementTarget Target = Placement->MapTest_GetTarget();
	Check(not bSetAgain && Target.Refusal == ETrenchModificationRefusal::PieceAlreadyHasPosition &&
	      M_Trench->GetModificationCount() == 1 &&
	      TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld()) == RadixiteBefore,
	      TEXT("piece_with_a_position_takes_no_second_one"),
	      FString::Printf(TEXT("refusal=%d positions=%d"), static_cast<int32>(Target.Refusal),
	                      M_Trench->GetModificationCount()));

	// A spot on the neighbouring piece: free where the piece offers it, refused against the first post.
	int32 NeighbourPiece = INDEX_NONE;
	FTrenchModificationSlot NeighbourSlot;
	const FVector NeighbourCentre = TrenchPositionTestHelpers::GetStraightCentre(
		M_TrenchStart, M_TrenchYaw, StraightNumber + 1);
	const bool bFound = M_Trench->FindNearestModificationSlot(
		NeighbourCentre, TrenchPositionTestHelpers::StraightLengthCm, NeighbourPiece, NeighbourSlot) >= 0.0f;
	FTrenchModificationSlot AgainstPost = NeighbourSlot;
	AgainstPost.PivotLocation = Position.GetSlot().PivotLocation + GetAxis(M_TrenchYaw) * PostAgainstPostCm;
	Check(bFound && M_Trench->GetModificationRefusalAtSlot(NeighbourPiece, RTSPlayers::HumanPlayer, NeighbourSlot) ==
	      ETrenchModificationRefusal::None &&
	      M_Trench->GetModificationRefusalAtSlot(NeighbourPiece, RTSPlayers::HumanPlayer, AgainstPost) ==
	      ETrenchModificationRefusal::TooCloseToPosition, TEXT("post_against_another_post_is_refused"),
	      FString::Printf(TEXT("neighbour_piece=%d"), NeighbourPiece));

	GetController()->StopTrenchModificationPlacement();
	Check(not Placement->GetIsPlacing() && not IsValid(Placement->MapTest_GetPreview()),
	      TEXT("cancel_removes_the_ghost"));
	Check(not Placement->MapTest_GetIsWeaponRangeRingShown(), TEXT("cancel_removes_the_range_ring"));
}

void UTrenchPositionPlacementTestSubsystem::CheckSaleRefundsPosition(ARTSTrenchModification& Position,
                                                                     const int32 PaidRadixite)
{
	ARTSFieldTrench* Trench = M_Trench.Get();
	int32 PieceIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Trench->GetPieceCount(); ++Index)
	{
		PieceIndex = Trench->GetModificationOfPiece(Index) == &Position ? Index : PieceIndex;
	}
	UPrimitiveComponent* PieceComponent = Trench->GetPieces().IsValidIndex(PieceIndex)
		? Trench->GetPieces()[PieceIndex].Component.Get()
		: nullptr;
	AActor* Target = RTSSellRules::ResolveSellTarget(Trench);
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(Target, PieceComponent);
	// The trench itself was dug for free here, so the refund is the position's share alone.
	const int32 ExpectedRefund = FMath::FloorToInt32(PaidRadixite * RTSSellRules::RefundFraction);
	const int32 QuotedRefund = Quote.Refund.FindRef(ERTSResourceType::Resource_Radixite);
	Check(PieceIndex != INDEX_NONE && Quote.GetIsSellable() && QuotedRefund == ExpectedRefund,
	      TEXT("selling_the_piece_quotes_the_positions_share"),
	      FString::Printf(TEXT("piece=%d refund=%d expected=%d"), PieceIndex, QuotedRefund, ExpectedRefund));
	const TWeakObjectPtr<ARTSTrenchModification> SoldPosition = &Position;
	const int32 PositionsBefore = Trench->GetModificationCount();
	const int32 RadixiteBefore = TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld());
	FRTSSellQuote PaidQuote;
	const bool bSold = RTSSellRules::ExecuteSale(Target, PieceComponent, PaidQuote);
	const int32 Gained = TrenchPositionTestHelpers::GetPlayerRadixite(*GetWorld()) - RadixiteBefore;
	const bool bPositionGone = not SoldPosition.IsValid() || SoldPosition->IsActorBeingDestroyed();
	Check(bSold && Gained == ExpectedRefund && bPositionGone &&
	      IsValid(Trench) && Trench->GetModificationCount() == PositionsBefore - 1 &&
	      Trench->FindPieceIndexOfComponent(PieceComponent) == PieceIndex && PaidQuote.TrenchPiecesRemoved == 0,
	      TEXT("first_sale_refunds_only_the_position_and_preserves_the_piece"),
	      FString::Printf(TEXT("sold=%d gained=%d position_gone=%d positions=%d"), bSold ? 1 : 0, Gained,
	                      bPositionGone ? 1 : 0, IsValid(Trench) ? Trench->GetModificationCount() : -1));
	FRTSSellQuote SecondQuote;
	Check(IsValid(PieceComponent) && RTSSellRules::ExecuteSale(Target, PieceComponent, SecondQuote) &&
	      SecondQuote.TrenchPiecesRemoved > 0 && SecondQuote.Refund.FindRef(ERTSResourceType::Resource_Radixite) == 0,
	      TEXT("second_sale_removes_the_free_trench_piece_without_refunding_the_position_again"));
}

void UTrenchPositionPlacementTestSubsystem::PickPosition(const EBuildingExpansionType Type)
{
	const UTrenchModificationPlacementComponent* Placement = GetPlacement();
	const bool bClicked = ClickMenuItem(Type);
	Check(bClicked && Placement->GetIsPlacing() && Placement->GetPlacedType() == Type,
	      TEXT("menu_click_starts_placing"),
	      FString::Printf(TEXT("%s item_widget_found=%d"), *Global_GetBxpTypeEnumAsString(Type), bClicked ? 1 : 0));
	if (Placement->GetIsPlacing() && Placement->GetPlacedType() == Type)
	{
		return;
	}
	// Without the widget the rest is still tested through the controller, at the price the menu should ask.
	GetController()->StartTrenchModificationPlacement(
		M_Trainer.Get(), Type,
		{{ERTSResourceType::Resource_Radixite, TrenchPositionPlacementTestPrivate::GetExpectedRadixite(Type)}});
}

bool UTrenchPositionPlacementTestSubsystem::ClickMenuItem(const EBuildingExpansionType Type) const
{
	const FTrainingOption Option = TrenchPositionPlacementTestPrivate::MakeOption(Type);
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Widgets, UW_TrainingItem::StaticClass(), false);
	for (UUserWidget* Widget : Widgets)
	{
		UW_TrainingItem* TrainingItem = Cast<UW_TrainingItem>(Widget);
		if (not IsValid(TrainingItem) || not (TrainingItem->GetTrainingItemState().ItemID == Option))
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

bool UTrenchPositionPlacementTestSubsystem::ClickAt(const FVector& Location) const
{
	UTrenchModificationPlacementComponent* Placement = GetPlacement();
	if (not Placement->GetIsPlacing())
	{
		return false;
	}
	Placement->MapTest_SetCursorOverride(Location);
	Placement->MapTest_UpdatePreview();
	return GetController()->MapTest_ClickTrenchModificationAt(Location);
}

FVector UTrenchPositionPlacementTestSubsystem::GetCursorBesideStraight(const FVector& TrenchStart,
                                                                       const int32 StraightNumber) const
{
	using namespace TrenchPositionPlacementTestPrivate;
	return TrenchPositionTestHelpers::GetStraightCentre(TrenchStart, M_TrenchYaw, StraightNumber) +
		GetAxis(M_TrenchYaw - 90.0f) * CursorBesideTrenchCm;
}

ACPPController* UTrenchPositionPlacementTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

UTrenchModificationPlacementComponent* UTrenchPositionPlacementTestSubsystem::GetPlacement() const
{
	const ACPPController* Controller = GetController();
	return IsValid(Controller) ? Controller->MapTest_GetTrenchModificationPlacement() : nullptr;
}

bool UTrenchPositionPlacementTestSubsystem::FindHQ()
{
	for (TActorIterator<ANomadicVehicle> NomadicIterator(GetWorld()); NomadicIterator; ++NomadicIterator)
	{
		ANomadicVehicle* Nomadic = *NomadicIterator;
		const URTSComponent* RTSComponent = IsValid(Nomadic) ? Nomadic->GetRTSComponent() : nullptr;
		if (IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == RTSPlayers::HumanPlayer &&
			RTSComponent->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq)
		{
			M_HQ = Nomadic;
			return true;
		}
	}
	return false;
}

void UTrenchPositionPlacementTestSubsystem::GivePlayerResources() const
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
		ResourceManager->CheatAddStorage(Resource, TrenchPositionPlacementTestPrivate::TestResourceAmount);
	}
}

void UTrenchPositionPlacementTestSubsystem::KeepHQAnimating() const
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
#endif

// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateTrenchMouse: the field trench laid out with viewport mouse events, see LayingTrenchWithMouse.

#include "FieldDefenseTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "DistanceFieldAtlas.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTrenchMouseTest, Log, All);

namespace FieldDefenseTrenchMouseTestPrivate
{
	const FTrainingOption FieldTrenchOption(EAllUnitType::UNType_BuildingExpansion,
	                                        static_cast<uint8>(EBuildingExpansionType::BTX_GerFieldTrench));
	// A pit with a TrenchPort_Rear (the raised Pak 40 pit has none since 2026-12-15).
	const FTrainingOption AnchorPitOption(EAllUnitType::UNType_BuildingExpansion,
	                                      static_cast<uint8>(EBuildingExpansionType::BTX_GerFlak37Pit));
	// The HQ layout's fourth tab.
	constexpr int32 BarriersTabIndex = 3;
	// The first click lands this far out of the anchor; inside the snap radius.
	constexpr float AnchorClickOffset = 200.f;
	// Out of the pit's rear port (which faces the HQ), then a right-angle turn away from the HQ, so most of the
	// trench lies on open ground where the pictures show it clearly.
	constexpr float TrenchFirstLegLength = 400.f;
	constexpr float TrenchSecondLegLength = 1400.f;
	// The before/after pictures look at this fraction of the path, on the leg away from the HQ.
	constexpr float CaptureSpotPathFraction = 0.7f;
	// Spring arm length of the close pictures; the gameplay default is farther out.
	constexpr float CloseCaptureZoom = 2000.f;
	// Before a capture the cursor rests this far beside the trench, off any unit, so no tooltip covers it.
	constexpr float CursorParkDistance = 1000.f;
	// The cursor moves this far along the trench path every frame while the trench follows it.
	constexpr float TrenchCursorStep = 60.f;
	// The camera glides to its spot before the cursor is put on the map.
	constexpr float CameraSettleSeconds = 2.f;
	// How long a viewport click or cursor move may take to reach the placement through the input stack.
	constexpr float InputSettleSeconds = 0.75f;
	// The button stays down this much longer than the controller's marquee hold time (the Blueprint may use its own,
	// shorter one; the control hold shows the marquee does start within this time).
	constexpr float HoldBeyondMarqueeSeconds = 1.f;
	// A capture is taken this long after the camera was aimed; the next aim waits a little longer.
	constexpr float CaptureDelaySeconds = 1.5f;
	constexpr float CaptureStepSeconds = 2.5f;
	// Enough zoom-out steps to reach the camera's limit from any zoom.
	constexpr int32 ZoomOutSteps = 60;
	// A piece far beyond this lies at a broken transform.
	constexpr double MaximumPieceDistanceFromOrigin = 2000000.0;
	// The wire hold is done this far from the HQ, on the other side of the pit.
	constexpr float WireHoldDistanceFromHQ = 1500.f;
	constexpr bool bSlateCursorMovesEnabled = false;

	enum EMouseTrenchStep : int32
	{
		PlanPit = 0,
		WaitForPitAndAim,
		CaptureEmptyGround,
		PickTrenchInMenu,
		CheckHoverAndPress,
		HoldFirstClick,
		CheckDrawingStarted,
		DrawAlongPath,
		PressToConfirm,
		HoldConfirmClick,
		CheckConfirmed,
		// From here on TickMouseTrench_AfterConfirm.
		WaitForDigging,
		CaptureMaximumZoomOut,
		CaptureClose,
		CaptureAnchorClose,
		StartWireAndPress,
		HoldWire,
		StartControlHold,
		HoldControl,
		Done
	};
}

void UFieldDefenseTestSubsystem::TickLayingTrenchWithMouse()
{
	using namespace FieldDefenseTrenchMouseTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller)
		                                            ? Controller->MapTest_GetFieldTrenchPlacement()
		                                            : nullptr;
	if (not IsValid(Controller) || not IsValid(Trainer) || not M_HQ.IsValid() || not IsValid(Placement))
	{
		Check(false, TEXT("mouse_trench_setup"), TEXT("the HQ, its trainer or the trench placement is missing"));
		Finish();
		return;
	}
	if (M_PhaseStep == PlanPit && GetIsCursorOwnedByVisibleWindow())
	{
		Check(false, TEXT("mouse_trench_needs_offscreen_window"),
		      TEXT("a visible window owns the cursor; run with -RenderOffscreen"));
		Finish();
		return;
	}
	if (M_PhaseStep < WaitForDigging)
	{
		TickMouseTrench_LayingOut(*Controller, *Placement);
		return;
	}
	TickMouseTrench_AfterConfirm(*Controller, *Trainer);
}

void UFieldDefenseTestSubsystem::TickMouseTrench_LayingOut(ACPPController& Controller,
                                                           UFieldTrenchPlacementComponent& Placement)
{
	using namespace FieldDefenseTrenchMouseTestPrivate;
	// With -FieldDefensePausePlacement both viewport clicks and the cursor drag happen under game pause.
	const bool bPausePlacement = FParse::Param(FCommandLine::Get(), TEXT("FieldDefensePausePlacement"));
	const float Now = bPausePlacement ? GetWorld()->GetRealTimeSeconds() : GetWorld()->GetTimeSeconds();
	const UFieldTrenchAnchorComponent* Anchor = M_TestAnchor.Get();
	switch (M_PhaseStep)
	{
	case PlanPit:
		{
			const bool bPlaced = PlacePitAtValidSpot(M_PhaseSpot, AnchorPitOption);
			Check(bPlaced, TEXT("mouse_trench_pit_planned"), M_PhaseSpot.ToCompactString());
			if (not bPlaced)
			{
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	case WaitForPitAndAim:
		{
			ABuildingExpansion* Pit = FindPitNear(M_PhaseSpot);
			if (not IsValid(Pit) || Pit->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
			{
				return;
			}
			M_PhasePit = Pit;
			UFieldTrenchAnchorComponent* PitAnchor = Pit->FindComponentByClass<UFieldTrenchAnchorComponent>();
			M_TestAnchor = PitAnchor;
			const bool bHasAnchor = IsValid(PitAnchor) && PitAnchor->GetAnchorCount() >= 1 &&
				PitAnchor->GetIsAnchorFree(0);
			Check(bHasAnchor, TEXT("mouse_trench_pit_offers_a_free_anchor"));
			if (not bHasAnchor)
			{
				Finish();
				return;
			}
			const FFieldTrenchOpenPort& Port = PitAnchor->GetAnchorPort(0);
			const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Port.Yaw)), FMath::Sin(FMath::DegreesToRadians(Port.Yaw)));
			const FVector2D Bend = Port.Location + Out * TrenchFirstLegLength;
			FVector2D Sideways(-Out.Y, Out.X);
			if (FVector2D::DotProduct(Sideways, Bend - FVector2D(M_HQ->GetActorLocation())) < 0.f)
			{
				Sideways = -Sideways;
			}
			const FVector2D End = Bend + Sideways * TrenchSecondLegLength;
			M_TrenchPath.Reset();
			for (const FVector2D& Point : {Port.Location + Out * AnchorClickOffset, Bend, End})
			{
				FVector Ground;
				M_TrenchPath.Add(GetGroundAt(Point, Ground) ? Ground : FVector(Point, M_HQ->GetActorLocation().Z));
			}
			M_TrenchCursorDistance = 0.f;
			SetSyntheticCursorMovesEnabled(bSlateCursorMovesEnabled);
			// The player's way in: the HQ selected, its Barriers tab open, the camera at the gameplay zoom.
			Controller.SelectSingleUnitFromUI(M_HQ.Get());
			const UMainGameUI* MainGameUI = Controller.GetMainMenuUI();
			if (UTrainingMenuManager* MenuManager = IsValid(MainGameUI) ? MainGameUI->GetTrainingMenuManager() : nullptr)
			{
				MenuManager->OnSubSectionTabClicked(BarriersTabIndex);
			}
			// The ground the trench will be dug on, before it is: compared with TrenchMouse_6_Dug_Close.
			M_SecondPhaseSpot = GetPointAlongPath(M_TrenchPath, GetPathLength(M_TrenchPath) * CaptureSpotPathFraction);
			AimCaptureCamera(M_SecondPhaseSpot, false, CloseCaptureZoom);
			ScheduleCapture(TEXT("TrenchMouse_0_Before_Close"), M_SecondPhaseSpot, CaptureDelaySeconds, false);
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
			return;
		}
	case CaptureEmptyGround:
		if (Now - M_PhaseMarkSeconds >= CaptureStepSeconds)
		{
			AimCaptureCamera(GetPointAlongPath(M_TrenchPath, GetPathLength(M_TrenchPath) * 0.5f), false);
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case PickTrenchInMenu:
		{
			if (Now - M_PhaseMarkSeconds < CameraSettleSeconds)
			{
				return;
			}
			const bool bCursorOnMap = MoveViewportCursorTo(M_TrenchPath[0]);
			const bool bClicked = ClickTrainingItemWidget(FieldTrenchOption, true);
			Check(bCursorOnMap && bClicked && Placement.GetIsPlacing(), TEXT("mouse_trench_menu_click_starts_placement"),
			      FString::Printf(TEXT("cursor_on_map=%d item_clicked=%d placing=%d"), bCursorOnMap ? 1 : 0,
			                      bClicked ? 1 : 0, Placement.GetIsPlacing() ? 1 : 0));
			if (not Placement.GetIsPlacing())
			{
				Finish();
				return;
			}
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
			return;
		}
	case CheckHoverAndPress:
		{
			(void)MoveViewportCursorTo(M_TrenchPath[0]);
			if (Now - M_PhaseMarkSeconds < InputSettleSeconds)
			{
				return;
			}
			const ARTSFieldTrench* Preview = Placement.MapTest_GetPreviewTrench();
			Check(IsValid(Preview) && Placement.MapTest_GetPlannedPieces().Num() > 0,
			      TEXT("mouse_hover_shows_the_trench_under_the_real_cursor"),
			      FString::Printf(TEXT("preview=%d pieces=%d"), IsValid(Preview) ? 1 : 0,
			                      Placement.MapTest_GetPlannedPieces().Num()));
			Check(Placement.MapTest_GetPlanAnchor().Get() == Anchor, TEXT("mouse_hover_snaps_to_the_pit_anchor"));
			if (IsValid(Preview))
			{
				CheckTrenchPiecesDrawable(*Preview, TEXT("hover"));
			}
			ScheduleCapture(TEXT("TrenchMouse_1_Hover"), M_TrenchPath[0], 0.f, false);
			if (bPausePlacement)
			{
				Controller.PauseGame(ERTSPauseGameOptions::ForcePause);
			}
			M_SelectedUnitsBeforeHold = CountSelectedUnits(Controller);
			++M_PhaseStep;
			return;
		}
	case HoldFirstClick:
		if (HoldLeftButtonPastMarqueeTime(Controller, false, TEXT("holding_the_first_trench_click_draws_no_marquee")))
		{
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case CheckDrawingStarted:
		{
			if (Now - M_PhaseMarkSeconds < InputSettleSeconds)
			{
				return;
			}
			Check(Placement.GetIsDrawing() && Placement.MapTest_GetPlanAnchor().Get() == Anchor,
			      TEXT("mouse_first_click_starts_the_trench_on_the_anchor"),
			      FString::Printf(TEXT("drawing=%d"), Placement.GetIsDrawing() ? 1 : 0));
			if (not Placement.GetIsDrawing())
			{
				if (bPausePlacement)
				{
					Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
				}
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	case DrawAlongPath:
		{
			const float PathLength = GetPathLength(M_TrenchPath);
			const bool bWasBeforeHalf = M_TrenchCursorDistance < PathLength * 0.5f;
			M_TrenchCursorDistance = FMath::Min(M_TrenchCursorDistance + TrenchCursorStep, PathLength);
			(void)MoveViewportCursorTo(GetPointAlongPath(M_TrenchPath, M_TrenchCursorDistance));
			if (bWasBeforeHalf && M_TrenchCursorDistance >= PathLength * 0.5f)
			{
				ScheduleCapture(TEXT("TrenchMouse_2_Drawing"), FVector::ZeroVector, 0.f, false);
			}
			if (M_TrenchCursorDistance >= PathLength)
			{
				M_PhaseMarkSeconds = Now;
				++M_PhaseStep;
			}
			return;
		}
	case PressToConfirm:
		{
			if (Now - M_PhaseMarkSeconds < InputSettleSeconds)
			{
				return;
			}
			const ARTSFieldTrench* Preview = Placement.MapTest_GetPreviewTrench();
			Check(Placement.MapTest_GetPlannedPieces().Num() > 3 && Placement.MapTest_GetPlanAnchor().Get() == Anchor,
			      TEXT("mouse_drawn_trench_follows_the_real_cursor_from_the_anchor"),
			      FString::Printf(TEXT("pieces=%d"), Placement.MapTest_GetPlannedPieces().Num()));
			if (IsValid(Preview))
			{
				CheckTrenchPiecesDrawable(*Preview, TEXT("drawing"));
			}
			M_SelectedUnitsBeforeHold = CountSelectedUnits(Controller);
			++M_PhaseStep;
			return;
		}
	case HoldConfirmClick:
		if (HoldLeftButtonPastMarqueeTime(Controller, false, TEXT("holding_the_confirming_trench_click_draws_no_marquee")))
		{
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case CheckConfirmed:
		{
			if (Now - M_PhaseMarkSeconds < InputSettleSeconds)
			{
				return;
			}
			M_TestTrench = Placement.MapTest_GetLastConfirmedTrench();
			if (bPausePlacement)
			{
				Check(GetWorld()->IsPaused() && M_TestTrench.IsValid() && M_TestTrench->GetBuiltPieceCount() == 0,
				      TEXT("mouse_trench_confirmed_before_unpause"));
				Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
			}
			const int32 SelectedAfter = CountSelectedUnits(Controller);
			Check(M_TestTrench.IsValid() && not Placement.GetIsPlacing() && IsValid(Anchor) &&
			      not Anchor->GetIsAnchorFree(0), TEXT("mouse_confirmed_trench_claims_the_anchor"));
			Check(SelectedAfter == M_SelectedUnitsBeforeHold && not Controller.MapTest_GetIsMarqueeSelecting(),
			      TEXT("mouse_trench_holds_leave_the_selection_alone"),
			      FString::Printf(TEXT("selected_before=%d after=%d"), M_SelectedUnitsBeforeHold, SelectedAfter));
			if (not M_TestTrench.IsValid())
			{
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	default:
		return;
	}
}

void UFieldDefenseTestSubsystem::TickMouseTrench_AfterConfirm(ACPPController& Controller, UTrainerComponent& Trainer)
{
	using namespace FieldDefenseTrenchMouseTestPrivate;
	const float Now = GetWorld()->GetTimeSeconds();
	const ARTSFieldTrench* Trench = M_TestTrench.Get();
	const UFieldTrenchAnchorComponent* Anchor = M_TestAnchor.Get();
	const FVector TrenchMiddle = GetPointAlongPath(M_TrenchPath, GetPathLength(M_TrenchPath) * 0.5f);
	switch (M_PhaseStep)
	{
	case WaitForDigging:
		{
			if (IsValid(Trench) && Trench->GetBuiltPieceCount() < Trench->GetPieceCount())
			{
				return;
			}
			Check(IsValid(Trench) && Trench->GetPieceCount() > 3, TEXT("mouse_trench_is_dug"));
			Check(IsValid(Anchor) && Anchor->GetIsAnchorJoined(0) && GetIsNeckShown(),
			      TEXT("mouse_trench_opens_the_pit_neck"));
			if (IsValid(Trench))
			{
				CheckTrenchPiecesDrawable(*Trench, TEXT("dug"));
			}
			LogReferenceDistanceFields();
			// Off the HQ and the trench, so no unit tooltip covers the pictures.
			const FVector2D AwayFromHQ = (FVector2D(TrenchMiddle) - FVector2D(M_HQ->GetActorLocation())).GetSafeNormal();
			AimCaptureCamera(M_SecondPhaseSpot, false);
			(void)MoveViewportCursorTo(M_SecondPhaseSpot + FVector(AwayFromHQ * CursorParkDistance, 0.f));
			ScheduleCapture(TEXT("TrenchMouse_3_Dug_DefaultZoom"), M_SecondPhaseSpot, CaptureDelaySeconds, false);
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
			return;
		}
	case CaptureMaximumZoomOut:
		if (Now - M_PhaseMarkSeconds >= CaptureStepSeconds)
		{
			AimCaptureCamera(M_SecondPhaseSpot, true);
			ScheduleCapture(TEXT("TrenchMouse_4_Dug_MaximumZoomOut"), M_SecondPhaseSpot, CaptureDelaySeconds, false);
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case CaptureClose:
		if (Now - M_PhaseMarkSeconds >= CaptureStepSeconds)
		{
			// The same camera as TrenchMouse_0_Before_Close: empty ground there, the dug trench here.
			AimCaptureCamera(M_SecondPhaseSpot, false, CloseCaptureZoom);
			ScheduleCapture(TEXT("TrenchMouse_6_Dug_Close"), M_SecondPhaseSpot, CaptureDelaySeconds, false);
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case CaptureAnchorClose:
		if (Now - M_PhaseMarkSeconds >= CaptureStepSeconds && IsValid(Anchor))
		{
			AimCaptureCamera(Anchor->GetAnchorLocation(0), false, CloseCaptureZoom);
			ScheduleCapture(TEXT("TrenchMouse_5_AnchorJoined"), FVector::ZeroVector, CaptureDelaySeconds, false);
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case StartWireAndPress:
		{
			if (Now - M_PhaseMarkSeconds < CaptureStepSeconds)
			{
				return;
			}
			const TMap<ERTSResourceType, int32> WireCostPerPiece = {
				{ERTSResourceType::Resource_Radixite,
					DeveloperSettings::GameBalance::UnitCosts::Bxps::GerBarbedWireLine_RadixitePerPiece}
			};
			const FVector2D AwayFromTrench = (FVector2D(M_HQ->GetActorLocation()) - FVector2D(TrenchMiddle)).GetSafeNormal();
			FVector WireSpot;
			const FVector2D WireSpot2D = FVector2D(M_HQ->GetActorLocation()) + AwayFromTrench * WireHoldDistanceFromHQ;
			if (not GetGroundAt(WireSpot2D, WireSpot))
			{
				WireSpot = FVector(WireSpot2D, M_HQ->GetActorLocation().Z);
			}
			AimCaptureCamera(WireSpot, false);
			Controller.StartBarbedWirePlacement(&Trainer, WireCostPerPiece);
			const UBarbedWirePlacementComponent* WirePlacement = Controller.MapTest_GetBarbedWirePlacement();
			Check(IsValid(WirePlacement) && WirePlacement->GetIsPlacing(), TEXT("mouse_wire_placement_starts"));
			M_PhaseSpot = WireSpot;
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
			return;
		}
	case HoldWire:
		if (Now - M_PhaseMarkSeconds < CameraSettleSeconds)
		{
			return;
		}
		if (M_LeftButtonDownSeconds < 0.f)
		{
			(void)MoveViewportCursorTo(M_PhaseSpot);
			M_SelectedUnitsBeforeHold = CountSelectedUnits(Controller);
		}
		if (HoldLeftButtonPastMarqueeTime(Controller, false, TEXT("holding_a_wire_click_draws_no_marquee")))
		{
			Controller.StopBarbedWirePlacement();
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case StartControlHold:
		if (Now - M_PhaseMarkSeconds >= CameraSettleSeconds)
		{
			// Without any line placement the same hold must start the marquee, or the checks above prove nothing.
			Check(not Controller.MapTest_GetIsMarqueeSelecting(), TEXT("no_marquee_left_after_the_wire_hold"));
			(void)MoveViewportCursorTo(M_PhaseSpot);
			++M_PhaseStep;
		}
		return;
	case HoldControl:
		if (HoldLeftButtonPastMarqueeTime(Controller, true, TEXT("control_hold_without_line_placement_starts_marquee")))
		{
			M_PhaseMarkSeconds = Now;
			++M_PhaseStep;
		}
		return;
	case Done:
		if (Now - M_PhaseMarkSeconds >= CaptureStepSeconds)
		{
			SetSyntheticCursorMovesEnabled(true);
			Finish();
		}
		return;
	default:
		return;
	}
}

bool UFieldDefenseTestSubsystem::HoldLeftButtonPastMarqueeTime(ACPPController& Controller, const bool bExpectMarquee,
                                                               const FString& Description)
{
	const float Now = GetWorld()->IsPaused() ? GetWorld()->GetRealTimeSeconds() : GetWorld()->GetTimeSeconds();
	if (M_LeftButtonDownSeconds < 0.f)
	{
		SendViewportLeftButton(true);
		M_LeftButtonDownSeconds = Now;
		return false;
	}
	if (Now - M_LeftButtonDownSeconds < Controller.MapTest_GetTimeHoldLeftMarquee() +
		FieldDefenseTrenchMouseTestPrivate::HoldBeyondMarqueeSeconds)
	{
		return false;
	}
	const bool bIsSelecting = Controller.MapTest_GetIsMarqueeSelecting();
	const UFieldTrenchPlacementComponent* Placement = Controller.MapTest_GetFieldTrenchPlacement();
	// Tells whether the Blueprint clicks on the press (the trench already moved on) or on the release.
	Check(bIsSelecting == bExpectMarquee, Description,
	      FString::Printf(TEXT("marquee=%d held=%.2fs hold_time=%.2fs trench_placing=%d trench_drawing=%d"),
	                      bIsSelecting ? 1 : 0, Now - M_LeftButtonDownSeconds,
	                      Controller.MapTest_GetTimeHoldLeftMarquee(),
	                      IsValid(Placement) && Placement->GetIsPlacing() ? 1 : 0,
	                      IsValid(Placement) && Placement->GetIsDrawing() ? 1 : 0));
	SendViewportLeftButton(false);
	M_LeftButtonDownSeconds = -1.f;
	return true;
}

FString UFieldDefenseTestSubsystem::GetDistanceFieldProblem(const UStaticMesh& Mesh,
                                                           const FStaticMeshRenderData& RenderData)
{
	// A piece enters the distance field scene once it is dug (opaque); a broken volume there tripped the renderer's
	// "OriginX <= OriginMax" ensure at the confirm click.
	constexpr float MaximumVolumeExtentCm = 100000.f;
#if WITH_EDITOR
	// In the editor the volume may still be building (it is then cached); the check is about the finished volume.
	if (GDistanceFieldAsyncQueue != nullptr)
	{
		constexpr bool bWarnIfBlocked = false;
		GDistanceFieldAsyncQueue->BlockUntilBuildComplete(const_cast<UStaticMesh*>(&Mesh), bWarnIfBlocked);
	}
#endif
	const FDistanceFieldVolumeData* VolumeData = RenderData.LODResources[0].DistanceFieldData;
	if (VolumeData == nullptr)
	{
		// No distance field built for the mesh: the renderer leaves it out.
		return FString();
	}
	const FBox3f& Volume = VolumeData->LocalSpaceMeshBounds;
	const FVector3f Extent = Volume.GetExtent();
	UE_LOG(LogRTSTrenchMouseTest, Display,
	       TEXT("RTS_FIELD_DEFENSE_TEST INFO distance_field %s valid=%d min=%s max=%s async=%d id=%llu indirection=%s always_loaded=%d mesh_bounds=%s"),
	       *Mesh.GetName(), Volume.IsValid ? 1 : 0, *Volume.Min.ToString(), *Volume.Max.ToString(),
	       VolumeData->bAsyncBuilding ? 1 : 0, VolumeData->Id, *VolumeData->Mips[0].IndirectionDimensions.ToString(),
	       VolumeData->AlwaysLoadedMip.Num(), *Mesh.GetBounds().BoxExtent.ToString());
	if (not Volume.IsValid || Extent.ContainsNaN() || Extent.GetMin() <= 0.f || Extent.GetMax() > MaximumVolumeExtentCm)
	{
		return FString::Printf(TEXT("%s distance field volume %s..%s"), *Mesh.GetName(), *Volume.Min.ToString(),
		                       *Volume.Max.ToString());
	}
	return FString();
}

void UFieldDefenseTestSubsystem::CheckTrenchPiecesDrawable(const ARTSFieldTrench& Trench, const FString& Context)
{
	using namespace FieldDefenseTrenchMouseTestPrivate;
	int32 PiecesChecked = 0;
	FString FirstProblem;
	for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
	{
		++PiecesChecked;
		const UStaticMeshComponent* Component = Piece.Component;
		const UStaticMesh* Mesh = IsValid(Component) ? Component->GetStaticMesh() : nullptr;
		const FStaticMeshRenderData* RenderData = IsValid(Mesh) ? Mesh->GetRenderData() : nullptr;
		FString Problem;
		if (not IsValid(Component) || not Component->IsRegistered() || not Component->IsVisible() ||
			Component->bHiddenInGame)
		{
			Problem = TEXT("component missing or hidden");
		}
		else if (RenderData == nullptr || RenderData->LODResources.IsEmpty())
		{
			Problem = FString::Printf(TEXT("%s has no render data"), *GetNameSafe(Mesh));
		}
		else if (Component->GetComponentLocation().GetAbsMax() > MaximumPieceDistanceFromOrigin)
		{
			Problem = FString::Printf(TEXT("%s at %s"), *GetNameSafe(Mesh), *Component->GetComponentLocation().ToString());
		}
		if (Problem.IsEmpty())
		{
			Problem = GetDistanceFieldProblem(*Mesh, *RenderData);
		}
		for (int32 LODIndex = 0; Problem.IsEmpty() && LODIndex < RenderData->LODResources.Num(); ++LODIndex)
		{
			const FStaticMeshLODResources& LOD = RenderData->LODResources[LODIndex];
			if (LOD.GetNumVertices() == 0 || LOD.Sections.IsEmpty())
			{
				Problem = FString::Printf(TEXT("%s LOD %d is empty (vertices=%d sections=%d)"), *GetNameSafe(Mesh),
				                          LODIndex, LOD.GetNumVertices(), LOD.Sections.Num());
			}
		}
		if (not Problem.IsEmpty() && FirstProblem.IsEmpty())
		{
			FirstProblem = Problem;
		}
	}
	Check(PiecesChecked > 0 && FirstProblem.IsEmpty(), TEXT("trench_pieces_drawable_") + Context,
	      FString::Printf(TEXT("pieces=%d %s"), PiecesChecked, *FirstProblem));
}

void UFieldDefenseTestSubsystem::LogReferenceDistanceFields()
{
	// Meshes that draw fine in game, to compare the trench pieces' distance field volumes with.
	const TCHAR* const ReferenceMeshes[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/SovFieldTrench/Meshes/SM_SovFieldTrench_Straight_250_A.SM_SovFieldTrench_Straight_250_A"),
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/SM_GerPit_Pak_TrenchNeck_Rear.SM_GerPit_Pak_TrenchNeck_Rear")
	};
	for (const TCHAR* const MeshPath : ReferenceMeshes)
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
		const FStaticMeshRenderData* RenderData = IsValid(Mesh) ? Mesh->GetRenderData() : nullptr;
		if (RenderData != nullptr && not RenderData->LODResources.IsEmpty())
		{
			(void)GetDistanceFieldProblem(*Mesh, *RenderData);
		}
	}
}

int32 UFieldDefenseTestSubsystem::CountSelectedUnits(const ACPPController& Controller)
{
	return Controller.TSelectedSquadControllers.Num() + Controller.TSelectedPawnMasters.Num() +
		Controller.TSelectedActorsMasters.Num();
}

void UFieldDefenseTestSubsystem::AimCaptureCamera(const FVector& FocusLocation, const bool bMaximumZoomOut,
                                                   const float CustomZoomLevel) const
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return;
	}
	// The camera is held still every tick; it only zooms while it is free. Focusing resets the zoom to the default.
	Controller->SetCameraMovementDisabled(false);
	Controller->FocusCameraOnLocation(FocusLocation);
	UPlayerCameraController* CameraController = Controller->GetValidPlayerCameraController();
	for (int32 Step = 0; IsValid(CameraController) && bMaximumZoomOut &&
	     Step < FieldDefenseTrenchMouseTestPrivate::ZoomOutSteps; ++Step)
	{
		CameraController->ZoomOut();
	}
	if (IsValid(CameraController) && CustomZoomLevel > 0.f)
	{
		CameraController->SetCustomCameraZoomLevel(CustomZoomLevel);
	}
	Controller->SetCameraMovementDisabled(true);
}

#endif

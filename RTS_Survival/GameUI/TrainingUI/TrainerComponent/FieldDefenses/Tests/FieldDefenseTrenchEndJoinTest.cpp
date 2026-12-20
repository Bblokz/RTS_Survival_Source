// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateTrenchEndJoin: trenches that continue another trench at its capped end, see LayingJoinedTrenches.

#include "FieldDefenseTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace FieldDefenseTrenchEndJoinTestPrivate
{
	// The base trench: a straight run away from the HQ, where the trench test lays its trench too.
	constexpr float BaseTrenchStartFromHQ = 1500.f;
	constexpr float BaseTrenchLength = 1000.f;
	// The cursor moves this far along a trench path every frame.
	constexpr float CursorStep = 100.f;
	// Digging is not what is tested; the trenches are dug fast.
	constexpr float FastDigSecondsPerMetre = 0.05f;
	// A first click (or the end of a drag) this far out of a trench end; inside the 3.5 m snap radius.
	constexpr float NearEndOffset = 150.f;
	// The trench started on the far end turns away to the side.
	constexpr float FromEndBendOut = 500.f;
	constexpr float FromEndBendSide = 300.f;
	constexpr float FromEndFinishOut = 600.f;
	constexpr float FromEndFinishSide = 900.f;
	// The trench drawn onto the start end comes from the side, between the HQ and the base trench.
	constexpr float OntoEndStartOut = 300.f;
	constexpr float OntoEndStartSide = 900.f;
	constexpr float OntoEndPassOut = 400.f;
	constexpr float OntoEndPassSide = 350.f;
	// A cap sits on its end's port; the plan puts it there to the centimetre.
	constexpr float CapOnPortToleranceCm = 5.f;
	// The hover that only looks at the free ends: this far beside the base trench, out of reach of both.
	constexpr float LookingHoverSide = 2000.f;
	// Long enough for the camera to settle and the picture to be taken.
	constexpr float LookingHoverSeconds = 2.f;
	constexpr float LookingHoverCaptureDelay = 1.f;
	constexpr int32 BaseStartEndAnchor = 0;
	constexpr int32 BaseFarEndAnchor = 1;

	FVector2D GetYawDirection(const float YawDegrees)
	{
		return FVector2D(FMath::Cos(FMath::DegreesToRadians(YawDegrees)), FMath::Sin(FMath::DegreesToRadians(YawDegrees)));
	}

	bool GetIsFullyDug(const TWeakObjectPtr<ARTSFieldTrench>& Trench)
	{
		return Trench.IsValid() && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	}
}

void UFieldDefenseTestSubsystem::TickLayingJoinedTrenches()
{
	using namespace FieldDefenseTrenchEndJoinTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	const ANomadicVehicle* HQ = M_HQ.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (not IsValid(Trainer) || not IsValid(HQ) || not IsValid(Placement))
	{
		Check(false, TEXT("end_join_setup"), TEXT("the HQ, its trainer or the trench placement is missing"));
		Finish();
		return;
	}
	auto OnGround = [this, HQ](const FVector2D& Point)
	{
		FVector Ground;
		return GetGroundAt(Point, Ground) ? Ground : FVector(Point, HQ->GetActorLocation().Z);
	};
	ARTSFieldTrench* BaseTrench = M_EndJoin.BaseTrench.Get();
	UFieldTrenchAnchorComponent* BaseEnds = IsValid(BaseTrench)
		? BaseTrench->FindComponentByClass<UFieldTrenchAnchorComponent>()
		: nullptr;
	const FFieldTrenchAnchorHandle StartEnd{BaseEnds, BaseStartEndAnchor};
	const FFieldTrenchAnchorHandle FarEnd{BaseEnds, BaseFarEndAnchor};
	// From the base trench's confirmation until the step that destroys it, every step reads it.
	constexpr int32 FirstStepWithBaseTrench = 2;
	constexpr int32 LastStepWithBaseTrench = 7;
	const bool bNeedsBaseTrench = M_PhaseStep >= FirstStepWithBaseTrench && M_PhaseStep <= LastStepWithBaseTrench;
	if (bNeedsBaseTrench && (not IsValid(BaseTrench) || not IsValid(BaseEnds)))
	{
		Check(false, TEXT("base_trench_still_there"), FString::Printf(TEXT("step=%d"), M_PhaseStep));
		Finish();
		return;
	}
	switch (M_PhaseStep)
	{
	case 0:
		{
			const FVector2D Forward = GetYawDirection(HQ->GetActorRotation().Yaw);
			const FVector2D Start = FVector2D(HQ->GetActorLocation()) + Forward * BaseTrenchStartFromHQ;
			M_TrenchPath = {OnGround(Start), OnGround(Start + Forward * BaseTrenchLength)};
			Check(StartTestTrenchAlongPath(*Controller, *Trainer, *Placement) &&
			      not Placement->MapTest_GetPlanAnchor().IsSet(), TEXT("base_trench_starts_free"));
			++M_PhaseStep;
			return;
		}
	case 1:
		{
			if (not MoveTestCursorAlongPath(*Placement))
			{
				return;
			}
			ARTSFieldTrench* Confirmed = ConfirmTestTrench(*Controller, *Placement);
			M_EndJoin.BaseTrench = Confirmed;
			const UFieldTrenchAnchorComponent* Ends = IsValid(Confirmed)
				? Confirmed->FindComponentByClass<UFieldTrenchAnchorComponent>()
				: nullptr;
			const bool bOffersBothEnds = IsValid(Ends) && Ends->GetAnchorCount() == 2 && Ends->GetIsAnchorFree(0) &&
				Ends->GetIsAnchorFree(1) && Ends->GetOwningPlayer() == 1;
			Check(bOffersBothEnds, TEXT("confirmed_trench_offers_both_capped_ends"),
			      FString::Printf(TEXT("trench=%d component=%d anchors=%d"), IsValid(Confirmed) ? 1 : 0,
			                      IsValid(Ends) ? 1 : 0, IsValid(Ends) ? Ends->GetAnchorCount() : 0));
			if (not bOffersBothEnds)
			{
				Finish();
				return;
			}
			++M_PhaseStep;
			return;
		}
	case 2:
		if (M_EndJoin.HoverStartSeconds < 0.f)
		{
			if (not GetIsFullyDug(M_EndJoin.BaseTrench))
			{
				return;
			}
			Check(CountCapsOnAnchor(*BaseTrench, StartEnd) == 1 && CountCapsOnAnchor(*BaseTrench, FarEnd) == 1,
			      TEXT("base_trench_dug_with_a_cap_on_each_end"));
			// Before any click and far from both ends, the player already sees where a trench can join.
			const FVector TrenchMiddle = (BaseEnds->GetAnchorLocation(BaseStartEndAnchor) +
				BaseEnds->GetAnchorLocation(BaseFarEndAnchor)) * 0.5f;
			const FVector2D Along = GetYawDirection(BaseEnds->GetAnchorPort(BaseFarEndAnchor).Yaw);
			Controller->FocusCameraOnLocation(TrenchMiddle);
			Placement->MapTest_SetCursorOverride(
				OnGround(FVector2D(TrenchMiddle) + FVector2D(-Along.Y, Along.X) * LookingHoverSide));
			Controller->StartFieldTrenchPlacement(Trainer, TMap<ERTSResourceType, int32>());
			CheckAnchorMarker(*Placement, StartEnd, false, TEXT("far_hover_marks_the_free_start_end"));
			CheckAnchorMarker(*Placement, FarEnd, false, TEXT("far_hover_marks_the_free_far_end"));
			ScheduleCapture(TEXT("TrenchEndJoin_FreeEndsMarked"), TrenchMiddle, LookingHoverCaptureDelay);
			M_EndJoin.HoverStartSeconds = GetWorld()->GetTimeSeconds();
			return;
		}
		if (GetWorld()->GetTimeSeconds() - M_EndJoin.HoverStartSeconds < LookingHoverSeconds)
		{
			return;
		}
		{
			// Out of the far end, turning away to the side.
			const FFieldTrenchOpenPort& Port = BaseEnds->GetAnchorPort(BaseFarEndAnchor);
			const FVector2D Out = GetYawDirection(Port.Yaw);
			const FVector2D Side(-Out.Y, Out.X);
			M_TrenchPath = {
				OnGround(Port.Location + Out * NearEndOffset),
				OnGround(Port.Location + Out * FromEndBendOut + Side * FromEndBendSide),
				OnGround(Port.Location + Out * FromEndFinishOut + Side * FromEndFinishSide)
			};
			Check(StartTestTrenchAlongPath(*Controller, *Trainer, *Placement) &&
			      Placement->MapTest_GetPlanAnchor() == FarEnd, TEXT("click_near_a_trench_end_starts_on_it"));
			++M_PhaseStep;
			return;
		}
	case 3:
		{
			if (not MoveTestCursorAlongPath(*Placement))
			{
				return;
			}
			const TArray<FFieldTrenchPiecePlacement> Plan = Placement->MapTest_GetPlannedPieces();
			CheckPlanStartsOnAnchor(FarEnd, Plan, TEXT("trench_from_an_end_leaves_its_port"));
			Check(not Plan.IsEmpty() && Plan[0].Piece != EFieldTrenchPiece::End &&
			      Plan.Last().Piece == EFieldTrenchPiece::End, TEXT("trench_from_an_end_has_no_cap_at_the_join"),
			      Plan.IsEmpty() ? FString(TEXT("empty plan")) : UEnum::GetValueAsString(Plan[0].Piece));
			M_EndJoin.BasePieceCountBeforeJoin = BaseTrench->GetPieceCount();
			M_EndJoin.FromEndTrench = ConfirmTestTrench(*Controller, *Placement);
			Check(M_EndJoin.FromEndTrench.IsValid() && not BaseEnds->GetIsAnchorFree(BaseFarEndAnchor) &&
			      CountCapsOnAnchor(*BaseTrench, FarEnd) == 0 &&
			      BaseTrench->GetPieceCount() == M_EndJoin.BasePieceCountBeforeJoin - 1,
			      TEXT("joined_end_loses_its_cap"),
			      FString::Printf(TEXT("pieces=%d before=%d caps=%d"), BaseTrench->GetPieceCount(),
			                      M_EndJoin.BasePieceCountBeforeJoin, CountCapsOnAnchor(*BaseTrench, FarEnd)));
			++M_PhaseStep;
			return;
		}
	case 4:
		{
			if (not GetIsFullyDug(M_EndJoin.FromEndTrench))
			{
				return;
			}
			Check(BaseEnds->GetIsAnchorJoined(BaseFarEndAnchor) && CountCapsOnAnchor(*BaseTrench, FarEnd) == 0,
			      TEXT("dug_join_stays_open"));
			ScheduleCapture(TEXT("TrenchEndJoin_FromEnd"), BaseEnds->GetAnchorLocation(BaseFarEndAnchor), 1.f);
			// From the side, between the HQ and the base trench, ending by the base trench's start.
			const FFieldTrenchOpenPort& Port = BaseEnds->GetAnchorPort(BaseStartEndAnchor);
			const FVector2D Out = GetYawDirection(Port.Yaw);
			const FVector2D Side(-Out.Y, Out.X);
			M_TrenchPath = {
				OnGround(Port.Location + Out * OntoEndStartOut + Side * OntoEndStartSide),
				OnGround(Port.Location + Out * OntoEndPassOut + Side * OntoEndPassSide),
				OnGround(Port.Location + Out * NearEndOffset)
			};
			Check(StartTestTrenchAlongPath(*Controller, *Trainer, *Placement) &&
			      not Placement->MapTest_GetPlanAnchor().IsSet(), TEXT("second_joiner_starts_free"));
			++M_PhaseStep;
			return;
		}
	case 5:
		{
			if (not MoveTestCursorAlongPath(*Placement))
			{
				return;
			}
			const TArray<FFieldTrenchPiecePlacement> Plan = Placement->MapTest_GetPlannedPieces();
			Check(Placement->MapTest_GetPlanAnchor() == StartEnd, TEXT("mouse_near_a_trench_end_snaps_the_end"));
			CheckPlanStartsOnAnchor(StartEnd, Plan, TEXT("trench_onto_an_end_is_laid_from_its_port"));
			Check(not Plan.IsEmpty() && Plan[0].Piece != EFieldTrenchPiece::End &&
			      Plan.Last().Piece == EFieldTrenchPiece::End, TEXT("trench_onto_an_end_has_no_cap_at_the_join"));
			M_EndJoin.OntoEndTrench = ConfirmTestTrench(*Controller, *Placement);
			Check(M_EndJoin.OntoEndTrench.IsValid() && not BaseEnds->GetIsAnchorFree(BaseStartEndAnchor) &&
			      CountCapsOnAnchor(*BaseTrench, StartEnd) == 0, TEXT("both_ends_joined_leave_no_cap"),
			      FString::Printf(TEXT("caps_start=%d caps_far=%d"), CountCapsOnAnchor(*BaseTrench, StartEnd),
			                      CountCapsOnAnchor(*BaseTrench, FarEnd)));
			++M_PhaseStep;
			return;
		}
	case 6:
		{
			if (not GetIsFullyDug(M_EndJoin.OntoEndTrench))
			{
				return;
			}
			ScheduleCapture(TEXT("TrenchEndJoin_OntoEnd"), BaseEnds->GetAnchorLocation(BaseStartEndAnchor), 1.f);
			if (ARTSFieldTrench* FromEndTrench = M_EndJoin.FromEndTrench.Get())
			{
				FromEndTrench->Destroy();
			}
			++M_PhaseStep;
			return;
		}
	case 7:
		{
			const int32 CapIndex = BaseTrench->GetPieces().IndexOfByPredicate(
				[&FarEnd](const FFieldTrenchPieceRuntime& Piece)
				{
					return Piece.Placement.Piece == EFieldTrenchPiece::End &&
						FVector2D::Distance(FVector2D(Piece.Placement.Location),
						                    FarEnd.Get()->GetAnchorPort(FarEnd.AnchorIndex).Location) <= CapOnPortToleranceCm;
				});
			Check(BaseEnds->GetIsAnchorFree(BaseFarEndAnchor) && CapIndex != INDEX_NONE &&
			      BaseTrench->GetPieces()[CapIndex].State == EFieldTrenchPieceState::Built,
			      TEXT("removed_joiner_gives_the_end_its_cap_back"));
			const ARTSFieldTrench* OntoEndTrench = M_EndJoin.OntoEndTrench.Get();
			M_EndJoin.OntoEndPieceCountBeforeLoss = IsValid(OntoEndTrench) ? OntoEndTrench->GetPieceCount() : 0;
			BaseTrench->Destroy();
			++M_PhaseStep;
			return;
		}
	case 8:
		{
			const ARTSFieldTrench* OntoEndTrench = M_EndJoin.OntoEndTrench.Get();
			const UFieldTrenchAnchorComponent* OntoEnds = IsValid(OntoEndTrench)
				? OntoEndTrench->FindComponentByClass<UFieldTrenchAnchorComponent>()
				: nullptr;
			const bool bCapped = IsValid(OntoEndTrench) &&
				OntoEndTrench->GetPieceCount() == M_EndJoin.OntoEndPieceCountBeforeLoss + 1 &&
				OntoEndTrench->GetPieces().Last().Placement.Piece == EFieldTrenchPiece::End &&
				not OntoEndTrench->GetStartAnchor().IsSet();
			Check(bCapped, TEXT("lost_base_trench_caps_the_joined_end"),
			      FString::Printf(TEXT("pieces=%d before=%d"), IsValid(OntoEndTrench) ? OntoEndTrench->GetPieceCount() : -1,
			                      M_EndJoin.OntoEndPieceCountBeforeLoss));
			// Its own far cap and the new one.
			Check(IsValid(OntoEnds) && OntoEnds->GetAnchorCount() == 2 && OntoEnds->GetIsAnchorFree(1),
			      TEXT("new_cap_is_offered_as_a_trench_end"),
			      FString::Printf(TEXT("anchors=%d"), IsValid(OntoEnds) ? OntoEnds->GetAnchorCount() : -1));
			Finish();
			return;
		}
	default:
		Finish();
		return;
	}
}

bool UFieldDefenseTestSubsystem::StartTestTrenchAlongPath(
	ACPPController& Controller,
	UTrainerComponent& Trainer,
	UFieldTrenchPlacementComponent& Placement)
{
	M_TrenchCursorDistance = 0.f;
	Controller.FocusCameraOnLocation(GetPointAlongPath(M_TrenchPath, GetPathLength(M_TrenchPath) * 0.5f));
	Placement.MapTest_SetCursorOverride(M_TrenchPath[0]);
	// Free: the joins are tested, not the payment.
	Controller.StartFieldTrenchPlacement(&Trainer, TMap<ERTSResourceType, int32>());
	return not Controller.MapTest_ClickFieldTrenchAt(M_TrenchPath[0]) && Placement.GetIsDrawing();
}

bool UFieldDefenseTestSubsystem::MoveTestCursorAlongPath(UFieldTrenchPlacementComponent& Placement)
{
	const float PathLength = GetPathLength(M_TrenchPath);
	M_TrenchCursorDistance = FMath::Min(M_TrenchCursorDistance + FieldDefenseTrenchEndJoinTestPrivate::CursorStep,
	                                    PathLength);
	Placement.MapTest_SetCursorOverride(GetPointAlongPath(M_TrenchPath, M_TrenchCursorDistance));
	return M_TrenchCursorDistance >= PathLength;
}

ARTSFieldTrench* UFieldDefenseTestSubsystem::ConfirmTestTrench(
	ACPPController& Controller,
	UFieldTrenchPlacementComponent& Placement)
{
	const bool bConfirmed = Controller.MapTest_ClickFieldTrenchAt(M_TrenchPath.Last());
	Placement.MapTest_SetCursorOverride(TOptional<FVector>());
	ARTSFieldTrench* Confirmed = bConfirmed ? Placement.MapTest_GetLastConfirmedTrench() : nullptr;
	if (IsValid(Confirmed))
	{
		Confirmed->SetDigSecondsPerMetre(FieldDefenseTrenchEndJoinTestPrivate::FastDigSecondsPerMetre);
	}
	return Confirmed;
}

int32 UFieldDefenseTestSubsystem::CountCapsOnAnchor(const ARTSFieldTrench& Trench, const FFieldTrenchAnchorHandle& Anchor)
{
	const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	if (not IsValid(AnchorComponent))
	{
		return -1;
	}
	const FVector2D PortLocation = AnchorComponent->GetAnchorPort(Anchor.AnchorIndex).Location;
	return Trench.GetPieces().FilterByPredicate([&PortLocation](const FFieldTrenchPieceRuntime& Piece)
	{
		return Piece.Placement.Piece == EFieldTrenchPiece::End &&
			FVector2D::Distance(FVector2D(Piece.Placement.Location), PortLocation) <=
			FieldDefenseTrenchEndJoinTestPrivate::CapOnPortToleranceCm;
	}).Num();
}

#endif

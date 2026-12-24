// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateTrenchSideJoin: trenches that join the side of another trench, see LayingSideJoinedTrenches.

#include "FieldDefenseTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverSocketSource.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace FieldDefenseTrenchSideJoinTestPrivate
{
	constexpr float BaseStartFromHQ = 1500.f;
	constexpr float BaseLength = 2400.f;
	// Where along the long trench the slanted trench is drawn onto it, and the slant: enough to bend, and still too
	// square for a Y junction (FieldDefenseTrenchJunctionTest.cpp has those).
	constexpr float JoinAlong = 1300.f;
	constexpr float JoinSlantDegrees = 72.f;
	constexpr float JoinerLength = 1300.f;
	// The mouse stops this far short of the middle of the long trench.
	constexpr float NearSideOffset = 120.f;
	constexpr float CrossingLength = 1000.f;
	// The trench that is joined before it is dug lies this far beside the long one, on the side of the crossing trench.
	constexpr float PlannedBaseSide = 2300.f;
	constexpr float PlannedBaseLength = 1500.f;
	constexpr float PlannedJoinAlong = 700.f;
	constexpr float PlannedJoinerLength = 800.f;
	// So slow that nothing of it is dug before it is joined.
	constexpr float SlowDigSecondsPerMetre = 1000.f;
	constexpr float FastDigSecondsPerMetre = 0.05f;
	constexpr float PortToleranceCm = 5.f;
	constexpr float PortToleranceDegrees = 5.f;
	constexpr float LengthToleranceCm = 2.f;
	constexpr float PictureDelaySeconds = 1.f;
	constexpr float PictureSeconds = 2.f;
	constexpr float PictureZoom = 2200.f;
	constexpr float GuestMouseStep = 7.f;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 HostCostPerPiece = 50;
	// The placement's default.
	constexpr float HostMaximumSlope = 15.f;
	constexpr double HostBranchToleranceCm = 0.1;
	constexpr float GuestSnapRadius = 300.f;
	constexpr int32 AnchorsWithOneBranch = 3;
	constexpr int32 BranchAnchorIndex = 2;
	constexpr int32 LastDugTrenchStep = 7;

	struct FTestPort
	{
		FFieldTrenchOpenPort Port;
		FString PieceName;
	};

	bool GetIsFullyDug(const TWeakObjectPtr<ARTSFieldTrench>& Trench)
	{
		return Trench.IsValid() && Trench->GetPieceCount() > 0 && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	}

	int32 CountPieces(const ARTSFieldTrench& Trench, const EFieldTrenchPiece PieceType)
	{
		return Trench.GetPieces().FilterByPredicate([PieceType](const FFieldTrenchPieceRuntime& Piece)
		{
			return Piece.Placement.Piece == PieceType;
		}).Num();
	}

	float GetTotalLength(const ARTSFieldTrench& Trench)
	{
		float Length = 0.f;
		for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
		{
			Length += Piece.Placement.LengthCm;
		}
		return Length;
	}

	void AppendPorts(const ARTSFieldTrench& Trench, TArray<FTestPort>& OutPorts)
	{
		for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
		{
			const int32 PortCount = FieldTrenchLayout::GetPieceDefinition(Piece.Placement.Piece).Ports.Num();
			for (int32 PortIndex = 0; PortIndex < PortCount; ++PortIndex)
			{
				const TOptional<FFieldTrenchOpenPort> Port = FieldTrenchLayout::GetPlacedPort(Piece.Placement, PortIndex);
				if (Port.IsSet())
				{
					OutPorts.Add({Port.GetValue(), UEnum::GetValueAsString(Piece.Placement.Piece)});
				}
			}
		}
	}

	// The trench the way a guest of a match has it: placed in whole centimetres.
	TArray<FFieldTrenchSideJoinPiece> MakeGuestCopy(const ARTSFieldTrench& Trench)
	{
		TArray<FFieldTrenchSideJoinPiece> GuestPieces;
		for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
		{
			FFieldTrenchSideJoinPiece& GuestPiece = GuestPieces.AddDefaulted_GetRef();
			GuestPiece.Placement = Piece.Placement;
			GuestPiece.Placement.Location.X = FMath::RoundToDouble(Piece.Placement.Location.X);
			GuestPiece.Placement.Location.Y = FMath::RoundToDouble(Piece.Placement.Location.Y);
			GuestPiece.bIsBuilt = Piece.State == EFieldTrenchPieceState::Built;
			GuestPiece.bIsReplaceable = Piece.State != EFieldTrenchPieceState::Digging;
		}
		return GuestPieces;
	}

	bool GetDoPortsMeet(const FFieldTrenchOpenPort& First, const FFieldTrenchOpenPort& Second)
	{
		return FVector2D::Distance(First.Location, Second.Location) <= PortToleranceCm &&
			FMath::Abs(FRotator::NormalizeAxis(First.Yaw - Second.Yaw + 180.f)) <= PortToleranceDegrees;
	}
}

FVector UFieldDefenseTestSubsystem::GetOnTestGround(const FVector2D& Point)
{
	FVector Ground;
	const float FallbackHeight = M_HQ.IsValid() ? M_HQ->GetActorLocation().Z : 0.f;
	return GetGroundAt(Point, Ground) ? Ground : FVector(Point, FallbackHeight);
}

void UFieldDefenseTestSubsystem::CheckTrenchesAreClosed(
	const TArray<TWeakObjectPtr<ARTSFieldTrench>>& Trenches,
	const FString& Description)
{
	using namespace FieldDefenseTrenchSideJoinTestPrivate;
	TArray<FTestPort> Ports;
	for (const TWeakObjectPtr<ARTSFieldTrench>& Trench : Trenches)
	{
		if (Trench.IsValid())
		{
			AppendPorts(*Trench, Ports);
		}
	}
	FString Problems;
	for (const FTestPort& Port : Ports)
	{
		const int32 MeetingCount = Ports.FilterByPredicate([&Port](const FTestPort& Other)
		{
			return GetDoPortsMeet(Port.Port, Other.Port);
		}).Num();
		if (MeetingCount != 1)
		{
			Problems += FString::Printf(TEXT(" %s at %s meets %d;"), *Port.PieceName, *Port.Port.Location.ToString(),
			                            MeetingCount);
		}
	}
	Check(Ports.Num() > 0 && Problems.IsEmpty(), Description, FString::Printf(TEXT("ports=%d%s"), Ports.Num(), *Problems));
}

void UFieldDefenseTestSubsystem::CheckShownSideJoin(
	const UFieldTrenchPlacementComponent& Placement,
	const ARTSFieldTrench* Joined,
	const EFieldTrenchPiece Junction,
	const FString& Description)
{
	const FFieldTrenchSideJoin& SideJoin = Placement.MapTest_GetPlanSideJoin();
	const FFieldTrenchPiecePlacement* Planned = SideJoin.Plan.GetJunction();
	const bool bIsExpectedJoin = SideJoin.IsSet() && SideJoin.JoinedTrench.Get() == Joined && Planned != nullptr &&
		Planned->Piece == Junction;
	Check(bIsExpectedJoin, Description, FString::Printf(
		      TEXT("set=%d junction=%s"), SideJoin.IsSet() ? 1 : 0,
		      Planned != nullptr ? *UEnum::GetValueAsString(Planned->Piece) : TEXT("none")));
	if (not bIsExpectedJoin)
	{
		return;
	}
	const ARTSFieldTrench* Ghost = Placement.MapTest_GetJunctionPreview();
	Check(IsValid(Ghost) && Ghost->GetPieceCount() == 1 && Ghost->GetPieces()[0].Placement.Piece == Junction,
	      Description + TEXT("_shows_its_ghost"));
	const TArray<FFieldTrenchPiecePlacement>& Plan = Placement.MapTest_GetPlannedPieces();
	Check(Plan.Num() >= 2 && Plan[0].Piece != EFieldTrenchPiece::End && Plan.Last().Piece == EFieldTrenchPiece::End,
	      Description + TEXT("_plan_has_no_cap_at_the_join"), FString::Printf(TEXT("pieces=%d"), Plan.Num()));
	// The confirm step and the host of a match only get the branch port and work the join out again from it.
	const FFieldTrenchSideJoin Again = Joined->FindSideJoinAtBranchPort(SideJoin.Plan.BranchPort.Location);
	bool bIsSamePlan = Again.IsSet() && Again.Plan.RemovedPieceIndices == SideJoin.Plan.RemovedPieceIndices &&
		Again.Plan.NewPieces.Num() == SideJoin.Plan.NewPieces.Num();
	for (int32 PieceIndex = 0; bIsSamePlan && PieceIndex < Again.Plan.NewPieces.Num(); ++PieceIndex)
	{
		const FFieldTrenchPiecePlacement& First = Again.Plan.NewPieces[PieceIndex];
		const FFieldTrenchPiecePlacement& Second = SideJoin.Plan.NewPieces[PieceIndex];
		bIsSamePlan = First.Piece == Second.Piece && First.Location.Equals(Second.Location, 1.0f);
	}
	Check(bIsSamePlan, Description + TEXT("_is_found_again_from_its_branch"));
	CheckGuestSideJoinsAreFound(*Joined, Description);
	CheckHostLaysTheSameTrench(Placement, Description);
}

void UFieldDefenseTestSubsystem::CheckHostLaysTheSameTrench(
	const UFieldTrenchPlacementComponent& Placement,
	const FString& Description)
{
	using namespace FieldDefenseTrenchSideJoinTestPrivate;
	const TArray<FVector2D> Path = Placement.MapTest_GetLastPlanPath();
	const TArray<FFieldTrenchPiecePlacement> Plan = Placement.MapTest_GetPlannedPieces();
	ARTSFieldTrench* HostTrench = Path.IsEmpty() ? nullptr : GetWorld()->SpawnActor<ARTSFieldTrench>(
		ARTSFieldTrench::StaticClass(), GetOnTestGround(Path[0]), FRotator::ZeroRotator);
	if (not IsValid(HostTrench))
	{
		Check(false, Description + TEXT("_host_lays_the_same_trench"), TEXT("no path or no trench"));
		return;
	}
	FRTSPlayerCommand Command;
	Command.IssuingPlayer = HumanPlayer;
	Command.ResourceCosts.Add(ERTSResourceType::Resource_Radixite, HostCostPerPiece);
	const bool bIsAccepted = FRTSPlacementValidator::TrenchPlan(
		*HostTrench, Path, Command, HostMaximumSlope);
	const FFieldTrenchSideJoin& Shown = Placement.MapTest_GetPlanSideJoin();
	const bool bJoinsSameTrench = IsValid(HostTrench) && HostTrench->GetStartSideJoin().IsSet() &&
		HostTrench->GetStartSideJoin().JoinedTrench == Shown.JoinedTrench;
	const double BranchErrorCm = bJoinsSameTrench
		? FVector2D::Distance(HostTrench->GetStartSideJoin().Plan.BranchPort.Location, Shown.Plan.BranchPort.Location)
		: TNumericLimits<double>::Max();
	const bool bIsJoined = BranchErrorCm <= HostBranchToleranceCm;
	int32 SamePieces = 0;
	for (int32 PieceIndex = 0; bIsJoined && PieceIndex < HostTrench->GetPieceCount(); ++PieceIndex)
	{
		const FFieldTrenchPiecePlacement& HostPiece = HostTrench->GetPieces()[PieceIndex].Placement;
		SamePieces += Plan.IsValidIndex(PieceIndex) && HostPiece.Piece == Plan[PieceIndex].Piece &&
			FVector2D::Distance(FVector2D(HostPiece.Location), FVector2D(Plan[PieceIndex].Location)) <= PortToleranceCm
			? 1
			: 0;
	}
	Check(bIsAccepted && bIsJoined && SamePieces == Plan.Num(), Description + TEXT("_host_lays_the_same_trench"),
	      FString::Printf(TEXT("accepted=%d same_trench=%d branch_error=%.5f same=%d planned=%d"), bIsAccepted ? 1 : 0,
	                      bJoinsSameTrench ? 1 : 0, bJoinsSameTrench ? BranchErrorCm : -1.0, SamePieces, Plan.Num()));
	if (IsValid(HostTrench))
	{
		HostTrench->Destroy();
	}
}

void UFieldDefenseTestSubsystem::CheckJunctionIsUsable(
	const ARTSFieldTrench& Trench,
	const EFieldTrenchPiece Junction,
	const FString& Description)
{
	TArray<FRTSActorCoverSocket> CoverSockets;
	Trench.GetUsableCoverSockets(CoverSockets);
	int32 PiecesWithoutCover = 0;
	int32 PiecesWithoutRamp = 0;
	int32 PiecesWithoutCollision = 0;
	int32 JunctionSockets = 0;
	for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
	{
		const int32 SocketCount = CoverSockets.FilterByPredicate([&Piece](const FRTSActorCoverSocket& Socket)
		{
			return Piece.Component->DoesSocketExist(Socket.SocketName) && Socket.WorldTransform.GetLocation().Equals(
				Piece.Component->GetSocketLocation(Socket.SocketName), 1.0);
		}).Num();
		JunctionSockets += Piece.Placement.Piece == Junction ? SocketCount : 0;
		PiecesWithoutCover += SocketCount == 0 ? 1 : 0;
		PiecesWithoutRamp += IsValid(Piece.RampComponent) && Piece.RampComponent->GetStaticMesh() != nullptr &&
			Piece.RampComponent->GetCollisionEnabled() == ECollisionEnabled::PhysicsOnly ? 0 : 1;
		PiecesWithoutCollision += Piece.Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision ? 1 : 0;
	}
	Check(JunctionSockets > 0 && PiecesWithoutCover == 0 && PiecesWithoutRamp == 0 && PiecesWithoutCollision == 0,
	      Description, FString::Printf(TEXT("junction_sockets=%d no_cover=%d no_ramp=%d no_collision=%d"), JunctionSockets,
	                                   PiecesWithoutCover, PiecesWithoutRamp, PiecesWithoutCollision));
}

void UFieldDefenseTestSubsystem::CheckGuestSideJoinsAreFound(const ARTSFieldTrench& Joined, const FString& Description)
{
	using namespace FieldDefenseTrenchSideJoinTestPrivate;
	const TArray<FFieldTrenchSideJoinPiece> GuestPieces = MakeGuestCopy(Joined);
	int32 PlannedCount = 0;
	int32 RefusedCount = 0;
	int32 DiggingReplacedCount = 0;
	// The mouse on both sides, all along the trench.
	for (float AlongCm = 0.f; AlongCm <= BaseLength; AlongCm += GuestMouseStep)
	{
		for (const float SideSign : {-1.f, 1.f})
		{
			const FVector2D Mouse = FVector2D(Joined.GetPieces()[0].Placement.Location) + M_SideJoin.Along * AlongCm +
				M_SideJoin.Side * SideSign * NearSideOffset;
			const TOptional<FFieldTrenchSideJoinPlan> Plan = FieldTrenchSideJoin::PlanNear(
				GuestPieces, Mouse, Mouse, GuestSnapRadius);
			if (Plan.IsSet())
			{
				++PlannedCount;
				DiggingReplacedCount += Plan->RemovedPieceIndices.ContainsByPredicate([&Joined](const int32 PieceIndex)
				{
					return Joined.GetPieces()[PieceIndex].State == EFieldTrenchPieceState::Digging;
				}) ? 1 : 0;
				RefusedCount += Joined.FindSideJoinAtBranchPort(Plan->BranchPort.Location).IsSet() ? 0 : 1;
			}
		}
	}
	Check(PlannedCount > 0 && RefusedCount == 0 && DiggingReplacedCount == 0, Description + TEXT("_host_accepts_every_join_a_guest_is_shown"),
	      FString::Printf(TEXT("shown=%d refused=%d digging_replaced=%d"), PlannedCount, RefusedCount, DiggingReplacedCount));
}

bool UFieldDefenseTestSubsystem::TakeSideJoinPicture(const FString& PictureName, const FVector2D& Centre)
{
	using namespace FieldDefenseTrenchSideJoinTestPrivate;
	const float Now = GetWorld()->GetTimeSeconds();
	if (M_SideJoin.CaptureStartSeconds < 0.f)
	{
		const FVector Focus = GetOnTestGround(Centre);
		AimCaptureCamera(Focus, false, PictureZoom);
		ScheduleCapture(PictureName, Focus, PictureDelaySeconds, false);
		M_SideJoin.CaptureStartSeconds = Now;
		return false;
	}
	if (Now - M_SideJoin.CaptureStartSeconds < PictureSeconds)
	{
		return false;
	}
	M_SideJoin.CaptureStartSeconds = -1.f;
	return true;
}

void UFieldDefenseTestSubsystem::TickLayingSideJoinedTrenches()
{
	using namespace FieldDefenseTrenchSideJoinTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (not IsValid(Trainer) || not M_HQ.IsValid() || not IsValid(Placement))
	{
		Check(false, TEXT("side_join_setup"), TEXT("the HQ, its trainer or the trench placement is missing"));
		Finish();
		return;
	}
	if (M_PhaseStep > 1 && not M_SideJoin.BaseTrench.IsValid())
	{
		Check(false, TEXT("long_trench_still_there"), FString::Printf(TEXT("step=%d"), M_PhaseStep));
		Finish();
		return;
	}
	if (M_PhaseStep <= LastDugTrenchStep)
	{
		TickSideJoin_DugTrench(*Controller, *Trainer, *Placement);
		return;
	}
	TickSideJoin_LettingGoAndPlanned(*Controller, *Trainer, *Placement);
}

void UFieldDefenseTestSubsystem::TickSideJoin_DugTrench(
	ACPPController& Controller,
	UTrainerComponent& Trainer,
	UFieldTrenchPlacementComponent& Placement)
{
	using namespace FieldDefenseTrenchSideJoinTestPrivate;
	ARTSFieldTrench* BaseTrench = M_SideJoin.BaseTrench.Get();
	switch (M_PhaseStep)
	{
	case 0:
		M_SideJoin.Along = FVector2D(M_HQ->GetActorForwardVector()).GetSafeNormal();
		M_SideJoin.Side = FVector2D(-M_SideJoin.Along.Y, M_SideJoin.Along.X);
		M_SideJoin.BaseStart = FVector2D(M_HQ->GetActorLocation()) + M_SideJoin.Along * BaseStartFromHQ;
		M_TrenchPath = {
			GetOnTestGround(M_SideJoin.BaseStart),
			GetOnTestGround(M_SideJoin.BaseStart + M_SideJoin.Along * BaseLength)
		};
		Check(StartTestTrenchAlongPath(Controller, Trainer, Placement), TEXT("long_trench_started"));
		++M_PhaseStep;
		return;
	case 1:
		if (not MoveTestCursorAlongPath(Placement))
		{
			return;
		}
		M_SideJoin.BaseTrench = ConfirmTestTrench(Controller, Placement);
		Check(M_SideJoin.BaseTrench.IsValid(), TEXT("long_trench_confirmed"));
		++M_PhaseStep;
		return;
	case 2:
		{
			if (not GetIsFullyDug(M_SideJoin.BaseTrench))
			{
				return;
			}
			CheckTrenchesAreClosed({BaseTrench}, TEXT("long_trench_is_closed_before_the_join"));
			M_SideJoin.BaseLengthBefore = GetTotalLength(*BaseTrench);
			const FVector2D Meeting = M_SideJoin.BaseStart + M_SideJoin.Along * JoinAlong;
			const float Slant = FMath::DegreesToRadians(JoinSlantDegrees);
			const FVector2D Outward = M_SideJoin.Along * FMath::Cos(Slant) + M_SideJoin.Side * FMath::Sin(Slant);
			M_TrenchPath = {
				GetOnTestGround(Meeting + Outward * JoinerLength), GetOnTestGround(Meeting + Outward * NearSideOffset)
			};
			Check(StartTestTrenchAlongPath(Controller, Trainer, Placement) &&
			      not Placement.MapTest_GetPlanSideJoin().IsSet(), TEXT("slanted_trench_starts_free"));
			++M_PhaseStep;
			return;
		}
	case 3:
		if (M_SideJoin.CaptureStartSeconds < 0.f && not MoveTestCursorAlongPath(Placement))
		{
			return;
		}
		if (M_SideJoin.CaptureStartSeconds < 0.f)
		{
			CheckShownSideJoin(Placement, BaseTrench, EFieldTrenchPiece::Tee, TEXT("mouse_near_a_side_joins_it"));
			M_SideJoin.JunctionCentre = Placement.MapTest_GetPlanSideJoin().Plan.Centre;
			M_SideJoin.BranchPort = Placement.MapTest_GetPlanSideJoin().Plan.BranchPort.Location;
		}
		if (not TakeSideJoinPicture(TEXT("TrenchSideJoin_1_Ghost"), M_SideJoin.JunctionCentre))
		{
			return;
		}
		M_SideJoin.OntoSideTrench = ConfirmTestTrench(Controller, Placement);
		Check(M_SideJoin.OntoSideTrench.IsValid() && not IsValid(Placement.MapTest_GetJunctionPreview()),
		      TEXT("slanted_trench_confirmed_and_the_ghost_goes"));
		Check(CountPieces(*BaseTrench, EFieldTrenchPiece::Tee) == 1 && GetIsFullyDug(M_SideJoin.BaseTrench),
		      TEXT("dug_trench_gets_a_dug_tee"));
		Check(FMath::Abs(GetTotalLength(*BaseTrench) - M_SideJoin.BaseLengthBefore) <= LengthToleranceCm,
		      TEXT("long_trench_keeps_its_length"),
		      FString::Printf(TEXT("before=%.1f after=%.1f"), M_SideJoin.BaseLengthBefore, GetTotalLength(*BaseTrench)));
		++M_PhaseStep;
		return;
	case 4:
		{
			if (not GetIsFullyDug(M_SideJoin.OntoSideTrench))
			{
				return;
			}
			if (M_SideJoin.CaptureStartSeconds < 0.f)
			{
				const UFieldTrenchAnchorComponent* Ends = BaseTrench->FindComponentByClass<UFieldTrenchAnchorComponent>();
				Check(IsValid(Ends) && Ends->GetAnchorCount() == AnchorsWithOneBranch &&
				      Ends->GetIsAnchorJoined(BranchAnchorIndex), TEXT("branch_is_an_anchor_the_new_trench_holds"));
				CheckTrenchesAreClosed({BaseTrench, M_SideJoin.OntoSideTrench}, TEXT("t_junction_has_no_gap"));
				CheckTrenchPiecesDrawable(*BaseTrench, TEXT("side_join"));
				CheckJunctionIsUsable(*BaseTrench, EFieldTrenchPiece::Tee, TEXT("tee_gives_cover_and_lets_vehicles_over"));
			}
			if (not TakeSideJoinPicture(TEXT("TrenchSideJoin_2_Dug"), M_SideJoin.JunctionCentre))
			{
				return;
			}
			// Clicked on the side without a branch: the Tee has to open there too.
			const FVector2D Opposite = (M_SideJoin.JunctionCentre - M_SideJoin.BranchPort).GetSafeNormal();
			M_TrenchPath = {
				GetOnTestGround(M_SideJoin.JunctionCentre + Opposite * NearSideOffset),
				GetOnTestGround(M_SideJoin.JunctionCentre + Opposite * CrossingLength)
			};
			Check(StartTestTrenchAlongPath(Controller, Trainer, Placement), TEXT("crossing_trench_started"));
			++M_PhaseStep;
			return;
		}
	case 5:
		if (not MoveTestCursorAlongPath(Placement))
		{
			return;
		}
		++M_PhaseStep;
		return;
	case 6:
		CheckShownSideJoin(Placement, BaseTrench, EFieldTrenchPiece::Cross, TEXT("click_opposite_a_tee_makes_a_cross"));
		M_SideJoin.CrossingTrench = ConfirmTestTrench(Controller, Placement);
		Check(M_SideJoin.CrossingTrench.IsValid() && CountPieces(*BaseTrench, EFieldTrenchPiece::Cross) == 1 &&
		      CountPieces(*BaseTrench, EFieldTrenchPiece::Tee) == 0, TEXT("tee_became_a_cross"));
		++M_PhaseStep;
		return;
	default:
		if (not GetIsFullyDug(M_SideJoin.CrossingTrench))
		{
			return;
		}
		if (M_SideJoin.CaptureStartSeconds < 0.f)
		{
			CheckTrenchesAreClosed({BaseTrench, M_SideJoin.OntoSideTrench, M_SideJoin.CrossingTrench},
			                       TEXT("crossing_has_no_gap"));
			CheckJunctionIsUsable(*BaseTrench, EFieldTrenchPiece::Cross, TEXT("cross_gives_cover_and_lets_vehicles_over"));
		}
		if (TakeSideJoinPicture(TEXT("TrenchSideJoin_3_Cross"), M_SideJoin.JunctionCentre))
		{
			++M_PhaseStep;
		}
	}
}

void UFieldDefenseTestSubsystem::TickSideJoin_LettingGoAndPlanned(
	ACPPController& Controller,
	UTrainerComponent& Trainer,
	UFieldTrenchPlacementComponent& Placement)
{
	using namespace FieldDefenseTrenchSideJoinTestPrivate;
	ARTSFieldTrench* BaseTrench = M_SideJoin.BaseTrench.Get();
	const FVector2D PlannedStart = M_SideJoin.BaseStart - M_SideJoin.Side * PlannedBaseSide;
	switch (M_PhaseStep)
	{
	case 8:
		if (ARTSFieldTrench* OntoSideTrench = M_SideJoin.OntoSideTrench.Get())
		{
			OntoSideTrench->Destroy();
		}
		++M_PhaseStep;
		return;
	case 9:
		{
			CheckTrenchesAreClosed({BaseTrench, M_SideJoin.CrossingTrench}, TEXT("removed_joiner_leaves_a_capped_branch"));
			const int32 CrossIndex = BaseTrench->GetPieces().IndexOfByPredicate([](const FFieldTrenchPieceRuntime& Piece)
			{
				return Piece.Placement.Piece == EFieldTrenchPiece::Cross;
			});
			Check(CrossIndex != INDEX_NONE && BaseTrench->SellPiece(CrossIndex), TEXT("cross_can_be_sold"));
			++M_PhaseStep;
			return;
		}
	case 10:
		CheckTrenchesAreClosed({BaseTrench, M_SideJoin.CrossingTrench}, TEXT("sold_cross_caps_every_arm"));
		M_TrenchPath = {
			GetOnTestGround(PlannedStart), GetOnTestGround(PlannedStart + M_SideJoin.Along * PlannedBaseLength)
		};
		Check(StartTestTrenchAlongPath(Controller, Trainer, Placement), TEXT("undug_trench_started"));
		++M_PhaseStep;
		return;
	case 11:
		{
			if (not MoveTestCursorAlongPath(Placement))
			{
				return;
			}
			ARTSFieldTrench* PlannedBase = ConfirmTestTrench(Controller, Placement);
			M_SideJoin.PlannedBaseTrench = PlannedBase;
			if (not IsValid(PlannedBase))
			{
				Check(false, TEXT("undug_trench_confirmed"));
				Finish();
				return;
			}
			PlannedBase->SetDigSecondsPerMetre(SlowDigSecondsPerMetre);
			// Clicked on one side and drawn off to the other: the junction has to turn round with the mouse.
			const FVector2D Meeting = PlannedStart + M_SideJoin.Along * PlannedJoinAlong;
			M_TrenchPath = {
				GetOnTestGround(Meeting + M_SideJoin.Side * NearSideOffset),
				GetOnTestGround(Meeting - M_SideJoin.Side * PlannedJoinerLength)
			};
			Check(StartTestTrenchAlongPath(Controller, Trainer, Placement), TEXT("trench_from_an_undug_side_started"));
			++M_PhaseStep;
			return;
		}
	case 12:
		if (MoveTestCursorAlongPath(Placement))
		{
			++M_PhaseStep;
		}
		return;
	case 13:
		{
			ARTSFieldTrench* PlannedBase = M_SideJoin.PlannedBaseTrench.Get();
			if (not IsValid(PlannedBase))
			{
				Check(false, TEXT("undug_trench_still_there"));
				Finish();
				return;
			}
			CheckShownSideJoin(Placement, PlannedBase, EFieldTrenchPiece::Tee, TEXT("undug_side_is_joined"));
			const FFieldTrenchSideJoinPlan& Plan = Placement.MapTest_GetPlanSideJoin().Plan;
			Check(FVector2D::DotProduct(Plan.BranchPort.Location - Plan.Centre, M_SideJoin.Side) < 0.f,
			      TEXT("junction_turns_to_the_side_of_the_mouse"));
			M_SideJoin.JunctionCentre = Plan.Centre;
			M_SideJoin.OntoPlannedTrench = ConfirmTestTrench(Controller, Placement);
			Check(CountPieces(*PlannedBase, EFieldTrenchPiece::Tee) == 1 && PlannedBase->GetBuiltPieceCount() == 0,
			      TEXT("undug_trench_gets_an_undug_tee"),
			      FString::Printf(TEXT("built=%d"), PlannedBase->GetBuiltPieceCount()));
			PlannedBase->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
			++M_PhaseStep;
			return;
		}
	default:
		if (not GetIsFullyDug(M_SideJoin.PlannedBaseTrench) || not GetIsFullyDug(M_SideJoin.OntoPlannedTrench))
		{
			return;
		}
		if (M_SideJoin.CaptureStartSeconds < 0.f)
		{
			CheckTrenchesAreClosed({M_SideJoin.PlannedBaseTrench, M_SideJoin.OntoPlannedTrench},
			                       TEXT("trench_joined_before_digging_has_no_gap"));
		}
		if (TakeSideJoinPicture(TEXT("TrenchSideJoin_4_JoinedBeforeDigging"), M_SideJoin.JunctionCentre))
		{
			Finish();
		}
	}
}

#endif

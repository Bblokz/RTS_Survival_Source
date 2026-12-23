// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateTrenchLink: trenches that are joined at both ends, see LayingLinkedTrenches.

#include "FieldDefenseTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/Closing/FieldTrenchClosing.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace FieldDefenseTrenchLinkTestPrivate
{
	constexpr float FirstTrenchFromHQ = 1500.f;
	constexpr float SlowDigSecondsPerMetre = 1000.f;
	constexpr float FastDigSecondsPerMetre = 0.05f;
	constexpr float PortToleranceCm = 1.f;
	constexpr float PortToleranceDegrees = 4.f;
	constexpr float HostPieceToleranceCm = 1.f;
	constexpr float HostMaximumSlope = 15.f;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 HostCostPerPiece = 50;
	constexpr int32 NoTrench = INDEX_NONE;
	// The trenches in the order they are laid, which is their place in FTrenchLinkTestState::Trenches.
	constexpr int32 UndugTrench = 2;
	constexpr int32 SideToSideLink = 3;
	constexpr int32 ShiftBase = 10;

	/** One trench of the test; its path is in centimetres along and beside the first trench. */
	struct FTestTrench
	{
		const TCHAR* Name = TEXT("");
		TArray<FVector2D> Path;
		// Which trenches its ends join; both none for a trench of its own.
		int32 StartTrench = NoTrench;
		int32 EndTrench = NoTrench;
		bool bIsLink = false;
		bool bIsDugSlowly = false;
		// The test port, a stand-in for a pit, is spawned this much behind the point of the drag it is joined at.
		bool bStartsOnTestPort = false;
		bool bEndsOnTestPort = false;
		float TestPortYaw = 0.f;
		// The pieces do not fit: the trench has to end in a cap, and is not confirmed.
		bool bIsTooTight = false;
		// Has no path of its own: from the end of ShiftBase to a test port that nearly lines up with it.
		bool bIsShift = false;
	};

	const TArray<FTestTrench>& GetTestTrenches()
	{
		static const TArray<FTestTrench> TestTrenches = {
			{TEXT("first"), {{0.f, 0.f}, {2400.f, 0.f}}},
			{TEXT("second"), {{0.f, 1800.f}, {2400.f, 1800.f}}},
			{TEXT("undug"), {{0.f, 3900.f}, {2400.f, 3900.f}}, NoTrench, NoTrench, false, true},
			{TEXT("side_to_side"), {{1200.f, 120.f}, {1350.f, 1680.f}}, 0, 1, true},
			{TEXT("end_to_end"), {{2450.f, 0.f}, {3300.f, 0.f}, {3300.f, 1800.f}, {2450.f, 1800.f}}, 0, 1, true},
			{TEXT("side_to_undug_side"), {{700.f, 1920.f}, {850.f, 3780.f}}, 1, 2, true},
			{TEXT("loop_on_one_trench"), {{400.f, -120.f}, {400.f, -1000.f}, {1900.f, -1000.f}, {1900.f, -120.f}}, 0, 0, true},
			{TEXT("pit_port_to_end"), {{-1450.f, 2600.f}, {-750.f, 2200.f}, {-60.f, 1800.f}}, NoTrench, 1, true, false, true},
			{TEXT("end_to_pit_port"), {{-60.f, 3900.f}, {-750.f, 3700.f}, {-1450.f, 3500.f}}, 2, NoTrench, true, false, false, true},
			// Looks away from the trench beside it, with no room to turn round.
			{TEXT("too_tight"), {{1200.f, 4350.f}, {1200.f, 4400.f}, {1300.f, 4400.f}, {1300.f, 4030.f}}, NoTrench, 2, true, false,
				true, false, 90.f, true},
			{TEXT("shift_base"), {{0.f, -1900.f}, {1000.f, -1900.f}}},
			{TEXT("shift"), {}, ShiftBase, NoTrench, true, false, false, true, 180.f, false, true},
			{TEXT("given_up"), {{1700.f, 1920.f}, {1800.f, 3780.f}}, 1, 2, true, true}
		};
		return TestTrenches;
	}

	bool GetIsFullyDug(const TWeakObjectPtr<ARTSFieldTrench>& Trench)
	{
		return Trench.IsValid() && Trench->GetPieceCount() > 0 && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	}

	bool GetDoPortsMeet(const FFieldTrenchOpenPort& First, const FFieldTrenchOpenPort& Second)
	{
		return FVector2D::Distance(First.Location, Second.Location) <= PortToleranceCm &&
			FMath::Abs(FRotator::NormalizeAxis(First.Yaw - Second.Yaw + 180.f)) <= PortToleranceDegrees;
	}

	// Whether the pieces run from the one port to the other without a gap or a cap.
	bool GetIsLinkClosed(const TArray<FFieldTrenchPiecePlacement>& Pieces, const FFieldTrenchOpenPort& StartPort,
	                     const FFieldTrenchOpenPort& EndPort)
	{
		FFieldTrenchOpenPort OpenPort = StartPort;
		for (const FFieldTrenchPiecePlacement& Piece : Pieces)
		{
			const TOptional<FFieldTrenchOpenPort> First = FieldTrenchLayout::GetPlacedPort(Piece, 0);
			const TOptional<FFieldTrenchOpenPort> Second = FieldTrenchLayout::GetPlacedPort(Piece, 1);
			if (not First.IsSet() || not Second.IsSet())
			{
				return false;
			}
			const bool bEntersFirst = GetDoPortsMeet(OpenPort, First.GetValue());
			if (not bEntersFirst && not GetDoPortsMeet(OpenPort, Second.GetValue()))
			{
				return false;
			}
			OpenPort = bEntersFirst ? Second.GetValue() : First.GetValue();
		}
		return not Pieces.IsEmpty() && GetDoPortsMeet(OpenPort, EndPort);
	}

	FFieldTrenchOpenPort GetRounded(const FFieldTrenchOpenPort& Port)
	{
		return {FVector2D(FMath::RoundToDouble(Port.Location.X), FMath::RoundToDouble(Port.Location.Y)), Port.Yaw};
	}

	int32 CountSharpBends(const TArray<FFieldTrenchPiecePlacement>& Pieces);
	TArray<FVector2D> GetStraightDrag(const FVector2D& From, const FVector2D& To);

	// The place of a port, along and beside the end of a trench, that only two sharp bends reach well.
	FVector2D FindShiftForSharpBends()
	{
		constexpr double LargestShiftCm = 200.0;
		constexpr double SmallestShiftCm = 100.0;
		constexpr double NearestCm = 350.0;
		constexpr double FarthestCm = 460.0;
		constexpr double StepCm = 10.0;
		constexpr float MaximumLengthCm = 6000.f;
		constexpr int32 BendsOfAShift = 2;
		for (double ShiftCm = LargestShiftCm; ShiftCm >= SmallestShiftCm; ShiftCm -= StepCm)
		{
			for (double GapCm = NearestCm; GapCm <= FarthestCm; GapCm += StepCm)
			{
				FFieldTrenchPlanOptions Options;
				Options.StartPort = FFieldTrenchOpenPort();
				Options.EndPort = FFieldTrenchOpenPort{FVector2D(GapCm, -ShiftCm), 180.f};
				const TArray<FFieldTrenchPiecePlacement> Link = FieldTrenchClosing::PlanBetweenPorts(
					GetStraightDrag(FVector2D::ZeroVector, Options.EndPort->Location), MaximumLengthCm, Options);
				if (CountSharpBends(Link) == BendsOfAShift)
				{
					return Options.EndPort->Location;
				}
			}
		}
		return FVector2D(FarthestCm, -LargestShiftCm);
	}

	int32 CountSharpBends(const TArray<FFieldTrenchPiecePlacement>& Pieces)
	{
		return Pieces.FilterByPredicate([](const FFieldTrenchPiecePlacement& Piece)
		{
			return Piece.Piece == EFieldTrenchPiece::Bend_45_Tight;
		}).Num();
	}

	TArray<FVector2D> GetStraightDrag(const FVector2D& From, const FVector2D& To)
	{
		constexpr float DragSpacingCm = 50.f;
		const int32 StepCount = FMath::Max(1, FMath::FloorToInt32(FVector2D::Distance(From, To) / DragSpacingCm));
		TArray<FVector2D> Drag;
		for (int32 Step = 0; Step <= StepCount; ++Step)
		{
			Drag.Add(FMath::Lerp(From, To, static_cast<double>(Step) / StepCount));
		}
		return Drag;
	}
}

void UFieldDefenseTestSubsystem::CheckClosingSolver()
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	constexpr int32 CaseCount = 400;
	constexpr int32 RandomSeed = 4;
	constexpr float NearestCm = 800.f;
	constexpr float FarthestCm = 2500.f;
	constexpr float MaximumBearing = 40.f;
	constexpr float MaximumSlant = 60.f;
	constexpr float MaximumLengthCm = 6000.f;
	constexpr double SlowestAllowedSeconds = 0.02;
	FRandomStream Random(RandomSeed);
	int32 PlannedCount = 0;
	int32 OpenCount = 0;
	int32 HostRefusedCount = 0;
	double SlowestSeconds = 0.0;
	for (int32 CaseIndex = 0; CaseIndex < CaseCount; ++CaseIndex)
	{
		const float Bearing = FMath::DegreesToRadians(Random.FRandRange(-MaximumBearing, MaximumBearing));
		const FFieldTrenchOpenPort Start;
		const FFieldTrenchOpenPort End{
			FVector2D(FMath::Cos(Bearing), FMath::Sin(Bearing)) * Random.FRandRange(NearestCm, FarthestCm),
			FRotator::NormalizeAxis(180.f + Random.FRandRange(-MaximumSlant, MaximumSlant))
		};
		FFieldTrenchPlanOptions GuestOptions;
		GuestOptions.StartPort = GetRounded(Start);
		GuestOptions.EndPort = GetRounded(End);
		const TArray<FVector2D> Drag = GetStraightDrag(Start.Location, GuestOptions.EndPort->Location);
		const double StartSeconds = FPlatformTime::Seconds();
		const TArray<FFieldTrenchPiecePlacement> Guest = FieldTrenchClosing::PlanBetweenPorts(
			Drag, MaximumLengthCm, GuestOptions);
		SlowestSeconds = FMath::Max(SlowestSeconds, FPlatformTime::Seconds() - StartSeconds);
		if (Guest.IsEmpty())
		{
			continue;
		}
		++PlannedCount;
		OpenCount += GetIsLinkClosed(Guest, GuestOptions.StartPort.GetValue(), GuestOptions.EndPort.GetValue()) ? 0 : 1;
		FFieldTrenchPlanOptions HostOptions;
		HostOptions.StartPort = Start;
		HostOptions.EndPort = End;
		HostOptions.bAllowsRoundedPorts = true;
		HostRefusedCount += FieldTrenchClosing::PlanBetweenPorts(Drag, MaximumLengthCm, HostOptions).IsEmpty() ? 1 : 0;
	}
	constexpr float WantedPart = 0.95f;
	Check(PlannedCount >= CaseCount * WantedPart && OpenCount == 0, TEXT("ports_are_linked_without_a_gap"),
	      FString::Printf(TEXT("planned=%d of %d open=%d"), PlannedCount, CaseCount, OpenCount));
	Check(HostRefusedCount == 0, TEXT("host_lays_every_link_a_guest_is_shown"),
	      FString::Printf(TEXT("refused=%d"), HostRefusedCount));
	Check(SlowestSeconds < SlowestAllowedSeconds, TEXT("link_is_found_within_a_frame"),
	      FString::Printf(TEXT("slowest_ms=%.2f"), SlowestSeconds * 1000.0));
	CheckShiftSolver();
}

void UFieldDefenseTestSubsystem::CheckShiftSolver()
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	// Two ports that face each other and nearly line up.
	constexpr float NearestCm = 350.f;
	constexpr float FarthestCm = 460.f;
	constexpr float SmallestShiftCm = 100.f;
	constexpr float LargestShiftCm = 200.f;
	constexpr float StepCm = 10.f;
	constexpr float MaximumLengthCm = 6000.f;
	constexpr float WantedPart = 0.85f;
	int32 CaseCount = 0;
	int32 PlannedCount = 0;
	int32 SharpCount = 0;
	int32 WrongCount = 0;
	for (float GapCm = NearestCm; GapCm <= FarthestCm; GapCm += StepCm)
	{
		for (float ShiftCm = -LargestShiftCm; ShiftCm <= LargestShiftCm; ShiftCm += StepCm)
		{
			if (FMath::Abs(ShiftCm) < SmallestShiftCm)
			{
				continue;
			}
			++CaseCount;
			FFieldTrenchPlanOptions Options;
			Options.StartPort = FFieldTrenchOpenPort();
			Options.EndPort = FFieldTrenchOpenPort{FVector2D(GapCm, ShiftCm), 180.f};
			const TArray<FFieldTrenchPiecePlacement> Link = FieldTrenchClosing::PlanBetweenPorts(
				GetStraightDrag(FVector2D::ZeroVector, Options.EndPort->Location), MaximumLengthCm, Options);
			PlannedCount += Link.IsEmpty() ? 0 : 1;
			const int32 SharpBends = CountSharpBends(Link);
			SharpCount += SharpBends > 0 ? 1 : 0;
			// One sharp and one round bend make a shift as well.
			constexpr int32 MostSharpBends = 2;
			const bool bIsRight = Link.IsEmpty() || (SharpBends <= MostSharpBends &&
				GetIsLinkClosed(Link, Options.StartPort.GetValue(), Options.EndPort.GetValue()));
			WrongCount += bIsRight ? 0 : 1;
		}
	}
	Check(PlannedCount >= CaseCount * WantedPart && SharpCount > 0 && WrongCount == 0,
	      TEXT("trenches_that_nearly_line_up_are_linked"),
	      FString::Printf(TEXT("planned=%d of %d sharp=%d wrong=%d"), PlannedCount, CaseCount, SharpCount, WrongCount));
}

TArray<FVector2D> UFieldDefenseTestSubsystem::GetShiftTestPath() const
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	constexpr double PortBehindDragCm = 50.0;
	const ARTSFieldTrench* Base = M_Link.Trenches[ShiftBase].Get();
	if (not IsValid(Base) || Base->GetPieceCount() < 2)
	{
		return {};
	}
	// The last piece is the cap; the link takes its place.
	const TArray<FFieldTrenchPieceRuntime>& Pieces = Base->GetPieces();
	const FVector2D End = FieldTrenchLayout::GetPlacedPort(Pieces[Pieces.Num() - 1].Placement, 0)->Location - M_Link.Origin;
	const FVector2D EndAlongAndSide(FVector2D::DotProduct(End, M_Link.Along), FVector2D::DotProduct(End, M_Link.Side));
	const FVector2D GapAndShift = FindShiftForSharpBends();
	return {EndAlongAndSide, EndAlongAndSide + GapAndShift - FVector2D(PortBehindDragCm, 0.0)};
}

FVector UFieldDefenseTestSubsystem::GetLinkTestPoint(const FVector2D& AlongAndSide)
{
	return GetOnTestGround(M_Link.Origin + M_Link.Along * AlongAndSide.X + M_Link.Side * AlongAndSide.Y);
}

void UFieldDefenseTestSubsystem::SpawnLinkTestPort(const FVector2D& DragPoint, const float YawFromAlong)
{
	// Stands in for a pit: an actor with one trench port, that looks at the drag from this far behind it.
	constexpr double PortBehindDragCm = 50.0;
	const double YawRadians = FMath::DegreesToRadians(YawFromAlong);
	const FVector2D PortOut(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	const FVector Location = GetLinkTestPoint(DragPoint - PortOut * PortBehindDragCm);
	AActor* PortOwner = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location));
	if (not IsValid(PortOwner))
	{
		return;
	}
	UFieldTrenchAnchorComponent* Anchor = NewObject<UFieldTrenchAnchorComponent>(PortOwner);
	Anchor->InitAsPortAnchors(FieldDefenseTrenchLinkTestPrivate::HumanPlayer);
	Anchor->RegisterComponent();
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(M_Link.Along.Y, M_Link.Along.X)) + YawFromAlong;
	Anchor->AddPortAnchor({FVector2D(Location), Yaw}, Location.Z);
	M_Link.PortAnchor = Anchor;
}

void UFieldDefenseTestSubsystem::CheckShownLink(
	const UFieldTrenchPlacementComponent& Placement,
	const int32 TestIndex)
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	const FTestTrench& TestTrench = GetTestTrenches()[TestIndex];
	const FString Name = TestTrench.Name;
	const FFieldTrenchJoinTarget Start{Placement.MapTest_GetPlanAnchor(), Placement.MapTest_GetPlanSideJoin()};
	const FFieldTrenchJoinTarget& End = Placement.MapTest_GetPlanEndJoin();
	const TArray<FFieldTrenchPiecePlacement>& Plan = Placement.MapTest_GetPlannedPieces();
	if (TestTrench.bIsTooTight)
	{
		Check(Start.IsSet() && not End.IsSet() && not Plan.IsEmpty() && Plan.Last().Piece == EFieldTrenchPiece::End,
		      Name + TEXT("_ends_in_a_cap"), FString::Printf(TEXT("start=%d end=%d pieces=%d"), Start.IsSet() ? 1 : 0,
		                                                     End.IsSet() ? 1 : 0, Plan.Num()));
		return;
	}
	const auto GetJoinedActor = [](const FFieldTrenchJoinTarget& Join) -> const AActor*
	{
		return Join.Anchor.IsSet() ? Join.Anchor.Get()->GetOwner() : Join.Side.JoinedTrench.Get();
	};
	const auto GetWanted = [this](const int32 TrenchIndex) -> const AActor*
	{
		return M_Link.Trenches.IsValidIndex(TrenchIndex)
			? M_Link.Trenches[TrenchIndex].Get()
			: M_Link.PortAnchor.IsValid() ? M_Link.PortAnchor->GetOwner() : nullptr;
	};
	const bool bJoinsRight = Start.IsSet() && End.IsSet() && GetJoinedActor(Start) == GetWanted(TestTrench.StartTrench) &&
		GetJoinedActor(End) == GetWanted(TestTrench.EndTrench);
	Check(bJoinsRight, Name + TEXT("_is_joined_at_both_ends"),
	      FString::Printf(TEXT("start=%d end=%d pieces=%d"), Start.IsSet() ? 1 : 0, End.IsSet() ? 1 : 0, Plan.Num()));
	if (not bJoinsRight)
	{
		return;
	}
	Check(GetIsLinkClosed(Plan, Start.GetPort().GetValue(), End.GetPort().GetValue()), Name + TEXT("_plan_has_no_gap"));
	if (TestTrench.bIsShift)
	{
		constexpr int32 BendsOfAShift = 2;
		Check(CountSharpBends(Plan) == BendsOfAShift, Name + TEXT("_moves_sideways_with_two_sharp_bends"),
		      FString::Printf(TEXT("sharp=%d pieces=%d"), CountSharpBends(Plan), Plan.Num()));
	}
	Check(IsValid(Placement.MapTest_GetJunctionPreview()) == Start.Side.IsSet() &&
	      IsValid(Placement.MapTest_GetEndJunctionPreview()) == End.Side.IsSet(), Name + TEXT("_shows_its_junctions"));
	CheckHostLaysTheSameLink(Placement, Name);
}

void UFieldDefenseTestSubsystem::CheckHostLaysTheSameLink(
	const UFieldTrenchPlacementComponent& Placement,
	const FString& Name)
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	const TArray<FVector2D> Path = Placement.MapTest_GetLastPlanPath();
	const TArray<FFieldTrenchPiecePlacement> Plan = Placement.MapTest_GetPlannedPieces();
	ARTSFieldTrench* HostTrench = Path.IsEmpty() ? nullptr : GetWorld()->SpawnActor<ARTSFieldTrench>(
		ARTSFieldTrench::StaticClass(), GetOnTestGround(Path[0]), FRotator::ZeroRotator);
	if (not IsValid(HostTrench))
	{
		Check(false, Name + TEXT("_host_lays_the_same_link"), TEXT("no path or no trench"));
		return;
	}
	FRTSPlayerCommand Command;
	Command.IssuingPlayer = HumanPlayer;
	Command.ResourceCosts.Add(ERTSResourceType::Resource_Radixite, HostCostPerPiece);
	const bool bIsAccepted = FRTSPlacementValidator::TrenchPlan(*HostTrench, Path, Command, HostMaximumSlope);
	// A refused trench is destroyed by the validator.
	const TArray<FFieldTrenchPieceRuntime> HostPieces = IsValid(HostTrench)
		? HostTrench->GetPieces()
		: TArray<FFieldTrenchPieceRuntime>();
	int32 SamePieces = 0;
	for (int32 PieceIndex = 0; PieceIndex < HostPieces.Num() && PieceIndex < Plan.Num(); ++PieceIndex)
	{
		const FFieldTrenchPiecePlacement& HostPiece = HostPieces[PieceIndex].Placement;
		SamePieces += HostPiece.Piece == Plan[PieceIndex].Piece && FVector2D::Distance(
			FVector2D(HostPiece.Location), FVector2D(Plan[PieceIndex].Location)) <= HostPieceToleranceCm ? 1 : 0;
	}
	Check(bIsAccepted && SamePieces == Plan.Num() && HostPieces.Num() == Plan.Num(),
	      Name + TEXT("_host_lays_the_same_link"), FString::Printf(TEXT("accepted=%d same=%d host=%d planned=%d"),
	                                                               bIsAccepted ? 1 : 0, SamePieces, HostPieces.Num(), Plan.Num()));
	if (IsValid(HostTrench))
	{
		HostTrench->Destroy();
	}
}

void UFieldDefenseTestSubsystem::CheckConfirmedLink(const ARTSFieldTrench& Link, const FString& Name)
{
	const FFieldTrenchAnchorHandle& End = Link.GetEndAnchor();
	const UFieldTrenchAnchorComponent* Anchor = End.Get();
	const ARTSFieldTrench* JoinedTrench = IsValid(Anchor) ? Cast<ARTSFieldTrench>(Anchor->GetOwner()) : nullptr;
	const int32 CapCount = IsValid(JoinedTrench) ? CountCapsOnAnchor(*JoinedTrench, End) : INDEX_NONE;
	const bool bIsClosed = CapCount == 1 || (IsValid(Anchor) && not IsValid(JoinedTrench));
	// Confirmed only just now: nothing of the link is near its far end yet. A pit opens its wall only once it is joined.
	Check(Link.GetStartAnchor().IsSet() && IsValid(Anchor) && Anchor->GetAnchorOccupant(End.AnchorIndex) == &Link &&
	      not Anchor->GetIsAnchorJoined(End.AnchorIndex) && bIsClosed, Name + TEXT("_far_end_stays_closed_until_dug"),
	      FString::Printf(TEXT("start=%d end=%d caps=%d"), Link.GetStartAnchor().IsSet() ? 1 : 0, End.IsSet() ? 1 : 0,
	                      CapCount));
}

void UFieldDefenseTestSubsystem::TickLayingLinkedTrenches()
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (not IsValid(Trainer) || not M_HQ.IsValid() || not IsValid(Placement))
	{
		Check(false, TEXT("link_setup"), TEXT("the HQ, its trainer or the trench placement is missing"));
		Finish();
		return;
	}
	const int32 TestIndex = M_Link.Trenches.Num();
	if (not GetTestTrenches().IsValidIndex(TestIndex))
	{
		TickLettingLinksGo();
		return;
	}
	switch (M_PhaseStep)
	{
	case 0:
		StartLinkTestTrench(*Controller, *Trainer, *Placement, TestIndex);
		++M_PhaseStep;
		return;
	case 1:
		if (MoveTestCursorAlongPath(*Placement))
		{
			++M_PhaseStep;
		}
		return;
	case 2:
		ShowAndConfirmLinkTestTrench(*Controller, *Placement, TestIndex);
		return;
	default:
		WaitForLinkTestTrench(TestIndex);
	}
}

void UFieldDefenseTestSubsystem::StartLinkTestTrench(
	ACPPController& Controller,
	UTrainerComponent& Trainer,
	UFieldTrenchPlacementComponent& Placement,
	const int32 TestIndex)
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	if (TestIndex == 0)
	{
		M_Link.Along = FVector2D(M_HQ->GetActorForwardVector()).GetSafeNormal();
		M_Link.Side = FVector2D(-M_Link.Along.Y, M_Link.Along.X);
		M_Link.Origin = FVector2D(M_HQ->GetActorLocation()) + M_Link.Along * FirstTrenchFromHQ;
		CheckClosingSolver();
	}
	const FTestTrench& TestTrench = GetTestTrenches()[TestIndex];
	const TArray<FVector2D> Path = TestTrench.bIsShift ? GetShiftTestPath() : TestTrench.Path;
	if (Path.IsEmpty())
	{
		Check(false, FString(TestTrench.Name) + TEXT("_started"), TEXT("no trench to start from"));
		Finish();
		return;
	}
	if (TestTrench.bStartsOnTestPort || TestTrench.bEndsOnTestPort)
	{
		SpawnLinkTestPort(TestTrench.bStartsOnTestPort ? Path[0] : Path.Last(), TestTrench.TestPortYaw);
	}
	M_TrenchPath.Reset();
	for (const FVector2D& Point : Path)
	{
		M_TrenchPath.Add(GetLinkTestPoint(Point));
	}
	Check(StartTestTrenchAlongPath(Controller, Trainer, Placement), FString(TestTrench.Name) + TEXT("_started"));
}

void UFieldDefenseTestSubsystem::ShowAndConfirmLinkTestTrench(
	ACPPController& Controller,
	UFieldTrenchPlacementComponent& Placement,
	const int32 TestIndex)
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	const FTestTrench& TestTrench = GetTestTrenches()[TestIndex];
	const FString Name = TestTrench.Name;
	const FVector2D Middle = FVector2D(M_TrenchPath[0] + M_TrenchPath.Last()) * 0.5;
	if (TestTrench.bIsLink && M_SideJoin.CaptureStartSeconds < 0.f)
	{
		CheckShownLink(Placement, TestIndex);
	}
	if (TestTrench.bIsLink && not TakeSideJoinPicture(TEXT("TrenchLink_") + Name + TEXT("_1_Ghost"), Middle))
	{
		return;
	}
	if (TestTrench.bIsTooTight)
	{
		Controller.StopFieldTrenchPlacement();
		Placement.MapTest_SetCursorOverride(TOptional<FVector>());
		M_Link.Trenches.Add(nullptr);
		M_PhaseStep = 0;
		return;
	}
	ARTSFieldTrench* Confirmed = ConfirmTestTrench(Controller, Placement);
	Check(IsValid(Confirmed) && not IsValid(Placement.MapTest_GetJunctionPreview()) &&
	      not IsValid(Placement.MapTest_GetEndJunctionPreview()), Name + TEXT("_confirmed"));
	if (not IsValid(Confirmed))
	{
		Finish();
		return;
	}
	if (TestTrench.bIsDugSlowly)
	{
		Confirmed->SetDigSecondsPerMetre(SlowDigSecondsPerMetre);
	}
	if (TestTrench.bIsLink)
	{
		CheckConfirmedLink(*Confirmed, Name);
	}
	M_Link.LastTrench = Confirmed;
	if (TestTrench.EndTrench == UndugTrench && not TestTrench.bIsDugSlowly && M_Link.Trenches[UndugTrench].IsValid())
	{
		M_Link.Trenches[UndugTrench]->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
	}
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::WaitForLinkTestTrench(const int32 TestIndex)
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	const FTestTrench& TestTrench = GetTestTrenches()[TestIndex];
	const bool bWaitsForJoined = TestTrench.EndTrench == UndugTrench && not TestTrench.bIsDugSlowly;
	const bool bIsDug = TestTrench.bIsDugSlowly || (GetIsFullyDug(M_Link.LastTrench) &&
		(not bWaitsForJoined || GetIsFullyDug(M_Link.Trenches[UndugTrench])));
	if (not bIsDug)
	{
		return;
	}
	const FString Name = TestTrench.Name;
	const bool bUsesTestPort = TestTrench.bStartsOnTestPort || TestTrench.bEndsOnTestPort;
	if (TestTrench.bIsLink && not TestTrench.bIsDugSlowly)
	{
		const FFieldTrenchAnchorHandle& End = M_Link.LastTrench->GetEndAnchor();
		if (M_SideJoin.CaptureStartSeconds < 0.f)
		{
			Check(End.IsSet() && End.Get()->GetIsAnchorJoined(End.AnchorIndex), Name + TEXT("_far_end_is_joined_once_dug"));
		}
		// A test port has no trench of its own to meet; that link is checked once the port is gone.
		if (M_SideJoin.CaptureStartSeconds < 0.f && not bUsesTestPort)
		{
			TArray<TWeakObjectPtr<ARTSFieldTrench>> Laid = M_Link.Trenches;
			Laid.Add(M_Link.LastTrench);
			CheckTrenchesAreClosed(Laid, Name + TEXT("_leaves_no_gap"));
		}
		if (not TakeSideJoinPicture(TEXT("TrenchLink_") + Name + TEXT("_2_Dug"),
		                            FVector2D(M_TrenchPath[0] + M_TrenchPath.Last()) * 0.5))
		{
			return;
		}
	}
	if (bUsesTestPort && M_Link.PortAnchor.IsValid())
	{
		M_Link.PortAnchor->SetAnchorsAvailable(false);
	}
	M_Link.Trenches.Add(M_Link.LastTrench);
	M_PhaseStep = 0;
	if (bUsesTestPort)
	{
		CheckTrenchesAreClosed(M_Link.Trenches, Name + TEXT("_closes_its_end_once_the_pit_is_gone"));
	}
}

void UFieldDefenseTestSubsystem::CheckLinkSearchTime()
{
	// Every way along a trench that is tried on one move of the mouse, in a build without optimisation.
	constexpr double SlowestAllowedSeconds = 0.1;
	const ACPPController* Controller = GetController();
	const UFieldTrenchPlacementComponent* Placement = IsValid(Controller)
		? Controller->MapTest_GetFieldTrenchPlacement()
		: nullptr;
	const double SlowestSeconds = IsValid(Placement) ? Placement->MapTest_GetSlowestLinkSearchSeconds() : 0.0;
	Check(SlowestSeconds > 0.0 && SlowestSeconds < SlowestAllowedSeconds, TEXT("mouse_moves_stay_quick_near_a_join"),
	      FString::Printf(TEXT("slowest_ms=%.2f"), SlowestSeconds * 1000.0));
}

void UFieldDefenseTestSubsystem::TickLettingLinksGo()
{
	using namespace FieldDefenseTrenchLinkTestPrivate;
	switch (M_PhaseStep)
	{
	case 0:
		CheckLinkSearchTime();
		// Not a piece of it is dug.
		if (ARTSFieldTrench* GivenUp = M_Link.Trenches.Last().Get())
		{
			GivenUp->Destroy();
		}
		++M_PhaseStep;
		return;
	case 1:
		CheckTrenchesAreClosed(M_Link.Trenches, TEXT("link_given_up_leaves_both_trenches_closed"));
		if (ARTSFieldTrench* Link = M_Link.Trenches[SideToSideLink].Get())
		{
			// A sold end lets go of the trench there, and only there.
			const FFieldTrenchAnchorHandle EndAnchor = Link->GetEndAnchor();
			const int32 LastPiece = Link->GetPieces().IndexOfByPredicate([&EndAnchor](const FFieldTrenchPieceRuntime& Piece)
			{
				const FFieldTrenchOpenPort& Port = EndAnchor.Get()->GetAnchorPort(EndAnchor.AnchorIndex);
				const TOptional<FFieldTrenchOpenPort> First = FieldTrenchLayout::GetPlacedPort(Piece.Placement, 0);
				const TOptional<FFieldTrenchOpenPort> Second = FieldTrenchLayout::GetPlacedPort(Piece.Placement, 1);
				return (First.IsSet() && GetDoPortsMeet(First.GetValue(), Port)) ||
					(Second.IsSet() && GetDoPortsMeet(Second.GetValue(), Port));
			});
			Check(LastPiece != INDEX_NONE && Link->SellPiece(LastPiece) && not Link->GetEndAnchor().IsSet() &&
			      Link->GetStartAnchor().IsSet(), TEXT("sold_end_lets_go_of_its_trench"));
		}
		++M_PhaseStep;
		return;
	case 2:
		CheckTrenchesAreClosed(M_Link.Trenches, TEXT("sold_end_leaves_no_gap"));
		if (ARTSFieldTrench* First = M_Link.Trenches[0].Get())
		{
			First->Destroy();
		}
		++M_PhaseStep;
		return;
	default:
		CheckTrenchesAreClosed(M_Link.Trenches, TEXT("links_close_where_a_trench_is_gone"));
		Finish();
	}
}

#endif

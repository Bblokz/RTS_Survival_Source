// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateTrenchJunction: slanted, compact and bend junctions, see LayingTrenchJunctions.

#include "FieldDefenseTestSubsystem.h"

#include "Algo/Reverse.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/BankCut/FieldTrenchBankCut.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace FieldDefenseTrenchJunctionTestPrivate
{
	constexpr float FirstTrenchFromHQ = 1500.f;
	constexpr float FastDigSecondsPerMetre = 0.05f;
	constexpr int32 HumanPlayer = 1;
	// The mouse is this far beside the middle of the trench when it clicks.
	constexpr float ClickBesideCm = 100.f;
	constexpr int32 LongTrench = 0;
	constexpr int32 ShortTrench = 1;
	constexpr int32 BaseTrenchCount = 2;

	/** A trench that is drawn onto one of the base trenches. */
	struct FTestBranch
	{
		const TCHAR* Name = TEXT("");
		int32 BaseTrench = LongTrench;
		// The piece of the base trench it starts at.
		int32 BasePiece = 0;
		// Its way out: along the piece and square to it, towards the larger yaw.
		TArray<FVector2D> Way;
		EFieldTrenchPiece Junction = EFieldTrenchPiece::Tee;
		// Drawn from its far end onto the trench, instead of away from it.
		bool bIsDrawnOnto = false;
	};

	using P = EFieldTrenchPiece;

	const TArray<P>& GetBasePieces(const int32 BaseTrench)
	{
		// The bends turn to the smaller yaw. The short trench has room for the compact Tee only.
		static const TArray<P> LongPieces = {
			P::Straight_500_A, P::Straight_500_A, P::Straight_250_A, P::Straight_125, P::Bend_30, P::Straight_125, P::Straight_500_A,
			P::Straight_250_B, P::Bend_15, P::Straight_250_A, P::Straight_500_A
		};
		static const TArray<P> ShortPieces = {P::Straight_250_A};
		return BaseTrench == LongTrench ? LongPieces : ShortPieces;
	}

	const TArray<FTestBranch>& GetTestBranches()
	{
		static const TArray<FTestBranch> TestBranches = {
			{TEXT("y_forward"), LongTrench, 1, {{600.f, -600.f}}, P::Y_45},
			// The slant of the owner's screenshot.
			{TEXT("y_back_drawn_onto"), LongTrench, 0, {{-600.f, -857.f}}, P::Y_45_Back, true},
			{TEXT("bend_30"), LongTrench, 4, {{0.f, 1100.f}}, P::Tee_Bend_30},
			{TEXT("bend_15"), LongTrench, 8, {{0.f, 1100.f}}, P::Tee_Bend_15},
			{TEXT("compact"), ShortTrench, 0, {{0.f, 900.f}}, P::Tee_Compact},
			{TEXT("compact_crossing"), ShortTrench, 0, {{0.f, -900.f}}, P::Cross_Compact},
			// Beside the first, turning back along the trench: its bank has to stay out of what it turns to.
			{TEXT("y_turning"), LongTrench, 6, {{500.f, -500.f}, {1500.f, -500.f}}, P::Y_45}
		};
		return TestBranches;
	}

	TArray<FFieldTrenchPiecePlacement> LayPieces(const TArray<P>& PieceTypes, const FFieldTrenchOpenPort& Start)
	{
		TArray<FFieldTrenchPiecePlacement> Pieces;
		FFieldTrenchOpenPort OpenPort{Start.Location, Start.Yaw + 180.f};
		FFieldTrenchOpenPort Unused;
		FieldTrenchLayout::PlacePieceOnPort(P::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), Unused);
		OpenPort = Start;
		for (const P PieceType : PieceTypes)
		{
			FieldTrenchLayout::PlacePieceOnPort(PieceType, 0, OpenPort, Pieces.AddDefaulted_GetRef(), OpenPort);
		}
		FieldTrenchLayout::PlacePieceOnPort(P::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), Unused);
		return Pieces;
	}

	bool GetIsFullyDug(const TWeakObjectPtr<ARTSFieldTrench>& Trench)
	{
		return Trench.IsValid() && Trench->GetPieceCount() > 0 && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	}

	// Middle of a piece between its first two ports, and the way through it there.
	void GetMiddleOfPiece(const FFieldTrenchPiecePlacement& Piece, FVector2D& OutMiddle, FVector2D& OutAlong)
	{
		const FFieldTrenchOpenPort First = FieldTrenchLayout::GetPlacedPort(Piece, 0).GetValue();
		const FFieldTrenchOpenPort Second = FieldTrenchLayout::GetPlacedPort(Piece, 1).GetValue();
		OutMiddle = (First.Location + Second.Location) * 0.5;
		OutAlong = (Second.Location - First.Location).GetSafeNormal();
	}

	TArray<FFieldTrenchSideJoinPiece> MakeSolverPieces(const TArray<FFieldTrenchPiecePlacement>& Placements,
	                                                   const bool bIsGuestCopy)
	{
		TArray<FFieldTrenchSideJoinPiece> Pieces;
		for (FFieldTrenchPiecePlacement Placement : Placements)
		{
			if (bIsGuestCopy)
			{
				Placement.Location.X = FMath::RoundToDouble(Placement.Location.X);
				Placement.Location.Y = FMath::RoundToDouble(Placement.Location.Y);
			}
			constexpr bool bIsReplaceable = true;
			constexpr bool bIsBuilt = true;
			Pieces.Add({Placement, bIsReplaceable, bIsBuilt});
		}
		return Pieces;
	}

	// Ports that do not lie on exactly one other port that faces them.
	int32 CountLoosePorts(const TArray<FFieldTrenchSideJoinPiece>& Pieces)
	{
		constexpr float PortToleranceCm = 4.f;
		TArray<FVector2D> Ports;
		for (const FFieldTrenchSideJoinPiece& Piece : Pieces)
		{
			const int32 PortCount = FieldTrenchLayout::GetPieceDefinition(Piece.Placement.Piece).Ports.Num();
			for (int32 PortIndex = 0; PortIndex < PortCount; ++PortIndex)
			{
				Ports.Add(FieldTrenchLayout::GetPlacedPort(Piece.Placement, PortIndex)->Location);
			}
		}
		return Ports.FilterByPredicate([&Ports](const FVector2D& Port)
		{
			return Ports.FilterByPredicate([&Port](const FVector2D& Other)
			{
				return FVector2D::Distance(Port, Other) <= PortToleranceCm;
			}).Num() != 2;
		}).Num();
	}

	bool GetIsClosedWithPlan(const FFieldTrenchSideJoinPlan& Plan, TArray<FFieldTrenchSideJoinPiece> Pieces)
	{
		FieldTrenchSideJoin::ApplyPlan(Plan, Pieces);
		// Only the new branch is open.
		return CountLoosePorts(Pieces) == 1;
	}

	// The straights beside the junction may be cut up another way: the guest's copy is up to half a centimetre off.
	bool GetIsSameJunction(const FFieldTrenchSideJoinPlan& First, const FFieldTrenchSideJoinPlan& Second)
	{
		constexpr float SamePlaceCm = 2.f;
		constexpr float SameWayDegrees = 1.f;
		return First.GetJunction()->Piece == Second.GetJunction()->Piece &&
			FVector2D::Distance(First.BranchPort.Location, Second.BranchPort.Location) <= SamePlaceCm &&
			FMath::Abs(FRotator::NormalizeAxis(First.BranchPort.Yaw - Second.BranchPort.Yaw)) <= SameWayDegrees;
	}

	FString DescribePlan(const FFieldTrenchSideJoinPlan& Plan)
	{
		return FString::Printf(TEXT("%s branch=%s yaw=%.1f removed=%d new=%d"),
		                       *UEnum::GetValueAsString(Plan.GetJunction()->Piece), *Plan.BranchPort.Location.ToString(),
		                       Plan.BranchPort.Yaw, Plan.RemovedPieceIndices.Num(), Plan.NewPieces.Num());
	}
}

void UFieldDefenseTestSubsystem::CheckJunctionSolver()
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	constexpr int32 CaseCount = 1500;
	constexpr int32 RandomSeed = 7;
	constexpr float TrenchLengthCm = 3600.f;
	constexpr float BesideCm = 150.f;
	constexpr float SnapRadius = 300.f;
	constexpr float HeadingCm = 600.f;
	// Askew, so the guest's whole centimetres are off in both directions.
	constexpr float TrenchYaw = 37.f;
	const FVector2D TrenchStart(1234.4, -567.7);
	const TArray<FFieldTrenchPiecePlacement> Placements = LayPieces(GetBasePieces(LongTrench), {TrenchStart, TrenchYaw});
	const TArray<FFieldTrenchSideJoinPiece> HostPieces = MakeSolverPieces(Placements, false);
	const TArray<FFieldTrenchSideJoinPiece> GuestPieces = MakeSolverPieces(Placements, true);
	FRandomStream Random(RandomSeed);
	TMap<EFieldTrenchPiece, int32> Kinds;
	int32 DifferentAtHost = 0;
	int32 WithGap = 0;
	FString Differences;
	for (int32 CaseIndex = 0; CaseIndex < CaseCount; ++CaseIndex)
	{
		const FVector2D FromStart(Random.FRandRange(0.f, TrenchLengthCm), Random.FRandRange(-TrenchLengthCm * 0.3f, BesideCm));
		const FVector2D Location = TrenchStart + FromStart.GetRotated(TrenchYaw);
		const float Heading = Random.FRandRange(-PI, PI);
		const FVector2D Towards = Location + FVector2D(FMath::Cos(Heading), FMath::Sin(Heading)) * HeadingCm;
		const TOptional<FFieldTrenchSideJoinPlan> Shown = FieldTrenchSideJoin::PlanNear(
			GuestPieces, Location, Towards, SnapRadius);
		if (not Shown.IsSet())
		{
			continue;
		}
		++Kinds.FindOrAdd(Shown->GetJunction()->Piece);
		const TOptional<FFieldTrenchSideJoinPlan> Host = FieldTrenchSideJoin::PlanAtBranchPort(
			HostPieces, Shown->BranchPort.Location);
		WithGap += GetIsClosedWithPlan(Shown.GetValue(), GuestPieces) ? 0 : 1;
		if (Host.IsSet() && GetIsSameJunction(Host.GetValue(), Shown.GetValue()))
		{
			WithGap += GetIsClosedWithPlan(Host.GetValue(), HostPieces) ? 0 : 1;
			continue;
		}
		++DifferentAtHost;
		Differences += FString::Printf(TEXT(" [guest %s | host %s]"), *DescribePlan(Shown.GetValue()),
		                               Host.IsSet() ? *DescribePlan(Host.GetValue()) : TEXT("none"));
	}
	FString Seen;
	for (const TPair<EFieldTrenchPiece, int32>& Kind : Kinds)
	{
		Seen += FString::Printf(TEXT(" %s=%d"), *UEnum::GetValueAsString(Kind.Key), Kind.Value);
	}
	constexpr int32 KindsOfALongTrench = 6;
	Check(Kinds.Num() == KindsOfALongTrench, TEXT("every_kind_of_junction_is_offered"), Seen);
	Check(DifferentAtHost == 0, TEXT("host_finds_the_junction_a_guest_is_shown"),
	      FString::Printf(TEXT("different=%d%s"), DifferentAtHost, *Differences));
	Check(WithGap == 0, TEXT("junctions_leave_no_gap"), FString::Printf(TEXT("with_gap=%d"), WithGap));
	CheckBankCutSolver();
}

void UFieldDefenseTestSubsystem::CheckBankCutSolver()
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	const auto CountCutPieces = [](const TArray<FFieldTrenchPiecePlacement>& Pieces)
	{
		int32 CutPieces = 0;
		for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
		{
			TArray<FFieldTrenchPiecePlacement> Others = Pieces;
			Others.RemoveAt(PieceIndex);
			CutPieces += FieldTrenchBankCut::FindChannelsInBank(Pieces[PieceIndex], Others).IsEmpty() ? 0 : 1;
		}
		return CutPieces;
	};
	Check(CountCutPieces(LayPieces(GetBasePieces(LongTrench), FFieldTrenchOpenPort())) == 0,
	      TEXT("bank_of_a_plain_trench_is_whole"));
	// The branch runs on straight, and the trench turns towards it right behind the junction.
	TArray<FFieldTrenchPiecePlacement> Corner;
	FFieldTrenchOpenPort OpenPort;
	FieldTrenchLayout::PlacePieceOnPort(P::Tee_Compact, 0, OpenPort, Corner.AddDefaulted_GetRef(), OpenPort);
	const FFieldTrenchOpenPort Branch = FieldTrenchLayout::GetPlacedPort(Corner[0], 2).GetValue();
	FFieldTrenchOpenPort Unused;
	FieldTrenchLayout::PlacePieceOnPort(P::Straight_500_A, 0, Branch, Corner.AddDefaulted_GetRef(), Unused);
	FieldTrenchLayout::PlacePieceOnPort(P::Corner_90, 0, OpenPort, Corner.AddDefaulted_GetRef(), OpenPort);
	FieldTrenchLayout::PlacePieceOnPort(P::Straight_500_A, 0, OpenPort, Corner.AddDefaulted_GetRef(), Unused);
	Check(CountCutPieces(Corner) >= 2, TEXT("bank_is_cut_where_two_trenches_run_side_by_side"));
}

void UFieldDefenseTestSubsystem::DigJunctionBaseTrenches()
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	constexpr float ShortTrenchAlongCm = 200.f;
	constexpr float ShortTrenchBesideCm = 3000.f;
	M_Link.Along = FVector2D(M_HQ->GetActorForwardVector()).GetSafeNormal();
	M_Link.Side = FVector2D(-M_Link.Along.Y, M_Link.Along.X);
	M_Link.Origin = FVector2D(M_HQ->GetActorLocation()) + M_Link.Along * FirstTrenchFromHQ;
	// The checks shared with the side join test look along these.
	M_SideJoin.Along = M_Link.Along;
	M_SideJoin.Side = M_Link.Side;
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(M_Link.Along.Y, M_Link.Along.X));
	for (int32 BaseTrench = 0; BaseTrench < BaseTrenchCount; ++BaseTrench)
	{
		const FVector Start = GetLinkTestPoint(BaseTrench == LongTrench
			? FVector2D::ZeroVector
			: FVector2D(ShortTrenchAlongCm, ShortTrenchBesideCm));
		TArray<FFieldTrenchPiecePlacement> Pieces = LayPieces(GetBasePieces(BaseTrench), {FVector2D(Start), Yaw});
		for (FFieldTrenchPiecePlacement& Piece : Pieces)
		{
			Piece.Location.Z = Start.Z;
		}
		ARTSFieldTrench* Trench = GetWorld()->SpawnActor<ARTSFieldTrench>(
			ARTSFieldTrench::StaticClass(), Start, FRotator::ZeroRotator);
		if (IsValid(Trench))
		{
			Trench->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
			Trench->StartConstruction(Pieces, HumanPlayer, TMap<ERTSResourceType, int32>());
		}
		M_Link.Trenches.Add(Trench);
	}
}

void UFieldDefenseTestSubsystem::StartJunctionTestBranch(
	ACPPController& Controller,
	UTrainerComponent& Trainer,
	UFieldTrenchPlacementComponent& Placement,
	const int32 BranchIndex)
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	const FTestBranch& TestBranch = GetTestBranches()[BranchIndex];
	if (BranchIndex == 0)
	{
		// Where the pieces were laid: junctions take their place later.
		for (int32 BaseTrench = 0; BaseTrench < BaseTrenchCount; ++BaseTrench)
		{
			TArray<FFieldTrenchPiecePlacement>& Laid = M_JunctionBasePieces.AddDefaulted_GetRef();
			for (const FFieldTrenchPieceRuntime& Piece : M_Link.Trenches[BaseTrench]->GetPieces())
			{
				Laid.Add(Piece.Placement);
			}
		}
	}
	// From here on the origin is where the junction comes, for the pictures.
	FVector2D Middle;
	FVector2D Along;
	constexpr int32 CapsBeforeFirstPiece = 1;
	GetMiddleOfPiece(M_JunctionBasePieces[TestBranch.BaseTrench][TestBranch.BasePiece + CapsBeforeFirstPiece], Middle, Along);
	const FVector2D Side(-Along.Y, Along.X);
	M_TrenchPath = {GetOnTestGround(Middle + Side * ClickBesideCm * FMath::Sign(TestBranch.Way[0].Y))};
	for (const FVector2D& Point : TestBranch.Way)
	{
		M_TrenchPath.Add(GetOnTestGround(Middle + Along * Point.X + Side * Point.Y));
	}
	M_Link.Origin = FVector2D(M_TrenchPath[0]);
	if (TestBranch.bIsDrawnOnto)
	{
		Algo::Reverse(M_TrenchPath);
	}
	Check(StartTestTrenchAlongPath(Controller, Trainer, Placement), FString(TestBranch.Name) + TEXT("_started"));
}

void UFieldDefenseTestSubsystem::ShowAndConfirmJunctionTestBranch(
	ACPPController& Controller,
	UFieldTrenchPlacementComponent& Placement,
	const int32 BranchIndex)
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	const FTestBranch& TestBranch = GetTestBranches()[BranchIndex];
	const FString Name = TestBranch.Name;
	if (M_SideJoin.CaptureStartSeconds < 0.f)
	{
		CheckShownSideJoin(Placement, M_Link.Trenches[TestBranch.BaseTrench].Get(), TestBranch.Junction, Name + TEXT("_shown"));
	}
	if (not TakeSideJoinPicture(TEXT("TrenchJunction_") + Name + TEXT("_1_Ghost"), M_Link.Origin))
	{
		return;
	}
	ARTSFieldTrench* Confirmed = ConfirmTestTrench(Controller, Placement);
	Check(IsValid(Confirmed), Name + TEXT("_confirmed"));
	if (not IsValid(Confirmed))
	{
		Finish();
		return;
	}
	M_Link.LastTrench = Confirmed;
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::WaitForJunctionTestBranch(const int32 BranchIndex)
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	const FTestBranch& TestBranch = GetTestBranches()[BranchIndex];
	const FString Name = TestBranch.Name;
	const ARTSFieldTrench* BaseTrench = M_Link.Trenches[TestBranch.BaseTrench].Get();
	if (not GetIsFullyDug(M_Link.LastTrench) || not IsValid(BaseTrench))
	{
		return;
	}
	if (not TakeSideJoinPicture(TEXT("TrenchJunction_") + Name + TEXT("_2_Dug"), M_Link.Origin))
	{
		return;
	}
	M_Link.Trenches.Add(M_Link.LastTrench);
	CheckTrenchesAreClosed(M_Link.Trenches, Name + TEXT("_leaves_no_gap"));
	CheckJunctionIsUsable(*BaseTrench, TestBranch.Junction, Name + TEXT("_gives_cover_and_lets_vehicles_over"));
	M_PhaseStep = 0;
}

void UFieldDefenseTestSubsystem::CheckCutBanksAreShown()
{
	int32 CutPieces = 0;
	int32 PiecesWithoutCutMaterial = 0;
	for (const TWeakObjectPtr<ARTSFieldTrench>& Trench : M_Link.Trenches)
	{
		if (not Trench.IsValid())
		{
			continue;
		}
		for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
		{
			if (Piece.ChannelsInBank.IsEmpty())
			{
				continue;
			}
			++CutPieces;
			const int32 BankSlot = FieldTrenchBankCut::GetBankSlot(*Piece.Component);
			const UStaticMesh* PieceMesh = Piece.Component->GetStaticMesh();
			const bool bIsShown = BankSlot != INDEX_NONE && IsValid(PieceMesh) &&
				IsValid(Piece.Component->GetMaterial(BankSlot)) &&
				Piece.Component->GetMaterial(BankSlot) != PieceMesh->GetMaterial(BankSlot);
			PiecesWithoutCutMaterial += bIsShown ? 0 : 1;
		}
	}
	Check(CutPieces > 0 && PiecesWithoutCutMaterial == 0, TEXT("cut_banks_are_shown"),
	      FString::Printf(TEXT("cut=%d without_material=%d"), CutPieces, PiecesWithoutCutMaterial));
}

void UFieldDefenseTestSubsystem::TickLettingJunctionsGo()
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	// The trenches in the order they were made: the base trenches, then the branches.
	constexpr int32 YForwardTrench = BaseTrenchCount;
	const TWeakObjectPtr<ARTSFieldTrench>& LongBase = M_Link.Trenches[LongTrench];
	switch (M_PhaseStep)
	{
	case 0:
		CheckCutBanksAreShown();
		if (ARTSFieldTrench* YForward = M_Link.Trenches[YForwardTrench].Get())
		{
			YForward->Destroy();
		}
		++M_PhaseStep;
		return;
	case 1:
		CheckTrenchesAreClosed(M_Link.Trenches, TEXT("destroyed_branch_leaves_a_capped_y"));
		SellJunctionOfTestTrench(*LongBase, EFieldTrenchPiece::Tee_Bend_30);
		++M_PhaseStep;
		return;
	case 2:
		CheckTrenchesAreClosed(M_Link.Trenches, TEXT("sold_bend_junction_caps_every_arm"));
		SellJunctionOfTestTrench(*LongBase, EFieldTrenchPiece::Y_45_Back);
		++M_PhaseStep;
		return;
	default:
		CheckTrenchesAreClosed(M_Link.Trenches, TEXT("sold_y_caps_every_arm"));
		CheckCutBanksAreShown();
		Finish();
	}
}

void UFieldDefenseTestSubsystem::SellJunctionOfTestTrench(ARTSFieldTrench& Trench, const EFieldTrenchPiece Junction)
{
	const int32 JunctionIndex = Trench.GetPieces().IndexOfByPredicate([Junction](const FFieldTrenchPieceRuntime& Piece)
	{
		return Piece.Placement.Piece == Junction;
	});
	Check(JunctionIndex != INDEX_NONE && Trench.SellPiece(JunctionIndex),
	      UEnum::GetValueAsString(Junction) + TEXT("_can_be_sold"));
}

void UFieldDefenseTestSubsystem::TickLayingTrenchJunctions()
{
	using namespace FieldDefenseTrenchJunctionTestPrivate;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (not IsValid(Trainer) || not M_HQ.IsValid() || not IsValid(Placement))
	{
		Check(false, TEXT("junction_setup"), TEXT("the HQ, its trainer or the trench placement is missing"));
		Finish();
		return;
	}
	if (M_Link.Trenches.IsEmpty())
	{
		CheckJunctionSolver();
		DigJunctionBaseTrenches();
		return;
	}
	if (not GetIsFullyDug(M_Link.Trenches[LongTrench]) || not GetIsFullyDug(M_Link.Trenches[ShortTrench]))
	{
		return;
	}
	const int32 BranchIndex = M_Link.Trenches.Num() - BaseTrenchCount;
	if (not GetTestBranches().IsValidIndex(BranchIndex))
	{
		TickLettingJunctionsGo();
		return;
	}
	switch (M_PhaseStep)
	{
	case 0:
		StartJunctionTestBranch(*Controller, *Trainer, *Placement, BranchIndex);
		++M_PhaseStep;
		return;
	case 1:
		if (MoveTestCursorAlongPath(*Placement))
		{
			++M_PhaseStep;
		}
		return;
	case 2:
		ShowAndConfirmJunctionTestBranch(*Controller, *Placement, BranchIndex);
		return;
	default:
		WaitForJunctionTestBranch(BranchIndex);
	}
}

#endif

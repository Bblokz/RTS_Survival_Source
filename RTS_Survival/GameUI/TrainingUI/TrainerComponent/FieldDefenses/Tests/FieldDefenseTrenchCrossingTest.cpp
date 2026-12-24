// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateTrenchCrossing: drags straight through other trenches, see LayingCrossingTrenches.

#include "FieldDefenseTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace FieldDefenseTrenchCrossingTestPrivate
{
	constexpr float FirstTrenchFromHQ = 1500.f;
	constexpr float FastDigSecondsPerMetre = 0.05f;
	constexpr float SamePieceCm = 1.f;
	constexpr float HostMaximumSlope = 15.f;
	constexpr int32 HumanPlayer = 1;
	constexpr int32 HostCostPerPiece = 50;
	// The trenches that are crossed, in the order they are made.
	constexpr int32 NearTrench = 0;
	constexpr int32 FarTrench = 1;
	constexpr int32 StubTrench = 2;
	constexpr int32 BaseTrenchCount = 3;

	using P = EFieldTrenchPiece;

	/** One drag; its path is in centimetres along and beside the near trench. */
	struct FTestDrag
	{
		const TCHAR* Name = TEXT("");
		TArray<FVector2D> Path;
		TArray<int32> Crosses;
		bool bIsTakenBackFirst = false;
		bool bIsLaidByHost = false;
	};

	const TArray<FTestDrag>& GetTestDrags()
	{
		static const TArray<FTestDrag> TestDrags = {
			{TEXT("one"), {{700.f, -900.f}, {700.f, 800.f}}, {NearTrench}, true},
			{TEXT("two"), {{1400.f, -900.f}, {1400.f, 2500.f}}, {NearTrench, FarTrench}, false, true},
			{TEXT("slanted"), {{1850.f, -900.f}, {2250.f, 800.f}}, {NearTrench}},
			{TEXT("from_side"), {{2650.f, 100.f}, {2650.f, 2500.f}}, {FarTrench}},
			{TEXT("no_room"), {{562.f, 2900.f}, {562.f, 4100.f}}, {}},
			// Over the trench it starts at: that only opens its other side.
			{TEXT("other_side"), {{200.f, 100.f}, {200.f, -900.f}}, {}},
			// Too far from the far trench to join it, and too near to cross it.
			{TEXT("starts_beside"), {{500.f, 1150.f}, {500.f, 2300.f}}, {}}
		};
		return TestDrags;
	}

	bool GetIsFullyDug(const TWeakObjectPtr<ARTSFieldTrench>& Trench)
	{
		return Trench.IsValid() && Trench->GetPieceCount() > 0 && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	}

	bool GetIsCross(const P Piece)
	{
		return Piece == P::Cross || Piece == P::Cross_Compact;
	}

	TArray<FFieldTrenchPiecePlacement> LayStraights(const P Straight, const int32 Count, const FVector& Start, const float Yaw)
	{
		TArray<FFieldTrenchPiecePlacement> Pieces;
		FFieldTrenchOpenPort OpenPort{FVector2D(Start), Yaw + 180.f};
		FFieldTrenchOpenPort Unused;
		FieldTrenchLayout::PlacePieceOnPort(P::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), Unused);
		OpenPort.Yaw = Yaw;
		for (int32 PieceIndex = 0; PieceIndex < Count; ++PieceIndex)
		{
			FieldTrenchLayout::PlacePieceOnPort(Straight, 0, OpenPort, Pieces.AddDefaulted_GetRef(), OpenPort);
		}
		FieldTrenchLayout::PlacePieceOnPort(P::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), Unused);
		for (FFieldTrenchPiecePlacement& Piece : Pieces)
		{
			Piece.Location.Z = Start.Z;
		}
		return Pieces;
	}

	int32 CountSamePieces(const ARTSFieldTrench& Trench, const TArray<FFieldTrenchPiecePlacement>& Plan)
	{
		int32 SamePieces = 0;
		for (int32 PieceIndex = 0; PieceIndex < Trench.GetPieceCount() && PieceIndex < Plan.Num(); ++PieceIndex)
		{
			const FFieldTrenchPiecePlacement& Laid = Trench.GetPieces()[PieceIndex].Placement;
			SamePieces += Laid.Piece == Plan[PieceIndex].Piece && FVector2D::Distance(
				FVector2D(Laid.Location), FVector2D(Plan[PieceIndex].Location)) <= SamePieceCm ? 1 : 0;
		}
		return SamePieces;
	}
}

void UFieldDefenseTestSubsystem::DigCrossingBaseTrenches()
{
	using namespace FieldDefenseTrenchCrossingTestPrivate;
	struct FBaseTrench
	{
		FVector2D Start;
		P Straight;
		int32 Count;
	};
	const FBaseTrench BaseTrenches[BaseTrenchCount] = {
		{FVector2D::ZeroVector, P::Straight_500_A, 6},
		{FVector2D(0.0, 1500.0), P::Straight_500_A, 6},
		// Too short for any junction.
		{FVector2D(500.0, 3500.0), P::Straight_125, 1}
	};
	M_Link.Along = FVector2D(M_HQ->GetActorForwardVector()).GetSafeNormal();
	M_Link.Side = FVector2D(-M_Link.Along.Y, M_Link.Along.X);
	M_Link.Origin = FVector2D(M_HQ->GetActorLocation()) + M_Link.Along * FirstTrenchFromHQ;
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(M_Link.Along.Y, M_Link.Along.X));
	for (const FBaseTrench& BaseTrench : BaseTrenches)
	{
		const FVector Start = GetLinkTestPoint(BaseTrench.Start);
		ARTSFieldTrench* Trench = GetWorld()->SpawnActor<ARTSFieldTrench>(
			ARTSFieldTrench::StaticClass(), Start, FRotator::ZeroRotator);
		if (IsValid(Trench))
		{
			Trench->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
			Trench->StartConstruction(LayStraights(BaseTrench.Straight, BaseTrench.Count, Start, Yaw), HumanPlayer,
			                          TMap<ERTSResourceType, int32>());
		}
		M_Link.Trenches.Add(Trench);
	}
}

void UFieldDefenseTestSubsystem::StartCrossingTestDrag(
	ACPPController& Controller,
	UTrainerComponent& Trainer,
	UFieldTrenchPlacementComponent& Placement)
{
	const auto& TestDrag = FieldDefenseTrenchCrossingTestPrivate::GetTestDrags()[M_CrossingTestIndex];
	M_TrenchPath.Reset();
	for (const FVector2D& Point : TestDrag.Path)
	{
		M_TrenchPath.Add(GetLinkTestPoint(Point));
	}
	M_CrossingParts.Reset();
	Check(StartTestTrenchAlongPath(Controller, Trainer, Placement), FString(TestDrag.Name) + TEXT("_started"));
}

void UFieldDefenseTestSubsystem::CheckShownCrossings(const UFieldTrenchPlacementComponent& Placement, const FString& Name)
{
	using namespace FieldDefenseTrenchCrossingTestPrivate;
	const TArray<int32>& Crosses = GetTestDrags()[M_CrossingTestIndex].Crosses;
	const TArray<FFieldTrenchCrossingLeg>& Legs = Placement.MapTest_GetCrossingLegs();
	Check(Legs.Num() == Crosses.Num() && not Placement.MapTest_GetPlannedPieces().IsEmpty(), Name + TEXT("_crosses"),
	      FString::Printf(TEXT("crossed=%d wanted=%d pieces=%d"), Legs.Num(), Crosses.Num(),
	                      Placement.MapTest_GetPlannedPieces().Num()));
	M_ShownCrossings.Reset();
	if (Legs.IsEmpty() || Legs.Num() != Crosses.Num())
	{
		return;
	}
	int32 RightLegs = 0;
	for (int32 LegIndex = 0; LegIndex < Legs.Num(); ++LegIndex)
	{
		const FFieldTrenchCrossingLeg& Leg = Legs[LegIndex];
		// The next part starts on the far side of the same junction.
		const FFieldTrenchSideJoin& FarSide = LegIndex + 1 < Legs.Num()
			? Legs[LegIndex + 1].StartJoin.Side
			: Placement.MapTest_GetPlanSideJoin();
		const ARTSFieldTrench* Crossed = M_Link.Trenches[Crosses[LegIndex]].Get();
		const FFieldTrenchPiecePlacement* Junction = FarSide.Plan.GetJunction();
		const bool bIsRight = Leg.Preview.IsValid() && not Leg.Pieces.IsEmpty() && Leg.CrossedTrench.Get() == Crossed &&
			FarSide.JoinedTrench.Get() == Crossed && Junction != nullptr && GetIsCross(Junction->Piece);
		RightLegs += bIsRight ? 1 : 0;
		M_ShownCrossings.Emplace(Leg.CrossedTrench, Junction != nullptr ? Junction->Piece : P::None);
	}
	const ARTSFieldTrench* Ghost = Placement.MapTest_GetJunctionPreview();
	Check(RightLegs == Legs.Num() && IsValid(Ghost) && Ghost->GetPieceCount() == 1 &&
	      GetIsCross(Ghost->GetPieces()[0].Placement.Piece), Name + TEXT("_shows_a_cross"),
	      FString::Printf(TEXT("right=%d of %d"), RightLegs, Legs.Num()));
	const float LastLengthCm = FieldTrenchLayout::GetTotalLengthCm(Placement.MapTest_GetPlannedPieces());
	Check(LastLengthCm <= Placement.MapTest_GetLengthLeftCm(), Name + TEXT("_is_not_longer_than_one_drag"),
	      FString::Printf(TEXT("last_part=%.0f left=%.0f"), LastLengthCm, Placement.MapTest_GetLengthLeftCm()));
}

void UFieldDefenseTestSubsystem::TickCrossingTakenBack(UFieldTrenchPlacementComponent& Placement)
{
	const FString Name = FieldDefenseTrenchCrossingTestPrivate::GetTestDrags()[M_CrossingTestIndex].Name;
	// The placement follows the mouse on its own tick, so each move is looked at a tick later.
	constexpr int32 StepMovedBack = 3;
	constexpr int32 StepWasBack = 4;
	switch (M_PhaseStep)
	{
	case StepMovedBack:
		Placement.MapTest_SetCursorOverride(M_TrenchPath[0] * 0.6f + M_TrenchPath.Last() * 0.4f);
		++M_PhaseStep;
		return;
	case StepWasBack:
		if (Placement.MapTest_GetCrossingLegs().IsEmpty())
		{
			Check(not Placement.MapTest_GetPlannedPieces().IsEmpty() && IsValid(Placement.MapTest_GetPreviewTrench()),
			      Name + TEXT("_is_taken_back"));
			Placement.MapTest_SetCursorOverride(M_TrenchPath.Last());
			++M_PhaseStep;
		}
		return;
	default:
		if (Placement.MapTest_GetCrossingLegs().IsEmpty())
		{
			return;
		}
		CheckShownCrossings(Placement, Name + TEXT("_again"));
		++M_PhaseStep;
	}
}

void UFieldDefenseTestSubsystem::LayCrossingAsHost(
	ACPPController& Controller,
	UFieldTrenchPlacementComponent& Placement,
	const FString& Name)
{
	using namespace FieldDefenseTrenchCrossingTestPrivate;
	TArray<TPair<TArray<FVector2D>, TArray<FFieldTrenchPiecePlacement>>> Parts;
	for (const FFieldTrenchCrossingLeg& Leg : Placement.MapTest_GetCrossingLegs())
	{
		Parts.Emplace(Leg.PlanPath, Leg.Pieces);
	}
	Parts.Emplace(Placement.MapTest_GetLastPlanPath(), Placement.MapTest_GetPlannedPieces());
	Controller.StopFieldTrenchPlacement();
	Placement.MapTest_SetCursorOverride(TOptional<FVector>());
	int32 SameParts = 0;
	FString Differences;
	for (const TPair<TArray<FVector2D>, TArray<FFieldTrenchPiecePlacement>>& Part : Parts)
	{
		ARTSFieldTrench* Trench = GetWorld()->SpawnActor<ARTSFieldTrench>(
			ARTSFieldTrench::StaticClass(), GetOnTestGround(Part.Key[0]), FRotator::ZeroRotator);
		FRTSPlayerCommand Command;
		Command.IssuingPlayer = HumanPlayer;
		Command.ResourceCosts.Add(ERTSResourceType::Resource_Radixite, HostCostPerPiece);
		// A refused trench is destroyed by the validator.
		if (not IsValid(Trench) || not FRTSPlacementValidator::TrenchPlan(*Trench, Part.Key, Command, HostMaximumSlope))
		{
			Differences += TEXT(" refused");
			continue;
		}
		const int32 SamePieces = CountSamePieces(*Trench, Part.Value);
		const bool bIsSame = SamePieces == Part.Value.Num() && Trench->GetPieceCount() == Part.Value.Num();
		SameParts += bIsSame ? 1 : 0;
		Differences += FString::Printf(TEXT(" %d/%d/%d"), SamePieces, Trench->GetPieceCount(), Part.Value.Num());
		Trench->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
		Trench->StartConstruction({}, HumanPlayer, TMap<ERTSResourceType, int32>());
		M_CrossingParts.Add(Trench);
	}
	Check(SameParts == Parts.Num(), Name + TEXT("_host_lays_the_same_parts"),
	      TEXT("same/host/planned pieces:") + Differences);
}

void UFieldDefenseTestSubsystem::FinishCrossingTestDrag(
	ACPPController& Controller,
	UFieldTrenchPlacementComponent& Placement)
{
	using namespace FieldDefenseTrenchCrossingTestPrivate;
	const FTestDrag& TestDrag = GetTestDrags()[M_CrossingTestIndex];
	const FString Name = TestDrag.Name;
	const FVector2D Middle = FVector2D(M_TrenchPath[0] + M_TrenchPath.Last()) * 0.5;
	if (not TakeSideJoinPicture(TEXT("TrenchCrossing_") + Name + TEXT("_1_Ghost"), Middle))
	{
		return;
	}
	if (TestDrag.Crosses.IsEmpty())
	{
		// Not built: one would lie over the trench it cannot cross.
		Controller.StopFieldTrenchPlacement();
		Placement.MapTest_SetCursorOverride(TOptional<FVector>());
		++M_CrossingTestIndex;
		M_PhaseStep = 0;
		return;
	}
	if (TestDrag.bIsLaidByHost)
	{
		LayCrossingAsHost(Controller, Placement, Name);
		++M_PhaseStep;
		return;
	}
	ARTSFieldTrench* Confirmed = ConfirmTestTrench(Controller, Placement);
	M_CrossingParts = Placement.MapTest_GetLastConfirmedLegs();
	for (const TWeakObjectPtr<ARTSFieldTrench>& Leg : M_CrossingParts)
	{
		if (Leg.IsValid())
		{
			Leg->SetDigSecondsPerMetre(FastDigSecondsPerMetre);
		}
	}
	const int32 LegCount = M_CrossingParts.Num();
	M_CrossingParts.Add(Confirmed);
	const bool bIsConfirmed = IsValid(Confirmed) && LegCount == TestDrag.Crosses.Num() &&
		Placement.MapTest_GetCrossingLegs().IsEmpty() && not IsValid(Placement.MapTest_GetJunctionPreview());
	Check(bIsConfirmed, Name + TEXT("_confirmed_by_one_click"), FString::Printf(TEXT("legs=%d"), LegCount));
	if (not bIsConfirmed)
	{
		Finish();
		return;
	}
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::WaitForCrossingTestTrenches()
{
	using namespace FieldDefenseTrenchCrossingTestPrivate;
	const bool bAreDug = not M_CrossingParts.ContainsByPredicate([](const TWeakObjectPtr<ARTSFieldTrench>& Part)
	{
		return not GetIsFullyDug(Part);
	});
	if (not bAreDug)
	{
		return;
	}
	const FString Name = GetTestDrags()[M_CrossingTestIndex].Name;
	if (not TakeSideJoinPicture(TEXT("TrenchCrossing_") + Name + TEXT("_2_Dug"),
	                            FVector2D(M_TrenchPath[0] + M_TrenchPath.Last()) * 0.5))
	{
		return;
	}
	M_Link.Trenches.Append(M_CrossingParts);
	CheckTrenchesAreClosed(M_Link.Trenches, Name + TEXT("_leaves_no_gap"));
	for (const TPair<TWeakObjectPtr<ARTSFieldTrench>, EFieldTrenchPiece>& Crossing : M_ShownCrossings)
	{
		if (Crossing.Key.IsValid())
		{
			CheckJunctionIsUsable(*Crossing.Key, Crossing.Value, Name + TEXT("_gives_cover_and_lets_vehicles_over"));
		}
	}
	++M_CrossingTestIndex;
	M_PhaseStep = 0;
}

void UFieldDefenseTestSubsystem::TickLettingCrossingsGo()
{
	using namespace FieldDefenseTrenchCrossingTestPrivate;
	ARTSFieldTrench* Crossed = M_Link.Trenches[NearTrench].Get();
	if (M_PhaseStep == 0 && IsValid(Crossed))
	{
		const FFieldTrenchPieceRuntime* Cross = Crossed->GetPieces().FindByPredicate([](const FFieldTrenchPieceRuntime& Piece)
		{
			return GetIsCross(Piece.Placement.Piece);
		});
		if (Cross != nullptr)
		{
			SellJunctionOfTestTrench(*Crossed, Cross->Placement.Piece);
		}
		if (ARTSFieldTrench* LastPart = M_Link.Trenches.Last().Get())
		{
			LastPart->Destroy();
		}
		++M_PhaseStep;
		return;
	}
	CheckTrenchesAreClosed(M_Link.Trenches, TEXT("sold_cross_and_removed_part_leave_no_gap"));
	Finish();
}

void UFieldDefenseTestSubsystem::TickLayingCrossingTrenches()
{
	using namespace FieldDefenseTrenchCrossingTestPrivate;
	constexpr double SlowestAllowedSeconds = 0.1;
	constexpr int32 StepTakenBackDone = 6;
	ACPPController* Controller = GetController();
	UTrainerComponent* Trainer = M_Trainer.Get();
	UFieldTrenchPlacementComponent* Placement = IsValid(Controller) ? Controller->MapTest_GetFieldTrenchPlacement() : nullptr;
	if (not IsValid(Trainer) || not M_HQ.IsValid() || not IsValid(Placement))
	{
		Check(false, TEXT("crossing_setup"), TEXT("the HQ, its trainer or the trench placement is missing"));
		Finish();
		return;
	}
	if (M_Link.Trenches.IsEmpty())
	{
		DigCrossingBaseTrenches();
		return;
	}
	if (not GetIsFullyDug(M_Link.Trenches[NearTrench]) || not GetIsFullyDug(M_Link.Trenches[FarTrench]) ||
		not GetIsFullyDug(M_Link.Trenches[StubTrench]))
	{
		return;
	}
	if (not GetTestDrags().IsValidIndex(M_CrossingTestIndex))
	{
		if (M_PhaseStep == 0)
		{
			const double SlowestSeconds = Placement->MapTest_GetSlowestCrossingSeconds();
			Check(SlowestSeconds > 0.0 && SlowestSeconds < SlowestAllowedSeconds, TEXT("crossing_is_found_quickly"),
			      FString::Printf(TEXT("slowest_ms=%.2f"), SlowestSeconds * 1000.0));
		}
		TickLettingCrossingsGo();
		return;
	}
	const FTestDrag& TestDrag = GetTestDrags()[M_CrossingTestIndex];
	switch (M_PhaseStep)
	{
	case 0:
		StartCrossingTestDrag(*Controller, *Trainer, *Placement);
		++M_PhaseStep;
		return;
	case 1:
		if (MoveTestCursorAlongPath(*Placement))
		{
			++M_PhaseStep;
		}
		return;
	case 2:
		CheckShownCrossings(*Placement, TestDrag.Name);
		M_PhaseStep = TestDrag.bIsTakenBackFirst ? M_PhaseStep + 1 : StepTakenBackDone;
		return;
	case 3:
	case 4:
	case 5:
		TickCrossingTakenBack(*Placement);
		return;
	case StepTakenBackDone:
		FinishCrossingTestDrag(*Controller, *Placement);
		return;
	default:
		WaitForCrossingTestTrenches();
	}
}

#endif

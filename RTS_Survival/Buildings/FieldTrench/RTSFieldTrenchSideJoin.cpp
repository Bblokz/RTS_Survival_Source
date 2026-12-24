// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSFieldTrench that lets another trench join its side: a junction takes the place of some straights.

#include "RTSFieldTrench.h"

#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"

namespace RTSFieldTrenchSideJoinPrivate
{
	// A piece starts at an anchor when one of its ports lies this near to the anchor's port.
	constexpr float PieceOnAnchorToleranceCm = 5.0f;
	// Longer than any piece, also a stretched one.
	constexpr float LongestPieceCm = 750.0f;

	bool GetHasPortAt(const FFieldTrenchPiecePlacement& Placement, const FVector2D& Location)
	{
		const int32 PortCount = FieldTrenchLayout::GetPieceDefinition(Placement.Piece).Ports.Num();
		for (int32 PortIndex = 0; PortIndex < PortCount; ++PortIndex)
		{
			const TOptional<FFieldTrenchOpenPort> Port = FieldTrenchLayout::GetPlacedPort(Placement, PortIndex);
			if (Port.IsSet() && FVector2D::Distance(Port->Location, Location) <= PieceOnAnchorToleranceCm)
			{
				return true;
			}
		}
		return false;
	}
}

TArray<FFieldTrenchSideJoinPiece> ARTSFieldTrench::GetSideJoinPieces(
	const TConstArrayView<FFieldTrenchSideJoin> EarlierJoins) const
{
	TArray<FFieldTrenchSideJoinPiece> SideJoinPieces;
	SideJoinPieces.Reserve(M_Pieces.Num());
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		FFieldTrenchSideJoinPiece& SideJoinPiece = SideJoinPieces.AddDefaulted_GetRef();
		SideJoinPiece.Placement = Piece.Placement;
		SideJoinPiece.bIsBuilt = Piece.State == EFieldTrenchPieceState::Built;
		SideJoinPiece.bIsReplaceable = Piece.State != EFieldTrenchPieceState::Digging && not IsValid(Piece.Modification);
	}
	for (const FFieldTrenchSideJoin& EarlierJoin : EarlierJoins)
	{
		if (EarlierJoin.JoinedTrench.Get() == this)
		{
			FieldTrenchSideJoin::ApplyPlan(EarlierJoin.Plan, SideJoinPieces);
		}
	}
	return SideJoinPieces;
}

FFieldTrenchSideJoin ARTSFieldTrench::FindSideJoin(
	const FVector2D& Location,
	const FVector2D& TowardsLocation,
	const float MaximumDistanceCm,
	const FFieldTrenchSideJoin& OtherJoin) const
{
	return FindSideJoin(Location, TowardsLocation, MaximumDistanceCm, MakeArrayView(&OtherJoin, 1));
}

FFieldTrenchSideJoin ARTSFieldTrench::FindSideJoin(
	const FVector2D& Location,
	const FVector2D& TowardsLocation,
	const float MaximumDistanceCm,
	const TConstArrayView<FFieldTrenchSideJoin> EarlierJoins) const
{
	// Asked every frame of every trench of the player while one is laid out; most are nowhere near the mouse.
	const float ReachCm = MaximumDistanceCm + RTSFieldTrenchSideJoinPrivate::LongestPieceCm;
	const bool bIsNear = M_Pieces.ContainsByPredicate([&Location, ReachCm](const FFieldTrenchPieceRuntime& Piece)
	{
		return FVector2D::Distance(FVector2D(Piece.Placement.Location), Location) <= ReachCm;
	});
	if (not bIsNear)
	{
		return FFieldTrenchSideJoin();
	}
	return MakeSideJoin(FieldTrenchSideJoin::PlanNear(
		GetSideJoinPieces(EarlierJoins), Location, TowardsLocation, MaximumDistanceCm));
}

FFieldTrenchSideJoin ARTSFieldTrench::FindSideJoinAtBranchPort(
	const FVector2D& BranchPortLocation,
	const FFieldTrenchSideJoin& OtherJoin) const
{
	return FindSideJoinAtBranchPort(BranchPortLocation, MakeArrayView(&OtherJoin, 1));
}

FFieldTrenchSideJoin ARTSFieldTrench::FindSideJoinAtBranchPort(
	const FVector2D& BranchPortLocation,
	const TConstArrayView<FFieldTrenchSideJoin> EarlierJoins) const
{
	return MakeSideJoin(FieldTrenchSideJoin::PlanAtBranchPort(GetSideJoinPieces(EarlierJoins), BranchPortLocation));
}

FFieldTrenchSideJoin ARTSFieldTrench::MakeSideJoin(TOptional<FFieldTrenchSideJoinPlan>&& Plan) const
{
	FFieldTrenchSideJoin SideJoin;
	const FFieldTrenchPiecePlacement* Junction = Plan.IsSet() ? Plan->GetJunction() : nullptr;
	if (IsActorBeingDestroyed() || Junction == nullptr)
	{
		return SideJoin;
	}
	SideJoin.JoinedTrench = const_cast<ARTSFieldTrench*>(this);
	SideJoin.Height = Junction->Location.Z;
	FVector BranchGround;
	if (TryTraceGround(Plan->BranchPort.Location, SideJoin.Height, BranchGround))
	{
		SideJoin.Height = BranchGround.Z;
	}
	SideJoin.Plan = MoveTemp(Plan.GetValue());
	return SideJoin;
}

void ARTSFieldTrench::SetStartSideJoin(const FFieldTrenchSideJoin& SideJoin)
{
	SetJoinSide(M_StartJoin, SideJoin);
}

void ARTSFieldTrench::SetEndSideJoin(const FFieldTrenchSideJoin& SideJoin)
{
	SetJoinSide(M_EndJoin, SideJoin);
}

void ARTSFieldTrench::SetJoinSide(FFieldTrenchEndJoin& Join, const FFieldTrenchSideJoin& SideJoin)
{
	Join.SideJoin = SideJoin;
	if (SideJoin.IsSet())
	{
		// The branch port lies between the joined trench's sandbags; the ground under them is what counts.
		Join.GroundIgnoredActor = SideJoin.JoinedTrench.Get();
	}
	else if (not Join.Anchor.IsSet())
	{
		Join.GroundIgnoredActor.Reset();
	}
}

bool ARTSFieldTrench::TryOpenJoinedSide(FFieldTrenchEndJoin& Join, const bool bIsClosedUntilJoined)
{
	const FVector2D BranchPortLocation = Join.SideJoin.Plan.BranchPort.Location;
	ARTSFieldTrench* JoinedTrench = Join.SideJoin.JoinedTrench.Get();
	Join.SideJoin.Reset();
	const FFieldTrenchAnchorHandle Branch = IsValid(JoinedTrench)
		? JoinedTrench->OpenSideForJoin(BranchPortLocation, bIsClosedUntilJoined)
		: FFieldTrenchAnchorHandle();
	if (not Branch.IsSet())
	{
		return false;
	}
	SetJoinAnchor(Join, Branch);
	return true;
}

FFieldTrenchAnchorHandle ARTSFieldTrench::OpenSideForJoin(
	const FVector2D& BranchPortLocation,
	const bool bIsClosedUntilJoined)
{
	FFieldTrenchAnchorHandle Branch;
	const FFieldTrenchSideJoin SideJoin = FindSideJoinAtBranchPort(BranchPortLocation);
	if (not SideJoin.IsSet() || not GetIsValidEndAnchors())
	{
		return Branch;
	}
	ReplacePiecesForSideJoin(SideJoin.Plan);
	FFieldTrenchPieceRuntime BranchCap;
	FFieldTrenchOpenPort UnusedExit;
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, SideJoin.Plan.BranchPort, BranchCap.Placement, UnusedExit);
	BranchCap.Placement.Location.Z = SideJoin.Height;
	BranchCap.GroundTransform.SetLocation(BranchCap.Placement.Location);
	const int32 BranchAnchorIndex = M_EndAnchorCaps.Num();
	OfferEndCapAsAnchor(BranchCap);
	if (M_EndAnchorCaps.Num() != BranchAnchorIndex + 1)
	{
		return Branch;
	}
	// Otherwise the cap is not put down: the joining trench claims the branch now, and it comes when that lets go.
	if (bIsClosedUntilJoined)
	{
		AddBuiltPiece(BranchCap.Placement);
	}
	Branch.Component = M_EndAnchors;
	Branch.AnchorIndex = BranchAnchorIndex;
	return Branch;
}

void ARTSFieldTrench::ReplacePiecesForSideJoin(const FFieldTrenchSideJoinPlan& Plan)
{
	using namespace RTSFieldTrenchSideJoinPrivate;
	TArray<int32> RemovedIndices = Plan.RemovedPieceIndices;
	// From the back, so the indices still to remove stay valid.
	RemovedIndices.Sort(TGreater<int32>());
	const EFieldTrenchPieceState State = M_Pieces[RemovedIndices[0]].State;
	int32 PaidPiecesLeft = 0;
	TArray<FFieldTrenchEndJoin*, TInlineAllocator<2>> MovedJoins;
	for (const int32 RemovedIndex : RemovedIndices)
	{
		PaidPiecesLeft += M_Pieces[RemovedIndex].bWasPaidFor ? 1 : 0;
	}
	for (FFieldTrenchEndJoin* Join : {&M_StartJoin, &M_EndJoin})
	{
		if (Join->Piece.IsValid() && RemovedIndices.ContainsByPredicate([this, Join](const int32 RemovedIndex)
		{
			return Join->Piece.Get() == M_Pieces[RemovedIndex].Component;
		}))
		{
			MovedJoins.Add(Join);
		}
	}
	// The place in the digging order of a trench that is not dug yet.
	int32 InsertIndex = RemovedIndices.Last();
	TArray<FFieldTrenchPieceRuntime> NewPieces;
	NewPieces.Reserve(Plan.NewPieces.Num());
	for (const FFieldTrenchPiecePlacement& Placement : Plan.NewPieces)
	{
		FFieldTrenchPieceRuntime& Piece = NewPieces.AddDefaulted_GetRef();
		EnsurePieceComponents(Piece, Placement.Piece);
		Piece.Placement = Placement;
		Piece.State = State;
		Piece.DigProgress = State == EFieldTrenchPieceState::Built ? 1.0f : 0.0f;
		// Never more refunds than were paid for: the opening itself is free, like the cap that goes at a joined end.
		Piece.bWasPaidFor = PaidPiecesLeft > 0;
		--PaidPiecesLeft;
		for (FFieldTrenchEndJoin* Join : MovedJoins)
		{
			// Before the old piece goes, or the trench would let go of the anchor.
			Join->Piece = GetHasPortAt(Placement, Join->Port.Location) ? Piece.Component.Get() : Join->Piece.Get();
		}
	}
	for (const int32 RemovedIndex : RemovedIndices)
	{
		RemovePiece(RemovedIndex);
	}
	for (FFieldTrenchPieceRuntime& Piece : NewPieces)
	{
		FitPieceToGround(Piece);
		ShowPieceState(Piece);
		M_Pieces.Insert(Piece, InsertIndex);
		++InsertIndex;
	}
	ScheduleCoverRefresh();
}

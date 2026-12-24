// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSFieldTrench that keeps earth banks out of the channels of other pieces and other trenches.

#include "RTSFieldTrench.h"

#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/FieldTrench/BankCut/FieldTrenchBankCut.h"

void ARTSFieldTrench::ScheduleBankCutsFor(FFieldTrenchPieceRuntime& Piece)
{
	constexpr float SamePlaceCm = 1.0f;
	const bool bIsKnown = Piece.BankCutState == Piece.State && Piece.BankCutPlacement.Piece == Piece.Placement.Piece &&
		Piece.BankCutPlacement.Location.Equals(Piece.Placement.Location, SamePlaceCm);
	// A planned piece is only a marking: it has no bank and no channel.
	if (bIsKnown || Piece.State == EFieldTrenchPieceState::Planned)
	{
		return;
	}
	Piece.BankCutState = Piece.State;
	Piece.BankCutPlacement = Piece.Placement;
	ScheduleBankCuts();
}

void ARTSFieldTrench::ScheduleBankCutsWithout(const FFieldTrenchPieceRuntime& RemovedPiece)
{
	if (RemovedPiece.State == EFieldTrenchPieceState::Planned)
	{
		return;
	}
	M_PiecesGoneFromBanks.Add(RemovedPiece.Placement);
	ScheduleBankCuts();
}

void ARTSFieldTrench::ScheduleBankCuts()
{
	if (bM_BankCutsScheduled || not HasActorBegunPlay() || IsActorBeingDestroyed())
	{
		return;
	}
	bM_BankCutsScheduled = true;
	GetWorldTimerManager().SetTimerForNextTick(this, &ARTSFieldTrench::RefreshBankCuts);
}

void ARTSFieldTrench::RefreshBankCuts()
{
	bM_BankCutsScheduled = false;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// The trench may have nothing left; its neighbours are the ones where it was.
	TArray<FFieldTrenchPiecePlacement> OwnPieces = MoveTemp(M_PiecesGoneFromBanks);
	M_PiecesGoneFromBanks.Reset();
	AppendBuiltPieces(OwnPieces);
	TArray<ARTSFieldTrench*> NearbyTrenches;
	TArray<FFieldTrenchPiecePlacement> NearbyPieces;
	for (TActorIterator<ARTSFieldTrench> Trench(World); Trench; ++Trench)
	{
		// A trench that goes tells the others; it is not one of them any more.
		const bool bIsNear = *Trench == this || Trench->GetIsAnyPieceNear(OwnPieces);
		if (bIsNear && not Trench->IsActorBeingDestroyed())
		{
			NearbyTrenches.Add(*Trench);
			Trench->AppendBuiltPieces(NearbyPieces);
		}
	}
	for (ARTSFieldTrench* Trench : NearbyTrenches)
	{
		Trench->CutOwnBanks(NearbyPieces);
	}
}

void ARTSFieldTrench::CutOwnBanks(const TArray<FFieldTrenchPiecePlacement>& NearbyPieces)
{
	constexpr float SamePlaceCm = 0.1f;
	for (FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.State == EFieldTrenchPieceState::Planned || not IsValid(Piece.Component))
		{
			continue;
		}
		const TArray<FFieldTrenchPiecePlacement> OtherPieces = NearbyPieces.FilterByPredicate(
			[&Piece](const FFieldTrenchPiecePlacement& Nearby)
			{
				return Nearby.Piece != Piece.Placement.Piece ||
					not Nearby.Location.Equals(Piece.Placement.Location, SamePlaceCm);
			});
		TArray<FFieldTrenchSegment> Channels = FieldTrenchBankCut::FindChannelsInBank(Piece.Placement, OtherPieces);
		if (Channels.IsEmpty() && Piece.ChannelsInBank.IsEmpty())
		{
			continue;
		}
		Piece.ChannelsInBank = MoveTemp(Channels);
		FieldTrenchBankCut::SetChannels(*Piece.Component, Piece.ChannelsInBank);
		ShowPieceMaterials(Piece);
	}
}

void ARTSFieldTrench::AppendBuiltPieces(TArray<FFieldTrenchPiecePlacement>& OutPieces) const
{
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.State == EFieldTrenchPieceState::Built)
		{
			OutPieces.Add(Piece.Placement);
		}
	}
}

bool ARTSFieldTrench::GetIsAnyPieceNear(const TArray<FFieldTrenchPiecePlacement>& Pieces) const
{
	return M_Pieces.ContainsByPredicate([&Pieces](const FFieldTrenchPieceRuntime& OwnPiece)
	{
		return Pieces.ContainsByPredicate([&OwnPiece](const FFieldTrenchPiecePlacement& Piece)
		{
			return FieldTrenchBankCut::GetIsNear(OwnPiece.Placement, Piece);
		});
	});
}

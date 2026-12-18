// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSBarbedWireLine (and the hedgehog line) a networked match adds: what the host reads of a line
// for the clients, and how a client's host-driven copy shows it. Nothing here runs in a standalone game.

#include "RTSBarbedWireLine.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/Game/Net/State/RTSNetLinePieces.h"

void ARTSBarbedWireLine::NetCopy_ReadPieces(TArray<FRTSNetLinePiece>& OutPieces) const
{
	OutPieces.Reset(M_Pieces.Num());
	const FVector LineLocation = GetActorLocation();
	const float BuildSeconds = BuildSecondsPerMetre * PieceLength / 100.0f;
	for (const FBarbedWirePieceRuntime& Piece : M_Pieces)
	{
		FRTSNetLinePiece& Told = OutPieces.AddDefaulted_GetRef();
		Told.State = static_cast<uint8>(Piece.State);
		Told.SetGroundTransform(Piece.GroundTransform, LineLocation);
		// How far the building is is not told: the copy lets the piece rise in this time; the finished piece
		// arrives as an actor of its own.
		Told.RiseDeciSeconds = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32(BuildSeconds * 10.0f), 0, 65535));
	}
}

void ARTSBarbedWireLine::NetCopy_ShowPieces(const TArray<FRTSNetLinePiece>& Pieces, const int32 OwningPlayer)
{
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		return;
	}
	M_OwningPlayer = OwningPlayer;
	// Never set on a copy: bM_IsConstructionStarted stays false, so nothing of the line's own building runs.
	SetPlanIsValid(true);
	for (int32 LeftoverIndex = M_Pieces.Num() - 1; LeftoverIndex >= Pieces.Num(); --LeftoverIndex)
	{
		DestroyGhost(M_Pieces[LeftoverIndex]);
		M_Pieces.RemoveAt(LeftoverIndex);
	}
	M_NetCopyRiseSeconds.SetNum(Pieces.Num());
	const FVector LineLocation = GetActorLocation();
	for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
	{
		const FRTSNetLinePiece& Told = Pieces[PieceIndex];
		const bool bIsNewPiece = not M_Pieces.IsValidIndex(PieceIndex);
		FBarbedWirePieceRuntime& Piece = bIsNewPiece ? M_Pieces.AddDefaulted_GetRef() : M_Pieces[PieceIndex];
		const EBarbedWirePieceState ToldState = static_cast<EBarbedWirePieceState>(Told.State);
		const bool bKeepsItsRise = not bIsNewPiece && Piece.State == EBarbedWirePieceState::Building
			&& ToldState == EBarbedWirePieceState::Building;
		Piece.GroundTransform = Told.MakeGroundTransform(LineLocation);
		Piece.bHasGround = true;
		Piece.State = ToldState;
		Piece.BuildProgress = bKeepsItsRise ? Piece.BuildProgress : 0.0f;
		M_NetCopyRiseSeconds[PieceIndex] = Told.RiseDeciSeconds / 10.0f;
		const bool bShowsGhost = ToldState == EBarbedWirePieceState::Planned || ToldState == EBarbedWirePieceState::Building;
		if (not bShowsGhost)
		{
			DestroyGhost(Piece);
			continue;
		}
		if (not IsValid(Piece.GhostComponent))
		{
			Piece.GhostComponent = CreateGhostComponent();
		}
		ShowPieceState(Piece);
	}
}

bool ARTSBarbedWireLine::NetCopy_Advance(const float DeltaSeconds)
{
	bool bIsAnyRising = false;
	for (int32 PieceIndex = 0; PieceIndex < M_Pieces.Num(); ++PieceIndex)
	{
		FBarbedWirePieceRuntime& Piece = M_Pieces[PieceIndex];
		if (Piece.State != EBarbedWirePieceState::Building || Piece.BuildProgress >= 1.0f)
		{
			continue;
		}
		const float RiseSeconds = M_NetCopyRiseSeconds.IsValidIndex(PieceIndex) ? M_NetCopyRiseSeconds[PieceIndex] : 0.0f;
		Piece.BuildProgress = RiseSeconds > KINDA_SMALL_NUMBER
			                      ? FMath::Min(1.0f, Piece.BuildProgress + DeltaSeconds / RiseSeconds)
			                      : 1.0f;
		ShowPieceState(Piece);
		bIsAnyRising = bIsAnyRising || Piece.BuildProgress < 1.0f;
	}
	return bIsAnyRising;
}

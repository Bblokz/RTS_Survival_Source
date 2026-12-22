// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSFieldTrench a networked match adds: what the host reads of a trench for the clients, and how
// a client's host-driven copy shows it. Nothing here runs in a standalone game.

#include "RTSFieldTrench.h"
#include "Modifications/RTSTrenchModification.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/Game/Net/State/RTSNetLinePieces.h"

bool ARTSFieldTrench::NetCopy_ReadPieces(TArray<FRTSNetLinePiece>& OutPieces) const
{
	OutPieces.Reset(M_Pieces.Num());
	const FVector LineLocation = GetActorLocation();
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		FRTSNetLinePiece& Told = OutPieces.AddDefaulted_GetRef();
		Told.Type = static_cast<uint8>(Piece.Placement.Piece);
		Told.State = static_cast<uint8>(Piece.State);
		Told.SetGroundTransform(Piece.GroundTransform, LineLocation);
		// How far the digging is is not told: the copy lets the piece rise in this time and waits for "built".
		const float DigSeconds = DigSecondsPerMetre * Piece.Placement.LengthCm / 100.0f;
		Told.RiseDeciSeconds = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32(DigSeconds * 10.0f), 0, 65535));
	}
	return bM_HidePlannedPieces;
}

void ARTSFieldTrench::NetCopy_ShowPieces(const TArray<FRTSNetLinePiece>& Pieces, const EFieldTrenchKit HostKit,
                                         const bool bHidePlanned, const int32 OwningPlayer)
{
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		return;
	}
	SetKit(HostKit);
	bM_HidePlannedPieces = bHidePlanned;
	M_OwningPlayer = OwningPlayer;
	for (int32 LeftoverIndex = M_Pieces.Num() - 1; LeftoverIndex >= Pieces.Num(); --LeftoverIndex)
	{
		DestroyPieceComponents(M_Pieces[LeftoverIndex]);
		M_Pieces.RemoveAt(LeftoverIndex);
	}
	M_NetCopyRiseSeconds.SetNum(Pieces.Num());
	const FVector LineLocation = GetActorLocation();
	for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
	{
		const FRTSNetLinePiece& Told = Pieces[PieceIndex];
		const bool bIsNewPiece = not M_Pieces.IsValidIndex(PieceIndex);
		FFieldTrenchPieceRuntime& Piece = bIsNewPiece ? M_Pieces.AddDefaulted_GetRef() : M_Pieces[PieceIndex];
		const EFieldTrenchPiece PieceType = static_cast<EFieldTrenchPiece>(Told.Type);
		const EFieldTrenchPieceState ToldState = static_cast<EFieldTrenchPieceState>(Told.State);
		const FTransform ToldGround = Told.MakeGroundTransform(LineLocation);
		// A piece that was already rising here keeps how far it rose: the host tells every piece again when any
		// one of them changes.
		const bool bKeepsItsRise = not bIsNewPiece && Piece.State == EFieldTrenchPieceState::Digging
			&& ToldState == EFieldTrenchPieceState::Digging && Piece.Placement.Piece == PieceType
			&& Piece.GroundTransform.GetLocation().Equals(ToldGround.GetLocation(), 1.0);
		EnsurePieceComponents(Piece, PieceType);
		Piece.Placement.Piece = PieceType;
		Piece.Placement.Location = ToldGround.GetLocation();
		Piece.Placement.Yaw = ToldGround.Rotator().Yaw;
		Piece.Placement.LengthScale = Told.LengthScaleMilli / 1000.0f;
		Piece.GroundTransform = ToldGround;
		Piece.State = ToldState;
		Piece.DigProgress = bKeepsItsRise ? Piece.DigProgress : (ToldState == EFieldTrenchPieceState::Built ? 1.0f : 0.0f);
		M_NetCopyRiseSeconds[PieceIndex] = Told.RiseDeciSeconds / 10.0f;
		ShowPieceState(Piece);
	}
}

bool ARTSFieldTrench::NetCopy_Advance(const float DeltaSeconds)
{
	bool bIsAnyRising = false;
	for (int32 PieceIndex = 0; PieceIndex < M_Pieces.Num(); ++PieceIndex)
	{
		FFieldTrenchPieceRuntime& Piece = M_Pieces[PieceIndex];
		if (Piece.State != EFieldTrenchPieceState::Digging || Piece.DigProgress >= 1.0f)
		{
			continue;
		}
		const float RiseSeconds = M_NetCopyRiseSeconds.IsValidIndex(PieceIndex) ? M_NetCopyRiseSeconds[PieceIndex] : 0.0f;
		// Up to the top and no further: the piece is built when the host says so.
		Piece.DigProgress = RiseSeconds > KINDA_SMALL_NUMBER
			? FMath::Min(1.0f, Piece.DigProgress + DeltaSeconds / RiseSeconds)
			: 1.0f;
		ShowPieceState(Piece);
		bIsAnyRising = bIsAnyRising || Piece.DigProgress < 1.0f;
	}
	return bIsAnyRising;
}

bool ARTSFieldTrench::NetCopy_LinkPosition(const int32 PieceIndex, ARTSTrenchModification& Position)
{
	if (not FRTSNetHostDrivenCopy::GetIsCopy(*this) || not M_Pieces.IsValidIndex(PieceIndex)
		|| M_Pieces[PieceIndex].State != EFieldTrenchPieceState::Built)
	{
		return false;
	}
	// Selection and sale previews ask the piece. Lifetime remains with the separate runtime record.
	M_Pieces[PieceIndex].Modification = &Position;
	return true;
}

void ARTSFieldTrench::NetCopy_UnlinkPosition(const ARTSTrenchModification& Position)
{
	for (FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.Modification == &Position)
		{
			Piece.Modification = nullptr;
		}
	}
}

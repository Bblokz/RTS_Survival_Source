// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSFieldTrench a networked match adds: what the host reads of a trench for the clients, and how
// a client's host-driven copy shows it. Nothing here runs in a standalone game.

#include "RTSFieldTrench.h"
#include "Modifications/RTSTrenchModification.h"

#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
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
		ScheduleBankCutsWithout(M_Pieces[LeftoverIndex]);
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
	if (NetCopy_OfferEnds())
	{
		NetCopy_ClaimPortsOfAll(GetWorld());
		return;
	}
	NetCopy_ClaimPorts();
}

bool ARTSFieldTrench::NetCopy_OfferEnds()
{
	TArray<FFieldTrenchPiecePlacement> Caps;
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.Placement.Piece == EFieldTrenchPiece::End)
		{
			Caps.Add(Piece.Placement);
		}
	}
	bool bIsSame = Caps.Num() == M_EndAnchorCaps.Num();
	for (int32 Index = 0; bIsSame && Index < Caps.Num(); ++Index)
	{
		bIsSame = Caps[Index].Location.Equals(M_EndAnchorCaps[Index].Location, 1.0)
			&& FMath::IsNearlyEqual(Caps[Index].Yaw, M_EndAnchorCaps[Index].Yaw, 1.f);
	}
	if (bIsSame)
	{
		return false;
	}
	if (IsValid(M_EndAnchors))
	{
		M_EndAnchors->DestroyComponent();
	}
	M_EndAnchors = nullptr;
	M_EndAnchorCaps.Reset();
	if (Caps.IsEmpty() || not FRTSPlayers::IsHumanPlayer(M_OwningPlayer))
	{
		return false;
	}
	// Not bound to OnAnchorChanged: the host takes the cap away and puts it back.
	M_EndAnchors = NewObject<UFieldTrenchAnchorComponent>(this);
	M_EndAnchors->InitAsPortAnchors(M_OwningPlayer);
	M_EndAnchors->RegisterComponent();
	AddInstanceComponent(M_EndAnchors);
	for (const FFieldTrenchPieceRuntime& Piece : M_Pieces)
	{
		if (Piece.Placement.Piece == EFieldTrenchPiece::End)
		{
			OfferEndCapAsAnchor(Piece);
		}
	}
	return true;
}

void ARTSFieldTrench::NetCopy_ClaimPorts()
{
	const UWorld* const World = GetWorld();
	const auto* const Subsystem = IsValid(World) ? World->GetSubsystem<UFieldTrenchAnchorSubsystem>() : nullptr;
	if (not IsValid(Subsystem) || not FRTSPlayers::IsHumanPlayer(M_OwningPlayer))
	{
		return;
	}
	const TArray<int32> NoneExcluded;
	FFieldTrenchOpenPort Unused;
	for (int32 Index = M_NetCopyPorts.Num() - 1; Index >= 0; --Index)
	{
		const FFieldTrenchAnchorHandle Port = M_NetCopyPorts[Index];
		auto* const Component = Port.Get();
		const bool bIsMine = IsValid(Component) && Component->GetAnchorOccupant(Port.AnchorIndex) == this;
		if (bIsMine && FindPieceJoinedToPort(Component->GetAnchorPort(Port.AnchorIndex), NoneExcluded, Unused) != INDEX_NONE)
		{
			continue;
		}
		if (bIsMine)
		{
			Component->ReleaseAnchor(Port.AnchorIndex, *this);
		}
		M_NetCopyPorts.RemoveAt(Index);
	}
	TArray<FFieldTrenchAnchorHandle> Free;
	Subsystem->GetFreeAnchorsOfPlayer(M_OwningPlayer, Free);
	for (const FFieldTrenchAnchorHandle& Port : Free)
	{
		// The cap of an own end lies on the port it offers.
		if (Port.Get() != M_EndAnchors
			&& FindPieceJoinedToPort(Port.Get()->GetAnchorPort(Port.AnchorIndex), NoneExcluded, Unused) != INDEX_NONE
			&& Port.Get()->TryClaimAnchor(Port.AnchorIndex, *this, true))
		{
			M_NetCopyPorts.Add(Port);
		}
	}
	for (const FFieldTrenchAnchorHandle& Port : M_NetCopyPorts)
	{
		const int32 Piece = FindPieceJoinedToPort(Port.Get()->GetAnchorPort(Port.AnchorIndex), NoneExcluded, Unused);
		const bool bIsDug = M_Pieces.IsValidIndex(Piece) && M_Pieces[Piece].State == EFieldTrenchPieceState::Built;
		if (Port.Get()->GetIsAnchorJoined(Port.AnchorIndex) != bIsDug)
		{
			Port.Get()->SetAnchorJoined(Port.AnchorIndex, bIsDug);
		}
	}
}

void ARTSFieldTrench::NetCopy_ReleasePorts()
{
	for (const FFieldTrenchAnchorHandle& Port : M_NetCopyPorts)
	{
		if (auto* const Component = Port.Get(); IsValid(Component))
		{
			Component->ReleaseAnchor(Port.AnchorIndex, *this);
		}
	}
	M_NetCopyPorts.Reset();
}

void ARTSFieldTrench::NetCopy_ClaimPortsOfAll(const UWorld* const World)
{
	for (TActorIterator<ARTSFieldTrench> Trench(World); Trench; ++Trench)
	{
		if (FRTSNetHostDrivenCopy::GetIsCopy(**Trench))
		{
			Trench->NetCopy_ClaimPorts();
		}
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

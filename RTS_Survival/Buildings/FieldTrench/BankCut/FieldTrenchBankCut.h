// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"

class UMaterialInterface;
class UStaticMeshComponent;

/**
 * @brief Keeps the earth bank of one trench piece out of the channels of the pieces around it, such as where a corner
 * right behind a junction turns towards the branch. The bank gets a material that leaves those channels open.
 */
namespace FieldTrenchBankCut
{
	// As many channels as the cut material reads (ue_field_trench_bank_material.py, build(cut=True)).
	constexpr int32 MaximumChannels = 6;

	/**
	 * @brief Finds the channels that run through the bank of a piece, the ones that cross most of it first.
	 * @param OtherPieces Dug pieces of this trench and the ones near it; the piece itself is not among them.
	 * @return At most MaximumChannels stretches of centreline; empty for a piece that needs no cut.
	 */
	RTS_SURVIVAL_API TArray<FFieldTrenchSegment> FindChannelsInBank(
		const FFieldTrenchPiecePlacement& Piece,
		const TArray<FFieldTrenchPiecePlacement>& OtherPieces);

	/** @return Whether any bank of one of these pieces can reach the other one. */
	RTS_SURVIVAL_API bool GetIsNear(const FFieldTrenchPiecePlacement& First, const FFieldTrenchPiecePlacement& Second);

	/** @return Material slot of the earth bank; INDEX_NONE for a mesh without one. */
	int32 GetBankSlot(const UStaticMeshComponent& PieceComponent);

	/** @brief Tells the cut material of a piece where the channels are. */
	void SetChannels(UStaticMeshComponent& PieceComponent, const TArray<FFieldTrenchSegment>& Channels);
}

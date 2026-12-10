// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "RTSSellTypes.generated.h"

class UPrimitiveComponent;

/** What a sell click on an actor would sell; decides the refund and whether the player must confirm. */
UENUM()
enum class ERTSSellTargetKind : uint8
{
	// Not something the player can sell (units, enemy and neutral actors, the ground).
	None,
	// A pit, emplacement or bunker of the HQ's Field Defenses tab, standing on its own: sold at once.
	FieldDefense,
	// A non-HQ base building (expanded nomadic vehicle), sold with its expansions after a confirm.
	NomadicBuilding,
	// An expansion attached to a base building (the HQ included), sold after a confirm; frees its slot.
	BuildingExpansion,
	// One piece of a field trench the player dug: sold at once; the trench closes itself around the gap.
	FieldTrenchPiece
};

/** Why a player structure under the cursor cannot be sold right now; None when it can (or it is no structure). */
UENUM()
enum class ERTSSellRefusal : uint8
{
	None,
	// Not a player structure at all: the sell mode shows no outline and no refusal for it.
	NotSellable,
	Headquarters,
	UnderConstruction,
	// Packing up into a truck, unpacking, or still a truck.
	Converting,
	// One of its expansions is being placed, built, packed or unpacked.
	ExpansionBusy
};

/**
 * @brief Everything the sell mode shows and pays for one target. RTSSellRules::MakeQuote fills it; the tooltip, the
 * outline, the confirm dialog and the sale itself all read the same quote, so the preview is what the player gets.
 */
USTRUCT()
struct FRTSSellQuote
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Target;

	// The part of Target under the cursor; only a field trench sells a part of itself (the piece it belongs to).
	UPROPERTY()
	TWeakObjectPtr<UPrimitiveComponent> TargetComponent;

	// A trench piece sale: the pieces that go (the sold one and the caps that would close nothing), each refunded.
	int32 TrenchPiecesRemoved = 0;

	ERTSSellTargetKind Kind = ERTSSellTargetKind::None;

	ERTSSellRefusal Refusal = ERTSSellRefusal::NotSellable;

	// "Pak 40 Pit", "Barracks"; empty for actors that are no player structure.
	FText DisplayName;

	// The share of the price paid back (RTSSellRules::RefundFraction), the expansions sold along included.
	TMap<ERTSResourceType, int32> Refund;

	// What the target's training queue already paid; a sale cancels the queue and pays this back in full.
	TMap<ERTSResourceType, int32> TrainingRefund;

	// The part of Refund + TrainingRefund that will not fit in storage once the target's own storage is gone.
	TMap<ERTSResourceType, int32> RefundLostToFullStorage;

	// Resources that the target's storage holds and that leave with it.
	TMap<ERTSResourceType, int32> StoredResourcesLost;

	// Expansions of a sold building that are sold along with it (their refund is in Refund).
	int32 IncludedExpansionCount = 0;

	bool GetIsSellable() const { return Kind != ERTSSellTargetKind::None && Refusal == ERTSSellRefusal::None; }

	/** @return Whether this is a player structure the cursor should tell the player about (sellable or refused). */
	bool GetIsPlayerStructure() const { return Refusal != ERTSSellRefusal::NotSellable; }

	bool GetNeedsConfirm() const
	{
		return Kind == ERTSSellTargetKind::NomadicBuilding || Kind == ERTSSellTargetKind::BuildingExpansion;
	}
};

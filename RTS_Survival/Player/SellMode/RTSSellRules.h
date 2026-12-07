// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSSellTypes.h"

class UPrimitiveComponent;

/**
 * @brief What the player may sell and for how much (Docs/UI/SellMode.md). The sell mode asks MakeQuote for the
 * hovered actor every frame and ExecuteSale on the click (or the confirm), so the cursor preview, the outline and
 * the refund always agree.
 */
namespace RTSSellRules
{
	// The share of a structure's price that selling it pays back.
	inline constexpr float RefundFraction = 0.75f;

	/**
	 * @brief Turrets, guns and building attachments are actors of their own; a click on them sells the structure
	 * they belong to. Units (pawns, characters) are never part of a structure.
	 * @param HitActor The actor under the cursor.
	 * @return The expansion or base building HitActor belongs to, or null.
	 */
	AActor* ResolveSellTarget(AActor* HitActor);

	/**
	 * @brief Prices a sale of the target as it stands now, including what storage it takes along and what of the
	 * refund will not fit.
	 * @param Target A resolved sell target (see ResolveSellTarget); anything else gives a NotSellable quote.
	 * @return The quote; GetIsSellable tells whether a click may sell it.
	 */
	FRTSSellQuote MakeQuote(AActor* Target);

	/**
	 * @brief Prices a sale of the target as above; for a field trench the sale of the piece the component belongs to.
	 * @param HitComponent The component under the cursor; a trench without one is not sellable.
	 */
	FRTSSellQuote MakeQuote(AActor* Target, UPrimitiveComponent* HitComponent);

	/**
	 * @brief Prices the target again and, when it is still sellable, removes it and pays the refund.
	 * @param Target The structure to sell.
	 * @param OutQuote The quote the sale was paid by (refund, training refund and what storage could not take).
	 * @return Whether the target was sold.
	 */
	bool ExecuteSale(AActor* Target, FRTSSellQuote& OutQuote);

	/**
	 * @brief Sells the target as above; a field trench sells the piece the component belongs to and closes itself.
	 * @param HitComponent The component the player clicked.
	 */
	bool ExecuteSale(AActor* Target, UPrimitiveComponent* HitComponent, FRTSSellQuote& OutQuote);

	/**
	 * @brief The components that go in the sale of the quote, for the outline: a trench sale's pieces. Empty for any
	 * other sale, which goes as whole actors (GatherActorsSoldWithTarget).
	 */
	void GatherComponentsSoldWithQuote(const FRTSSellQuote& Quote, TArray<UPrimitiveComponent*>& OutComponents);

	/**
	 * @brief The outline and the sale's sink both cover what goes with a structure: a building's expansions, and
	 * turrets, guns and attachments (actors of their own). Units sheltering in it are not part of it.
	 * @param Target A resolved sell target.
	 * @param OutActors Target first, then everything sold with it.
	 */
	void GatherActorsSoldWithTarget(AActor& Target, TArray<AActor*>& OutActors);

	/** @return What the player gets per resource: refund and training refund, less what does not fit. */
	TMap<ERTSResourceType, int32> GetGrantedResources(const FRTSSellQuote& Quote);

	/** @return One short line on why the structure cannot be sold; empty for None and NotSellable. */
	FText GetRefusalText(const ERTSSellRefusal Refusal);
}

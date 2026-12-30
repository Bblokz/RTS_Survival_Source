// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Looks what is under and before something that floats: ground, walls, houses, but no units. */
class RTS_SURVIVAL_API FPDFloatGround
{
public:
	/**
	 * @param ClearanceCm What is higher than this above the ground is in its way; it floats over the rest.
	 * @param RadiusCm Width of what it looks with.
	 */
	void Setup(const AActor& Owner, float ClearanceCm, float RadiusCm);

	/**
	 * @brief Looks down at one place.
	 * @param Place Only X and Y count.
	 * @param Floor Height of the ground it counts from.
	 * @param OutTop Highest thing there; the floor itself when there is nothing.
	 * @return False when something there is too high to float over.
	 */
	bool Look(const FVector& Place, float Floor, float& OutTop) const;

	/** @return Whether it can float from one place to the other in a straight line. */
	bool GetIsFree(const FVector& From, const FVector& To) const { return GetIsLineFree(From, To, LongestLineCm); }

	/**
	 * @brief Finds a way: straight when that is free, otherwise the way the vehicles would take.
	 * @return The points after From; empty when it cannot come any nearer.
	 */
	TArray<FVector> FindWay(const FVector& From, const FVector& To) const;

	/**
	 * @brief A way leads round a corner on the inside of its bend, and what glides cuts that bend.
	 * @return The bend, this much further to the outside; itself when the way goes straight on.
	 */
	static FVector PushOut(const FVector& Before, const FVector& Bend, const FVector& After, float DistanceCm);

private:
	// Longer lines are not looked at.
	static constexpr float LongestLineCm = 30000.f;

	TWeakObjectPtr<const AActor> M_Owner;
	float M_Clearance = 0.f;
	float M_Radius = 0.f;

	bool GetIsLineFree(const FVector& From, const FVector& To, float LongestCm) const;
	/** Moves the bends away from the corners they lead round, where there is room for it. */
	void Widen(const FVector& From, TArray<FVector>& Way) const;
	/** Cuts the corners that it can float over. */
	TArray<FVector> Straighten(const FVector& From, const TArray<FVector>& Way) const;
};

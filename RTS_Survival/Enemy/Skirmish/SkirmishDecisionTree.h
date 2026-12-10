// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "SkirmishPersonality.h"
#include "SkirmishPersonalitySettings.h"

class UStochasticDecisionTree;

/**
 * The fixed core of every skirmish personality and its default options. The core (main actions, attack-versus-defend
 * balance, attack tempo range) is code only, so DA_SkirmishAIPersonalities can vary how a personality plays but not
 * what it is. Skirmish combat orders come from the AI's own scouting (direct control is off), so the tree only sets the
 * training pressure; the attack style sets the size and pace of the attacks.
 */
namespace SkirmishDecisionTree
{
	/**
	 * @brief The decision tree an AI plays: the personality's core actions plus the option's extras, all owned by
	 * Outer so every AI keeps its own sub-actions (they hold run state).
	 * @param Outer Owner of the tree (the controller).
	 * @param Personality Picks the core.
	 * @param Option Its extra actions are copied in; null = core only.
	 * @return The new tree; never null.
	 */
	UStochasticDecisionTree* BuildTree(UObject& Outer, ESkirmishPersonality Personality,
	                                   const FSkirmishPersonalityOption* Option);

	/**
	 * @brief Builds the default options of a personality (extras only; the core is added by BuildTree).
	 * @param Outer Owner of the extra sub-actions (the data asset, or the controller for the fallback).
	 * @param Personality The personality to build for.
	 * @return Three options; the first plays the personality as it did before options existed.
	 */
	TArray<FSkirmishPersonalityOption> BuildDefaultOptions(UObject& Outer, ESkirmishPersonality Personality);

	/** @return Style kept inside the personality's attack tempo range (see FSkirmishAttackStyle). */
	FSkirmishAttackStyle ClampAttackStyle(ESkirmishPersonality Personality, const FSkirmishAttackStyle& Style);

	/** @return One line listing the tree's actions and sub-actions with their pressure, for the match log. */
	FString Describe(const UStochasticDecisionTree& Tree);
}

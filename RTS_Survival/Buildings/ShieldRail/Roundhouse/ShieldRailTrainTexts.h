// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
enum class EShieldRailTrainFault : uint8;
enum class EShieldRailWagonKind : uint8;
enum class EShieldRailWagonRefusal : uint8;

/** What the player reads about the armoured train and its roundhouse. */
namespace ShieldRailTrainTexts
{
	FText GetFaultText(EShieldRailTrainFault Fault);
	FText GetRefusalText(EShieldRailWagonRefusal Refusal);
	FText GetWagonName(EShieldRailWagonKind Kind);
	FText GetSecondRoundhouseText();
	FText GetNotStandingText();
	FText GetCutOffText();

	/** Shows a line to the player who owns the unit, when that is the one at this screen. */
	void Show(const AActor& Unit, const FText& Text);
	/** Shows nothing without a fault. */
	void ShowFault(const AActor& Unit, EShieldRailTrainFault Fault);
	void ShowGoesHome(const AActor& Unit);
	void ShowTrackTaken(const AActor& Unit);
	void ShowMakesRoom(const AActor& Unit);
}

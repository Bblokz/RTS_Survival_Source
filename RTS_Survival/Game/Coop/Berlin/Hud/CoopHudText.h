#pragma once

#include "CoopHudModel.h"

struct FCoopHudText
{
	FText Title;
	FText Description;
};

/** @brief Word the shared plates like the matching single player stages, including their live states. */
namespace CoopHudText
{
	/**
	 * @brief Fold the live numbers into the text where single player shows them.
	 * @param Authored Title and description of the placed stage.
	 * @param PatrolFormat Patrol report of the stealth stage, empty on every other stage.
	 * @param Plate Shared progress and situation published by the host.
	 * @return Text to show now, the authored one for stages without live state.
	 */
	FCoopHudText MakePlate(const FCoopHudText& Authored, const FText& PatrolFormat, const FCoopHudPlate& Plate);
	FText MakeTimerLabel(const FText& Title, const FCoopHudPlate* Plate);
}

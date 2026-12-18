#pragma once

#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeTypes.h"

namespace CrewNet
{
	// Preserve the host's turret survivor and hatch constraints without a second gameplay roll.
	constexpr uint16 SizeShift = 9;
	constexpr uint16 DeathShift = 12;
	constexpr uint16 Thrown = 1 << 14;
	constexpr uint16 TurretSurvivor = 1 << 15;
	constexpr float MaximumSeconds = 3.f;

	inline uint16 MakeSeed(const FCrewEscapeRequest& Request, const int32 TurretSurvivors)
	{
		return uint16(FMath::RandRange(0, (1 << SizeShift) - 1) | (uint16(Request.SizeClass) << SizeShift)
			| (uint16(Request.DeathKind) << DeathShift) | (Request.bTurretThrown ? Thrown : 0)
			| (TurretSurvivors > 0 ? TurretSurvivor : 0));
	}
}

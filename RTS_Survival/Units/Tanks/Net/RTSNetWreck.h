#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"

namespace WreckNet
{
	constexpr uint8 Turret = 6;
	constexpr uint8 Engine = 7;
	// Bit of FRTSNetDressingBlock::Variant: the wreck falls from the air, its tank died hanging under an aircraft.
	constexpr uint8 FallsFromAir = 0x80;

	/** @return The death variant without the FallsFromAir bit. */
	constexpr uint8 GetDeathVariant(const uint8 WireVariant)
	{
		return static_cast<uint8>(WireVariant & ~FallsFromAir);
	}

	void Apply(AActor& Wreck, const FRTSNetDressingBlock& Block);
}

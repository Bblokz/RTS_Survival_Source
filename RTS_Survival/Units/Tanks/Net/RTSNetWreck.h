#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"

namespace WreckNet
{
	constexpr uint8 Turret = 6;
	constexpr uint8 Engine = 7;
	void Apply(AActor& Wreck, const FRTSNetDressingBlock& Block);
}

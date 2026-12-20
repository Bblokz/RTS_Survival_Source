#pragma once

#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"

namespace ConstructionPlacement
{
	// Auxiliary meshes and child actors can answer both grid and slope queries even when the chassis ignores them.
	inline bool IsPlayerHarvester(const AActor* Actor)
	{
		for (const AActor* Unit = Actor; IsValid(Unit); Unit = Unit->GetParentActor())
		{
			if (Unit->FindComponentByClass<UHarvester>())
			{
				return FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(Unit));
			}
		}
		return false;
	}
}

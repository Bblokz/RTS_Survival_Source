#pragma once

#include "../Resolve/CoopEncounter.h"

#if !UE_BUILD_SHIPPING
namespace CoopFixtures
{
	FCoopRecipe Reichstag(ERTSGameDifficulty Difficulty);
	FCoopRecipe Patrol(bool bAir);
	FCoopRecipe Sortie(ERTSGameDifficulty Difficulty);
	FCoopRecipe Random(ECoopGroup Group, ERTSGameDifficulty Difficulty);
}
#endif

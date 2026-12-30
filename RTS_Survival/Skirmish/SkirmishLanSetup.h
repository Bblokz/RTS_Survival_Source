// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "SkirmishSetupTypes.h"

class USkirmishMapDefinition;
enum class ERTSGameDifficulty : uint8;
struct FRTSCoopShared;
struct FRTSCoopSkirmish;

/** Turns the choices of the skirmish lobby into those of the lobby for two people. */
namespace SkirmishLanSetup
{
	/**
	 * @brief The guest gets a free start as an ally of the host, or on a full map the place of the last AI player.
	 * @param Setup The skirmish lobby's choices.
	 * @param Players The same, resolved: the host first, then at least one AI player.
	 * @param StartCount How many can play on the map.
	 * @param HostPalette Colour that the AI players leave to the host.
	 */
	RTS_SURVIVAL_API FRTSCoopSkirmish MakePlayers(const FSkirmishMatchSetup& Setup, const TArray<FSkirmishResolvedPlayer>& Players,
	                                              int32 StartCount, uint8 HostPalette);

	/**
	 * @brief What the lobby for two starts with.
	 * @param OutReason For the player, when this match cannot be opened.
	 */
	bool TryMake(const FSkirmishMatchSetup& Setup, const USkirmishMapDefinition& Map, ERTSGameDifficulty Difficulty,
	             FRTSCoopShared& OutShared, FText& OutReason);
}

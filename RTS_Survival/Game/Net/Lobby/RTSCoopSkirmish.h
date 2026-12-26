// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"

#include "RTSCoopSkirmish.generated.h"

struct FRTSStartWire;

/** @brief One player of a skirmish between two PCs. The faction, personality and colour only count for an AI player. */
USTRUCT()
struct FRTSCoopSkirmishPlayer
{
	GENERATED_BODY()

	UPROPERTY()
	bool bPlays = false;

	/** 1..4; players with the same team are allies. */
	UPROPERTY()
	uint8 Team = 1;

	/** Place in the start positions of the map. */
	UPROPERTY()
	uint8 Start = 0;

	UPROPERTY()
	uint8 Palette = 0;

	UPROPERTY()
	ESkirmishAIFaction Faction = ESkirmishAIFaction::Soviet;

	UPROPERTY()
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;

	bool operator==(const FRTSCoopSkirmishPlayer& Other) const = default;
};

/**
 * @brief Who plays a skirmish between two PCs: players 1 and 2 are the host and the guest, 3 and 4 are AI players that
 * the host may add. The lobby only uses it for a skirmish map from the world builder.
 */
USTRUCT()
struct FRTSCoopSkirmish
{
	GENERATED_BODY()

	static constexpr int32 FirstAI = 3;

	FRTSCoopSkirmish();
	/** @return Both humans against one AI, or against each other on a map with two starts. */
	static FRTSCoopSkirmish MakeFor(int32 StartCount);

	/** @param Player Player number, 1..4. */
	const FRTSCoopSkirmishPlayer& At(const int32 Player) const { return M_Players[Player - 1]; }
	int32 GetPlayerCount() const;
	bool Legal(int32 StartCount) const;
	FRTSMatchSides Sides() const;

	void SetTeam(int32 Player, uint8 Team);
	/** The player who had this start gets the start that becomes free. */
	void SetStart(int32 Player, uint8 Start);
	void SetPersonality(int32 Player, ESkirmishPersonality Personality);
	void SetPalette(int32 Player, uint8 Palette);
	void SetFaction(int32 Player, ESkirmishAIFaction Faction);
	/** @param Palette A colour that nobody else has. */
	void AddAI(int32 Player, ESkirmishAIFaction Faction, uint8 Palette);
	/** The AI players stay numbered without a gap. */
	void RemoveAI(int32 Player);

	void Put(FRTSStartWire& Wire) const;
	void Transfer(FArchive& Archive);
	bool operator==(const FRTSCoopSkirmish& Other) const { return M_Players == Other.M_Players; }

private:
	FRTSCoopSkirmishPlayer* FindPlaying(int32 Player);
	/** An unused start for a player that joins. */
	uint8 FindFreeStart() const;
	/** Puts the two people in different teams when nobody else is left to fight. */
	void LetPeopleFight();

	/** Always one entry for each of the four players. */
	UPROPERTY()
	TArray<FRTSCoopSkirmishPlayer> M_Players;
};

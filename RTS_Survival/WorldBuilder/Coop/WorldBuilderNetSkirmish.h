// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"

class AWorldBuilderCoopStatus;
class UWorld;
struct FRTSCoopMatchSetup;
struct FWorldBuilderMapHeader;
struct FWorldBuilderStart;

/** @brief One line of the list of players that both PCs show during a skirmish. */
struct FWorldBuilderNetPlayerLine
{
	int32 Player = INDEX_NONE;
	FText Text;
	FLinearColor Colour = FLinearColor::White;
};

/**
 * @brief A skirmish of two people on a custom map, with up to four players: who starts where, the AI players, and who
 * has won. UWorldBuilderCoopDirector runs the arrival and the screen; this holds what differs from co-op.
 */
class FWorldBuilderNetSkirmish
{
public:
	/** @param Setup The setup that both PCs agreed on; both get the same players from it. */
	explicit FWorldBuilderNetSkirmish(const FRTSCoopMatchSetup& Setup);

	const TArray<FSkirmishResolvedPlayer>& GetPlayers() const { return M_Players; }

	/** @return The starts of the host and the guest, in that order. */
	TArray<FWorldBuilderStart> GetHumanStarts(const FWorldBuilderMapHeader& Header) const;

	/** @return A line for every player, as one of the humans sees them. */
	TArray<FWorldBuilderNetPlayerLine> MakeLines(int32 Viewer) const;

	/**
	 * @brief Host only: watches all players and writes to the status who is out and who has won.
	 * @param World World of the match.
	 * @param Status Replicated to the guest.
	 */
	void StartJudging(UWorld& World, AWorldBuilderCoopStatus& Status) const;

private:
	static void Judge(const TArray<FSkirmishResolvedPlayer>& Players, const TArray<int32>& KnockedOut,
	                  AWorldBuilderCoopStatus& Status);

	// The host, the guest, then the AI players.
	TArray<FSkirmishResolvedPlayer> M_Players;
	TMap<int32, FLinearColor> M_Colours;
};

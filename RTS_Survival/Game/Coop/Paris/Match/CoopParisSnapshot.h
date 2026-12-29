// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "CoopParisSnapshot.generated.h"

/** One nest as both players see it. Rows are in the order in which the nests wake. */
USTRUCT()
struct FCoopParisNestRow
{
	GENERATED_BODY()

	UPROPERTY()
	ECoopParisNestPhase Phase = ECoopParisNestPhase::Waiting;
	UPROPERTY()
	ECoopParisCrown Crown = ECoopParisCrown::Tower;
	// Simulation milliseconds.
	UPROPERTY()
	int64 BurstAt = 0;
	UPROPERTY()
	uint8 HealthPercent = CoopParis::UnknownPercent;
	// Standing root spines, which protect the nest; none while the growth is not dangerous.
	UPROPERTY()
	uint8 Roots = 0;

	bool operator==(const FCoopParisNestRow&) const = default;
};

/**
 * @brief The whole state of the match that a player can see. The host replicates it, so a guest who comes back has the
 * right plates, bar and marks at once. Masks hold a bit per ECoopParisCrown or per player.
 */
USTRUCT()
struct FCoopParisSnapshot
{
	GENERATED_BODY()

	UPROPERTY()
	ECoopParisPhase Phase = ECoopParisPhase::Arriving;
	UPROPERTY()
	ECoopParisResult Result = ECoopParisResult::Running;
	UPROPERTY()
	uint8 LostHeadquarters = 0;

	// Share of the hold that is left, 0 to 1, and its loss in points per second.
	UPROPERTY()
	float Hold = 1.f;
	UPROPERTY()
	float Loss = 0.f;

	// Crowns under a player flag; one of them can be swallowed at the same time and then counts for nobody.
	UPROPERTY()
	uint8 PlayerFlags = 0;
	UPROPERTY()
	uint8 SovietFlags = 0;
	UPROPERTY()
	uint8 Swallowed = 0;
	UPROPERTY()
	uint8 AttackedCrowns = 0;

	UPROPERTY()
	FCoopParisNestRow Nests[CoopParis::CrownCount];
	UPROPERTY()
	uint8 LivingArteries = 0;
	UPROPERTY()
	uint8 HeartPercent = CoopParis::UnknownPercent;
	UPROPERTY()
	bool bIsHeartOpen = false;
	UPROPERTY()
	bool bIsHeartExposed = false;
	UPROPERTY()
	int64 NextSurgeAt = 0;

	// ECoopParisStage minus one.
	UPROPERTY()
	ECoopParisStageState Stages[CoopParis::StageCount] = {};

	UPROPERTY()
	ECoopParisMetroState Metro = ECoopParisMetroState::Unknown;
	// Milliseconds that infantry has stood at the entrance.
	UPROPERTY()
	int32 MetroHeldMs = 0;

	// Headquarters of player 1 and 2.
	UPROPERTY()
	uint8 HeadquartersPercent[2] = {100, 100};
	UPROPERTY()
	uint8 AttackedHeadquarters = 0;
	// Zero while the Soviet headquarters stands.
	UPROPERTY()
	int64 SovietHeadquartersGoneAt = 0;

	bool GetIsOver() const { return Result != ECoopParisResult::Running; }
	uint8 GetCountedCrowns() const { return PlayerFlags & ~Swallowed & CoopParis::AllCrowns; }
	ECoopParisStageState GetStage(const ECoopParisStage Stage) const
	{
		return Stages[static_cast<int32>(Stage) - 1];
	}
};

/** A film on the shared clock; the same facts as FCoopFilmState plus which Paris film it is. */
USTRUCT()
struct FCoopParisFilmRow
{
	GENERATED_BODY()

	UPROPERTY()
	ECoopParisFilm Film = ECoopParisFilm::None;
	// Counts up with every film, so the same film is never started twice.
	UPROPERTY()
	uint32 Serial = 0;
	UPROPERTY()
	uint8 Phase = 0;
	UPROPERTY()
	uint8 Reason = 0;
	UPROPERTY()
	uint8 Votes = 0;
	UPROPERTY()
	int64 Start = 0;
	UPROPERTY()
	int64 End = 0;
	UPROPERTY()
	int64 Skip = 0;
	// Moves every camera of the film, for a place that is not where it was when the film was made.
	UPROPERTY()
	FVector Shift = FVector::ZeroVector;

	bool operator==(const FCoopParisFilmRow&) const = default;
};

/** One spoken line. Whoever comes back into the match only hears the ones that are still fresh. */
USTRUCT()
struct FCoopParisCueRow
{
	GENERATED_BODY()

	// Entry of the cue catalogue.
	UPROPERTY()
	uint16 Cue = 0;
	UPROPERTY()
	uint16 Serial = 0;
	UPROPERTY()
	int64 At = 0;
	// A bit per player that should hear it.
	UPROPERTY()
	uint8 Audience = CoopParis::BothPlayers;

	bool operator==(const FCoopParisCueRow&) const = default;
};

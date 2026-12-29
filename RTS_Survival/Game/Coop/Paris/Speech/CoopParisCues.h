// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"

class UCoopCueCatalogue;
class USoundBase;
enum class ERTSPortraitTypes : uint8;
struct FCoopCueDefinition;

/** The first line of every group in Docs/Campaign/ParisCoopVoiceLines.md; its variants have the numbers after it. */
enum class ECoopParisLine : uint16
{
	Orders = 1,
	// Groups with a line per crown: CoopParisCues::AtCrown gives the one of a crown.
	Taken = 2,
	Lost = 8,
	Contested = 14,
	Swallowed = 20,
	Gift = 26,
	StrikeReady = 29,
	HoldTwo = 31,
	HoldThree = 32,
	HoldStopped = 34,
	Hold75 = 36,
	Hold50 = 37,
	Hold25 = 38,
	NestWarning = 39,
	NestOpen = 45,
	TurnDecision = 51,
	NestHowTo = 52,
	GrowthNear = 53,
	FirstInfantryLost = 59,
	HazmatHave = 60,
	HazmatNone = 61,
	GrowthOnTanks = 62,
	HarvestLosesPost = 63,
	NestDead = 64,
	SovietHeadquartersDown = 70,
	HelpSouth = 71,
	HelpLastSouth = 73,
	HelpNorth = 74,
	HelpLastNorth = 76,
	Concorde = 77,
	MetroCall1 = 79,
	MetroAdvisor = 80,
	MetroCall2 = 81,
	MetroCall3 = 82,
	MetroNear = 83,
	MetroHold = 84,
	MetroContested = 85,
	MetroFreedEarly = 87,
	MetroFreedLate = 88,
	MetroWho = 89,
	MetroLastCall = 90,
	MetroLost = 91,
	MetroMotherNest = 92,
	ArteriesThree = 93,
	ArteriesTwo = 94,
	ArteriesOne = 95,
	ArteriesNone = 96,
	ArteryWhere = 97,
	ArteryCut = 98,
	HeartImmune = 101,
	HeartVulnerable = 103,
	Surge = 104,
	HeartHalf = 107,
	HarvestRetreat = 108,
	// The lines of the films start after this one.
	Last = HarvestRetreat
};

/** How the lines of one group take turns and how urgent they are. */
struct FCoopParisLineGroup
{
	uint16 First = 0;
	uint8 Variants = 1;
	// 1 cuts off a less urgent line, 2 is next, 3 waits behind the others, 4 only plays when nobody speaks.
	uint8 Priority = 2;
	// Shortest pause before the group speaks again; zero means none.
	uint16 PauseSeconds = 0;
	bool bIsOnce = false;
	// Goes before the others of its priority and waits longer for its turn, but cuts nobody off.
	bool bIsPatient = false;
};

namespace CoopParisCues
{
	inline constexpr uint8 Urgent = 1;
	inline constexpr uint8 OnlyWhenSilent = 4;

	/** @return The lines of the match in the order of their numbers, without the lines of the films. */
	TConstArrayView<FCoopParisLineGroup> GetGroups();
	/** @return Null for a number that no group has, such as a film line. */
	const FCoopParisLineGroup* FindGroup(uint16 Cue);
	uint8 GetPriority(uint16 Cue);

	/** @return The group of this crown for Taken, Lost, Contested, Swallowed, Gift, the nest lines and ArteryCut. */
	ECoopParisLine AtCrown(ECoopParisLine Group, ECoopParisCrown Crown);

	/** @param ShotIndex Row of the film's cut, counted from 0. @return 0 for a shot without words. */
	uint16 FindFilmCue(ECoopParisFilm Film, int32 ShotIndex);

	/** @return Null with an error in the log when the asset is missing; the match is then silent. */
	UCoopCueCatalogue* LoadCatalogue();
	/** @return The speaker of a line; the advisor when the entry names nobody. */
	ERTSPortraitTypes GetPortrait(const FCoopCueDefinition& Entry);
	/** @return Null while the line has not been recorded. */
	USoundBase* FindRecording(const FCoopCueDefinition& Entry);
}

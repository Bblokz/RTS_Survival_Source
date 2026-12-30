// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Subtype of EAbilityID::IdPDAbility. Card entries and cooldowns are keyed by it, so append only. */
enum class EPDAbility : uint8
{
	None,
	Replicate,
	Disintegrate,
	Settle,
	CrawlerAmbush,
	CiliaSurge,
	TailContraction,
	HotDrop,
	Undermine,
	Haul,
	LayArtery,
	Charge,
	RootIn,
	HatchPod,
	PlantSpine,
	Sinkhole,
	InfectiousRounds,
};

/** What the player has to do after pressing the button. */
enum class EPDAbilityTarget : uint8
{
	// Happens at once.
	Instant,
	// Press to start, press again to stop.
	Toggle,
	// Click a place.
	Point,
	// Click a unit, building, resource or wreck.
	Actor
};

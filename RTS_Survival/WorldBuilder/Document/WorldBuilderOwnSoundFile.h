// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderMission;

/** The part of a map file with the sounds that the player imported. */
namespace WorldBuilderOwnSoundFile
{
	/**
	 * @brief Reads or writes FWorldBuilderMission::OwnSounds.
	 * @param Archive The section. Fails before it reserves memory when a file holds something impossible, and when an id does not fit its
	 * content or stands there twice.
	 */
	void Serialize(FArchive& Archive, FWorldBuilderMission& Mission);
}

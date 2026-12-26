// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderMission;

/** The part of a map file that is only needed by films that use the timeline. */
namespace WorldBuilderFilmFile
{
	/**
	 * @brief Keeps the old shot section readable by earlier games. Call after that section.
	 * @param Archive The film section. Fails when a file holds something impossible.
	 * @param Mission The shots already read or written, and the pieces and flags of their films.
	 */
	void Serialize(FArchive& Archive, FWorldBuilderMission& Mission);
}

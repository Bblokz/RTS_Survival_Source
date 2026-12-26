// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmClip.h"

/** Turns what the player typed into the rich text of a title. Knows no widget, so that the tests can ask it. */
namespace WorldBuilderTitleText
{
	/** @return Whether a preset has a smaller line, and what the field for it is called; empty when it has none. */
	FText GetSecondLabel(EWorldBuilderTitlePreset Preset);
	/** @return Whether the words type themselves. */
	bool GetTypes(EWorldBuilderTitlePreset Preset);
	/**
	 * @brief Marks a text with the styles of UW_WorldBuilderFilmTitles. Signs that mean something to rich text are written so that the
	 * player reads exactly what the map maker typed; *words between stars* get the style with Accent behind its name. A star without
	 * a second one stays a star.
	 * @param Text May have several lines.
	 * @param Style Name of the row in the style table.
	 * @param ShownLetters The letters after these get the style Hidden, so that the words do not move while they type themselves;
	 * INDEX_NONE shows all.
	 */
	FString MakeRich(const FString& Text, const FString& Style, int32 ShownLetters);
	/** @return How many letters MakeRich counts: without the stars that mark words. */
	int32 CountLetters(const FString& Text);
	/** @return How many letters a title that types itself shows at a time; INDEX_NONE for all. It is done well before the piece ends. */
	int32 GetShownLetters(const FWorldBuilderFilmClip& Clip, const FString& Text, float Seconds);
}

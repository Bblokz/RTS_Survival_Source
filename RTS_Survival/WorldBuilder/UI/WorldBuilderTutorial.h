// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"

class UPanelWidget;
class UTexture2D;
struct FWorldBuilderParts;

/** One thing that a tutorial explains. */
struct FWorldBuilderTutorialEntry
{
	// Name of a picture in the EditorIcons folder, without T_WB_.
	const TCHAR* Icon = TEXT("");
	FText Name;
	FText Text;
};

struct FWorldBuilderTutorialChapter
{
	FText Title;
	// The tutorial of the editor opens on the chapter of the tool that the player is using.
	TOptional<EWorldBuilderTool> Tool;
	TArray<FWorldBuilderTutorialEntry> Entries;
};

/**
 * The two tutorials. They are the one place in the builder with sentences that explain things; panels only have names and
 * tooltips. Change a chapter when its tool changes.
 */
namespace WorldBuilderTutorials
{
	/** @return The parts of the editor. */
	TArray<FWorldBuilderTutorialChapter> MakeForEditor();
	/** @return The trigger editor. */
	TArray<FWorldBuilderTutorialChapter> MakeForTriggers();
	/** @return The chapter about a tool, or the first one. */
	int32 FindChapter(const TArray<FWorldBuilderTutorialChapter>& Chapters, EWorldBuilderTool Tool);
}

/** What a tutorial needs of the screen that shows it. */
struct FWorldBuilderTutorialView
{
	const FWorldBuilderParts& Parts;
	TFunctionRef<UTexture2D*(const TCHAR*)> LoadIcon;
	// Shows another chapter.
	TFunction<void(int32)> OpenChapter;
	TFunction<void()> Close;

	static FVector2D GetWindowSize();
	/** Fills a window with the list of chapters and the texts of one of them. */
	void Build(UPanelWidget& Body, const TArray<FWorldBuilderTutorialChapter>& Chapters, int32 Chapter) const;

private:
	void AddChapterList(UPanelWidget& Columns, const TArray<FWorldBuilderTutorialChapter>& Chapters, int32 Chapter) const;
	void AddEntry(UPanelWidget& List, const FWorldBuilderTutorialEntry& Entry) const;
};

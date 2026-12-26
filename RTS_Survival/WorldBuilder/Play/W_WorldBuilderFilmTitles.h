// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmClip.h"

#include "W_WorldBuilderFilmTitles.generated.h"

class UBorder;
class UCanvasPanel;
class UDataTable;
class URichTextBlock;

/** The widgets of one title on the screen. */
USTRUCT()
struct FWorldBuilderShownTitle
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWidget> Root = nullptr;

	UPROPERTY()
	TObjectPtr<URichTextBlock> Text = nullptr;

	UPROPERTY()
	TObjectPtr<URichTextBlock> SecondText = nullptr;

	// What it shows now, so that nothing is laid out again without need.
	FWorldBuilderFilmClip Clip;
	int32 Letters = INDEX_NONE;
	int32 SecondLetters = INDEX_NONE;
};

/**
 * @brief The titles of a film and the black of its fades, over the whole screen of a match or over the picture of the cutting room;
 * it draws itself for a screen of 1920 by 1080 and scales with its own size. Its letters are those of the game's rich text.
 */
UCLASS()
class UW_WorldBuilderFilmTitles : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Shows what belongs to a time; call it every frame, also to go back.
	 * @param Clips The pieces of one film; it looks at the titles and the fades to and from black.
	 * @param Seconds Since the start of the film.
	 */
	void ShowAt(const TArray<FWorldBuilderFilmClip>& Clips, float Seconds);
	void HideAll();
	/** @return How many titles are on the screen. */
	int32 GetShownCount() const { return M_Titles.Num(); }

protected:
	virtual void NativeOnInitialized() override;

private:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** Makes the rows of the styles from the rich text styles of the game, larger. */
	void MakeStyles();
	void BuildTree();
	void BuildBottomRows();
	bool GetIsValidLayers() const;
	void SetBlack(float Opacity) const;
	void RemoveInactiveTitles(const TArray<FWorldBuilderFilmClip>& Clips, float Seconds);
	void ShowTitle(int32 Index, const FWorldBuilderFilmClip& Clip, float Seconds, float Opacity);
	FWorldBuilderShownTitle MakeTitle(const FWorldBuilderFilmClip& Clip);
	void MountTitle(UWidget& Root, EWorldBuilderTitlePreset Preset) const;
	/**
	 * @brief Keeps the existing rich text until its words or the typing cursor change.
	 * @param Title The widgets and words last displayed.
	 * @param Clip The current piece at this position in the film.
	 * @param Seconds The film clock, which can move in either direction.
	 */
	void UpdateTitle(FWorldBuilderShownTitle& Title, const FWorldBuilderFilmClip& Clip, float Seconds) const;

	UPROPERTY()
	TObjectPtr<UDataTable> M_Styles = nullptr;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Canvas = nullptr;

	UPROPERTY()
	TObjectPtr<UBorder> M_Black = nullptr;

	UPROPERTY()
	TObjectPtr<class UOverlay> M_Subtitles = nullptr;

	UPROPERTY()
	TObjectPtr<class UOverlay> M_Captions = nullptr;

	// By place of the piece in the list of the film.
	UPROPERTY()
	TMap<int32, FWorldBuilderShownTitle> M_Titles;
};

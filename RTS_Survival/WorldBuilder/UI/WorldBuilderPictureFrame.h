// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "WorldBuilderPictureFrame.generated.h"

class ULocalPlayer;

/** The part of the screen in which the game is drawn, as parts of its width and height. */
struct FWorldBuilderScreenPart
{
	FVector2D Origin = FVector2D::ZeroVector;
	FVector2D Size = FVector2D::UnitVector;

	/**
	 * @brief Fits a picture with the shape of the whole screen into a part of it, so that a film looks as it does in a match.
	 * @param Corner Of the room for it. @param Room How large that is. @param Screen In the same units.
	 */
	static FWorldBuilderScreenPart Fit(const FVector2D& Corner, const FVector2D& Room, const FVector2D& Screen);
};

/**
 * @brief Draws the game in a part of the screen only, and covers the rest: a match draws its world over the whole screen, and the
 * panels of the cutting room do not hide all of it. Give it the whole screen; it lies behind the panels.
 */
UCLASS()
class UWorldBuilderPictureFrame : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call right after creating the widget. @param Margins From the edges of this widget to the room for the picture. */
	void InitFrame(const FMargin& Margins);
	/** Fits the picture into its room again, for a window that changed. */
	void UpdatePicture();
	/** Draws the game over the whole screen again. */
	void Restore();
	/** @return Whether a place on the screen is on the picture. */
	bool GetIsOnPicture(const FVector2D& ScreenPosition) const;
	/** @return Corner and size in this widget. */
	FBox2D GetPicture() const { return M_Picture; }
	/** The rim shows whether the camera is that of the film. */
	void SetShowsFilm(const bool bShowsFilm) { bM_ShowsFilm = bShowsFilm; }

	/** For whoever ends the builder: a level that opens keeps the player, and with it a small picture. */
	static void Restore(ULocalPlayer* Player);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;

private:
	FMargin M_Margins;
	FBox2D M_Picture = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
	bool bM_ShowsFilm = false;
};

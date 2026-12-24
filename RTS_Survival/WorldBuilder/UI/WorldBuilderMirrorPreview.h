// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"

#include "WorldBuilderMirrorPreview.generated.h"

class UTextureRenderTarget2D;

/**
 * @brief A small picture of the map for the mirror dialog. It shows either which part is copied, or the map as the copies
 * will make it, put together from pieces of the minimap's picture. North is up.
 */
UCLASS()
class UWorldBuilderMirrorPreview : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Call right after creating the widget.
	 * @param Picture The map from above.
	 * @param Starts Start positions to draw, from -1 to 1 of the map.
	 * @param bShowResult Shows the mirrored map; else the present one with the copied part bright.
	 */
	void InitPreview(UTextureRenderTarget2D* Picture, const FWorldBuilderMirrorOptions& Options,
	                 const TArray<FVector2D>& Starts, bool bShowResult);
	/** One for each start position. */
	void SetStartColors(TArray<FLinearColor>&& Colors) { M_StartColors = MoveTemp(Colors); }

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;

private:
	/** Draws the copied part of the picture where a copy puts it. */
	void PaintPiece(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer,
	                const FWorldBuilderMirrorMap& Map) const;
	void PaintOutline(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer,
	                  const FWorldBuilderMirrorMap& Map, const FLinearColor& Color, float Width) const;
	void PaintStarts(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;

	UPROPERTY()
	FSlateBrush M_Brush;

	TArray<FVector2D> M_Shape;
	TArray<FWorldBuilderMirrorMap> M_Maps;
	TArray<FVector2D> M_Starts;
	TArray<FLinearColor> M_StartColors;
	bool bM_ShowResult = false;
	// Without ground or objects the mirrored map looks as it does now.
	bool bM_ChangesPicture = true;
};

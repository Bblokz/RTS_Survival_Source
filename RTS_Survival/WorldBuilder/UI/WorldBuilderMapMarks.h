// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"

#include "WorldBuilderMapMarks.generated.h"

class UTexture2D;
class UWorldBuilderEditor;

/**
 * @brief What the builder draws over the map with a fixed size on the screen: the names of the start positions, the
 * arrows of the move gizmo, the marquee, the bucket at the mouse and the keys that turn the object at the mouse.
 */
UCLASS()
class UWorldBuilderMapMarks : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call right after creating the widget. */
	void InitMarks(UWorldBuilderEditor* Editor, UTexture2D* Bucket);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;

private:
	/** Where the drawing goes; it saves every function the same four parameters. */
	struct FCanvas
	{
		const FGeometry& Geometry;
		FSlateWindowElementList& Elements;
		int32 Layer;
	};

	void PaintStartNames(const FCanvas& Canvas) const;
	void PaintArc(const FCanvas& Canvas, const TArray<FVector>& Arc, const FLinearColor& Color, float Width) const;
	void PaintBlock(const FCanvas& Canvas, const FVector2D& Center, const FLinearColor& Color, double Size) const;
	void PaintLines(const FCanvas& Canvas, const TArray<FVector2D>& Points, const FLinearColor& Color, float Width) const;
	void PaintGizmo(const FCanvas& Canvas) const;
	void PaintArrow(const FCanvas& Canvas, const FVector2D& From, const FVector2D& To, const FLinearColor& Color, float Width) const;
	void PaintMarquee(const FCanvas& Canvas) const;
	void PaintBucket(const FCanvas& Canvas) const;
	/** The keys < and > on both sides of the object that is being placed, never over it. */
	void PaintTurnKeys(const FCanvas& Canvas) const;
	/** @param Center Middle of the plate. */
	void PaintPlate(const FCanvas& Canvas, const FText& Text, const FVector2D& Center, int32 TextSize,
	                const FLinearColor& Color) const;
	bool Project(const FVector& World, FVector2D& OutPlace) const;
	/** @return A place on the screen in pixels, as a place on this widget. */
	FVector2D FromPixels(const FVector2D& Pixels) const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	FSlateBrush M_Bucket;
};

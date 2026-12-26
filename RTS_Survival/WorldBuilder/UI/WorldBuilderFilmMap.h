// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmHandles.h"

#include "WorldBuilderFilmMap.generated.h"

class UTextureRenderTarget2D;
class UWorldBuilderEditor;

/**
 * @brief The small map of the cutting room: the cameras of the open film with their numbers and the way that each of them goes. They can
 * be dragged; a click beside them moves the camera there. North is up.
 */
UCLASS()
class UWorldBuilderFilmMap : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call right after creating the widget. @param Picture The map from above, as the overview of the builder has it. */
	void InitMap(UWorldBuilderEditor& Editor, UTextureRenderTarget2D* Picture);
	bool GetIsDragging() const { return M_Held.IsSet(); }
	/** Puts back what the mouse holds. */
	void CancelDrag();

	// A camera or an effect was clicked.
	TFunction<void(const FWorldBuilderFilmHandle&)> OnPick;
	// It is being dragged.
	TFunction<void(const FWorldBuilderFilmHandle&)> OnMoved;
	// The player clicked beside them, at this place of the map.
	TFunction<void(const FVector2D&)> OnLook;

protected:
	virtual void NativeOnInitialized() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

private:
	bool GetIsReady() const;
	double GetExtentCm() const;
	FVector2D GetOnWidget(const FVector2D& Place, const FVector2D& Size) const;
	FVector2D GetOnMap(const FVector2D& OnWidget, const FVector2D& Size) const;
	void MoveHeld(const FVector2D& Place, bool bIsFinal);
	void PaintPaths(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	void PaintHandle(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, const FWorldBuilderFilmHandle& Handle) const;
	/** Where the camera stands, and what it looks at. */
	void PaintLook(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, const FWorldBuilderFilmHandle& Handle) const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	FSlateBrush M_Brush;

	// What the mouse holds, and where that was.
	TOptional<FWorldBuilderFilmHandle> M_Held;
	FVector2D M_Offset = FVector2D::ZeroVector;
	bool bM_HasMoved = false;
	bool bM_IsLooking = false;
};

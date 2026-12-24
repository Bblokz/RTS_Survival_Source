// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"

#include "WorldBuilderMinimap.generated.h"

class ASceneCapture2D;
class AWorldBuilderCameraPawn;
class UTextureRenderTarget2D;
class UWorldBuilderEditor;
struct FWorldBuilderPoint;

/**
 * @brief The whole map from above, with the ground that the camera sees and the starts drawn on it. A click or drag moves
 * the camera. It takes a new picture shortly after the map changed, never during a stroke. North is up.
 */
UCLASS()
class UWorldBuilderMinimap : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call right after creating the widget. */
	void InitMinimap(UWorldBuilderEditor& Editor);
	/** Takes a new picture soon. */
	void RequestPicture() { bM_IsPictureOld = true; }
	/** @return The map from above, north up; it stays the same texture. */
	UTextureRenderTarget2D* GetPicture() const { return M_Picture; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	bool GetIsValidEditor() const;
	bool GetIsValidCamera() const;
	void MakeCamera();
	void TakePicture();
	AWorldBuilderCameraPawn* GetView() const;
	void MoveView(const FGeometry& Geometry, const FVector2D& ScreenPosition) const;
	FVector2D GetPointOnWidget(const FVector2D& Position, const FVector2D& Size) const;
	/** @return The corners of the ground on the screen, or nothing without a camera. */
	TArray<FVector2D> FindSeenGround() const;
	void PaintView(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	/** The dotted lines between the sides while mirroring is on. */
	void PaintMirrorLines(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	void PaintStarts(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	void PaintPoints(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	void PaintRegion(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, const FWorldBuilderPoint& Region) const;
	/** Draws a square with a dark rim; uses two layers. */
	static void PaintMark(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, const FVector2D& Center,
	                      float Side, const FLinearColor& Color);

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> M_Picture = nullptr;

	UPROPERTY()
	TObjectPtr<ASceneCapture2D> M_Camera = nullptr;

	UPROPERTY()
	FSlateBrush M_Brush;

	double M_NextPictureSeconds = 0.0;
	// The exposure of the picture settles over a few captures.
	int32 M_CapturesLeft = 0;
	bool bM_IsPictureOld = true;
};

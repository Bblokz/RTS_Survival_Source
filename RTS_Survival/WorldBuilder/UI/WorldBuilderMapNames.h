// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"

#include "WorldBuilderMapNames.generated.h"

class UWorldBuilderEditor;

/** @brief Writes the names of points and enemy forces on the map. It fills the screen and lies under all panels. */
UCLASS()
class UWorldBuilderMapNames : public UUserWidget
{
	GENERATED_BODY()

public:
	using FGetName = TFunction<FText(int32 Key)>;

	/** Call right after creating the widget. */
	void InitNames(UWorldBuilderEditor* Editor, FGetName GetPointName, FGetName GetGroupName);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;

private:
	void PaintNames(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	void PaintName(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, const FText& Name,
	               const FVector2D& Position, double HeightCm) const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	FGetName M_GetPointName;
	FGetName M_GetGroupName;
};

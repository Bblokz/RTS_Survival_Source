// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"

#include "WorldBuilderMapNames.generated.h"

class UWorldBuilderEditor;
struct FWorldBuilderMission;

/** @brief Writes the names of points and enemy forces on the map. It fills the screen and lies under all panels. */
UCLASS()
class UWorldBuilderMapNames : public UUserWidget
{
	GENERATED_BODY()

public:
	using FGetName = TFunction<FText(int32 Key)>;

	/** Call right after creating the widget. */
	void InitNames(UWorldBuilderEditor* Editor, FGetName GetPointName, FGetName GetGroupName);
	/** @return The lines below the name of a point: the triggers that use it, and how many more there are. */
	static TArray<FText> ListTriggerLines(const FWorldBuilderMission& Mission, const TArray<int32>& Triggers);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;

private:
	void PaintNames(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer) const;
	/** @param Triggers Smaller lines below the name. */
	void PaintName(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer, const FText& Name,
	               const FVector2D& Position, double HeightCm, const TArray<FText>& Triggers = {}) const;
	/** @return The lines for a point, from what was found when the map last changed. */
	const TArray<FText>& FindTriggers(int32 PointKey) const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	// The triggers of each point. Looking for them in every line of every trigger is too much work for each frame.
	mutable TMap<int32, TArray<FText>> M_Triggers;
	mutable uint32 M_FoundAt = MAX_uint32;

	FGetName M_GetPointName;
	FGetName M_GetGroupName;
};

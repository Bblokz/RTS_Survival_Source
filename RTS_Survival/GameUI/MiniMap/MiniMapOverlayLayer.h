// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Widgets/SLeafWidget.h"
#include "MiniMapOverlayLayer.generated.h"

class UW_MiniMap;

/** Slate side of UMiniMapOverlayLayer: paints its owner's map overlays at this widget's place in the tree. */
class SMiniMapOverlayLayer : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMiniMapOverlayLayer)
		{
		}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void SetOwnerMiniMap(UW_MiniMap* const OwnerMiniMap);

	virtual int32 OnPaint(const FPaintArgs& Args,
	                      const FGeometry& AllottedGeometry,
	                      const FSlateRect& MyCullingRect,
	                      FSlateWindowElementList& OutDrawElements,
	                      int32 LayerId,
	                      const FWidgetStyle& InWidgetStyle,
	                      bool bParentEnabled) const override;

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }

private:
	TWeakObjectPtr<UW_MiniMap> M_OwnerMiniMap;
};

/**
 * @brief Place this in W_BP_MiniMap between the map image and the glass so the unit icons, pings and routes sit
 * under the glass pane and border. Fill the whole minimap; UW_MiniMap finds it by name (MapOverlayLayer).
 * Without it the minimap paints its overlays on top of all its children (the old behaviour).
 */
UCLASS()
class RTS_SURVIVAL_API UMiniMapOverlayLayer : public UWidget
{
	GENERATED_BODY()

public:
	void SetOwnerMiniMap(UW_MiniMap* const OwnerMiniMap);

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

#if WITH_EDITOR
	virtual const FText GetPaletteCategory() override;
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TSharedPtr<SMiniMapOverlayLayer> M_SlateLayer;

	UPROPERTY()
	TWeakObjectPtr<UW_MiniMap> M_OwnerMiniMap;
};

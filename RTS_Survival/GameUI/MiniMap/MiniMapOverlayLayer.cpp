// Copyright (C) Bas Blokzijl - All rights reserved.
#include "MiniMapOverlayLayer.h"

#include "W_MiniMap.h"

void SMiniMapOverlayLayer::Construct(const FArguments& InArgs)
{
	SetCanTick(false);
	// Icons and pings move every frame; never cache this layer's paint.
	ForceVolatile(true);
}

void SMiniMapOverlayLayer::SetOwnerMiniMap(UW_MiniMap* const OwnerMiniMap)
{
	M_OwnerMiniMap = OwnerMiniMap;
}

int32 SMiniMapOverlayLayer::OnPaint(const FPaintArgs& Args,
                                    const FGeometry& AllottedGeometry,
                                    const FSlateRect& MyCullingRect,
                                    FSlateWindowElementList& OutDrawElements,
                                    int32 LayerId,
                                    const FWidgetStyle& InWidgetStyle,
                                    bool bParentEnabled) const
{
	const UW_MiniMap* const OwnerMiniMap = M_OwnerMiniMap.Get();
	if (OwnerMiniMap == nullptr)
	{
		return LayerId;
	}
	return OwnerMiniMap->PaintMapOverlays(AllottedGeometry, OutDrawElements, LayerId);
}

void UMiniMapOverlayLayer::SetOwnerMiniMap(UW_MiniMap* const OwnerMiniMap)
{
	M_OwnerMiniMap = OwnerMiniMap;
	if (M_SlateLayer.IsValid())
	{
		M_SlateLayer->SetOwnerMiniMap(OwnerMiniMap);
	}
}

void UMiniMapOverlayLayer::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	M_SlateLayer.Reset();
}

#if WITH_EDITOR
const FText UMiniMapOverlayLayer::GetPaletteCategory()
{
	return NSLOCTEXT("MiniMap", "MiniMapPaletteCategory", "RTS MiniMap");
}
#endif

TSharedRef<SWidget> UMiniMapOverlayLayer::RebuildWidget()
{
	M_SlateLayer = SNew(SMiniMapOverlayLayer);
	M_SlateLayer->SetOwnerMiniMap(M_OwnerMiniMap.Get());
	return M_SlateLayer.ToSharedRef();
}

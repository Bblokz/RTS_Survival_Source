// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MiniMapPulsePainter.h"

#include "Components/Image.h"
#include "Engine/World.h"
#include "Layout/Clipping.h"
#include "Rendering/DrawElements.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTSMiniMapPulseSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/W_MiniMap.h"

namespace MiniMapPulsePrivate
{
	constexpr float IconSize = 28.f;
	constexpr float TacticalScale = 1.6f;
	constexpr int32 LayerCount = 3;

	struct FPulseCanvas
	{
		const FGeometry& Geometry;
		FSlateWindowElementList& Elements;
		int32 FirstLayer;
		float Scale;
	};

	void DrawRing(const FPulseCanvas& Canvas, const FVector2D& Center, const float Progress, FLinearColor Color)
	{
		constexpr int32 Segments = 48;
		constexpr float StartRadius = IconSize * 0.6f;
		constexpr float EndRadius = 46.f;
		constexpr float LineWidth = 2.f;
		constexpr float BorderWidth = 4.f;
		constexpr float BorderOpacity = 0.55f;
		const float Radius = Canvas.Scale * FMath::Lerp(StartRadius, EndRadius, Progress);
		TArray<FVector2f> Points;
		Points.Reserve(Segments + 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Angle = UE_TWO_PI * Index / Segments;
			Points.Add(FVector2f(Center) + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
		}
		Color.A *= 1.f - FMath::Square(Progress);
		const FLinearColor Border(0.f, 0.f, 0.f, Color.A * BorderOpacity);
		const FPaintGeometry PaintGeometry = Canvas.Geometry.ToPaintGeometry();
		FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.FirstLayer, PaintGeometry, Points,
		                            ESlateDrawEffect::None, Border, true, BorderWidth * Canvas.Scale);
		FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.FirstLayer + 1, PaintGeometry, MoveTemp(Points),
		                            ESlateDrawEffect::None, Color, true, LineWidth * Canvas.Scale);
	}

	void DrawPulse(const FPulseCanvas& Canvas, const FVector2D& Center, const FRTSMiniMapPulse& Pulse, const float Age)
	{
		constexpr int32 RingCount = 3;
		constexpr float Stagger = 0.45f;
		constexpr float Travel = FRTSMiniMapPulse::LifetimeSeconds - (RingCount - 1) * Stagger;
		constexpr float FadeSeconds = 0.45f;
		for (int32 Ring = 0; Ring < RingCount; ++Ring)
		{
			const float Progress = (Age - Ring * Stagger) / Travel;
			if (Progress >= 0.f && Progress < 1.f)
			{
				DrawRing(Canvas, Center, Progress, Pulse.RingColor);
			}
		}

		if (not IsValid(Pulse.Icon.GetResourceObject()))
		{
			return;
		}
		const FVector2D Size(IconSize * Canvas.Scale, IconSize * Canvas.Scale);
		const FSlateLayoutTransform Offset(Center - Size * 0.5);
		const float Alpha = FMath::Clamp((FRTSMiniMapPulse::LifetimeSeconds - Age) / FadeSeconds, 0.f, 1.f);
		FSlateDrawElement::MakeBox(Canvas.Elements, Canvas.FirstLayer + LayerCount - 1,
		                          Canvas.Geometry.ToPaintGeometry(Size, Offset), &Pulse.Icon,
		                          ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Alpha));
	}
}

int32 FMiniMapPulsePainter::Paint(const UW_MiniMap& Map,
                                 const FGeometry& Geometry, const bool bIsTacticalMap,
                                 FSlateWindowElementList& Elements, const int32 LayerId)
{
	using namespace MiniMapPulsePrivate;
	const UWorld* const World = Map.GetWorld();
	if (not IsValid(World))
	{
		return LayerId;
	}
	URTSMiniMapPulseSubsystem* const Subsystem = World->GetSubsystem<URTSMiniMapPulseSubsystem>();
	if (not IsValid(Subsystem))
	{
		return LayerId;
	}
	const double Now = World->GetRealTimeSeconds();
	const TArray<FRTSMiniMapPulse>& Pulses = Subsystem->GetActivePulses(Now);
	if (Pulses.IsEmpty())
	{
		return LayerId;
	}
	const AFowManager* const FowManager = Map.GetIsValidFowManager();
	const UImage* const MapImage = Map.GetIsValidMiniMapImg();
	if (not IsValid(FowManager) || not IsValid(MapImage))
	{
		return LayerId;
	}
	const FGeometry& MapGeometry = MapImage->GetPaintSpaceGeometry();
	const FVector2D MapSize = MapGeometry.GetLocalSize();
	if (MapSize.X <= 0.0 || MapSize.Y <= 0.0)
	{
		return LayerId;
	}

	const FPulseCanvas Canvas{Geometry, Elements, LayerId + 1, bIsTacticalMap ? TacticalScale : 1.f};
	Elements.PushClip(FSlateClippingZone(MapGeometry));
	for (const FRTSMiniMapPulse& Pulse : Pulses)
	{
		FVector2D UV;
		if (not FowManager->GetMiniMapUVFromWorldLocation(Pulse.WorldLocation, UV))
		{
			continue;
		}
		const FVector2D Center = Geometry.AbsoluteToLocal(MapGeometry.LocalToAbsolute(UV * MapSize));
		DrawPulse(Canvas, Center, Pulse, static_cast<float>(Now - Pulse.StartSeconds));
	}
	Elements.PopClip();
	return LayerId + LayerCount;
}

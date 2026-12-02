// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MiniMapRouteHighlightPainter.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/World.h"
#include "Layout/Clipping.h"
#include "Rendering/DrawElements.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MiniMap/RouteHighlights/RTSMiniMapRouteHighlightSubsystem.h"

namespace MiniMapRouteHighlightConstants
{
	// Glow, line and head each take a layer.
	constexpr int32 LayerCount = 3;

	constexpr float TacticalMapThicknessScale = 1.6f;

	// A wide faint line under the route line fakes a glow without a texture.
	constexpr float GlowThicknessScale = 2.8f;
	constexpr float GlowOpacity = 0.35f;

	// The tip of the growing line: a disc lifted towards white.
	constexpr float HeadDiameterScale = 3.2f;
	constexpr float HeadWhiteBlend = 0.6f;

	constexpr float DrawEaseExponent = 2.f;
}

namespace MiniMapRouteHighlightPrivate
{
	const URTSMiniMapRouteHighlightSubsystem* FindSubsystem(const UWorld* World)
	{
		return IsValid(World) ? World->GetSubsystem<URTSMiniMapRouteHighlightSubsystem>() : nullptr;
	}

	FLinearColor WithOpacity(const FLinearColor& Color, const float Opacity)
	{
		FLinearColor Result = Color;
		Result.A *= Opacity;
		return Result;
	}
}

bool FMiniMapRouteHighlightPainter::GetHasHighlights(const UWorld* World)
{
	const URTSMiniMapRouteHighlightSubsystem* const Subsystem = MiniMapRouteHighlightPrivate::FindSubsystem(World);
	return IsValid(Subsystem) && not Subsystem->GetHighlights().IsEmpty();
}

int32 FMiniMapRouteHighlightPainter::Paint(const UWorld* World, const AFowManager& FowManager,
                                           const FGeometry& MiniMapGeometry, const FGeometry& AllottedGeometry,
                                           const bool bIsTacticalMap, FSlateWindowElementList& OutDrawElements,
                                           const int32 LayerId)
{
	using namespace MiniMapRouteHighlightConstants;
	const URTSMiniMapRouteHighlightSubsystem* const Subsystem = MiniMapRouteHighlightPrivate::FindSubsystem(World);
	if (not IsValid(Subsystem) || Subsystem->GetHighlights().IsEmpty())
	{
		return LayerId;
	}
	const double MapSize = FowManager.GetMapExtent() * 2.0;
	if (MapSize <= 0.0 || MiniMapGeometry.GetLocalSize().X <= 0.f || MiniMapGeometry.GetLocalSize().Y <= 0.f)
	{
		return LayerId;
	}
	const FVector2D MapOrigin(FowManager.GetActorLocation());
	const float ThicknessScale = bIsTacticalMap ? TacticalMapThicknessScale : 1.f;
	const double NowSeconds = Subsystem->GetRealTimeSeconds();

	// Convoy routes start and end at (or past) the map edge; clip to the map image so the line never crosses the
	// frame around it.
	OutDrawElements.PushClip(FSlateClippingZone(MiniMapGeometry));
	for (const FRTSMiniMapRouteHighlight& Highlight : Subsystem->GetHighlights())
	{
		const float AgeSeconds = static_cast<float>(NowSeconds - Highlight.M_SpawnRealTimeSeconds);
		if (AgeSeconds < 0.f || AgeSeconds > Highlight.GetLifetimeSeconds())
		{
			continue;
		}
		PaintHighlight(Highlight, AgeSeconds, MapOrigin, MapSize, ThicknessScale, MiniMapGeometry, AllottedGeometry,
		               OutDrawElements, LayerId + 1);
	}
	OutDrawElements.PopClip();
	return LayerId + LayerCount;
}

void FMiniMapRouteHighlightPainter::PaintHighlight(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds,
                                                   const FVector2D& MapOrigin, const double MapSize,
                                                   const float ThicknessScale, const FGeometry& MiniMapGeometry,
                                                   const FGeometry& AllottedGeometry,
                                                   FSlateWindowElementList& OutDrawElements, const int32 LayerId)
{
	using namespace MiniMapRouteHighlightConstants;
	const float Opacity = GetOpacity(Highlight, AgeSeconds);
	const float DrawnFraction = GetDrawnFraction(Highlight, AgeSeconds);
	if (Opacity <= 0.f || DrawnFraction <= 0.f)
	{
		return;
	}
	const TArray<FVector2D> DrawnWorldPoints = GetDrawnWorldPoints(Highlight,
	                                                               Highlight.GetTotalLength() * DrawnFraction);
	if (DrawnWorldPoints.Num() < 2)
	{
		return;
	}
	TArray<FVector2f> LocalPoints = ToLocal(DrawnWorldPoints, MapOrigin, MapSize, MiniMapGeometry, AllottedGeometry);
	const FVector2f HeadInWidget = LocalPoints.Last();
	const float Thickness = Highlight.M_Thickness * ThicknessScale;
	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, LocalPoints, ESlateDrawEffect::None,
	                             MiniMapRouteHighlightPrivate::WithOpacity(Highlight.M_Color, Opacity * GlowOpacity),
	                             true, Thickness * GlowThicknessScale);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeometry, MoveTemp(LocalPoints),
	                             ESlateDrawEffect::None,
	                             MiniMapRouteHighlightPrivate::WithOpacity(Highlight.M_Color, Opacity), true,
	                             Thickness);
	if (DrawnFraction >= 1.f)
	{
		return;
	}
	FLinearColor HeadColor = FMath::Lerp(Highlight.M_Color, FLinearColor::White, HeadWhiteBlend);
	HeadColor.A = Highlight.M_Color.A * Opacity;
	PaintHead(HeadInWidget, Thickness * HeadDiameterScale, HeadColor, AllottedGeometry, OutDrawElements, LayerId + 2);
}

TArray<FVector2D> FMiniMapRouteHighlightPainter::GetDrawnWorldPoints(const FRTSMiniMapRouteHighlight& Highlight,
                                                                     const double DrawnLength)
{
	const TArray<FVector2D>& Points = Highlight.M_WorldPoints;
	const TArray<double>& DistancesAlong = Highlight.M_DistancesAlong;
	TArray<FVector2D> DrawnPoints;
	if (Points.Num() < 2 || DistancesAlong.Num() != Points.Num())
	{
		return DrawnPoints;
	}
	DrawnPoints.Reserve(Points.Num());
	DrawnPoints.Add(Points[0]);
	for (int32 PointIndex = 1; PointIndex < Points.Num(); ++PointIndex)
	{
		if (DistancesAlong[PointIndex] < DrawnLength)
		{
			DrawnPoints.Add(Points[PointIndex]);
			continue;
		}
		// The tip lies on this segment.
		const double SegmentLength = DistancesAlong[PointIndex] - DistancesAlong[PointIndex - 1];
		const double SegmentAlpha = SegmentLength > 0.0
			                            ? (DrawnLength - DistancesAlong[PointIndex - 1]) / SegmentLength
			                            : 1.0;
		DrawnPoints.Add(FMath::Lerp(Points[PointIndex - 1], Points[PointIndex], FMath::Clamp(SegmentAlpha, 0.0, 1.0)));
		break;
	}
	return DrawnPoints;
}

float FMiniMapRouteHighlightPainter::GetDrawnFraction(const FRTSMiniMapRouteHighlight& Highlight,
                                                      const float AgeSeconds)
{
	if (Highlight.M_DrawSeconds <= 0.f)
	{
		return 1.f;
	}
	const float LinearFraction = FMath::Clamp(AgeSeconds / Highlight.M_DrawSeconds, 0.f, 1.f);
	return FMath::InterpEaseOut(0.f, 1.f, LinearFraction, MiniMapRouteHighlightConstants::DrawEaseExponent);
}

float FMiniMapRouteHighlightPainter::GetOpacity(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds)
{
	const float SecondsLeft = Highlight.GetLifetimeSeconds() - AgeSeconds;
	return FMath::Clamp(SecondsLeft / RTSMiniMapRouteHighlightConstants::FadeOutSeconds, 0.f, 1.f);
}

void FMiniMapRouteHighlightPainter::PaintHead(const FVector2f& HeadInWidget, const float Diameter,
                                              const FLinearColor& Color, const FGeometry& AllottedGeometry,
                                              FSlateWindowElementList& OutDrawElements, const int32 LayerId)
{
	// Fully rounded white box, tinted per draw.
	static const FSlateRoundedBoxBrush HeadBrush(FLinearColor::White);
	const FVector2D HeadSize(Diameter, Diameter);
	const FVector2D TopLeft = FVector2D(HeadInWidget) - HeadSize * 0.5;
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
	                           AllottedGeometry.ToPaintGeometry(HeadSize, FSlateLayoutTransform(TopLeft)), &HeadBrush,
	                           ESlateDrawEffect::None, Color);
}

TArray<FVector2f> FMiniMapRouteHighlightPainter::ToLocal(const TArray<FVector2D>& WorldPoints,
                                                         const FVector2D& MapOrigin, const double MapSize,
                                                         const FGeometry& MiniMapGeometry,
                                                         const FGeometry& AllottedGeometry)
{
	// The same mapping as AFowManager::GetMiniMapUVFromWorldLocation, without its rejection of off-map points
	// (the clip zone cuts the line at the map edge instead).
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	TArray<FVector2f> LocalPoints;
	LocalPoints.Reserve(WorldPoints.Num());
	for (const FVector2D& WorldPoint : WorldPoints)
	{
		const FVector2D UV = (WorldPoint - MapOrigin) / MapSize + FVector2D(0.5, 0.5);
		const FVector2D Absolute = MiniMapGeometry.LocalToAbsolute(UV * MiniMapSize);
		LocalPoints.Add(FVector2f(AllottedGeometry.AbsoluteToLocal(Absolute)));
	}
	return LocalPoints;
}

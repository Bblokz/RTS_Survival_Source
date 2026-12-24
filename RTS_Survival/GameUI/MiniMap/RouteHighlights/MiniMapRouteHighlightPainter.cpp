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
	constexpr float EraseEaseExponent = 2.f;

	// The last share of the wipe in which the whole highlight fades to nothing.
	constexpr float EraseFadeShare = 0.35f;

	// While held, a light pulse runs from the start to the end of the route this often (real seconds per run).
	constexpr float PulseRunSeconds = 1.8f;
	constexpr float PulseDiameterScale = 2.6f;
	constexpr float PulseWhiteBlend = 0.75f;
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
		if (not Highlight.GetHasStarted())
		{
			// First paint of any map since it was added: its animation starts now, not behind a hidden HUD.
			Highlight.M_StartRealTimeSeconds = NowSeconds;
		}
		const float AgeSeconds = static_cast<float>(NowSeconds - Highlight.M_StartRealTimeSeconds);
		if (AgeSeconds < 0.f || Highlight.GetHasExpired(NowSeconds))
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
	const float Opacity = Highlight.GetFollowsConvoy() ? 1.f : GetOpacity(Highlight, AgeSeconds);
	const float DrawnFraction = GetDrawnFraction(Highlight, AgeSeconds);
	const float ErasedFraction = Highlight.GetFollowsConvoy() ? 0.f : GetErasedFraction(Highlight, AgeSeconds);
	const double TotalLength = Highlight.GetTotalLength();
	// A hidden HUD can first paint well into the drive. Animate only the remaining road.
	const double Front = Highlight.M_FrontDistance;
	const double StartLength = Front + TotalLength * ErasedFraction;
	const double EndLength = FMath::Lerp(Front, TotalLength, static_cast<double>(DrawnFraction));
	if (Opacity <= 0.f || EndLength <= StartLength)
	{
		return;
	}
	const TArray<FVector2D> LitWorldPoints = GetLitWorldPoints(Highlight, StartLength, EndLength);
	if (LitWorldPoints.Num() < 2)
	{
		return;
	}
	TArray<FVector2f> LocalPoints = ToLocal(LitWorldPoints, MapOrigin, MapSize, MiniMapGeometry, AllottedGeometry);
	// The moving end: the tip while the line grows, the tail while it is wiped towards the exit.
	const bool bIsGrowing = DrawnFraction < 1.f;
	const bool bIsErasing = ErasedFraction > 0.f;
	const FVector2f MovingEndInWidget = bIsGrowing ? LocalPoints.Last() : LocalPoints[0];
	const float Thickness = Highlight.M_Thickness * ThicknessScale;
	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, LocalPoints, ESlateDrawEffect::None,
	                             MiniMapRouteHighlightPrivate::WithOpacity(Highlight.M_Color, Opacity * GlowOpacity),
	                             true, Thickness * GlowThicknessScale);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeometry, MoveTemp(LocalPoints),
	                             ESlateDrawEffect::None,
	                             MiniMapRouteHighlightPrivate::WithOpacity(Highlight.M_Color, Opacity), true,
	                             Thickness);
	if (bIsGrowing || bIsErasing)
	{
		FLinearColor HeadColor = FMath::Lerp(Highlight.M_Color, FLinearColor::White, HeadWhiteBlend);
		HeadColor.A = Highlight.M_Color.A * Opacity;
		PaintHead(MovingEndInWidget, Thickness * HeadDiameterScale, HeadColor, AllottedGeometry, OutDrawElements,
		          LayerId + 2);
		return;
	}
	float PulseFraction = 0.f;
	float PulseOpacity = 0.f;
	if (not GetPulse(Highlight, AgeSeconds, PulseFraction, PulseOpacity) || PulseOpacity <= 0.f)
	{
		return;
	}
	const double PulseDistance = FMath::Lerp(Front, TotalLength, static_cast<double>(PulseFraction));
	const TArray<FVector2D> PulseWorldPoint = {GetWorldPointAtDistance(Highlight, PulseDistance)};
	const TArray<FVector2f> PulseInWidget = ToLocal(PulseWorldPoint, MapOrigin, MapSize, MiniMapGeometry,
	                                                AllottedGeometry);
	FLinearColor PulseColor = FMath::Lerp(Highlight.M_Color, FLinearColor::White, PulseWhiteBlend);
	PulseColor.A = Highlight.M_Color.A * Opacity * PulseOpacity;
	PaintHead(PulseInWidget[0], Thickness * PulseDiameterScale, PulseColor, AllottedGeometry, OutDrawElements,
	          LayerId + 2);
}

TArray<FVector2D> FMiniMapRouteHighlightPainter::GetLitWorldPoints(const FRTSMiniMapRouteHighlight& Highlight,
                                                                   const double StartLength, const double EndLength)
{
	const TArray<FVector2D>& Points = Highlight.M_WorldPoints;
	const TArray<double>& DistancesAlong = Highlight.M_DistancesAlong;
	TArray<FVector2D> LitPoints;
	if (Points.Num() < 2 || DistancesAlong.Num() != Points.Num() || EndLength <= StartLength)
	{
		return LitPoints;
	}
	LitPoints.Reserve(Points.Num() + 1);
	LitPoints.Add(GetWorldPointAtDistance(Highlight, StartLength));
	for (int32 PointIndex = 1; PointIndex < Points.Num() - 1; ++PointIndex)
	{
		if (DistancesAlong[PointIndex] <= StartLength)
		{
			continue;
		}
		if (DistancesAlong[PointIndex] >= EndLength)
		{
			break;
		}
		LitPoints.Add(Points[PointIndex]);
	}
	LitPoints.Add(GetWorldPointAtDistance(Highlight, EndLength));
	return LitPoints;
}

FVector2D FMiniMapRouteHighlightPainter::GetWorldPointAtDistance(const FRTSMiniMapRouteHighlight& Highlight,
                                                                 const double Distance)
{
	const TArray<FVector2D>& Points = Highlight.M_WorldPoints;
	const TArray<double>& DistancesAlong = Highlight.M_DistancesAlong;
	if (Points.IsEmpty() || DistancesAlong.Num() != Points.Num())
	{
		return FVector2D::ZeroVector;
	}
	if (Distance <= 0.0)
	{
		return Points[0];
	}
	for (int32 PointIndex = 1; PointIndex < Points.Num(); ++PointIndex)
	{
		if (DistancesAlong[PointIndex] < Distance)
		{
			continue;
		}
		const double SegmentLength = DistancesAlong[PointIndex] - DistancesAlong[PointIndex - 1];
		const double SegmentAlpha = SegmentLength > 0.0
			                            ? (Distance - DistancesAlong[PointIndex - 1]) / SegmentLength
			                            : 1.0;
		return FMath::Lerp(Points[PointIndex - 1], Points[PointIndex], FMath::Clamp(SegmentAlpha, 0.0, 1.0));
	}
	return Points.Last();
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

float FMiniMapRouteHighlightPainter::GetErasedFraction(const FRTSMiniMapRouteHighlight& Highlight,
                                                       const float AgeSeconds)
{
	const float SecondsIntoErase = AgeSeconds - Highlight.M_DrawSeconds - Highlight.M_HoldSeconds;
	if (SecondsIntoErase <= 0.f)
	{
		return 0.f;
	}
	if (Highlight.M_EraseSeconds <= 0.f)
	{
		return 1.f;
	}
	const float LinearFraction = FMath::Clamp(SecondsIntoErase / Highlight.M_EraseSeconds, 0.f, 1.f);
	// Starts slowly and speeds up towards the exit, as if the line is pulled along the road.
	return FMath::InterpEaseIn(0.f, 1.f, LinearFraction, MiniMapRouteHighlightConstants::EraseEaseExponent);
}

float FMiniMapRouteHighlightPainter::GetOpacity(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds)
{
	const float SecondsLeft = Highlight.GetLifetimeSeconds() - AgeSeconds;
	const float FadeSeconds = Highlight.M_EraseSeconds * MiniMapRouteHighlightConstants::EraseFadeShare;
	if (FadeSeconds <= 0.f)
	{
		return SecondsLeft >= 0.f ? 1.f : 0.f;
	}
	return FMath::Clamp(SecondsLeft / FadeSeconds, 0.f, 1.f);
}

bool FMiniMapRouteHighlightPainter::GetPulse(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds,
                                             float& OutFraction, float& OutOpacity)
{
	const float SecondsIntoHold = AgeSeconds - Highlight.M_DrawSeconds;
	if (SecondsIntoHold < 0.f || SecondsIntoHold > Highlight.M_HoldSeconds)
	{
		return false;
	}
	OutFraction = FMath::Fractional(SecondsIntoHold / MiniMapRouteHighlightConstants::PulseRunSeconds);
	OutOpacity = FMath::Sin(OutFraction * UE_PI);
	return true;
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

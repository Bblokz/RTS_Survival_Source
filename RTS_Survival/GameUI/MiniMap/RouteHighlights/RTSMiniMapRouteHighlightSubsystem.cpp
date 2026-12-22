// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSMiniMapRouteHighlightSubsystem.h"

#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSMiniMapRouteHighlightPrivate
{
	// Points closer than this (cm, XY) to the previous one add nothing to the line.
	constexpr double MinPointSpacing = 1.0;
	constexpr float MinThickness = 0.5f;
}

bool URTSMiniMapRouteHighlightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool URTSMiniMapRouteHighlightSubsystem::AddRouteHighlight(const TArray<FVector>& WorldPoints,
                                                           const float DrawSeconds, const float HoldSeconds,
                                                           const FLinearColor& Color, const float Thickness,
                                                           const float EraseSeconds, const int32 ConvoyId,
                                                           const EConvoyHighlightLeg Leg)
{
	const float ClampedDrawSeconds = FMath::Max(DrawSeconds, 0.f);
	const float ClampedHoldSeconds = FMath::Max(HoldSeconds, 0.f);
	const float ClampedEraseSeconds = FMath::Max(EraseSeconds, 0.f);
	if (ConvoyId == INDEX_NONE && ClampedDrawSeconds + ClampedHoldSeconds + ClampedEraseSeconds <= 0.f)
	{
		RTSFunctionLibrary::ReportError("AddRouteHighlight needs a draw, hold or erase duration above zero.");
		return false;
	}
	FRTSMiniMapRouteHighlight NewHighlight;
	BuildRoutePolyline(WorldPoints, NewHighlight.M_WorldPoints, NewHighlight.M_DistancesAlong);
	if (NewHighlight.M_WorldPoints.Num() < 2)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("AddRouteHighlight needs at least two distinct route points (got %d points)."), WorldPoints.Num()));
		return false;
	}
	const double NowSeconds = GetRealTimeSeconds();
	RemoveExpiredHighlights(NowSeconds);
	NewHighlight.M_ConvoyId = ConvoyId;
	NewHighlight.M_Leg = Leg;
	NewHighlight.M_SpawnRealTimeSeconds = NowSeconds;
	NewHighlight.M_DrawSeconds = ClampedDrawSeconds;
	NewHighlight.M_HoldSeconds = ClampedHoldSeconds;
	NewHighlight.M_EraseSeconds = ClampedEraseSeconds;
	NewHighlight.M_Color = Color;
	NewHighlight.M_Thickness = FMath::Max(Thickness, RTSMiniMapRouteHighlightPrivate::MinThickness);
	M_Highlights.Add(MoveTemp(NewHighlight));
	return true;
}

double URTSMiniMapRouteHighlightSubsystem::GetRealTimeSeconds() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.0;
}

void URTSMiniMapRouteHighlightSubsystem::UpdateConvoyFront(const int32 ConvoyId, const double FrontDistance,
                                                       const EConvoyHighlightLeg Leg)
{
	for (FRTSMiniMapRouteHighlight& Highlight : M_Highlights)
	{
		if (Highlight.GetFollowsConvoy() && Highlight.M_ConvoyId == ConvoyId && Highlight.M_Leg == Leg)
		{
			Highlight.M_FrontDistance = FMath::Clamp(FrontDistance, 0.0, Highlight.GetTotalLength());
			return;
		}
	}
}

void URTSMiniMapRouteHighlightSubsystem::RemoveConvoyHighlight(const UWorld* World, const int32 ConvoyId,
                                                           const EConvoyHighlightLeg Leg)
{
	if (not IsValid(World) || ConvoyId == INDEX_NONE)
	{
		return;
	}
	URTSMiniMapRouteHighlightSubsystem* const Subsystem = World->GetSubsystem<URTSMiniMapRouteHighlightSubsystem>();
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->M_Highlights.RemoveAll([ConvoyId, Leg](const FRTSMiniMapRouteHighlight& Highlight)
	{
		return Highlight.M_ConvoyId == ConvoyId && (Leg == EConvoyHighlightLeg::Both || Highlight.M_Leg == Leg);
	});
}

bool FRTSMiniMapRouteHighlight::GetHasExpired(const double NowSeconds) const
{
	if (GetFollowsConvoy())
	{
		return false;
	}
	if (not GetHasStarted())
	{
		return NowSeconds - M_SpawnRealTimeSeconds > RTSMiniMapRouteHighlightConstants::MaxSecondsWaitingForFirstPaint;
	}
	return NowSeconds - M_StartRealTimeSeconds > GetLifetimeSeconds();
}

void URTSMiniMapRouteHighlightSubsystem::RemoveExpiredHighlights(const double NowSeconds)
{
	M_Highlights.RemoveAll([NowSeconds](const FRTSMiniMapRouteHighlight& Highlight)
	{
		return Highlight.GetHasExpired(NowSeconds);
	});
}

void URTSMiniMapRouteHighlightSubsystem::BuildRoutePolyline(const TArray<FVector>& WorldPoints,
                                                            TArray<FVector2D>& OutPoints,
                                                            TArray<double>& OutDistancesAlong)
{
	OutPoints.Reset(WorldPoints.Num());
	OutDistancesAlong.Reset(WorldPoints.Num());
	double DistanceAlong = 0.0;
	for (const FVector& WorldPoint : WorldPoints)
	{
		const FVector2D Point(WorldPoint);
		if (not OutPoints.IsEmpty())
		{
			const double SegmentLength = FVector2D::Distance(OutPoints.Last(), Point);
			if (SegmentLength < RTSMiniMapRouteHighlightPrivate::MinPointSpacing)
			{
				continue;
			}
			DistanceAlong += SegmentLength;
		}
		OutPoints.Add(Point);
		OutDistancesAlong.Add(DistanceAlong);
	}
}

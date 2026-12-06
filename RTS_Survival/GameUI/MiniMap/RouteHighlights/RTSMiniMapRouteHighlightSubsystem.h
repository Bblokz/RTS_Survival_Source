// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSMiniMapRouteHighlightSubsystem.generated.h"

namespace RTSMiniMapRouteHighlightConstants
{
	// Also the defaults of AEnemyConvoyRoute's RouteHighlight* properties: about 10 s on screen in all.
	constexpr float DefaultDrawSeconds = 3.f;
	constexpr float DefaultHoldSeconds = 5.5f;
	constexpr float DefaultEraseSeconds = 1.5f;
	constexpr float DefaultThickness = 3.f;
	// A highlight added while no map paints (camera tour, cinematic) starts on the first paint; it is dropped if no
	// map paints within this many real seconds.
	constexpr float MaxSecondsWaitingForFirstPaint = 60.f;
	inline const FLinearColor DefaultColor = FLinearColor(1.f, 0.45f, 0.08f, 1.f);
}

/** One lit route on the minimap; the painter derives the drawn part and opacity from its age alone. */
struct FRTSMiniMapRouteHighlight
{
	// World XY of the route, start to end, without repeated points.
	TArray<FVector2D> M_WorldPoints;

	// Route length from the start up to each point (same count as M_WorldPoints); the last entry is the full length.
	TArray<double> M_DistancesAlong;

	// Real time, so the animation takes as long on screen at any game speed.
	double M_SpawnRealTimeSeconds = 0.0;

	// Real time of the first paint of a map (minimap or tactical map); the age counts from here so the animation
	// is not spent behind a hidden HUD. Negative until then. Set by the painter, hence mutable.
	mutable double M_StartRealTimeSeconds = -1.0;

	float M_DrawSeconds = RTSMiniMapRouteHighlightConstants::DefaultDrawSeconds;
	float M_HoldSeconds = RTSMiniMapRouteHighlightConstants::DefaultHoldSeconds;
	float M_EraseSeconds = RTSMiniMapRouteHighlightConstants::DefaultEraseSeconds;
	FLinearColor M_Color = RTSMiniMapRouteHighlightConstants::DefaultColor;
	float M_Thickness = RTSMiniMapRouteHighlightConstants::DefaultThickness;

	float GetLifetimeSeconds() const { return M_DrawSeconds + M_HoldSeconds + M_EraseSeconds; }
	bool GetHasStarted() const { return M_StartRealTimeSeconds >= 0.0; }
	double GetTotalLength() const { return M_DistancesAlong.IsEmpty() ? 0.0 : M_DistancesAlong.Last(); }
};

/**
 * @brief Holds the route lines that light up on the minimap and tactical map: a line drawn from start to end over
 * DrawSeconds, held HoldSeconds with light pulses running towards the end, then wiped away from its start to its end
 * over EraseSeconds. The clock starts on the first paint of a map, so a highlight added during a camera tour plays
 * once the HUD is back. Add with AddRouteHighlight (UMissionBase::ShowRouteOnMiniMap, AEnemyConvoyRoute at each
 * convoy launch); UW_MiniMap paints them through FMiniMapRouteHighlightPainter.
 */
UCLASS()
class RTS_SURVIVAL_API URTSMiniMapRouteHighlightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/**
	 * @brief Starts a route highlight now; several can run at once (each convoy route adds its own).
	 * @param WorldPoints The route in world space, start to end (Z is ignored).
	 * @param DrawSeconds Real seconds the line takes to grow from start to end; 0 shows it whole at once.
	 * @param HoldSeconds Real seconds the full line stays afterwards, with pulses running along it.
	 * @param Color Line colour; alpha scales the whole line.
	 * @param Thickness Line thickness in minimap pixels (the tactical map draws it thicker).
	 * @param EraseSeconds Real seconds the line takes to wipe away from its start to its end; 0 ends it at once.
	 * @return False (reported) when the points give no route of some length or all durations are zero.
	 */
	bool AddRouteHighlight(const TArray<FVector>& WorldPoints, const float DrawSeconds, const float HoldSeconds,
	                       const FLinearColor& Color, const float Thickness,
	                       const float EraseSeconds = RTSMiniMapRouteHighlightConstants::DefaultEraseSeconds);

	// May hold expired highlights until the next add; check the age against the lifetime before drawing.
	// Not started highlights (GetHasStarted) are started by the painter on their first paint.
	const TArray<FRTSMiniMapRouteHighlight>& GetHighlights() const { return M_Highlights; }

	double GetRealTimeSeconds() const;

private:
	TArray<FRTSMiniMapRouteHighlight> M_Highlights;

	void RemoveExpiredHighlights(const double NowSeconds);

	/** @brief Keeps the route's XY points without (near) repeats, with the distance along the route of each. */
	static void BuildRoutePolyline(const TArray<FVector>& WorldPoints, TArray<FVector2D>& OutPoints,
	                               TArray<double>& OutDistancesAlong);
};

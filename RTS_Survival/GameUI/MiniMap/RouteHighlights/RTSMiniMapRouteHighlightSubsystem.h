// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSMiniMapRouteHighlightSubsystem.generated.h"

namespace RTSMiniMapRouteHighlightConstants
{
	// Also the defaults of UMissionBase::ShowRouteOnMiniMap and AEnemyConvoyRoute; UFUNCTION defaults must be literals.
	constexpr float DefaultDrawSeconds = 3.f;
	constexpr float DefaultHoldSeconds = 2.f;
	constexpr float DefaultThickness = 3.f;
	// After the hold the line fades out over this, so it stays fully lit for the whole hold.
	constexpr float FadeOutSeconds = 0.5f;
	inline const FLinearColor DefaultColor = FLinearColor(1.f, 0.45f, 0.08f, 1.f);
}

/** One lit route on the minimap; the painter derives the drawn length and opacity from its age alone. */
struct FRTSMiniMapRouteHighlight
{
	// World XY of the route, start to end, without repeated points.
	TArray<FVector2D> M_WorldPoints;

	// Route length from the start up to each point (same count as M_WorldPoints); the last entry is the full length.
	TArray<double> M_DistancesAlong;

	// Real time, so the animation takes as long on screen at any game speed.
	double M_SpawnRealTimeSeconds = 0.0;
	float M_DrawSeconds = RTSMiniMapRouteHighlightConstants::DefaultDrawSeconds;
	float M_HoldSeconds = RTSMiniMapRouteHighlightConstants::DefaultHoldSeconds;
	FLinearColor M_Color = RTSMiniMapRouteHighlightConstants::DefaultColor;
	float M_Thickness = RTSMiniMapRouteHighlightConstants::DefaultThickness;

	float GetLifetimeSeconds() const
	{
		return M_DrawSeconds + M_HoldSeconds + RTSMiniMapRouteHighlightConstants::FadeOutSeconds;
	}
	double GetTotalLength() const { return M_DistancesAlong.IsEmpty() ? 0.0 : M_DistancesAlong.Last(); }
};

/**
 * @brief Holds the route lines that light up on the minimap and tactical map: a line drawn from start to end over
 * DrawSeconds that then stays HoldSeconds and fades out (FadeOutSeconds). Add with AddRouteHighlight (UMissionBase::ShowRouteOnMiniMap,
 * AEnemyConvoyRoute at each convoy launch); UW_MiniMap paints them through FMiniMapRouteHighlightPainter.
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
	 * @param HoldSeconds Real seconds the full line stays afterwards; then it fades out over FadeOutSeconds.
	 * @param Color Line colour; alpha scales the whole line.
	 * @param Thickness Line thickness in minimap pixels (the tactical map draws it thicker).
	 * @return False (reported) when the points give no route of some length or both durations are zero.
	 */
	bool AddRouteHighlight(const TArray<FVector>& WorldPoints, const float DrawSeconds, const float HoldSeconds,
	                       const FLinearColor& Color, const float Thickness);

	// May hold expired highlights until the next add; check the age against the lifetime before drawing.
	const TArray<FRTSMiniMapRouteHighlight>& GetHighlights() const { return M_Highlights; }

	double GetRealTimeSeconds() const;

private:
	TArray<FRTSMiniMapRouteHighlight> M_Highlights;

	void RemoveExpiredHighlights(const double NowSeconds);

	/** @brief Keeps the route's XY points without (near) repeats, with the distance along the route of each. */
	static void BuildRoutePolyline(const TArray<FVector>& WorldPoints, TArray<FVector2D>& OutPoints,
	                               TArray<double>& OutDistancesAlong);
};

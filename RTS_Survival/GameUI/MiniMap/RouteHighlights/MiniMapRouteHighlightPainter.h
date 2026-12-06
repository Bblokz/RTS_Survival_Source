// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AFowManager;
class FSlateWindowElementList;
class UWorld;
struct FGeometry;
struct FRTSMiniMapRouteHighlight;

/**
 * @brief Paints the route highlights of URTSMiniMapRouteHighlightSubsystem for UW_MiniMap (minimap and tactical
 * map): each line grows from its start to its end, holds with light pulses running towards the end, then is wiped
 * away from its start to its end, clipped to the map image. The first paint starts a highlight's clock.
 */
class FMiniMapRouteHighlightPainter
{
public:
	/** @return True when the world has route highlights that may still be on screen. */
	static bool GetHasHighlights(const UWorld* World);

	/**
	 * @brief Draws the highlights in world space converted through the minimap image's geometry.
	 * @param World The game world (holds the route highlight subsystem).
	 * @param FowManager Gives the minimap's world square.
	 * @param MiniMapGeometry Paint-space geometry of the map image (the same space as AllottedGeometry).
	 * @param AllottedGeometry The widget's paint geometry.
	 * @param bIsTacticalMap Thicker lines on the tactical map.
	 * @param OutDrawElements Paint output.
	 * @param LayerId First layer to use.
	 * @return The next free layer.
	 */
	static int32 Paint(const UWorld* World, const AFowManager& FowManager, const FGeometry& MiniMapGeometry,
	                   const FGeometry& AllottedGeometry, const bool bIsTacticalMap,
	                   FSlateWindowElementList& OutDrawElements, const int32 LayerId);

private:
	/**
	 * @brief Draws one highlight at its current age: glow and line over the lit part of the route, a bright head on
	 * the moving end while it grows or is wiped, and pulses running towards the end while it is held.
	 * @param Highlight The route and its look.
	 * @param AgeSeconds Real seconds since the highlight started; within its lifetime.
	 * @param MapOrigin World XY of the minimap's centre.
	 * @param MapSize World width of the minimap square.
	 * @param ThicknessScale Multiplies the highlight's thickness (tactical map).
	 * @param MiniMapGeometry Paint-space geometry of the map image.
	 * @param AllottedGeometry The widget's paint geometry.
	 * @param OutDrawElements Paint output.
	 * @param LayerId Glow layer; the line and the head use the two layers above it.
	 */
	static void PaintHighlight(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds,
	                           const FVector2D& MapOrigin, const double MapSize, const float ThicknessScale,
	                           const FGeometry& MiniMapGeometry, const FGeometry& AllottedGeometry,
	                           FSlateWindowElementList& OutDrawElements, const int32 LayerId);

	/** @return World XY points of the route between two distances along it, both ends interpolated. */
	static TArray<FVector2D> GetLitWorldPoints(const FRTSMiniMapRouteHighlight& Highlight, const double StartLength,
	                                           const double EndLength);

	/** @return The world XY point at a distance along the route (clamped to the route). */
	static FVector2D GetWorldPointAtDistance(const FRTSMiniMapRouteHighlight& Highlight, const double Distance);

	/** @return 0..1 share of the route drawn at this age (eased, so the line settles onto its end). */
	static float GetDrawnFraction(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds);

	/** @return 0..1 share of the route wiped away from its start at this age (0 until the hold ends). */
	static float GetErasedFraction(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds);

	/** @return 0..1 opacity of the whole highlight: full until late in the wipe, then down to zero at its end. */
	static float GetOpacity(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds);

	/**
	 * @brief The pulse running along the held line.
	 * @param OutFraction 0..1 position of the pulse along the route.
	 * @param OutOpacity 0..1 brightness: it swells in after the start and dies out before the end.
	 * @return False outside the hold.
	 */
	static bool GetPulse(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds, float& OutFraction,
	                     float& OutOpacity);

	static void PaintHead(const FVector2f& HeadInWidget, const float Diameter, const FLinearColor& Color,
	                      const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements,
	                      const int32 LayerId);

	/**
	 * @brief World XY points to the widget's local space.
	 * @param WorldPoints Points in world XY (cm).
	 * @param MapOrigin World XY of the minimap's centre.
	 * @param MapSize World width of the minimap square.
	 * @param MiniMapGeometry Paint-space geometry of the map image (the same space as AllottedGeometry).
	 * @param AllottedGeometry The widget's paint geometry.
	 */
	static TArray<FVector2f> ToLocal(const TArray<FVector2D>& WorldPoints, const FVector2D& MapOrigin,
	                                 const double MapSize, const FGeometry& MiniMapGeometry,
	                                 const FGeometry& AllottedGeometry);
};

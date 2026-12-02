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
 * map): each line grows from its start to its end, holds and fades, clipped to the map image.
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
	 * @brief Draws one highlight at its current age: glow and line up to the drawn length, a bright head while growing.
	 * @param Highlight The route and its look.
	 * @param AgeSeconds Real seconds since the highlight was added; within its lifetime.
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

	/** @return World XY points of the route from its start up to DrawnLength, the last one interpolated. */
	static TArray<FVector2D> GetDrawnWorldPoints(const FRTSMiniMapRouteHighlight& Highlight, const double DrawnLength);

	/** @return 0..1 share of the route drawn at this age (eased, so the line settles onto its end). */
	static float GetDrawnFraction(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds);

	/** @return 0..1 opacity of the whole highlight: it fades out over the FadeOutSeconds after the hold. */
	static float GetOpacity(const FRTSMiniMapRouteHighlight& Highlight, const float AgeSeconds);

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

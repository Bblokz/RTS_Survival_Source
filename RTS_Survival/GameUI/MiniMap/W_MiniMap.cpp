// W_MiniMap.cpp
// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_MiniMap.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MiniMap/MiniMapOverlayLayer.h"
#include "RTS_Survival/GameUI/MiniMap/DirectionFinding/MiniMapDirectionFindingPainter.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSettings.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/MapObjectFilters/RTSMapObjectFilterSettings.h"
#include "RTS_Survival/GameUI/MiniMap/MapObjectFilters/RTSMapObjectFilterSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/Pulses/MiniMapPulsePainter.h"
#include "RTS_Survival/GameUI/MiniMap/RouteHighlights/MiniMapRouteHighlightPainter.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace MiniMapRotationConstants
{
	// Map U runs along world +X and V along +Y. At camera yaw 0 the view's right is world +Y, which an unturned map
	// draws pointing down; turning the map by (-90 - yaw) degrees (clockwise on screen) puts the view's right at
	// screen right and the view's forward at the top.
	constexpr float CameraYawToMapAngleOffsetDegrees = -90.0f;
	constexpr float AngleToleranceDegrees = 0.05f;
	constexpr float RefractionShareTolerance = 0.01f;
	// A square turned by 45 degrees needs 1/sqrt(2) of its size to fit its own frame.
	constexpr float ConstantFitScale = 0.70710678f;
	// Below this many UV units of mouse travel a drag does not move the camera again.
	constexpr double DragUVTolerance = 0.0005;
	// Same reach as the camera jump trace (ACameraPawn::HandleMiniMapClick).
	constexpr float GroundTraceHalfHeight = 10000.0f;
	const FVector2D RenderTransformPivotCentre(0.5, 0.5);
}

namespace MiniMapRoundConstants
{
	constexpr float MinZoom = 1.0f;
	constexpr float ZoomTolerance = 0.001f;
	constexpr double ViewCentreUVTolerance = 0.00001;
	// A mask radius this large never cuts anything (map UV runs 0..1).
	constexpr float RoundMaskOffRadius = 10.0f;
	// Screen pixels of soft edge on the round mask.
	constexpr float RoundMaskFeatherPixels = 1.25f;
	// Three squares turned by 30 degrees intersect to a 12-gon around the circle.
	constexpr int32 RoundClipSquareCount = 3;
	constexpr float RoundClipTurnDegrees = 30.0f;
	const FName InnerRadiusParameter(TEXT("InnerRadius"));
	const FName DialAngleParameter(TEXT("DialAngle"));
	const FName DialStartAngleParameter(TEXT("DialStartAngle"));
	const FName DialEndAngleParameter(TEXT("DialEndAngle"));
	const FName DialZoomStepsParameter(TEXT("ZoomSteps"));
	const FName DialZoomShareParameter(TEXT("ZoomShare"));
	const FName RoundMaskCenterParameter(TEXT("RoundMaskCenter"));
	const FName RoundMaskRadiusParameter(TEXT("RoundMaskRadius"));
	const FName RoundMaskFeatherParameter(TEXT("RoundMaskFeather"));
	const FName CameraFrameTopParameter(TEXT("P1P2"));
	const FName CameraFrameBottomParameter(TEXT("P3P4"));
	// Test and look-dev hooks: swap the glass materials without editing the widget.
	const TCHAR* const BorderMaterialCommandLineKey = TEXT("MiniMapBorderMaterial=");
	const TCHAR* const GlassPaneMaterialCommandLineKey = TEXT("MiniMapGlassPaneMaterial=");
}

namespace MiniMapCombatPingConstants
{
	constexpr float FadeInSeconds = 0.12f;
	constexpr float FadeOutSeconds = 0.6f;

	// Rings start just outside the core and slow down as they reach the full radius.
	constexpr float RippleStartRadiusShare = 0.2f;
	constexpr float RippleEaseExponent = 2.5f;
	constexpr float RippleStartThicknessScale = 1.6f;
	constexpr float RippleEndThicknessScale = 0.6f;

	// Brackets snap in from outside the ripples to just inside them (a lock-on), then turn slowly.
	constexpr int32 BracketCount = 4;
	constexpr float BracketArcDegrees = 50.f;
	constexpr float BracketLockOnSeconds = 0.35f;
	constexpr float BracketStartRadiusShare = 1.6f;
	constexpr float BracketRadiusShare = 0.62f;
	constexpr float BracketThicknessScale = 1.25f;
	constexpr float BracketLockOnEaseExponent = 3.f;

	constexpr float CoreDiameterShare = 0.32f;
	constexpr float CorePulseAmount = 0.18f;
	// The core is lifted towards white so it reads on red terrain and on red enemy icons.
	constexpr float CoreWhiteBlend = 0.4f;

	// Stacked discs of shrinking size fake a soft glow without a texture.
	constexpr int32 GlowDiscCount = 3;
	constexpr float GlowDiameterShare = 1.3f;

	constexpr int32 FullCircleSegments = 48;
	constexpr int32 MinArcSegments = 4;
	constexpr float FullCircleDegrees = 360.f;

	/** @return 0..1 opacity of the whole ping: a quick fade in and a slower fade out at the end of its lifetime. */
	float GetPingEnvelope(const float AgeSeconds, const float LifetimeSeconds)
	{
		const float FadeIn = FMath::Clamp(AgeSeconds / FadeInSeconds, 0.f, 1.f);
		const float FadeOut = FMath::Clamp((LifetimeSeconds - AgeSeconds) / FadeOutSeconds, 0.f, 1.f);
		return FadeIn * FadeOut;
	}

	void DrawArc(const FVector2D& Center, const float Radius, const float StartDegrees, const float ArcDegrees,
	             const float Thickness, const FLinearColor& Color, const FGeometry& AllottedGeometry,
	             FSlateWindowElementList& OutDrawElements, const int32 LayerId)
	{
		const int32 SegmentCount = FMath::Max(
			MinArcSegments, FMath::CeilToInt(FullCircleSegments * ArcDegrees / FullCircleDegrees));
		TArray<FVector2f> Points;
		Points.Reserve(SegmentCount + 1);
		for (int32 PointIndex = 0; PointIndex <= SegmentCount; ++PointIndex)
		{
			const float AngleRadians = FMath::DegreesToRadians(
				StartDegrees + ArcDegrees * PointIndex / static_cast<float>(SegmentCount));
			const FVector2D Direction(FMath::Cos(AngleRadians), FMath::Sin(AngleRadians));
			Points.Add(FVector2f(Center + Direction * Radius));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), MoveTemp(Points),
		                             ESlateDrawEffect::None, Color, true, Thickness);
	}
}

namespace MiniMapReinforcementsPingConstants
{
	constexpr float FillOpacity = 0.28f;
	// Space between the label and the ring, as a share of the label height.
	constexpr float TextPaddingShare = 0.6f;
	constexpr int32 TextOutlineSizePixels = 1;

	// One ring keeps leaving the circle so the spot catches the eye without hiding the label.
	constexpr float RipplePeriodSeconds = 1.5f;
	constexpr float RippleEndRadiusShare = 1.45f;
	constexpr float RippleEaseExponent = 2.f;
	constexpr float RippleOpacityShare = 0.7f;

	// The ring breathes slightly over the same period.
	constexpr float RingPulseAmount = 0.04f;
	constexpr float TextWhiteBlend = 0.75f;
}

namespace MiniMapOrderConstants
{
	constexpr float FillOpacity = 0.3f;
	// Space between the word and the ring at its start size, as a share of the word's height.
	constexpr float TextPaddingShare = 0.35f;
	constexpr int32 TextOutlineSizePixels = 1;
	constexpr float ExpandEaseExponent = 2.5f;
	constexpr float TextWhiteBlend = 0.85f;

	FText GetOrderText(const ERTSMapOrderKind Kind)
	{
		switch (Kind)
		{
		case ERTSMapOrderKind::RallyPoint:
			return NSLOCTEXT("MiniMap", "MapOrderRallyPoint", "Rally");
		case ERTSMapOrderKind::Move:
		default:
			return NSLOCTEXT("MiniMap", "MapOrderMove", "Move");
		}
	}
}

UImage* UW_MiniMap::GetIsValidMiniMapImg() const
{
	if (not IsValid(MiniMapImg))
	{
		RTSFunctionLibrary::ReportError("MiniMap widget could not provide valid MiniMapImage");
		return nullptr;
	}
	return MiniMapImg;
}

AFowManager* UW_MiniMap::GetIsValidFowManager() const
{
	if (IsValid(M_FowManager))
	{
		bM_HasReportedMissingFowManager = false;
		return M_FowManager;
	}

	if (not bM_HasReportedMissingFowManager)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			"M_FowManager",
			"GetIsValidFowManager",
			this);
		bM_HasReportedMissingFowManager = true;
	}
	return nullptr;
}

void UW_MiniMap::InitMiniMapRTs(const TObjectPtr<UTexture>& Active,
                                const TObjectPtr<UTexture>& Passive,
                                const TObjectPtr<UTexture>& Terrain,
                                const TObjectPtr<AFowManager>& FowManager)
{
	M_FowManager = FowManager;
	bM_HasReportedMissingFowManager = false;

	UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not Active || not Passive || not Terrain || not MiniMapImage || not GetIsValidFowManager())
	{
		return;
	}

	UMaterialInstanceDynamic* const DynamicMaterial = MiniMapImage->GetDynamicMaterial();
	if (not IsValid(DynamicMaterial))
	{
		RTSFunctionLibrary::ReportError("Could not get valid dynamic material for MiniMapImg\nSee UW_MiniMap::InitMiniMapRTs");
		return;
	}

	DynamicMaterial->SetTextureParameterValue(FName("Active"), Active);
	DynamicMaterial->SetTextureParameterValue(FName("Passive"), Passive);
	DynamicMaterial->SetTextureParameterValue(FName("Terrain"), Terrain);
	RefreshCustomMiniMapIconBrushes();
	ApplyGlassSettings();
}

void UW_MiniMap::SetGlassSettings(const FMiniMapGlassSettings& NewGlassSettings)
{
	M_GlassSettings = NewGlassSettings;
	ApplyGlassSettings();
}

void UW_MiniMap::NativePreConstruct()
{
	Super::NativePreConstruct();

	// Also runs in the UMG designer, so edits to the glass settings preview live.
	EnsureGlassOverlayMaterial();
	ApplyGlassSettings();
}

void UW_MiniMap::NativeConstruct()
{
	Super::NativeConstruct();

	ForceVolatile(true);
	SetClipping(EWidgetClipping::ClipToBoundsAlways);
	// The turned map leaves the frame corners open; the widget itself must take clicks there, or they fall through
	// to the world behind the HUD.
	if (GetVisibility() == ESlateVisibility::SelfHitTestInvisible)
	{
		SetVisibility(ESlateVisibility::Visible);
	}
	M_MinimapIconBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	EnsureGlassOverlayMaterial();
	ApplyGlassSettings();
	if (IsValid(MiniMapImg))
	{
		MiniMapImg->SetRenderTransformPivot(MiniMapRotationConstants::RenderTransformPivotCentre);
	}
	SetupRoundElements();
	UpdateMapRotation();
}

void UW_MiniMap::NativeDestruct()
{
	StopCameraDrag();
	StopZoomDialLock();
	StopZoomDialDrag();
	M_PointerState = FMiniMapPointerState();
	// A hover can outlive the widget; never leave the camera's edge scroll switched off.
	if (bM_IsEdgeScrollSuppressedByMiniMap)
	{
		bM_IsEdgeScrollSuppressedByMiniMap = false;
		SetCameraEdgeScrollSuppressed(false);
	}
	Super::NativeDestruct();
}

void UW_MiniMap::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Slate can drop the capture without telling this widget (e.g. a menu opening); never keep a stale drag.
	if (M_PointerState.bM_IsDraggingCamera && not HasMouseCapture())
	{
		StopCameraDrag();
	}
	if (M_ZoomState.bM_IsDialDragging && not HasMouseCapture())
	{
		StopZoomDialDrag();
	}
	UpdateZoomDialLock();
	// Hovering the zoom controls has no event here; check it every frame.
	RefreshCameraEdgeScrollSuppression();
	UpdateMapRotation();
	// Something may still turn the whole widget; keep the glass lit from the screen's top left.
	if (not FMath::IsNearlyEqual(GetRenderTransformAngle(), M_GlassAppliedAngle))
	{
		ApplyGlassSettings();
	}

	AFowManager* const FowManager = GetIsValidFowManager();
	if (not IsValid(FowManager))
	{
		return;
	}

	FowManager->RefreshCustomMiniMapIconDrawDataForMiniMap();
}

int32 UW_MiniMap::NativePaint(const FPaintArgs& Args,
                              const FGeometry& AllottedGeometry,
                              const FSlateRect& MyCullingRect,
                              FSlateWindowElementList& OutDrawElements,
                              int32 LayerId,
                              const FWidgetStyle& InWidgetStyle,
                              bool bParentEnabled) const
{
	// Slate paints the children (map image, overlay layer, glass, zoom controls) before this.
	const int32 NextLayerId = Super::NativePaint(
		Args,
		AllottedGeometry,
		MyCullingRect,
		OutDrawElements,
		LayerId,
		InWidgetStyle,
		bParentEnabled);
	// Without an overlay layer in the tree the overlays go over everything, as before the round map.
	const int32 OverlayLayerId = IsValid(MapOverlayLayer)
		                             ? NextLayerId
		                             : PaintMapOverlays(AllottedGeometry, OutDrawElements, NextLayerId);
	if (GetIsRoundMap())
	{
		// The round map's glass is the pane and border widgets.
		return OverlayLayerId;
	}
	return DrawGlassOverlay(AllottedGeometry, OutDrawElements, OverlayLayerId);
}

int32 UW_MiniMap::PaintMapOverlays(const FGeometry& AllottedGeometry,
                                   FSlateWindowElementList& OutDrawElements,
                                   const int32 LayerId) const
{
	const int32 PushedClipCount = GetIsRoundMap() ? PushRoundClip(AllottedGeometry, OutDrawElements) : 0;
	const int32 WedgeLayerId = DrawDirectionFindingWedges(AllottedGeometry, OutDrawElements, LayerId);
	const int32 RouteLayerId = DrawRouteHighlights(AllottedGeometry, OutDrawElements, WedgeLayerId);
	const int32 FilterLayerId = DrawMapObjectFilters(AllottedGeometry, OutDrawElements, RouteLayerId);
	const int32 IconLayerId = DrawMiniMapUnitColorIcons(AllottedGeometry, OutDrawElements, FilterLayerId);
	const int32 CustomIconLayerId = DrawCustomMiniMapTextureIcons(AllottedGeometry, OutDrawElements, IconLayerId);
	const int32 TextLayerId = DrawCustomMiniMapText(AllottedGeometry, OutDrawElements, CustomIconLayerId);
	const int32 AreaLayerId = DrawObjectiveAreas(AllottedGeometry, OutDrawElements, TextLayerId);
	const int32 CombatPingLayerId = DrawCombatPings(AllottedGeometry, OutDrawElements, AreaLayerId);
	const int32 PulseLayerId = FMiniMapPulsePainter::Paint(*this, AllottedGeometry, bM_IsTacticalMapView,
	                                                      OutDrawElements, CombatPingLayerId);
	const int32 ReinforcementsLayerId = DrawReinforcementsPings(AllottedGeometry, OutDrawElements, PulseLayerId);
	const int32 MapOrderLayerId = DrawMapOrder(AllottedGeometry, OutDrawElements, ReinforcementsLayerId);
	for (int32 ClipIndex = 0; ClipIndex < PushedClipCount; ++ClipIndex)
	{
		OutDrawElements.PopClip();
	}
	return MapOrderLayerId;
}

int32 UW_MiniMap::PushRoundClip(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements) const
{
	if (not IsValid(MiniMapImg))
	{
		return 0;
	}
	FVector2D Centre;
	float Radius = 0.0f;
	if (not GetMapCircle(AllottedGeometry, MiniMapImg->GetPaintSpaceGeometry(), Centre, Radius))
	{
		return 0;
	}
	using namespace MiniMapRoundConstants;
	for (int32 SquareIndex = 0; SquareIndex < RoundClipSquareCount; ++SquareIndex)
	{
		// Square with the circle inscribed, turned about the centre.
		const FQuat2D Turn(FMath::DegreesToRadians(RoundClipTurnDegrees * SquareIndex));
		const auto ToAbsolute = [&](const double CornerX, const double CornerY)
		{
			const FVector2D Local = Centre + Turn.TransformVector(FVector2D(CornerX, CornerY) * Radius);
			return FVector2f(AllottedGeometry.LocalToAbsolute(Local));
		};
		const FSlateClippingZone Zone(ToAbsolute(-1.0, -1.0), ToAbsolute(1.0, -1.0), ToAbsolute(-1.0, 1.0),
		                              ToAbsolute(1.0, 1.0));
		OutDrawElements.PushClip(Zone);
	}
	return RoundClipSquareCount;
}

void UW_MiniMap::EnsureGlassOverlayMaterial()
{
	if (IsValid(M_GlassOverlayMaterialInstance))
	{
		return;
	}
	UMaterialInterface* const GlassMaterial = M_GlassOverlayMaterial.LoadSynchronous();
	if (not IsValid(GlassMaterial))
	{
		RTSFunctionLibrary::ReportError(
			"MiniMap glass overlay material is not set or could not be loaded."
			"\n See UW_MiniMap::EnsureGlassOverlayMaterial");
		return;
	}
	M_GlassOverlayMaterialInstance = UMaterialInstanceDynamic::Create(GlassMaterial, this);
	M_GlassOverlayBrush.SetResourceObject(M_GlassOverlayMaterialInstance);
	M_GlassOverlayBrush.DrawAs = ESlateBrushDrawType::Image;
}

void UW_MiniMap::ApplyGlassSettings()
{
	M_GlassAppliedAngle = GetRenderTransformAngle();
	if (IsValid(M_GlassOverlayMaterialInstance))
	{
		// The overlay is drawn over the fixed frame, so it only turns with the widget itself.
		ApplyGlassParameters(*M_GlassOverlayMaterialInstance, M_GlassAppliedAngle, 1.0f);
	}
	if (not IsValid(MiniMapImg))
	{
		return;
	}
	if (UMaterialInstanceDynamic* const MapMaterial = MiniMapImg->GetDynamicMaterial())
	{
		const float MapAngle = M_MapRotationState.M_AppliedAngleDegrees;
		M_MapRotationState.M_AppliedRefractionShare = GetMapRefractionShare(MapAngle);
		ApplyGlassParameters(*MapMaterial, M_GlassAppliedAngle + MapAngle, M_MapRotationState.M_AppliedRefractionShare);
	}
}

void UW_MiniMap::ApplyMapGlassRotation(UMaterialInstanceDynamic& MapMaterial) const
{
	const FMiniMapGlassSettings& Glass = M_GlassSettings;
	const float Refraction = Glass.bShowGlass ? Glass.Refraction * M_MapRotationState.M_AppliedRefractionShare : 0.0f;
	MapMaterial.SetScalarParameterValue(TEXT("Refraction"), Refraction);
	MapMaterial.SetScalarParameterValue(TEXT("ScreenRotation"),
	                                    M_GlassAppliedAngle + M_MapRotationState.M_AppliedAngleDegrees);
}

float UW_MiniMap::GetMapRefractionShare(const float AngleDegrees) const
{
	if (GetIsRoundMap())
	{
		// The round map's glass is the pane and border widgets; the map's own square refraction band is off.
		return 0.0f;
	}
	if (not M_RotationSettings.bRotateWithCamera)
	{
		return 1.0f;
	}
	if (M_RotationSettings.Fit == EMiniMapRotationFit::ConstantFit)
	{
		// The map never reaches the frame edges, where the refraction band sits.
		return 0.0f;
	}
	// 1 while axis aligned (the map's edges lie on the frame's), 0 at 45 degrees.
	const float AngleRadians = FMath::DegreesToRadians(AngleDegrees);
	return 1.0f - FMath::Abs(FMath::Sin(2.0f * AngleRadians));
}

void UW_MiniMap::ApplyGlassParameters(UMaterialInstanceDynamic& MaterialInstance,
                                      const float ScreenRotationDegrees,
                                      const float RefractionShare) const
{
	const FMiniMapGlassSettings& Glass = M_GlassSettings;
	const float GlassWidth = Glass.bShowGlass ? Glass.GlassWidth : 0.0f;
	MaterialInstance.SetScalarParameterValue(TEXT("GlassWidth"), GlassWidth);
	MaterialInstance.SetScalarParameterValue(TEXT("GlassCornerRadius"), Glass.CornerRadius);
	MaterialInstance.SetScalarParameterValue(TEXT("Refraction"),
	                                         Glass.bShowGlass ? Glass.Refraction * RefractionShare : 0.0f);
	MaterialInstance.SetScalarParameterValue(TEXT("FresnelPower"), Glass.FresnelPower);
	MaterialInstance.SetVectorParameterValue(TEXT("EdgeTint"), Glass.EdgeTint);
	MaterialInstance.SetScalarParameterValue(TEXT("RimIntensity"), Glass.RimIntensity);
	MaterialInstance.SetScalarParameterValue(TEXT("RimWidthPx"), Glass.RimWidthPx);
	MaterialInstance.SetScalarParameterValue(TEXT("InnerShadow"), Glass.InnerShadow);
	MaterialInstance.SetScalarParameterValue(TEXT("StreakIntensity"), Glass.StreakIntensity);
	MaterialInstance.SetScalarParameterValue(TEXT("StreakAngle"), Glass.StreakAngleDegrees);
	MaterialInstance.SetScalarParameterValue(TEXT("StreakWidth"), Glass.StreakWidth);
	MaterialInstance.SetScalarParameterValue(TEXT("StreakOffset"), Glass.StreakOffset);
	MaterialInstance.SetScalarParameterValue(TEXT("FrostIntensity"), Glass.FrostIntensity);
	MaterialInstance.SetScalarParameterValue(TEXT("FrostScale"), Glass.FrostScale);
	MaterialInstance.SetScalarParameterValue(TEXT("ScratchIntensity"), Glass.ScratchIntensity);
	MaterialInstance.SetScalarParameterValue(TEXT("ScratchDensity"), Glass.ScratchDensity);
	MaterialInstance.SetScalarParameterValue(TEXT("ScratchCoverage"), Glass.ScratchCoverage);
	MaterialInstance.SetScalarParameterValue(TEXT("ScratchLength"), Glass.ScratchLength);
	MaterialInstance.SetScalarParameterValue(TEXT("ScratchWidthPx"), Glass.ScratchWidthPx);
	MaterialInstance.SetScalarParameterValue(TEXT("ScratchEdgeBias"), Glass.ScratchEdgeBias);
	MaterialInstance.SetScalarParameterValue(TEXT("ScratchSeed"), Glass.ScratchSeed);
	// Light and streak are given in screen space; undo the quad's rotation inside the shader.
	MaterialInstance.SetScalarParameterValue(TEXT("ScreenRotation"), ScreenRotationDegrees);
}

int32 UW_MiniMap::DrawGlassOverlay(const FGeometry& AllottedGeometry,
                                   FSlateWindowElementList& OutDrawElements,
                                   const int32 LayerId) const
{
	if (not M_GlassSettings.bShowGlass || not IsValid(M_GlassOverlayMaterialInstance) || not IsValid(MiniMapImg))
	{
		return LayerId;
	}
	// The glass sits on the fixed frame; the map turns under it.
	FVector2D TopLeftInWidget;
	FVector2D SizeInWidget;
	if (not GetMapFrameRect(AllottedGeometry, MiniMapImg->GetPaintSpaceGeometry(), TopLeftInWidget, SizeInWidget))
	{
		return LayerId;
	}
	const int32 GlassLayerId = LayerId + 1;
	FSlateDrawElement::MakeBox(
		OutDrawElements,
		GlassLayerId,
		AllottedGeometry.ToPaintGeometry(SizeInWidget, FSlateLayoutTransform(TopLeftInWidget)),
		&M_GlassOverlayBrush,
		ESlateDrawEffect::None,
		FLinearColor::White);
	return GlassLayerId;
}

int32 UW_MiniMap::DrawMiniMapUnitColorIcons(const FGeometry& AllottedGeometry,
                                            FSlateWindowElementList& OutDrawElements,
                                            const int32 LayerId) const
{
	AFowManager* FowManager = GetIsValidFowManager();
	if (not IsValid(FowManager))
	{
		return LayerId;
	}

	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(MiniMapImage))
	{
		return LayerId;
	}

	// Paint space, as AllottedGeometry: the cached geometry also holds where the window stands on the desktop.
	const FGeometry MiniMapGeometry = MiniMapImage->GetPaintSpaceGeometry();
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	if (MiniMapSize.X <= 0.0f || MiniMapSize.Y <= 0.0f)
	{
		return LayerId;
	}

	const TArray<FRTSMinimapIconDrawData>& MiniMapIconDrawData = FowManager->GetMiniMapIconDrawData();
	if (MiniMapIconDrawData.Num() <= 0)
	{
		return LayerId;
	}

	const int32 IconLayerId = LayerId + 1;
	for (const FRTSMinimapIconDrawData& EachIcon : MiniMapIconDrawData)
	{
		if (EachIcon.M_IconSizePixels <= 0.0f)
		{
			continue;
		}

		const FVector2D IconSize = FVector2D(EachIcon.M_IconSizePixels, EachIcon.M_IconSizePixels);
		// Use the same full-image UV space as the render target material and camera minimap code paths.
		const FVector2D IconCenterLocalToMiniMap = FVector2D(
			EachIcon.M_UV.X * MiniMapSize.X,
			EachIcon.M_UV.Y * MiniMapSize.Y);
		const FVector2D IconCenterAbsolute = MiniMapGeometry.LocalToAbsolute(IconCenterLocalToMiniMap);
		const FVector2D IconTopLeftInWidget = AllottedGeometry.AbsoluteToLocal(IconCenterAbsolute)
			- (IconSize * 0.5f);
		const FPaintGeometry IconGeometry = AllottedGeometry.ToPaintGeometry(
			IconSize,
			FSlateLayoutTransform(IconTopLeftInWidget));
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			IconLayerId,
			IconGeometry,
			&M_MinimapIconBrush,
			ESlateDrawEffect::None,
			EachIcon.M_IconColor);
	}

	return IconLayerId;
}

FReply UW_MiniMap::NativeOnMouseButtonDown(const FGeometry& InGeometry,
                                           const FPointerEvent& InMouseEvent)
{
	const FKey Button = InMouseEvent.GetEffectingButton();
	const bool bIsLeftButton = Button == EKeys::LeftMouseButton;
	const bool bIsRightButton = Button == EKeys::RightMouseButton;
	if ((not bIsLeftButton && not bIsRightButton) || not IsValid(MiniMapImg))
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	const FVector2D ScreenPosition = InMouseEvent.GetScreenSpacePosition();
	if (bIsLeftButton && GetIsRoundMap() && GetIsScreenPositionOnZoomDial(ScreenPosition))
	{
		StopZoomDialLock();
		M_ZoomState.bM_IsDialDragging = true;
		M_ZoomState.M_DialDragLastScreenY = ScreenPosition.Y;
		RefreshCameraEdgeScrollSuppression();
		return FReply::Handled().CaptureMouse(TakeWidget());
	}
	FVector2D UV;
	const bool bIsOnMap = GetMiniMapUVFromScreenPosition(ScreenPosition, UV);
	if (not bIsOnMap && not GetIsScreenPositionInMapFrame(ScreenPosition))
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	if (not bIsOnMap && GetIsRoundMap())
	{
		// The border ring and the plate corners take the press (the world behind must not) but do nothing.
		return FReply::Handled();
	}

	// Both presses are taken here, open frame corners included, so the world behind the HUD never gets them.
	// The capture makes sure their release comes back here too.
	if (bIsLeftButton)
	{
		M_PointerState.bM_IsDraggingCamera = true;
		M_PointerState.M_LastDragUV = FVector2D(-1.0, -1.0);
		M_PointerState.M_DragStartImageGeometry = MiniMapImg->GetCachedGeometry();
		M_PointerState.bM_HasDragStartImageGeometry = true;
		RefreshCameraEdgeScrollSuppression();
		BroadcastCameraDragUV(UV);
	}
	else
	{
		M_PointerState.bM_IsRightPressOnMap = true;
	}
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UW_MiniMap::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D ScreenPosition = InMouseEvent.GetScreenSpacePosition();
	M_ZoomState.M_LastMouseScreenPosition = ScreenPosition;
	if (M_ZoomState.bM_IsDialDragging && HasMouseCapture())
	{
		AddZoomFromDialTravel(M_ZoomState.M_DialDragLastScreenY - ScreenPosition.Y);
		M_ZoomState.M_DialDragLastScreenY = ScreenPosition.Y;
		return FReply::Handled();
	}
	if (M_ZoomState.bM_IsDialLocked && not GetIsZoomDialLockKeyDown())
	{
		// Ctrl went up since the last tick: this move is free cursor movement, not dial travel.
		StopZoomDialLock();
	}
	if (M_ZoomState.bM_IsDialLocked)
	{
		// The cursor is put back on the dial after every move, so each move is measured from the lock spot.
		AddZoomFromDialTravel(M_ZoomState.M_DialLockScreenPosition.Y - ScreenPosition.Y);
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetCursorPos(M_ZoomState.M_DialLockScreenPosition);
		}
		return FReply::Handled();
	}
	if (not M_PointerState.bM_IsDraggingCamera || not HasMouseCapture())
	{
		return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
	}
	FVector2D UV;
	if (M_PointerState.bM_HasDragStartImageGeometry)
	{
		GetUVFromImageGeometry(M_PointerState.M_DragStartImageGeometry, ScreenPosition, UV);
	}
	else
	{
		GetMiniMapUVFromScreenPosition(ScreenPosition, UV);
	}
	BroadcastCameraDragUV(UV);
	return FReply::Handled();
}

FReply UW_MiniMap::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FKey Button = InMouseEvent.GetEffectingButton();
	if (Button == EKeys::LeftMouseButton && M_ZoomState.bM_IsDialDragging)
	{
		StopZoomDialDrag();
	}
	else if (Button == EKeys::LeftMouseButton && M_PointerState.bM_IsDraggingCamera)
	{
		StopCameraDrag();
	}
	else if (Button == EKeys::RightMouseButton && M_PointerState.bM_IsRightPressOnMap)
	{
		M_PointerState.bM_IsRightPressOnMap = false;
		FVector2D UV;
		// Releasing off the map cancels the order, like dragging off a button.
		if (GetMiniMapUVFromScreenPosition(InMouseEvent.GetScreenSpacePosition(), UV))
		{
			IssueMoveOrderAtMiniMapUV(UV);
		}
	}
	else
	{
		return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
	}

	FReply Reply = FReply::Handled();
	if (not M_PointerState.bM_IsDraggingCamera && not M_PointerState.bM_IsRightPressOnMap
		&& not M_ZoomState.bM_IsDialDragging)
	{
		Reply.ReleaseMouseCapture();
	}
	return Reply;
}

void UW_MiniMap::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
	StopCameraDrag();
	StopZoomDialDrag();
	M_PointerState = FMiniMapPointerState();
}

FReply UW_MiniMap::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D ScreenPosition = InMouseEvent.GetScreenSpacePosition();
	if (not GetIsRoundMap()
		|| (not GetIsScreenPositionInMapCircle(ScreenPosition) && not GetIsScreenPositionOnZoomDial(ScreenPosition)))
	{
		return Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
	}
	SetZoomLevel(M_ZoomState.M_ZoomLevel + InMouseEvent.GetWheelDelta() * M_RoundSettings.ScrollZoomStep);
	return FReply::Handled();
}

void UW_MiniMap::StopCameraDrag()
{
	if (not M_PointerState.bM_IsDraggingCamera)
	{
		return;
	}
	M_PointerState.bM_IsDraggingCamera = false;
	M_PointerState.bM_HasDragStartImageGeometry = false;
	RefreshCameraEdgeScrollSuppression();
}

void UW_MiniMap::RefreshCameraEdgeScrollSuppression()
{
	const bool bShouldSuppress = M_PointerState.bM_IsDraggingCamera || GetIsZoomDialHeld() || GetIsZoomControlHovered();
	if (bShouldSuppress == bM_IsEdgeScrollSuppressedByMiniMap)
	{
		return;
	}
	bM_IsEdgeScrollSuppressedByMiniMap = bShouldSuppress;
	SetCameraEdgeScrollSuppressed(bShouldSuppress);
}

bool UW_MiniMap::GetIsZoomControlHovered() const
{
	if (not GetIsRoundMap())
	{
		return false;
	}
	return (IsValid(ZoomDial) && ZoomDial->IsHovered())
		|| (IsValid(ZoomInButton) && ZoomInButton->IsHovered())
		|| (IsValid(ZoomOutButton) && ZoomOutButton->IsHovered());
}

void UW_MiniMap::SetCameraEdgeScrollSuppressed(const bool bIsSuppressed) const
{
	ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	if (not IsValid(PlayerController))
	{
		return;
	}
	if (UPlayerCameraController* const CameraController = PlayerController->GetValidPlayerCameraController())
	{
		CameraController->SetIsEdgeScrollSuppressed(bIsSuppressed);
	}
}

void UW_MiniMap::BroadcastCameraDragUV(const FVector2D& UnclampedUV)
{
	// Dragging past the edge keeps the camera on the map's border.
	const FVector2D ClampedUV(FMath::Clamp(UnclampedUV.X, 0.0, 1.0), FMath::Clamp(UnclampedUV.Y, 0.0, 1.0));
	if (ClampedUV.Equals(M_PointerState.M_LastDragUV, MiniMapRotationConstants::DragUVTolerance))
	{
		return;
	}
	M_PointerState.M_LastDragUV = ClampedUV;
	OnMiniMapClicked.Broadcast(ClampedUV);
}

void UW_MiniMap::IssueMoveOrderAtMiniMapUV(const FVector2D& UV) const
{
	FVector GroundLocation;
	if (not GetGroundLocationFromMiniMapUV(UV, GroundLocation))
	{
		return;
	}
	ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	if (not IsValid(PlayerController))
	{
		return;
	}
	PlayerController->IssueMiniMapMoveOrder(GroundLocation);
}

bool UW_MiniMap::GetGroundLocationFromMiniMapUV(const FVector2D& UV, FVector& OutGroundLocation) const
{
	const AFowManager* const FowManager = GetIsValidFowManager();
	UWorld* const World = GetWorld();
	if (not IsValid(FowManager) || not IsValid(World))
	{
		return false;
	}
	const float MapSize = FowManager->GetMapExtent() * 2.0f;
	if (MapSize <= UE_SMALL_NUMBER)
	{
		return false;
	}
	// Inverse of AFowManager::GetMiniMapUVFromWorldLocation (the half-texel shift is far below a click's precision).
	const FVector2D OffsetUV = UV - FVector2D(0.5, 0.5);
	const FVector MapLocation = FowManager->GetActorLocation() + FVector(OffsetUV.X * MapSize, OffsetUV.Y * MapSize, 0.0);
	OutGroundLocation = MapLocation;

	using MiniMapRotationConstants::GroundTraceHalfHeight;
	FHitResult GroundHit;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MiniMapGroundTrace), false);
	if (World->LineTraceSingleByChannel(GroundHit, MapLocation + FVector(0.0, 0.0, GroundTraceHalfHeight),
	                                    MapLocation - FVector(0.0, 0.0, GroundTraceHalfHeight), ECC_Visibility,
	                                    QueryParams))
	{
		OutGroundLocation = GroundHit.ImpactPoint;
	}
	return true;
}

void UW_MiniMap::SetFixedMapAngle(const float AngleDegrees)
{
	M_MapRotationState.M_FixedMapAngleDegrees = AngleDegrees;
	UpdateMapRotation();
}

void UW_MiniMap::UpdateMapRotation()
{
	if (not IsValid(MiniMapImg))
	{
		return;
	}
	const float TargetAngle = GetTargetMapAngle();
	const FVector2D FrameSize = FVector2D(MiniMapImg->GetCachedGeometry().GetLocalSize());
	const FVector2D ViewCentreUV = GetRoundViewCentreUV();
	if (M_MapRotationState.bM_HasAppliedRotation
		&& FrameSize.Equals(M_MapRotationState.M_AppliedFrameSize)
		&& FMath::IsNearlyEqual(TargetAngle, M_MapRotationState.M_AppliedAngleDegrees,
		                        MiniMapRotationConstants::AngleToleranceDegrees)
		&& FMath::IsNearlyEqual(M_ZoomState.M_ZoomLevel, M_ZoomState.M_AppliedZoomLevel,
		                        MiniMapRoundConstants::ZoomTolerance)
		&& ViewCentreUV.Equals(M_ZoomState.M_ViewCentreUV, MiniMapRoundConstants::ViewCentreUVTolerance))
	{
		return;
	}
	M_MapRotationState.M_AppliedFrameSize = FrameSize;
	M_ZoomState.M_ViewCentreUV = ViewCentreUV;
	M_ZoomState.M_AppliedZoomLevel = M_ZoomState.M_ZoomLevel;
	ApplyMapRotation(TargetAngle);
}

float UW_MiniMap::GetTargetMapAngle() const
{
	// The tactical map keeps one orientation, whatever way the camera faces.
	if (not M_RotationSettings.bRotateWithCamera || bM_IsTacticalMapView)
	{
		return M_MapRotationState.M_FixedMapAngleDegrees;
	}
	const APlayerController* PlayerController = GetOwningPlayer();
	if (not IsValid(PlayerController))
	{
		const UWorld* const World = GetWorld();
		PlayerController = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	}
	if (not IsValid(PlayerController) || not IsValid(PlayerController->PlayerCameraManager))
	{
		return M_MapRotationState.M_FixedMapAngleDegrees;
	}
	// The view's yaw, not the camera pawn's: whatever the spring arm adds is part of what the player sees.
	const float ViewYawDegrees = PlayerController->PlayerCameraManager->GetCameraRotation().Yaw;
	return FRotator::NormalizeAxis(MiniMapRotationConstants::CameraYawToMapAngleOffsetDegrees - ViewYawDegrees);
}

float UW_MiniMap::GetMapFitScale(const float AngleDegrees) const
{
	if (not M_RotationSettings.bRotateWithCamera)
	{
		return 1.0f;
	}
	switch (M_RotationSettings.Fit)
	{
	case EMiniMapRotationFit::ConstantFit:
		return MiniMapRotationConstants::ConstantFitScale;
	case EMiniMapRotationFit::ClipCorners:
		return 1.0f;
	case EMiniMapRotationFit::FitWholeMap:
	default:
		break;
	}
	// Bounding box of a W x H rect turned by the angle, fitted back into the W x H frame.
	const FVector2D FrameSize = IsValid(MiniMapImg) ? FVector2D(MiniMapImg->GetCachedGeometry().GetLocalSize())
		                            : FVector2D::ZeroVector;
	const float AngleRadians = FMath::DegreesToRadians(AngleDegrees);
	const float AbsCos = FMath::Abs(FMath::Cos(AngleRadians));
	const float AbsSin = FMath::Abs(FMath::Sin(AngleRadians));
	if (FrameSize.X <= 0.0 || FrameSize.Y <= 0.0)
	{
		return 1.0f / FMath::Max(AbsCos + AbsSin, 1.0f);
	}
	const float FrameWidth = static_cast<float>(FrameSize.X);
	const float FrameHeight = static_cast<float>(FrameSize.Y);
	const float TurnedWidth = FrameWidth * AbsCos + FrameHeight * AbsSin;
	const float TurnedHeight = FrameWidth * AbsSin + FrameHeight * AbsCos;
	return FMath::Min3(1.0f, FrameWidth / TurnedWidth, FrameHeight / TurnedHeight);
}

void UW_MiniMap::ApplyMapRotation(const float AngleDegrees)
{
	M_MapRotationState.M_AppliedAngleDegrees = AngleDegrees;
	M_MapRotationState.bM_HasAppliedRotation = true;

	FWidgetTransform MapTransform = MiniMapImg->GetRenderTransform();
	MapTransform.Angle = AngleDegrees;
	if (GetIsRoundMap())
	{
		// At zoom 1 the map's side equals the circle's diameter, so the circle is always full of map.
		const float MapScale = M_RoundSettings.MapRadiusShare * M_ZoomState.M_ZoomLevel;
		MapTransform.Scale = FVector2D(MapScale);
		// Move the view centre's spot on the image to the frame centre (scale, then turn, then translate).
		const FVector2D FrameSize = M_MapRotationState.M_AppliedFrameSize;
		const FVector2D CentreOffset = (M_ZoomState.M_ViewCentreUV - FVector2D(0.5, 0.5)) * FrameSize;
		MapTransform.Translation = -FQuat2D(FMath::DegreesToRadians(AngleDegrees)).TransformVector(
			CentreOffset * MapScale);
	}
	else
	{
		MapTransform.Scale = FVector2D(GetMapFitScale(AngleDegrees));
		MapTransform.Translation = FVector2D::ZeroVector;
	}
	MiniMapImg->SetRenderTransform(MapTransform);

	UMaterialInstanceDynamic* const MapMaterial = MiniMapImg->GetDynamicMaterial();
	if (not IsValid(MapMaterial))
	{
		return;
	}
	ApplyRoundMask(*MapMaterial);
	const float RefractionShare = GetMapRefractionShare(AngleDegrees);
	M_MapRotationState.M_AppliedRefractionShare = RefractionShare;
	ApplyMapGlassRotation(*MapMaterial);
}

bool UW_MiniMap::GetMapFrameRect(const FGeometry& AllottedGeometry,
                                 const FGeometry& ImageGeometry,
                                 FVector2D& OutTopLeft,
                                 FVector2D& OutSize)
{
	const FVector2D ImageSize = FVector2D(ImageGeometry.GetLocalSize());
	if (ImageSize.X <= 0.0 || ImageSize.Y <= 0.0)
	{
		return false;
	}
	// Layout transforms leave out the image's own render transform (its turn and fit scale).
	const FSlateLayoutTransform ImageLayout = ImageGeometry.GetAccumulatedLayoutTransform();
	const FSlateLayoutTransform WidgetLayoutInverse = AllottedGeometry.GetAccumulatedLayoutTransform().Inverse();
	OutTopLeft = FVector2D(WidgetLayoutInverse.TransformPoint(ImageLayout.TransformPoint(FVector2f::ZeroVector)));
	const FVector2D BottomRight = FVector2D(
		WidgetLayoutInverse.TransformPoint(ImageLayout.TransformPoint(FVector2f(ImageSize))));
	OutSize = BottomRight - OutTopLeft;
	return OutSize.X > 0.0 && OutSize.Y > 0.0;
}

bool UW_MiniMap::GetMiniMapUVFromScreenPosition(const FVector2D& ScreenPosition, FVector2D& OutUV) const
{
	OutUV = FVector2D(-1.0, -1.0);
	if (not IsValid(MiniMapImg))
	{
		return false;
	}
	const bool bIsOnMapImage = GetUVFromImageGeometry(MiniMapImg->GetCachedGeometry(), ScreenPosition, OutUV);
	if (not GetIsRoundMap())
	{
		return bIsOnMapImage;
	}
	// The round map only shows what lies inside its circle.
	return bIsOnMapImage && GetIsScreenPositionInMapCircle(ScreenPosition);
}

bool UW_MiniMap::GetUVFromImageGeometry(const FGeometry& ImageGeometry, const FVector2D& ScreenPosition,
                                        FVector2D& OutUV)
{
	OutUV = FVector2D(-1.0, -1.0);
	// Absolute-to-local undoes the image's turn, scale and shift, so the UV is the map spot under the cursor.
	const FVector2D MiniMapSize = FVector2D(ImageGeometry.GetLocalSize());
	if (MiniMapSize.X <= 0.0 || MiniMapSize.Y <= 0.0)
	{
		return false;
	}
	OutUV = FVector2D(ImageGeometry.AbsoluteToLocal(ScreenPosition)) / MiniMapSize;
	return OutUV.X >= 0.0 && OutUV.X <= 1.0 && OutUV.Y >= 0.0 && OutUV.Y <= 1.0;
}

bool UW_MiniMap::GetIsScreenPositionInMapFrame(const FVector2D& ScreenPosition) const
{
	if (not IsValid(MiniMapImg))
	{
		return false;
	}
	const FGeometry WidgetGeometry = GetCachedGeometry();
	FVector2D FrameTopLeft;
	FVector2D FrameSize;
	if (not GetMapFrameRect(WidgetGeometry, MiniMapImg->GetCachedGeometry(), FrameTopLeft, FrameSize))
	{
		return false;
	}
	const FVector2D LocalPosition = FVector2D(WidgetGeometry.AbsoluteToLocal(ScreenPosition)) - FrameTopLeft;
	return LocalPosition.X >= 0.0 && LocalPosition.X <= FrameSize.X
		&& LocalPosition.Y >= 0.0 && LocalPosition.Y <= FrameSize.Y;
}

int32 UW_MiniMap::DrawCustomMiniMapTextureIcons(const FGeometry& AllottedGeometry,
                                                FSlateWindowElementList& OutDrawElements,
                                                const int32 LayerId) const
{
	AFowManager* const FowManager = GetIsValidFowManager();
	if (not IsValid(FowManager))
	{
		return LayerId;
	}

	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(MiniMapImage))
	{
		return LayerId;
	}

	// Paint space, as AllottedGeometry: the cached geometry also holds where the window stands on the desktop.
	const FGeometry MiniMapGeometry = MiniMapImage->GetPaintSpaceGeometry();
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	if (MiniMapSize.X <= 0.0f || MiniMapSize.Y <= 0.0f)
	{
		return LayerId;
	}

	const TArray<FRTSMinimapCustomIconDrawData>& CustomMiniMapIconDrawData = FowManager->GetCustomMiniMapIconDrawData();
	if (CustomMiniMapIconDrawData.Num() <= 0)
	{
		return LayerId;
	}

	const int32 IconLayerId = LayerId + 1;
	for (const FRTSMinimapCustomIconDrawData& EachIcon : CustomMiniMapIconDrawData)
	{
		DrawCustomMiniMapTextureIcon(
			EachIcon,
			MiniMapGeometry,
			AllottedGeometry,
			MiniMapSize,
			OutDrawElements,
			IconLayerId);
	}

	return IconLayerId;
}

void UW_MiniMap::DrawCustomMiniMapTextureIcon(const FRTSMinimapCustomIconDrawData& IconDrawData,
                                              const FGeometry& MiniMapGeometry,
                                              const FGeometry& AllottedGeometry,
                                              const FVector2D& MiniMapSize,
                                              FSlateWindowElementList& OutDrawElements,
                                              const int32 LayerId) const
{
	if (IconDrawData.M_IconSizePixels <= 0.0f || IconDrawData.M_IconType == EMinimapIconType::None)
	{
		return;
	}

	const FSlateBrush* const IconBrush = GetCustomMiniMapIconBrush(IconDrawData.M_IconType);
	if (IconBrush == nullptr)
	{
		return;
	}

	const FVector2D IconSize = FVector2D(IconDrawData.M_IconSizePixels, IconDrawData.M_IconSizePixels);
	const FVector2D IconCenterLocalToMiniMap = FVector2D(
		IconDrawData.M_UV.X * MiniMapSize.X,
		IconDrawData.M_UV.Y * MiniMapSize.Y);
	const FVector2D IconCenterAbsolute = MiniMapGeometry.LocalToAbsolute(IconCenterLocalToMiniMap);
	const FVector2D IconTopLeftInWidget = AllottedGeometry.AbsoluteToLocal(IconCenterAbsolute)
		- (IconSize * 0.5f);
	const FPaintGeometry IconGeometry = AllottedGeometry.ToPaintGeometry(
		IconSize,
		FSlateLayoutTransform(IconTopLeftInWidget));
	// The icon is drawn in this widget's space while the map image turns inside it. Upright pictures cancel any
	// rotation of the widget itself, like the minimap text does; every other icon turns with its world yaw on the
	// turned map.
	const float IconRotationDegrees = Global_GetIsUprightMinimapIcon(IconDrawData.M_IconType)
		                                  ? -GetRenderTransformAngle()
		                                  : IconDrawData.M_RotationDegrees + M_MapRotationState.M_AppliedAngleDegrees;
	FSlateDrawElement::MakeRotatedBox(
		OutDrawElements,
		LayerId,
		IconGeometry,
		IconBrush,
		ESlateDrawEffect::None,
		FMath::DegreesToRadians(IconRotationDegrees),
		TOptional<FVector2D>(IconSize * 0.5f),
		FSlateDrawElement::RelativeToElement,
		FLinearColor::White);

	const FSlateBrush* const TeamBrush = IconDrawData.M_TeamColor.A > 0.f
		                                     ? M_CustomMinimapIconTeamBrushes.Find(IconDrawData.M_IconType)
		                                     : nullptr;
	if (TeamBrush == nullptr)
	{
		return;
	}
	FSlateDrawElement::MakeRotatedBox(
		OutDrawElements,
		LayerId,
		IconGeometry,
		TeamBrush,
		ESlateDrawEffect::None,
		FMath::DegreesToRadians(IconRotationDegrees),
		TOptional<FVector2D>(IconSize * 0.5f),
		FSlateDrawElement::RelativeToElement,
		IconDrawData.M_TeamColor.CopyWithNewOpacity(1.f));
}

int32 UW_MiniMap::DrawCustomMiniMapText(const FGeometry& AllottedGeometry,
	                                    FSlateWindowElementList& OutDrawElements,
	                                    const int32 LayerId) const
{
	const AFowManager* const FowManager = GetIsValidFowManager();
	if (not IsValid(FowManager))
	{
		return LayerId;
	}

	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(MiniMapImage))
	{
		return LayerId;
	}

	// Paint space, as AllottedGeometry: the cached geometry also holds where the window stands on the desktop.
	const FGeometry MiniMapGeometry = MiniMapImage->GetPaintSpaceGeometry();
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	if (MiniMapSize.X <= 0.0f || MiniMapSize.Y <= 0.0f)
	{
		return LayerId;
	}

	const TArray<FRTSMinimapTextDrawData>& TextDrawData = FowManager->GetCustomMiniMapTextDrawData();
	if (TextDrawData.IsEmpty())
	{
		return LayerId;
	}

	const int32 TextLayerId = LayerId + 1;
	for (const FRTSMinimapTextDrawData& EachText : TextDrawData)
	{
		DrawCustomMiniMapTextEntry(
			EachText,
			MiniMapGeometry,
			AllottedGeometry,
			MiniMapSize,
			OutDrawElements,
			TextLayerId);
	}

	return TextLayerId;
}

void UW_MiniMap::DrawCustomMiniMapTextEntry(const FRTSMinimapTextDrawData& TextDrawData,
	                                         const FGeometry& MiniMapGeometry,
	                                         const FGeometry& AllottedGeometry,
	                                         const FVector2D& MiniMapSize,
	                                         FSlateWindowElementList& OutDrawElements,
	                                         const int32 LayerId) const
{
	if (TextDrawData.M_Text.IsEmpty() || TextDrawData.M_TextSizePixels <= 0.0f
		|| not FSlateApplication::IsInitialized())
	{
		return;
	}

	constexpr int32 TextOutlineSizePixels = 1;
	const FName BoldTypefaceName(TEXT("Bold"));
	const FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle(
		BoldTypefaceName,
		TextDrawData.M_TextSizePixels,
		FFontOutlineSettings(TextOutlineSizePixels));
	FSlateRenderer* const SlateRenderer = FSlateApplication::Get().GetRenderer();
	if (SlateRenderer == nullptr)
	{
		return;
	}

	const TSharedRef<FSlateFontMeasure> FontMeasure =
		SlateRenderer->GetFontMeasureService();
	const FVector2D TextSize = FontMeasure->Measure(TextDrawData.M_Text, FontInfo);
	if (TextSize.X <= 0.0f || TextSize.Y <= 0.0f)
	{
		return;
	}

	const FVector2D TextCenterLocalToMiniMap = FVector2D(
		TextDrawData.M_UV.X * MiniMapSize.X,
		TextDrawData.M_UV.Y * MiniMapSize.Y);
	const FVector2D TextCenterAbsolute = MiniMapGeometry.LocalToAbsolute(TextCenterLocalToMiniMap);
	const FVector2D TextTopLeftInWidget = AllottedGeometry.AbsoluteToLocal(TextCenterAbsolute)
		- (TextSize * 0.5f);
	const float CounterRotationRadians = FMath::DegreesToRadians(-GetRenderTransformAngle());
	const FPaintGeometry TextGeometry = AllottedGeometry.ToPaintGeometry(
		TextSize,
		FSlateLayoutTransform(TextTopLeftInWidget),
		FSlateRenderTransform(FQuat2D(CounterRotationRadians)));

	FSlateDrawElement::MakeText(
		OutDrawElements,
		LayerId,
		TextGeometry,
		TextDrawData.M_Text,
		FontInfo,
		ESlateDrawEffect::None,
		TextDrawData.M_TextColor);
}

void UW_MiniMap::RefreshCustomMiniMapIconBrushes()
{
	M_CustomMinimapIconBrushes.Reset();
	M_CustomMinimapIconTeamBrushes.Reset();

	const AFowManager* const FowManager = GetIsValidFowManager();
	if (not IsValid(FowManager))
	{
		return;
	}

	TArray<FRTSMinimapIconBrushData> IconBrushDataList;
	FowManager->AppendCustomMiniMapIconBrushData(IconBrushDataList);
	M_CustomMinimapIconBrushes.Reserve(IconBrushDataList.Num());
	for (const FRTSMinimapIconBrushData& IconBrushData : IconBrushDataList)
	{
		UTexture2D* const IconTexture = IconBrushData.M_Texture.Get();
		if (IconBrushData.M_IconType == EMinimapIconType::None || not IsValid(IconTexture))
		{
			continue;
		}

		M_CustomMinimapIconBrushes.Add(IconBrushData.M_IconType, MakeCustomMiniMapIconBrush(*IconTexture));
		if (UTexture2D* const TeamTexture = IconBrushData.M_TeamColorTexture.Get())
		{
			M_CustomMinimapIconTeamBrushes.Add(IconBrushData.M_IconType, MakeCustomMiniMapIconBrush(*TeamTexture));
		}
	}
}

FSlateBrush UW_MiniMap::MakeCustomMiniMapIconBrush(UTexture2D& IconTexture)
{
	FSlateBrush IconBrush;
	IconBrush.SetResourceObject(&IconTexture);
	IconBrush.ImageSize = FVector2D(IconTexture.GetSizeX(), IconTexture.GetSizeY());
	IconBrush.DrawAs = ESlateBrushDrawType::Image;
	IconBrush.Tiling = ESlateBrushTileType::NoTile;
	IconBrush.Mirroring = ESlateBrushMirrorType::NoMirror;
	return IconBrush;
}

const FSlateBrush* UW_MiniMap::GetCustomMiniMapIconBrush(const EMinimapIconType IconType) const
{
	if (IconType == EMinimapIconType::None)
	{
		return nullptr;
	}

	return M_CustomMinimapIconBrushes.Find(IconType);
}

int32 UW_MiniMap::DrawDirectionFindingWedges(const FGeometry& AllottedGeometry,
                                             FSlateWindowElementList& OutDrawElements,
                                             const int32 LayerId) const
{
	// Most maps have no direction-finding manager; check that first so the validators only run where wedges exist.
	const UWorld* const World = GetWorld();
	if (not FMiniMapDirectionFindingPainter::GetHasWedges(World))
	{
		return LayerId;
	}
	const AFowManager* const FowManager = GetIsValidFowManager();
	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(FowManager) || not IsValid(MiniMapImage))
	{
		return LayerId;
	}
	// Paint space, like AllottedGeometry: the cached (tick space) geometry is in desktop space and is off by the
	// window position in a windowed game.
	return FMiniMapDirectionFindingPainter::Paint(World, *FowManager, MiniMapImage->GetPaintSpaceGeometry(),
	                                              AllottedGeometry, bM_IsTacticalMapView, OutDrawElements, LayerId);
}

int32 UW_MiniMap::DrawRouteHighlights(const FGeometry& AllottedGeometry,
                                      FSlateWindowElementList& OutDrawElements,
                                      const int32 LayerId) const
{
	// Highlights are rare and short; check them first so the validators only run while one is on screen.
	const UWorld* const World = GetWorld();
	if (not FMiniMapRouteHighlightPainter::GetHasHighlights(World))
	{
		return LayerId;
	}
	const AFowManager* const FowManager = GetIsValidFowManager();
	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(FowManager) || not IsValid(MiniMapImage))
	{
		return LayerId;
	}
	// Paint space, like the direction-finding wedges: the cached geometry is off by the window position.
	return FMiniMapRouteHighlightPainter::Paint(World, *FowManager, MiniMapImage->GetPaintSpaceGeometry(),
	                                            AllottedGeometry, bM_IsTacticalMapView, OutDrawElements, LayerId);
}

int32 UW_MiniMap::DrawCombatPings(const FGeometry& AllottedGeometry,
                                  FSlateWindowElementList& OutDrawElements,
                                  const int32 LayerId) const
{
	// No subsystem in the designer; pings are checked first so the validators only run while pings exist.
	const UWorld* const World = GetWorld();
	const URTSCombatPingSubsystem* const CombatPingSubsystem = IsValid(World)
		                                                           ? World->GetSubsystem<URTSCombatPingSubsystem>()
		                                                           : nullptr;
	if (not IsValid(CombatPingSubsystem) || CombatPingSubsystem->GetPings().IsEmpty())
	{
		return LayerId;
	}
	const AFowManager* const FowManager = GetIsValidFowManager();
	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(FowManager) || not IsValid(MiniMapImage))
	{
		return LayerId;
	}
	// Paint space, as AllottedGeometry: the cached geometry also holds where the window stands on the desktop.
	const FGeometry MiniMapGeometry = MiniMapImage->GetPaintSpaceGeometry();
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	if (MiniMapSize.X <= 0.0f || MiniMapSize.Y <= 0.0f)
	{
		return LayerId;
	}

	const URTSCombatPingSettings* const Settings = GetDefault<URTSCombatPingSettings>();
	const float MaxRadius = bM_IsTacticalMapView ? Settings->TacticalMapRadius : Settings->MiniMapRadius;
	const double NowSeconds = CombatPingSubsystem->GetRealTimeSeconds();
	for (const FRTSCombatPing& Ping : CombatPingSubsystem->GetPings())
	{
		const float AgeSeconds = static_cast<float>(NowSeconds - Ping.M_SpawnRealTimeSeconds);
		FVector2D PingUV;
		if (AgeSeconds < 0.f || AgeSeconds > Settings->PingLifetimeSeconds
			|| not FowManager->GetMiniMapUVFromWorldLocation(Ping.M_WorldLocation, PingUV))
		{
			continue;
		}
		const FVector2D CenterAbsolute = MiniMapGeometry.LocalToAbsolute(PingUV * MiniMapSize);
		DrawCombatPing(AllottedGeometry.AbsoluteToLocal(CenterAbsolute), AgeSeconds, MaxRadius, *Settings,
		               AllottedGeometry, OutDrawElements, LayerId + 1);
	}
	// Glow, rings and core each take a layer.
	constexpr int32 CombatPingLayerCount = 3;
	return LayerId + CombatPingLayerCount;
}

void UW_MiniMap::DrawCombatPing(const FVector2D& CenterInWidget,
                                const float AgeSeconds,
                                const float MaxRadius,
                                const URTSCombatPingSettings& Settings,
                                const FGeometry& AllottedGeometry,
                                FSlateWindowElementList& OutDrawElements,
                                const int32 LayerId) const
{
	using namespace MiniMapCombatPingConstants;
	const float Envelope = GetPingEnvelope(AgeSeconds, Settings.PingLifetimeSeconds);
	if (Envelope <= 0.f)
	{
		return;
	}
	const FLinearColor& PingColor = Settings.PingColor;
	if (Settings.GlowOpacity > 0.f)
	{
		const float GlowDiscOpacity = PingColor.A * Settings.GlowOpacity * Envelope / GlowDiscCount;
		for (int32 GlowDiscIndex = 0; GlowDiscIndex < GlowDiscCount; ++GlowDiscIndex)
		{
			const float DiameterScale = 1.f - GlowDiscIndex / static_cast<float>(GlowDiscCount);
			DrawMiniMapDisc(CenterInWidget, MaxRadius * GlowDiameterShare * DiameterScale,
			                   PingColor.CopyWithNewOpacity(GlowDiscOpacity), AllottedGeometry, OutDrawElements,
			                   LayerId);
		}
	}

	const int32 RingLayerId = LayerId + 1;
	DrawCombatPingRipples(CenterInWidget, AgeSeconds, MaxRadius, Envelope, Settings, AllottedGeometry,
	                      OutDrawElements, RingLayerId);
	if (Settings.bShowBrackets)
	{
		DrawCombatPingBrackets(CenterInWidget, AgeSeconds, MaxRadius, Envelope, Settings, AllottedGeometry,
		                       OutDrawElements, RingLayerId);
	}

	const float PulsePhaseRadians = AgeSeconds / Settings.RipplePeriodSeconds * UE_TWO_PI;
	const float CoreDiameter = MaxRadius * CoreDiameterShare
		* (1.f + CorePulseAmount * FMath::Sin(PulsePhaseRadians));
	const FLinearColor CoreColor = FMath::Lerp(PingColor, FLinearColor::White, CoreWhiteBlend);
	DrawMiniMapDisc(CenterInWidget, CoreDiameter, CoreColor.CopyWithNewOpacity(PingColor.A * Envelope),
	                   AllottedGeometry, OutDrawElements, RingLayerId + 1);
}

void UW_MiniMap::DrawCombatPingRipples(const FVector2D& CenterInWidget,
                                       const float AgeSeconds,
                                       const float MaxRadius,
                                       const float Envelope,
                                       const URTSCombatPingSettings& Settings,
                                       const FGeometry& AllottedGeometry,
                                       FSlateWindowElementList& OutDrawElements,
                                       const int32 LayerId) const
{
	using namespace MiniMapCombatPingConstants;
	const float Period = Settings.RipplePeriodSeconds;
	for (int32 RippleIndex = 0; RippleIndex < Settings.RippleCount; ++RippleIndex)
	{
		// Rings leave the centre one after another, evenly spread over one period.
		const float RippleAge = AgeSeconds - Period * RippleIndex / Settings.RippleCount;
		if (RippleAge < 0.f)
		{
			continue;
		}
		const float Phase = FMath::Frac(RippleAge / Period);
		const float Expansion = FMath::InterpEaseOut(0.f, 1.f, Phase, RippleEaseExponent);
		const float Radius = MaxRadius * FMath::Lerp(RippleStartRadiusShare, 1.f, Expansion);
		const float Thickness = Settings.RingThickness
			* FMath::Lerp(RippleStartThicknessScale, RippleEndThicknessScale, Phase);
		const float Opacity = Settings.PingColor.A * FMath::Square(1.f - Phase) * Envelope;
		DrawArc(CenterInWidget, Radius, 0.f, FullCircleDegrees, Thickness,
		        Settings.PingColor.CopyWithNewOpacity(Opacity), AllottedGeometry, OutDrawElements, LayerId);
	}
}

void UW_MiniMap::DrawCombatPingBrackets(const FVector2D& CenterInWidget,
                                        const float AgeSeconds,
                                        const float MaxRadius,
                                        const float Envelope,
                                        const URTSCombatPingSettings& Settings,
                                        const FGeometry& AllottedGeometry,
                                        FSlateWindowElementList& OutDrawElements,
                                        const int32 LayerId) const
{
	using namespace MiniMapCombatPingConstants;
	const float LockOn = FMath::Clamp(AgeSeconds / BracketLockOnSeconds, 0.f, 1.f);
	const float LockOnEased = FMath::InterpEaseOut(0.f, 1.f, LockOn, BracketLockOnEaseExponent);
	const float Radius = MaxRadius * FMath::Lerp(BracketStartRadiusShare, BracketRadiusShare, LockOnEased);
	const FLinearColor BracketColor = Settings.PingColor.CopyWithNewOpacity(
		Settings.PingColor.A * LockOn * Envelope);
	const float Thickness = Settings.RingThickness * BracketThicknessScale;
	const float SpinDegrees = AgeSeconds * Settings.BracketSpinDegreesPerSecond;
	const float BracketSpacingDegrees = FullCircleDegrees / BracketCount;
	for (int32 BracketIndex = 0; BracketIndex < BracketCount; ++BracketIndex)
	{
		const float StartDegrees = SpinDegrees + BracketIndex * BracketSpacingDegrees - BracketArcDegrees * 0.5f;
		DrawArc(CenterInWidget, Radius, StartDegrees, BracketArcDegrees, Thickness, BracketColor,
		        AllottedGeometry, OutDrawElements, LayerId);
	}
}

int32 UW_MiniMap::DrawReinforcementsPings(const FGeometry& AllottedGeometry,
                                          FSlateWindowElementList& OutDrawElements,
                                          const int32 LayerId) const
{
	// Same early out as the combat pings: no subsystem in the designer, validators only run while pings exist.
	const UWorld* const World = GetWorld();
	const URTSCombatPingSubsystem* const CombatPingSubsystem = IsValid(World)
		                                                           ? World->GetSubsystem<URTSCombatPingSubsystem>()
		                                                           : nullptr;
	if (not IsValid(CombatPingSubsystem) || CombatPingSubsystem->GetReinforcementsPings().IsEmpty()
		|| not FSlateApplication::IsInitialized())
	{
		return LayerId;
	}
	const AFowManager* const FowManager = GetIsValidFowManager();
	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(FowManager) || not IsValid(MiniMapImage))
	{
		return LayerId;
	}
	// Paint space, as AllottedGeometry: the cached geometry also holds where the window stands on the desktop.
	const FGeometry MiniMapGeometry = MiniMapImage->GetPaintSpaceGeometry();
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	if (MiniMapSize.X <= 0.0f || MiniMapSize.Y <= 0.0f)
	{
		return LayerId;
	}

	const URTSCombatPingSettings* const Settings = GetDefault<URTSCombatPingSettings>();
	const double NowSeconds = CombatPingSubsystem->GetRealTimeSeconds();
	for (const FRTSReinforcementsPing& Ping : CombatPingSubsystem->GetReinforcementsPings())
	{
		const float AgeSeconds = static_cast<float>(NowSeconds - Ping.M_SpawnRealTimeSeconds);
		FVector2D PingUV;
		if (AgeSeconds < 0.f || AgeSeconds > Ping.M_DurationSeconds
			|| not FowManager->GetMiniMapUVFromWorldLocation(Ping.M_WorldLocation, PingUV))
		{
			continue;
		}
		const FVector2D CenterAbsolute = MiniMapGeometry.LocalToAbsolute(PingUV * MiniMapSize);
		DrawReinforcementsPing(AllottedGeometry.AbsoluteToLocal(CenterAbsolute), Ping.M_Kind, AgeSeconds,
		                       Ping.M_DurationSeconds,
		                       *Settings, AllottedGeometry, OutDrawElements, LayerId + 1);
	}
	// Fill, rings and label each take a layer.
	constexpr int32 ReinforcementsLayerCount = 3;
	return LayerId + ReinforcementsLayerCount;
}

void UW_MiniMap::DrawReinforcementsPing(const FVector2D& CenterInWidget,
                                        const ERTSArrivalPingKind Kind,
                                        const float AgeSeconds,
                                        const float DurationSeconds,
                                        const URTSCombatPingSettings& Settings,
                                        const FGeometry& AllottedGeometry,
                                        FSlateWindowElementList& OutDrawElements,
                                        const int32 LayerId) const
{
	using namespace MiniMapReinforcementsPingConstants;
	using MiniMapCombatPingConstants::DrawArc;
	using MiniMapCombatPingConstants::FullCircleDegrees;
	const float Envelope = MiniMapCombatPingConstants::GetPingEnvelope(AgeSeconds, DurationSeconds);
	FSlateRenderer* const SlateRenderer = FSlateApplication::Get().GetRenderer();
	if (Envelope <= 0.f || SlateRenderer == nullptr)
	{
		return;
	}

	static const FText ReinforcementsText = NSLOCTEXT("MiniMap", "ReinforcementsPingLabel", "Reinforcements");
	static const FText EnemyDivisionText = NSLOCTEXT("MiniMap", "EnemyDivisionPingLabel", "Enemy Division");
	const bool bIsEnemyDivision = Kind == ERTSArrivalPingKind::EnemyDivision;
	const FText& ReinforcementsLabel = bIsEnemyDivision ? EnemyDivisionText : ReinforcementsText;
	const int32 TextSize = bM_IsTacticalMapView
		                       ? Settings.ReinforcementsTacticalMapTextSize
		                       : Settings.ReinforcementsMiniMapTextSize;
	const FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle(
		FName(TEXT("Bold")), TextSize, FFontOutlineSettings(TextOutlineSizePixels));
	const FVector2D LabelSize = SlateRenderer->GetFontMeasureService()->Measure(ReinforcementsLabel, FontInfo);
	const float MinRadius = bM_IsTacticalMapView
		                        ? Settings.ReinforcementsTacticalMapRadius
		                        : Settings.ReinforcementsMiniMapRadius;
	const float Radius = FMath::Max(MinRadius, LabelSize.X * 0.5f + LabelSize.Y * TextPaddingShare);

	const FLinearColor& Color = bIsEnemyDivision ? Settings.EnemyDivisionColor : Settings.ReinforcementsColor;
	DrawMiniMapDisc(CenterInWidget, Radius * 2.f, Color.CopyWithNewOpacity(Color.A * FillOpacity * Envelope),
	                AllottedGeometry, OutDrawElements, LayerId);

	const int32 RingLayerId = LayerId + 1;
	const float Phase = FMath::Frac(AgeSeconds / RipplePeriodSeconds);
	const float RingRadius = Radius * (1.f + RingPulseAmount * FMath::Sin(Phase * UE_TWO_PI));
	DrawArc(CenterInWidget, RingRadius, 0.f, FullCircleDegrees, Settings.ReinforcementsRingThickness,
	        Color.CopyWithNewOpacity(Color.A * Envelope), AllottedGeometry, OutDrawElements, RingLayerId);
	const float Expansion = FMath::InterpEaseOut(0.f, 1.f, Phase, RippleEaseExponent);
	const float RippleOpacity = Color.A * RippleOpacityShare * FMath::Square(1.f - Phase) * Envelope;
	DrawArc(CenterInWidget, Radius * FMath::Lerp(1.f, RippleEndRadiusShare, Expansion), 0.f, FullCircleDegrees,
	        Settings.ReinforcementsRingThickness, Color.CopyWithNewOpacity(RippleOpacity), AllottedGeometry,
	        OutDrawElements, RingLayerId);

	// The map may be rotated; the label is turned back so it always reads upright.
	const float CounterRotationRadians = FMath::DegreesToRadians(-GetRenderTransformAngle());
	const FPaintGeometry LabelGeometry = AllottedGeometry.ToPaintGeometry(
		LabelSize,
		FSlateLayoutTransform(CenterInWidget - LabelSize * 0.5f),
		FSlateRenderTransform(FQuat2D(CounterRotationRadians)));
	const FLinearColor LabelColor = FMath::Lerp(Color, FLinearColor::White, TextWhiteBlend);
	FSlateDrawElement::MakeText(OutDrawElements, RingLayerId + 1, LabelGeometry, ReinforcementsLabel, FontInfo,
	                            ESlateDrawEffect::None, LabelColor.CopyWithNewOpacity(Envelope));
}

int32 UW_MiniMap::DrawMapOrder(const FGeometry& AllottedGeometry,
                               FSlateWindowElementList& OutDrawElements,
                               const int32 LayerId) const
{
	const UWorld* const World = GetWorld();
	const URTSCombatPingSubsystem* const CombatPingSubsystem = IsValid(World)
		                                                           ? World->GetSubsystem<URTSCombatPingSubsystem>()
		                                                           : nullptr;
	if (not IsValid(CombatPingSubsystem) || not CombatPingSubsystem->GetLatestMapOrder().IsSet()
		|| not FSlateApplication::IsInitialized())
	{
		return LayerId;
	}
	const URTSCombatPingSettings* const Settings = GetDefault<URTSCombatPingSettings>();
	const FRTSMapOrderPing& Order = CombatPingSubsystem->GetLatestMapOrder().GetValue();
	const float AgeSeconds = static_cast<float>(
		CombatPingSubsystem->GetRealTimeSeconds() - Order.M_SpawnRealTimeSeconds);
	if (AgeSeconds < 0.f || AgeSeconds > Settings->MapOrderDurationSeconds)
	{
		return LayerId;
	}
	const AFowManager* const FowManager = GetIsValidFowManager();
	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	FVector2D OrderUV;
	if (not IsValid(FowManager) || not IsValid(MiniMapImage)
		|| not FowManager->GetMiniMapUVFromWorldLocation(Order.M_WorldLocation, OrderUV))
	{
		return LayerId;
	}
	// Paint space, as AllottedGeometry: the cached geometry also holds where the window stands on the desktop.
	const FGeometry MiniMapGeometry = MiniMapImage->GetPaintSpaceGeometry();
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	if (MiniMapSize.X <= 0.0f || MiniMapSize.Y <= 0.0f)
	{
		return LayerId;
	}
	const FVector2D CenterAbsolute = MiniMapGeometry.LocalToAbsolute(OrderUV * MiniMapSize);
	DrawMapOrderRing(AllottedGeometry.AbsoluteToLocal(CenterAbsolute), Order, AgeSeconds, *Settings,
	                 AllottedGeometry, OutDrawElements, LayerId + 1);
	// Fill, ring and word each take a layer.
	constexpr int32 MapOrderLayerCount = 3;
	return LayerId + MapOrderLayerCount;
}

void UW_MiniMap::DrawMapOrderRing(const FVector2D& CenterInWidget,
                                  const FRTSMapOrderPing& Order,
                                  const float AgeSeconds,
                                  const URTSCombatPingSettings& Settings,
                                  const FGeometry& AllottedGeometry,
                                  FSlateWindowElementList& OutDrawElements,
                                  const int32 LayerId) const
{
	using namespace MiniMapOrderConstants;
	const float Envelope = MiniMapCombatPingConstants::GetPingEnvelope(AgeSeconds, Settings.MapOrderDurationSeconds);
	FSlateRenderer* const SlateRenderer = FSlateApplication::Get().GetRenderer();
	if (Envelope <= 0.f || SlateRenderer == nullptr)
	{
		return;
	}

	const FText OrderText = GetOrderText(Order.M_Kind);
	const int32 TextSize = bM_IsTacticalMapView
		                       ? Settings.MapOrderTacticalMapTextSize
		                       : Settings.MapOrderMiniMapTextSize;
	const FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle(
		FName(TEXT("Bold")), TextSize, FFontOutlineSettings(TextOutlineSizePixels));
	const FVector2D TextExtent = SlateRenderer->GetFontMeasureService()->Measure(OrderText, FontInfo);
	const float MinStartRadius = bM_IsTacticalMapView
		                             ? Settings.MapOrderTacticalMapRadius
		                             : Settings.MapOrderMiniMapRadius;
	// The ring starts just around the word, so it never crosses it while expanding.
	const float StartRadius = FMath::Max(MinStartRadius, TextExtent.X * 0.5f + TextExtent.Y * TextPaddingShare);
	const float ExpandShare = FMath::Clamp(AgeSeconds / Settings.MapOrderExpandSeconds, 0.f, 1.f);
	const float Radius = StartRadius * FMath::InterpEaseOut(
		1.f, Settings.MapOrderExpandScale, ExpandShare, ExpandEaseExponent);

	const FLinearColor& Color = Settings.MapOrderColor;
	DrawMiniMapDisc(CenterInWidget, Radius * 2.f, Color.CopyWithNewOpacity(Color.A * FillOpacity * Envelope),
	                AllottedGeometry, OutDrawElements, LayerId);
	MiniMapCombatPingConstants::DrawArc(
		CenterInWidget, Radius, 0.f, MiniMapCombatPingConstants::FullCircleDegrees, Settings.MapOrderRingThickness,
		Color.CopyWithNewOpacity(Color.A * Envelope), AllottedGeometry, OutDrawElements, LayerId + 1);

	// The widget may be rotated; the word is turned back so it always reads upright.
	const float CounterRotationRadians = FMath::DegreesToRadians(-GetRenderTransformAngle());
	const FPaintGeometry TextGeometry = AllottedGeometry.ToPaintGeometry(
		TextExtent,
		FSlateLayoutTransform(CenterInWidget - TextExtent * 0.5f),
		FSlateRenderTransform(FQuat2D(CounterRotationRadians)));
	const FLinearColor TextColor = FMath::Lerp(Color, FLinearColor::White, TextWhiteBlend);
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, TextGeometry, OrderText, FontInfo,
	                            ESlateDrawEffect::None, TextColor.CopyWithNewOpacity(Envelope));
}

int32 UW_MiniMap::DrawMapObjectFilters(const FGeometry& AllottedGeometry,
                                       FSlateWindowElementList& OutDrawElements,
                                       const int32 LayerId) const
{
	// One cheap check while every filter is off (the default); no subsystem in the designer.
	const UWorld* const World = GetWorld();
	const URTSMapObjectFilterSubsystem* const MapObjectFilters = IsValid(World)
		                                                             ? World->GetSubsystem<URTSMapObjectFilterSubsystem>()
		                                                             : nullptr;
	if (not IsValid(MapObjectFilters) || not MapObjectFilters->GetShouldDrawAnyFilter(bM_IsTacticalMapView))
	{
		return LayerId;
	}
	const UImage* const MiniMapImage = GetIsValidMiniMapImg();
	if (not IsValid(MiniMapImage))
	{
		return LayerId;
	}
	// Paint space, as AllottedGeometry: the cached geometry also holds where the window stands on the desktop.
	const FGeometry MiniMapGeometry = MiniMapImage->GetPaintSpaceGeometry();
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	if (MiniMapSize.X <= 0.0f || MiniMapSize.Y <= 0.0f)
	{
		return LayerId;
	}

	const URTSMapObjectFilterSettings* const Settings = GetDefault<URTSMapObjectFilterSettings>();
	const int32 RingLayerId = LayerId + 1;
	for (const ERTSMapObjectFilter Filter : TEnumRange<ERTSMapObjectFilter>())
	{
		if (MapObjectFilters->GetShouldDrawFilter(Filter, bM_IsTacticalMapView))
		{
			DrawMapObjectFilterDots(MapObjectFilters->GetDiscoveredObjectUVs(Filter), Settings->GetLook(Filter),
			                        MiniMapGeometry, AllottedGeometry, OutDrawElements, RingLayerId);
		}
	}
	// Rings and dots each take a layer.
	constexpr int32 FilterLayerCount = 2;
	return LayerId + FilterLayerCount;
}

void UW_MiniMap::DrawMapObjectFilterDots(const TArray<FVector2D>& ObjectUVs,
                                         const FRTSMapObjectFilterLook& Look,
                                         const FGeometry& MiniMapGeometry,
                                         const FGeometry& AllottedGeometry,
                                         FSlateWindowElementList& OutDrawElements,
                                         const int32 LayerId) const
{
	const float DotDiameter = bM_IsTacticalMapView ? Look.TacticalMapDiameter : Look.MiniMapDiameter;
	const bool bDrawRing = Look.OutlineWidth > 0.f && Look.OutlineColor.A > 0.f;
	const float RingDiameter = DotDiameter + Look.OutlineWidth * 2.f;
	const FVector2D MiniMapSize = MiniMapGeometry.GetLocalSize();
	for (const FVector2D& ObjectUV : ObjectUVs)
	{
		const FVector2D CenterAbsolute = MiniMapGeometry.LocalToAbsolute(ObjectUV * MiniMapSize);
		const FVector2D CenterInWidget = AllottedGeometry.AbsoluteToLocal(CenterAbsolute);
		if (bDrawRing)
		{
			DrawMiniMapDisc(CenterInWidget, RingDiameter, Look.OutlineColor, AllottedGeometry, OutDrawElements,
			                LayerId);
		}
		DrawMiniMapDisc(CenterInWidget, DotDiameter, Look.Color, AllottedGeometry, OutDrawElements, LayerId + 1);
	}
}

void UW_MiniMap::DrawMiniMapDisc(const FVector2D& CenterInWidget,
                                    const float Diameter,
                                    const FLinearColor& Color,
                                    const FGeometry& AllottedGeometry,
                                    FSlateWindowElementList& OutDrawElements,
                                    const int32 LayerId) const
{
	// The unit icon brush is a fully rounded white box: a disc once tinted.
	const FVector2D DiscSize(Diameter, Diameter);
	FSlateDrawElement::MakeBox(
		OutDrawElements,
		LayerId,
		AllottedGeometry.ToPaintGeometry(DiscSize, FSlateLayoutTransform(CenterInWidget - DiscSize * 0.5f)),
		&M_MinimapIconBrush,
		ESlateDrawEffect::None,
		Color);
}

void UW_MiniMap::SetIsTacticalMapView(const bool bIsTacticalMapView)
{
	bM_IsTacticalMapView = bIsTacticalMapView;
	if (bM_IsTacticalMapView)
	{
		M_ZoomState.M_ZoomLevel = MiniMapRoundConstants::MinZoom;
	}
	ApplyRoundElementVisibility();
	UpdateMapRotation();
}

bool UW_MiniMap::GetIsRoundMap() const
{
	return M_RoundSettings.bIsRound && not bM_IsTacticalMapView;
}

void UW_MiniMap::SetZoomLevel(const float NewZoomLevel)
{
	const float MaxZoom = FMath::Max(MiniMapRoundConstants::MinZoom, M_RoundSettings.MaxZoom);
	M_ZoomState.M_ZoomLevel = GetIsRoundMap()
		                          ? FMath::Clamp(NewZoomLevel, MiniMapRoundConstants::MinZoom, MaxZoom)
		                          : MiniMapRoundConstants::MinZoom;
	UpdateZoomVisuals();
	UpdateMapRotation();
}

void UW_MiniMap::SetupRoundElements()
{
	if (IsValid(MapOverlayLayer))
	{
		MapOverlayLayer->SetOwnerMiniMap(this);
		MapOverlayLayer->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (IsValid(ZoomInButton))
	{
		ZoomInButton->OnClicked.AddUniqueDynamic(this, &UW_MiniMap::OnZoomInClicked);
	}
	if (IsValid(ZoomOutButton))
	{
		ZoomOutButton->OnClicked.AddUniqueDynamic(this, &UW_MiniMap::OnZoomOutClicked);
	}
	ApplyMaterialOverrideFromCommandLine(MiniMapBorder, MiniMapRoundConstants::BorderMaterialCommandLineKey);
	ApplyMaterialOverrideFromCommandLine(MiniMapGlassPane, MiniMapRoundConstants::GlassPaneMaterialCommandLineKey);
	ApplyRoundElementVisibility();
	ApplyBorderAndPaneRadius();
	UpdateZoomVisuals();
}

void UW_MiniMap::ApplyRoundElementVisibility() const
{
	const bool bIsRound = GetIsRoundMap();
	const ESlateVisibility GlassVisibility = bIsRound ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	const ESlateVisibility ControlVisibility = bIsRound ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (IsValid(MiniMapGlassPane))
	{
		MiniMapGlassPane->SetVisibility(GlassVisibility);
	}
	if (IsValid(MiniMapBorder))
	{
		MiniMapBorder->SetVisibility(GlassVisibility);
	}
	// The container only passes hits on to the dial and buttons inside it.
	if (IsValid(ZoomControls))
	{
		ZoomControls->SetVisibility(bIsRound ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (IsValid(ZoomLevelText))
	{
		ZoomLevelText->SetVisibility(GlassVisibility);
	}
	if (IsValid(ZoomDialScale))
	{
		ZoomDialScale->SetVisibility(GlassVisibility);
	}
	// The dial must be hit-testable so hovering it (for the Ctrl lock) and pressing it are seen.
	if (IsValid(ZoomDial))
	{
		ZoomDial->SetVisibility(ControlVisibility);
	}
	if (IsValid(ZoomInButton))
	{
		ZoomInButton->SetVisibility(ControlVisibility);
	}
	if (IsValid(ZoomOutButton))
	{
		ZoomOutButton->SetVisibility(ControlVisibility);
	}
}

void UW_MiniMap::ApplyBorderAndPaneRadius() const
{
	for (UImage* const GlassImage : {MiniMapGlassPane.Get(), MiniMapBorder.Get()})
	{
		if (not IsValid(GlassImage))
		{
			continue;
		}
		// A texture brush has no material to drive; that is a valid designer choice.
		if (UMaterialInstanceDynamic* const GlassMaterial = GlassImage->GetDynamicMaterial())
		{
			GlassMaterial->SetScalarParameterValue(MiniMapRoundConstants::InnerRadiusParameter,
			                                       M_RoundSettings.MapRadiusShare);
		}
	}
}

void UW_MiniMap::ApplyMaterialOverrideFromCommandLine(UImage* const Image, const TCHAR* const CommandLineKey) const
{
	FString MaterialPath;
	if (not IsValid(Image) || not FParse::Value(FCommandLine::Get(), CommandLineKey, MaterialPath))
	{
		return;
	}
	UMaterialInterface* const Material = LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
	if (not IsValid(Material))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("MiniMap material override %s%s could not be loaded.\n See UW_MiniMap::ApplyMaterialOverrideFromCommandLine"),
			CommandLineKey, *MaterialPath));
		return;
	}
	Image->SetBrushFromMaterial(Material);
}

void UW_MiniMap::UpdateZoomDialLock()
{
	if (not GetIsRoundMap() || not IsValid(ZoomDial))
	{
		StopZoomDialLock();
		return;
	}
	const bool bIsLockKeyDown = GetIsZoomDialLockKeyDown();
	if (M_ZoomState.bM_IsDialLocked)
	{
		if (not bIsLockKeyDown)
		{
			StopZoomDialLock();
		}
		return;
	}
	if (not bIsLockKeyDown || M_ZoomState.bM_IsDialDragging || not ZoomDial->IsHovered())
	{
		return;
	}
	M_ZoomState.bM_IsDialLocked = true;
	M_ZoomState.M_DialLockScreenPosition = M_ZoomState.M_LastMouseScreenPosition;
	RefreshCameraEdgeScrollSuppression();
}

void UW_MiniMap::StopZoomDialLock()
{
	if (not M_ZoomState.bM_IsDialLocked)
	{
		return;
	}
	M_ZoomState.bM_IsDialLocked = false;
	RefreshCameraEdgeScrollSuppression();
}

void UW_MiniMap::StopZoomDialDrag()
{
	if (not M_ZoomState.bM_IsDialDragging)
	{
		return;
	}
	M_ZoomState.bM_IsDialDragging = false;
	RefreshCameraEdgeScrollSuppression();
}

bool UW_MiniMap::GetIsZoomDialLockKeyDown() const
{
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsControlDown())
	{
		return true;
	}
	// The game viewport's own key state also sees keys Slate sends to it (e.g. from automated tests).
	const APlayerController* const PlayerController = GetOwningPlayer();
	if (not IsValid(PlayerController))
	{
		return false;
	}
	return PlayerController->IsInputKeyDown(EKeys::LeftControl) || PlayerController->IsInputKeyDown(EKeys::RightControl);
}

bool UW_MiniMap::GetIsScreenPositionOnZoomDial(const FVector2D& ScreenPosition) const
{
	if (not IsValid(ZoomDial) || not ZoomDial->IsVisible())
	{
		return false;
	}
	// The knob is round: only presses inside its circle grab it, the corners stay map presses.
	const FGeometry DialGeometry = ZoomDial->GetCachedGeometry();
	const FVector2D DialSize = FVector2D(DialGeometry.GetLocalSize());
	if (DialSize.X <= 0.0 || DialSize.Y <= 0.0)
	{
		return false;
	}
	const FVector2D DialHalfSize = DialSize * 0.5;
	const FVector2D FromDialCentre = FVector2D(DialGeometry.AbsoluteToLocal(ScreenPosition)) - DialHalfSize;
	return FromDialCentre.SizeSquared() <= FMath::Square(FMath::Min(DialHalfSize.X, DialHalfSize.Y));
}

void UW_MiniMap::AddZoomFromDialTravel(const double TravelUpPixels)
{
	if (FMath::IsNearlyZero(TravelUpPixels))
	{
		return;
	}
	SetZoomLevel(M_ZoomState.M_ZoomLevel + static_cast<float>(TravelUpPixels) * M_RoundSettings.DialZoomPerPixel);
}

void UW_MiniMap::UpdateZoomVisuals() const
{
	const float ZoomLevel = M_ZoomState.M_ZoomLevel;
	if (IsValid(ZoomLevelText))
	{
		FNumberFormattingOptions ZoomFormat;
		ZoomFormat.MinimumFractionalDigits = 0;
		ZoomFormat.MaximumFractionalDigits = 1;
		// Just the number: the readout's plate sits between the dial's 2 and 3 and has no room for an "x".
		ZoomLevelText->SetText(FText::AsNumber(ZoomLevel, &ZoomFormat));
	}
	// A texture brush has no material to drive; that is a valid designer choice.
	UMaterialInstanceDynamic* const DialMaterial = IsValid(ZoomDial) ? ZoomDial->GetDynamicMaterial() : nullptr;
	if (DialMaterial != nullptr)
	{
		DialMaterial->SetScalarParameterValue(MiniMapRoundConstants::DialAngleParameter, GetDialAngleDegrees());
	}
	UMaterialInstanceDynamic* const ScaleMaterial = IsValid(ZoomDialScale) ? ZoomDialScale->GetDynamicMaterial() : nullptr;
	if (ScaleMaterial != nullptr)
	{
		ScaleMaterial->SetScalarParameterValue(MiniMapRoundConstants::DialStartAngleParameter,
		                                       M_RoundSettings.DialStartAngleDegrees);
		ScaleMaterial->SetScalarParameterValue(MiniMapRoundConstants::DialEndAngleParameter,
		                                       M_RoundSettings.DialEndAngleDegrees);
		ScaleMaterial->SetScalarParameterValue(MiniMapRoundConstants::DialZoomStepsParameter,
		                                       M_RoundSettings.MaxZoom - MiniMapRoundConstants::MinZoom);
		ScaleMaterial->SetScalarParameterValue(MiniMapRoundConstants::DialZoomShareParameter, GetDialZoomShare());
	}
}

float UW_MiniMap::GetDialZoomShare() const
{
	const float ZoomRange = M_RoundSettings.MaxZoom - MiniMapRoundConstants::MinZoom;
	if (ZoomRange <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	return FMath::Clamp((M_ZoomState.M_ZoomLevel - MiniMapRoundConstants::MinZoom) / ZoomRange, 0.0f, 1.0f);
}

float UW_MiniMap::GetDialAngleDegrees() const
{
	return FMath::Lerp(M_RoundSettings.DialStartAngleDegrees, M_RoundSettings.DialEndAngleDegrees, GetDialZoomShare());
}

void UW_MiniMap::OnZoomInClicked()
{
	SetZoomLevel(M_ZoomState.M_ZoomLevel + M_RoundSettings.ButtonZoomStep);
}

void UW_MiniMap::OnZoomOutClicked()
{
	SetZoomLevel(M_ZoomState.M_ZoomLevel - M_RoundSettings.ButtonZoomStep);
}

bool UW_MiniMap::GetCameraViewUV(FVector2D& OutUV) const
{
	if (not IsValid(MiniMapImg))
	{
		return false;
	}
	// The camera pawn writes its view's four ground corners (map UV) into the map material each frame.
	const UMaterialInstanceDynamic* const MapMaterial = Cast<UMaterialInstanceDynamic>(MiniMapImg->GetBrush().GetResourceObject());
	if (not IsValid(MapMaterial))
	{
		return false;
	}
	FLinearColor FrameTop = FLinearColor::Transparent;
	FLinearColor FrameBottom = FLinearColor::Transparent;
	if (not MapMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(MiniMapRoundConstants::CameraFrameTopParameter), FrameTop)
		|| not MapMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(MiniMapRoundConstants::CameraFrameBottomParameter), FrameBottom))
	{
		return false;
	}
	const FVector2D CornerSum = FVector2D(FrameTop.R + FrameTop.B + FrameBottom.R + FrameBottom.B,
	                                      FrameTop.G + FrameTop.A + FrameBottom.G + FrameBottom.A);
	if (CornerSum.IsNearlyZero())
	{
		return false;
	}
	constexpr double CornerCount = 4.0;
	OutUV = CornerSum / CornerCount;
	return true;
}

FVector2D UW_MiniMap::GetRoundViewCentreUV() const
{
	const FVector2D MapCentreUV(0.5, 0.5);
	if (not GetIsRoundMap() || M_ZoomState.M_ZoomLevel <= MiniMapRoundConstants::MinZoom)
	{
		return MapCentreUV;
	}
	FVector2D CameraUV;
	if (not GetCameraViewUV(CameraUV))
	{
		return M_ZoomState.M_ViewCentreUV;
	}
	// The circle shows a disc of radius 0.5 / zoom (map UV); keep it inside the map so the glass stays full.
	const double VisibleRadiusUV = 0.5 / M_ZoomState.M_ZoomLevel;
	return FVector2D(FMath::Clamp(CameraUV.X, VisibleRadiusUV, 1.0 - VisibleRadiusUV),
	                 FMath::Clamp(CameraUV.Y, VisibleRadiusUV, 1.0 - VisibleRadiusUV));
}

void UW_MiniMap::ApplyRoundMask(UMaterialInstanceDynamic& MapMaterial) const
{
	using namespace MiniMapRoundConstants;
	if (not GetIsRoundMap())
	{
		MapMaterial.SetScalarParameterValue(RoundMaskRadiusParameter, RoundMaskOffRadius);
		return;
	}
	const float ZoomLevel = M_ZoomState.M_ZoomLevel;
	const FVector2D ViewCentreUV = M_ZoomState.M_ViewCentreUV;
	MapMaterial.SetVectorParameterValue(RoundMaskCenterParameter,
	                                    FLinearColor(ViewCentreUV.X, ViewCentreUV.Y, 0.0f, 0.0f));
	// The image is scaled so its side is the circle's diameter times the zoom: the circle is 0.5 / zoom in its UV.
	MapMaterial.SetScalarParameterValue(RoundMaskRadiusParameter, 0.5f / ZoomLevel);
	const double FrameWidth = FMath::Max(M_MapRotationState.M_AppliedFrameSize.X, 1.0);
	const double PixelsPerUV = FrameWidth * M_RoundSettings.MapRadiusShare * ZoomLevel;
	MapMaterial.SetScalarParameterValue(RoundMaskFeatherParameter,
	                                    static_cast<float>(RoundMaskFeatherPixels / PixelsPerUV));
}

bool UW_MiniMap::GetMapCircle(const FGeometry& AllottedGeometry,
                              const FGeometry& ImageGeometry,
                              FVector2D& OutCentre,
                              float& OutRadius) const
{
	FVector2D FrameTopLeft;
	FVector2D FrameSize;
	if (not GetMapFrameRect(AllottedGeometry, ImageGeometry, FrameTopLeft, FrameSize))
	{
		return false;
	}
	OutCentre = FrameTopLeft + FrameSize * 0.5;
	OutRadius = static_cast<float>(FMath::Min(FrameSize.X, FrameSize.Y) * 0.5) * M_RoundSettings.MapRadiusShare;
	return OutRadius > 0.0f;
}

bool UW_MiniMap::GetIsScreenPositionInMapCircle(const FVector2D& ScreenPosition) const
{
	if (not IsValid(MiniMapImg))
	{
		return false;
	}
	const FGeometry WidgetGeometry = GetCachedGeometry();
	FVector2D Centre;
	float Radius = 0.0f;
	if (not GetMapCircle(WidgetGeometry, MiniMapImg->GetCachedGeometry(), Centre, Radius))
	{
		return false;
	}
	return FVector2D::Distance(FVector2D(WidgetGeometry.AbsoluteToLocal(ScreenPosition)), Centre) <= Radius;
}

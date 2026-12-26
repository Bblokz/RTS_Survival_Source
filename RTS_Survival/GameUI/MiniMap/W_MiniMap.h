// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "RTS_Survival/GameUI/MiniMap/RTSMinimapIconHelpers.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "W_MiniMap.generated.h"

struct FRTSMinimapCustomIconDrawData;
class AFowManager;
class URTSCombatPingSettings;
enum class ERTSArrivalPingKind : uint8;
struct FRTSMapOrderPing;
struct FRTSMapObjectFilterLook;
class UButton;
class UPanelWidget;
class UImage;
class UMiniMapOverlayLayer;
class UTextBlock;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture;
class UTexture2D;

/** Delegate broadcast whenever the mini‐map is clicked, giving UV in [0,1]. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMiniMapClicked, FVector2D, LocalClickUV);

/**
 * @brief Look of the glass over the minimap edges: a refracting band, a lit rim, a reflection streak, frost and
 * post-apocalyptic scratches. Edited on W_BP_MiniMap (Class Defaults, MiniMap|Glass) with a live designer preview.
 */
USTRUCT(BlueprintType)
struct FMiniMapGlassSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass")
	bool bShowGlass = true;

	/** Width of the glass edge band as a fraction of the minimap's shortest side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float GlassWidth = 0.09f;

	/** Rounding of the glass corners as a fraction of the shortest side (0 = sharp square corners). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass", meta = (ClampMin = "0.0", ClampMax = "0.25"))
	float CornerRadius = 0.02f;

	/** How strongly the map bends under the glass band (lens magnification towards the edge). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Refraction = 0.3f;

	/** Falloff of the edge tint from the border inwards; higher keeps the tint closer to the border. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass", meta = (ClampMin = "0.5", ClampMax = "8.0"))
	float FresnelPower = 2.2f;

	/** Colour of the glass towards the border; alpha is its strength. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass")
	FLinearColor EdgeTint = FLinearColor(0.7f, 0.86f, 1.0f, 0.22f);

	/** Brightness of the thin highlight just inside the border (lit from the top left). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Rim", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float RimIntensity = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Rim", meta = (ClampMin = "0.5", ClampMax = "8.0"))
	float RimWidthPx = 1.5f;

	/** Dark line where the glass meets the frame, giving the pane its thickness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Rim", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InnerShadow = 0.35f;

	/** Diagonal reflection band across the glass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Reflection", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StreakIntensity = 0.16f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Reflection", meta = (ClampMin = "-180.0", ClampMax = "180.0"))
	float StreakAngleDegrees = 38.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Reflection", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float StreakWidth = 0.1f;

	/** Moves the streak across the glass (-0.5 .. 0.5 of the minimap). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Reflection", meta = (ClampMin = "-0.75", ClampMax = "0.75"))
	float StreakOffset = -0.18f;

	/** Cloudy frost on the glass band. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Frost", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FrostIntensity = 0.1f;

	/** Frost blobs across the minimap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Frost", meta = (ClampMin = "1.0", ClampMax = "64.0"))
	float FrostScale = 7.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Scratches", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScratchIntensity = 0.3f;

	/** Scratch cells across the minimap; more cells give more, shorter scratches. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Scratches", meta = (ClampMin = "1.0", ClampMax = "64.0"))
	float ScratchDensity = 11.0f;

	/** Share of cells that hold a scratch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Scratches", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScratchCoverage = 0.45f;

	/** Scratch length relative to its cell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Scratches", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float ScratchLength = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Scratches", meta = (ClampMin = "0.25", ClampMax = "4.0"))
	float ScratchWidthPx = 0.8f;

	/** 1 keeps scratches on the glass band only, 0 spreads them over the whole minimap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Scratches", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScratchEdgeBias = 0.75f;

	/** Changes the scratch pattern. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glass|Scratches")
	float ScratchSeed = 3.0f;
};

/** How the turning map fits inside its fixed (unrotated) frame. */
UENUM(BlueprintType)
enum class EMiniMapRotationFit : uint8
{
	// Shrinks the map just enough at each angle that the whole map stays inside the frame.
	FitWholeMap,
	// Always shows the map at the size that fits at 45 degrees, so it does not grow and shrink while turning.
	ConstantFit,
	// Keeps the full size; the frame cuts off the map's corners at diagonal angles.
	ClipCorners
};

/**
 * @brief Makes the map turn with the camera so left and right on the minimap match left and right on screen.
 * Edited on W_BP_MiniMap (Class Defaults, MiniMap|Rotation).
 */
USTRUCT(BlueprintType)
struct FMiniMapRotationSettings
{
	GENERATED_BODY()

	/** Off: the map keeps the map's start direction, whatever way the camera faces. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotation")
	bool bRotateWithCamera = true;

	// The frame corners a turned map leaves open show what lies behind the minimap widget (the HUD plate).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rotation", meta = (EditCondition = "bRotateWithCamera"))
	EMiniMapRotationFit Fit = EMiniMapRotationFit::FitWholeMap;
};

/**
 * @brief The round minimap: a map circle under glass that turns with the camera and zooms in on the camera.
 * Edited on W_BP_MiniMap (Class Defaults, MiniMap|Round). The tactical map is never round.
 */
USTRUCT(BlueprintType)
struct FMiniMapRoundSettings
{
	GENERATED_BODY()

	/** Off: the square minimap (no zoom; the zoom controls, glass pane and border are hidden). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round")
	bool bIsRound = true;

	/** Radius of the map circle as a share of half the widget size; the border's glass ring sits outside it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float MapRadiusShare = 0.925f;

	/** 1 = the circle just fits inside the map, so the glass is always full of map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Zoom", meta = (ClampMin = "1.0", ClampMax = "16.0"))
	float MaxZoom = 4.0f;

	/** Zoom added by one click on the plus or minus button. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Zoom", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float ButtonZoomStep = 0.5f;

	/** Zoom added by one notch of the mouse scroll wheel over the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Zoom", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float ScrollZoomStep = 0.25f;

	/** Zoom per pixel of mouse travel while the dial is held (Ctrl over the dial, or a left drag on it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Zoom", meta = (ClampMin = "0.001", ClampMax = "0.2"))
	float DialZoomPerPixel = 0.01f;

	/**
	 * Screen angle (degrees, clockwise from pointing right) of the dial's pointer at 1x; the scale's first tick.
	 * The 1..4 labels of W_BP_MiniMap are placed for -25..115 (Source/Tools/RoundMiniMap/build_minimap_widget.py).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Zoom", meta = (ClampMin = "-180.0", ClampMax = "180.0"))
	float DialStartAngleDegrees = -25.0f;

	/** Screen angle (degrees, clockwise from pointing right) of the dial's pointer at MaxZoom; the scale's last tick. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Zoom", meta = (ClampMin = "-180.0", ClampMax = "180.0"))
	float DialEndAngleDegrees = 115.0f;
};

/**
 * @brief Widget displaying the world mini‐map and handling mouse input.
 * Left click / drag moves the camera (OnMiniMapClicked); right click orders the selected units to move there.
 * The map image turns with the camera's yaw inside the fixed frame; overlays follow the image's geometry.
 */
UCLASS()
class UW_MiniMap : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @return the UImage used to render the mini‐map, or nullptr (and logs) if invalid */
	UFUNCTION(BlueprintCallable, BlueprintPure)
	UImage* GetIsValidMiniMapImg() const;

	AFowManager* GetIsValidFowManager() const;

	/**
	 * @brief Keeps the static terrain capture and live FOW textures in one minimap material.
	 * @param Active Live player-vision render target.
	 * @param Passive Live explored-area render target.
	 * @param Terrain One-shot playable-area capture owned by the game state.
	 * @param FowManager Supplies icon and coordinate data used by the widget.
	 */
	void InitMiniMapRTs(const TObjectPtr<UTexture>& Active,
	                    const TObjectPtr<UTexture>& Passive,
	                    const TObjectPtr<UTexture>& Terrain,
	                    const TObjectPtr<AFowManager>& FowManager);

	/** Applies new glass settings at runtime (both the map refraction and the overlay). */
	UFUNCTION(BlueprintCallable, Category = "MiniMap|Glass")
	void SetGlassSettings(const FMiniMapGlassSettings& NewGlassSettings);

	const FMiniMapGlassSettings& GetGlassSettings() const { return M_GlassSettings; }

	/** The tactical map draws its combat pings at the tactical map size from the Combat Pings settings. */
	void SetIsTacticalMapView(const bool bIsTacticalMapView);

	/** Angle (degrees) of the map's start direction; used while the map does not turn with the camera. */
	void SetFixedMapAngle(const float AngleDegrees);
	float GetFixedMapAngle() const { return M_MapRotationState.M_FixedMapAngleDegrees; }

	/** @return The angle (degrees, clockwise on screen) the map image is turned by right now. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "MiniMap|Rotation")
	float GetMapAngleDegrees() const { return M_MapRotationState.M_AppliedAngleDegrees; }

	/**
	 * @brief Converts a mouse position to map UV through the image's turn and scale (the turned map's own UV).
	 * @param ScreenPosition Mouse position (desktop space, as in pointer events).
	 * @param OutUV Map UV, not clamped.
	 * @return Whether the position lies on the map itself (UV inside 0..1).
	 */
	bool GetMiniMapUVFromScreenPosition(const FVector2D& ScreenPosition, FVector2D& OutUV) const;

	bool GetIsDraggingCamera() const { return M_PointerState.bM_IsDraggingCamera; }

	/** @return Whether the map is drawn as the round, zoomable minimap right now (never the tactical map). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "MiniMap|Round")
	bool GetIsRoundMap() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "MiniMap|Round")
	float GetZoomLevel() const { return M_ZoomState.M_ZoomLevel; }

	/** Sets the zoom of the round map (clamped to 1..MaxZoom); updates the dial, the text and the map at once. */
	UFUNCTION(BlueprintCallable, Category = "MiniMap|Round")
	void SetZoomLevel(const float NewZoomLevel);

	float GetMapRadiusShare() const { return M_RoundSettings.MapRadiusShare; }
	bool GetIsZoomDialLocked() const { return M_ZoomState.bM_IsDialLocked; }
	UImage* GetZoomDial() const { return ZoomDial; }
	UImage* GetZoomDialScale() const { return ZoomDialScale; }
	UButton* GetZoomInButton() const { return ZoomInButton; }
	UButton* GetZoomOutButton() const { return ZoomOutButton; }
	UTextBlock* GetZoomLevelText() const { return ZoomLevelText; }

	/** @return Screen angle (degrees, clockwise from pointing right) the dial's pointer shows for the current zoom. */
	float GetDialAngleDegrees() const;

	/** @return Whether the zoom dial is held right now (Ctrl over the dial, or a left drag on it). */
	bool GetIsZoomDialHeld() const { return M_ZoomState.bM_IsDialLocked || M_ZoomState.bM_IsDialDragging; }

	/**
	 * @brief Paints everything that lies on the map (wedges, routes, icons, text, pings) in the given geometry, under
	 * the glass. Called by UMiniMapOverlayLayer, or by this widget's own paint when the layer is missing.
	 * @param AllottedGeometry Geometry of the widget painting (covers the whole minimap).
	 * @param OutDrawElements Paint output.
	 * @param LayerId First free layer.
	 * @return The last layer used.
	 */
	int32 PaintMapOverlays(const FGeometry& AllottedGeometry,
	                       FSlateWindowElementList& OutDrawElements,
	                       const int32 LayerId) const;

	/** Fired when the user clicks or drags on the mini-map; UV coordinates in [0,1]. */
	UPROPERTY(BlueprintAssignable, Category="MiniMap")
	FOnMiniMapClicked OnMiniMapClicked;

protected:
	/** Bound widget in the UMG designer. */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UImage> MiniMapImg;

	// Paints the icons, pings and routes between the map and the glass; see UMiniMapOverlayLayer.
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UMiniMapOverlayLayer> MapOverlayLayer;

	// Glass over the round map (material gets InnerRadius = MapRadiusShare).
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> MiniMapGlassPane;

	// Glass ring around the round map that lights the map edge (material gets InnerRadius = MapRadiusShare).
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> MiniMapBorder;

	// Holds every zoom control (dial, scale, 1..4 labels, buttons, text); collapsed while the map is not round.
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> ZoomControls;

	// Lobed zoom knob (material gets DialAngle, so the lobes and pointer turn while the light stays put).
	// Hover + hold Ctrl, or left-drag it, to zoom.
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> ZoomDial;

	// Tick arc around the knob (material gets the dial angles, ZoomSteps and ZoomShare to light the ticks up to the zoom).
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> ZoomDialScale;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> ZoomInButton;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UButton> ZoomOutButton;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ZoomLevelText;

	/** Round map, zoom and dial; tweak in the Class Defaults of W_BP_MiniMap. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MiniMap|Round", meta = (DisplayName = "Round Settings"))
	FMiniMapRoundSettings M_RoundSettings;

	virtual void NativePreConstruct() override;

	virtual void NativeConstruct() override;

	// Ends a running drag, so the camera's edge scroll is never left switched off.
	virtual void NativeDestruct() override;

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Glass over the minimap edges; tweak in the Class Defaults of W_BP_MiniMap (previews in the designer). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MiniMap|Glass", meta = (DisplayName = "Glass Settings"))
	FMiniMapGlassSettings M_GlassSettings;

	// Drawn last, over the map, the unit icons and the camera frustum, so they all sit under the glass.
	UPROPERTY(EditAnywhere, Category = "MiniMap|Glass", meta = (DisplayName = "Glass Overlay Material"))
	TSoftObjectPtr<UMaterialInterface> M_GlassOverlayMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/RTS_Survival/Blueprints/GameUI/MiniMap/M_UI_MiniMapGlass.M_UI_MiniMapGlass")));


	virtual int32 NativePaint(const FPaintArgs& Args,
	                          const FGeometry& AllottedGeometry,
	                          const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements,
	                          int32 LayerId,
	                          const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;

	/** Turning of the map with the camera; tweak in the Class Defaults of W_BP_MiniMap. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MiniMap|Rotation", meta = (DisplayName = "Rotation Settings"))
	FMiniMapRotationSettings M_RotationSettings;

	/** Left press starts a camera drag; right press starts a move order given on release. */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry,
	                                       const FPointerEvent& InMouseEvent) override;

	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

	/** Scrolling over the round map zooms it. */
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	// Runtime turn of the map image and the mouse buttons held on it.
	struct FMiniMapRotationState
	{
		float M_FixedMapAngleDegrees = 0.0f;
		float M_AppliedAngleDegrees = 0.0f;
		bool bM_HasAppliedRotation = false;
		// The fit scale depends on the frame's shape; a layout change (e.g. the tactical map opening) re-fits.
		FVector2D M_AppliedFrameSize = FVector2D::ZeroVector;
		// Glass refraction bends the map's own edges; it only lines up with the frame while the map is axis aligned.
		float M_AppliedRefractionShare = 1.0f;
	};

	struct FMiniMapPointerState
	{
		bool bM_IsDraggingCamera = false;
		bool bM_IsRightPressOnMap = false;
		FVector2D M_LastDragUV = FVector2D(-1.0, -1.0);
		// A zoomed map re-centres on the camera while it moves; a drag reads the map as it was when pressed, or the
		// spot under the cursor would run away from the cursor.
		FGeometry M_DragStartImageGeometry;
		bool bM_HasDragStartImageGeometry = false;
	};

	// Zoom of the round map and the dial that sets it.
	struct FMiniMapZoomState
	{
		float M_ZoomLevel = 1.0f;
		// Ctrl held over the dial: the cursor stays put and mouse travel turns the dial.
		bool bM_IsDialLocked = false;
		FVector2D M_DialLockScreenPosition = FVector2D::ZeroVector;
		// Left press on the dial: dragging up/down turns it.
		bool bM_IsDialDragging = false;
		double M_DialDragLastScreenY = 0.0;
		// Last mouse position seen over this widget; where a Ctrl lock pins the cursor.
		FVector2D M_LastMouseScreenPosition = FVector2D::ZeroVector;
		// Map UV the round view is centred on (the camera, kept far enough from the map edge).
		FVector2D M_ViewCentreUV = FVector2D(0.5, 0.5);
		float M_AppliedZoomLevel = -1.0f;
	};

	// What this widget last told the camera controller about edge scrolling.
	bool bM_IsEdgeScrollSuppressedByMiniMap = false;

	FMiniMapRotationState M_MapRotationState;
	FMiniMapPointerState M_PointerState;
	FMiniMapZoomState M_ZoomState;

	void SetupRoundElements();
	void ApplyRoundElementVisibility() const;
	void ApplyBorderAndPaneRadius() const;
	void ApplyMaterialOverrideFromCommandLine(UImage* const Image, const TCHAR* const CommandLineKey) const;
	void UpdateZoomDialLock();
	void StopZoomDialLock();
	void StopZoomDialDrag();
	bool GetIsZoomDialLockKeyDown() const;
	bool GetIsScreenPositionOnZoomDial(const FVector2D& ScreenPosition) const;
	void AddZoomFromDialTravel(const double TravelUpPixels);
	void UpdateZoomVisuals() const;
	// 0 at 1x, 1 at MaxZoom: how far the dial is turned along its scale.
	float GetDialZoomShare() const;

	UFUNCTION()
	void OnZoomInClicked();

	UFUNCTION()
	void OnZoomOutClicked();

	/** @return Map UV under the camera's view (centre of the camera frame), or false before the camera is known. */
	bool GetCameraViewUV(FVector2D& OutUV) const;

	/**
	 * @brief Where the round view is centred: the camera while zoomed in, kept far enough from the map edge that the
	 * circle stays full of map; the map's centre at zoom 1.
	 */
	FVector2D GetRoundViewCentreUV() const;

	/** Pushes the round mask (centre and radius in the map image's UV) into the map material. */
	void ApplyRoundMask(UMaterialInstanceDynamic& MapMaterial) const;

	/**
	 * @brief The map circle in a geometry's local space.
	 * @param AllottedGeometry Geometry of this widget or a widget covering it (the overlay layer).
	 * @param ImageGeometry The map image's geometry in the same space (paint space while painting, cached otherwise).
	 * @param OutCentre Circle centre.
	 * @param OutRadius Radius of the map (inside the border).
	 * @return False while the map image has no size.
	 */
	bool GetMapCircle(const FGeometry& AllottedGeometry,
	                  const FGeometry& ImageGeometry,
	                  FVector2D& OutCentre,
	                  float& OutRadius) const;

	bool GetIsScreenPositionInMapCircle(const FVector2D& ScreenPosition) const;

	// Slate clips to quads only; three turned squares around the circle intersect to a 12-gon that hugs it.
	int32 PushRoundClip(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements) const;

	void UpdateMapRotation();
	float GetTargetMapAngle() const;

	/**
	 * @brief The scale that keeps the turned map inside the frame for the chosen fit.
	 * @param AngleDegrees Turn of the map image.
	 * @return 1 for an axis-aligned map or ClipCorners; less while the map is turned.
	 */
	float GetMapFitScale(const float AngleDegrees) const;

	void ApplyMapRotation(const float AngleDegrees);

	/**
	 * @brief The unturned rect of the map image in this widget's local space: the fixed frame the map turns in.
	 * The glass and the frame hit test use it so they do not turn with the map.
	 * @param AllottedGeometry Geometry the rect is expressed in (paint or tick geometry of this widget).
	 * @param ImageGeometry The map image's geometry in the same space as AllottedGeometry.
	 * @param OutTopLeft Top-left corner of the frame.
	 * @param OutSize Size of the frame.
	 * @return False while the image has no size yet.
	 */
	static bool GetMapFrameRect(const FGeometry& AllottedGeometry,
	                            const FGeometry& ImageGeometry,
	                            FVector2D& OutTopLeft,
	                            FVector2D& OutSize);

	bool GetIsScreenPositionInMapFrame(const FVector2D& ScreenPosition) const;

	/** UV under a screen position through a given (possibly frozen) map image geometry. */
	static bool GetUVFromImageGeometry(const FGeometry& ImageGeometry, const FVector2D& ScreenPosition, FVector2D& OutUV);

	void BroadcastCameraDragUV(const FVector2D& UnclampedUV);

	void StopCameraDrag();

	/**
	 * @brief Edge scrolling stops while the map is dragged, while the dial is held, and while the cursor rests on the
	 * dial or the + / - buttons (they sit near the screen edge). Tells the camera only when the answer changes, so
	 * the minimap and the tactical map (same class) never undo each other.
	 */
	void RefreshCameraEdgeScrollSuppression();
	bool GetIsZoomControlHovered() const;
	void SetCameraEdgeScrollSuppressed(const bool bIsSuppressed) const;

	void IssueMoveOrderAtMiniMapUV(const FVector2D& UV) const;

	/**
	 * @brief Ground under a minimap UV, traced straight down like the camera jump.
	 * @param UV Map UV in 0..1.
	 * @param OutGroundLocation The ground point (the map centre's height if nothing is hit).
	 * @return False without a fow manager or world.
	 */
	bool GetGroundLocationFromMiniMapUV(const FVector2D& UV, FVector& OutGroundLocation) const;


	int32 DrawMiniMapUnitColorIcons(const FGeometry& AllottedGeometry,
	                                FSlateWindowElementList& OutDrawElements,
	                                const int32 LayerId) const;

	int32 DrawCustomMiniMapTextureIcons(const FGeometry& AllottedGeometry,
	                                   FSlateWindowElementList& OutDrawElements,
	                                   const int32 LayerId) const;

	/**
	 * @brief Keeps stage labels readable as the map rotates.
	 * @param AllottedGeometry Map widget space.
	 * @param OutDrawElements Shared Slate draw list.
	 * @param LayerId Last occupied layer.
	 * @return Last layer used by objective areas.
	 */
	int32 DrawObjectiveAreas(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements,
	                         const int32 LayerId) const;

	int32 DrawCustomMiniMapText(const FGeometry& AllottedGeometry,
	                          FSlateWindowElementList& OutDrawElements,
	                          const int32 LayerId) const;

	void DrawCustomMiniMapTextEntry(const FRTSMinimapTextDrawData& TextDrawData,
	                                const FGeometry& MiniMapGeometry,
	                                const FGeometry& AllottedGeometry,
	                                const FVector2D& MiniMapSize,
	                                FSlateWindowElementList& OutDrawElements,
	                                const int32 LayerId) const;

	void DrawCustomMiniMapTextureIcon(const FRTSMinimapCustomIconDrawData& IconDrawData,
	                                  const FGeometry& MiniMapGeometry,
	                                  const FGeometry& AllottedGeometry,
	                                  const FVector2D& MiniMapSize,
	                                  FSlateWindowElementList& OutDrawElements,
	                                  const int32 LayerId) const;

	void RefreshCustomMiniMapIconBrushes();

	const FSlateBrush* GetCustomMiniMapIconBrush(const EMinimapIconType IconType) const;

	static FSlateBrush MakeCustomMiniMapIconBrush(UTexture2D& IconTexture);

	UPROPERTY()
	TObjectPtr<AFowManager> M_FowManager = nullptr;

	mutable bool bM_HasReportedMissingFowManager = false;

	FSlateRoundedBoxBrush M_MinimapIconBrush = FSlateRoundedBoxBrush(FLinearColor::White);

	UPROPERTY()
	TMap<EMinimapIconType, FSlateBrush> M_CustomMinimapIconBrushes;

	// The part of an icon that takes the team colour of the holder.
	UPROPERTY()
	TMap<EMinimapIconType, FSlateBrush> M_CustomMinimapIconTeamBrushes;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> M_GlassOverlayMaterialInstance = nullptr;

	FSlateBrush M_GlassOverlayBrush;

	// Render angle the glass light was last aligned to; the start direction rotates the whole widget.
	float M_GlassAppliedAngle = 0.0f;

	void EnsureGlassOverlayMaterial();
	void ApplyGlassSettings();

	/**
	 * @brief Writes the glass settings into one minimap material instance (map refraction or overlay).
	 * @param MaterialInstance The map image's or the overlay's dynamic material.
	 * @param ScreenRotationDegrees How far this material's quad is turned on screen; the shader undoes it for the light.
	 * @param RefractionShare Share of the refraction to keep (the turned map's edges leave the frame's edges).
	 */
	void ApplyGlassParameters(UMaterialInstanceDynamic& MaterialInstance,
	                          const float ScreenRotationDegrees,
	                          const float RefractionShare) const;

	// Only the two values that change while the map turns, so turning does not rewrite every glass parameter.
	void ApplyMapGlassRotation(UMaterialInstanceDynamic& MapMaterial) const;

	float GetMapRefractionShare(const float AngleDegrees) const;

	int32 DrawGlassOverlay(const FGeometry& AllottedGeometry,
	                       FSlateWindowElementList& OutDrawElements,
	                       const int32 LayerId) const;

	bool bM_IsTacticalMapView = false;

	// Discovered radixite, metal and scavenge objects toggled on the tactical map; drawn under the unit icons.
	int32 DrawMapObjectFilters(const FGeometry& AllottedGeometry,
	                           FSlateWindowElementList& OutDrawElements,
	                           const int32 LayerId) const;

	/**
	 * @brief Draws one filter's dots, each with an optional ring behind it so dark colours stay readable.
	 * @param ObjectUVs Minimap UVs of the discovered objects.
	 * @param Look Colour, size and ring of this filter.
	 * @param MiniMapGeometry Cached geometry of the map image the UVs refer to.
	 * @param AllottedGeometry This widget's paint geometry.
	 * @param OutDrawElements Paint output.
	 * @param LayerId Ring layer; the dots use the layer above it.
	 */
	void DrawMapObjectFilterDots(const TArray<FVector2D>& ObjectUVs,
	                             const FRTSMapObjectFilterLook& Look,
	                             const FGeometry& MiniMapGeometry,
	                             const FGeometry& AllottedGeometry,
	                             FSlateWindowElementList& OutDrawElements,
	                             const int32 LayerId) const;

	// Bearing wedges of the direction-finding hunt (ADirectionFindingManager); drawn over the map, under everything.
	int32 DrawDirectionFindingWedges(const FGeometry& AllottedGeometry,
	                                 FSlateWindowElementList& OutDrawElements,
	                                 const int32 LayerId) const;

	// Lit routes (URTSMiniMapRouteHighlightSubsystem, e.g. a convoy's road at launch); over the wedges, under the icons.
	int32 DrawRouteHighlights(const FGeometry& AllottedGeometry,
	                          FSlateWindowElementList& OutDrawElements,
	                          const int32 LayerId) const;

	// Ripples where enemies hit player units (URTSCombatPingSubsystem); drawn over the icons, under the glass.
	int32 DrawCombatPings(const FGeometry& AllottedGeometry,
	                      FSlateWindowElementList& OutDrawElements,
	                      const int32 LayerId) const;

	/**
	 * @brief Animates one ping from its age alone, so pings need no per-frame state.
	 * @param CenterInWidget Ping centre in this widget's local space.
	 * @param AgeSeconds Real seconds since the ping was created.
	 * @param MaxRadius Largest ripple radius for this map.
	 * @param Settings Look of the ping.
	 * @param AllottedGeometry This widget's paint geometry.
	 * @param OutDrawElements Paint output.
	 * @param LayerId Lowest layer; the ping uses this layer and the two above it.
	 */
	void DrawCombatPing(const FVector2D& CenterInWidget,
	                    const float AgeSeconds,
	                    const float MaxRadius,
	                    const URTSCombatPingSettings& Settings,
	                    const FGeometry& AllottedGeometry,
	                    FSlateWindowElementList& OutDrawElements,
	                    const int32 LayerId) const;

	void DrawCombatPingRipples(const FVector2D& CenterInWidget,
	                           const float AgeSeconds,
	                           const float MaxRadius,
	                           const float Envelope,
	                           const URTSCombatPingSettings& Settings,
	                           const FGeometry& AllottedGeometry,
	                           FSlateWindowElementList& OutDrawElements,
	                           const int32 LayerId) const;

	void DrawCombatPingBrackets(const FVector2D& CenterInWidget,
	                            const float AgeSeconds,
	                            const float MaxRadius,
	                            const float Envelope,
	                            const URTSCombatPingSettings& Settings,
	                            const FGeometry& AllottedGeometry,
	                            FSlateWindowElementList& OutDrawElements,
	                            const int32 LayerId) const;

	// "Reinforcements" circles (URTSCombatPingSubsystem::AddReinforcementsPing); drawn over the combat pings.
	int32 DrawReinforcementsPings(const FGeometry& AllottedGeometry,
	                              FSlateWindowElementList& OutDrawElements,
	                              const int32 LayerId) const;

	/**
	 * @brief Draws one circle with the label in its middle; the circle grows to fit the label.
	 * @param CenterInWidget Circle centre in this widget's local space.
	 * @param AgeSeconds Real seconds since the ping was created.
	 * @param DurationSeconds Real seconds the ping stays on the map.
	 * @param Settings Look of the circle.
	 * @param AllottedGeometry This widget's paint geometry.
	 * @param OutDrawElements Paint output.
	 * @param LayerId Lowest layer; the circle uses this layer and the two above it.
	 * @param Kind Reinforcements or enemy division: picks label and colour.
	 */
	void DrawReinforcementsPing(const FVector2D& CenterInWidget,
	                            const ERTSArrivalPingKind Kind,
	                            const float AgeSeconds,
	                            const float DurationSeconds,
	                            const URTSCombatPingSettings& Settings,
	                            const FGeometry& AllottedGeometry,
	                            FSlateWindowElementList& OutDrawElements,
	                            const int32 LayerId) const;

	// Ring of the latest order given on a map (URTSCombatPingSubsystem::ShowMapOrder); drawn over all other pings.
	int32 DrawMapOrder(const FGeometry& AllottedGeometry,
	                   FSlateWindowElementList& OutDrawElements,
	                   const int32 LayerId) const;

	/**
	 * @brief Draws a ring that expands once around the order's name, then fades.
	 * @param CenterInWidget Ring centre in this widget's local space.
	 * @param Order The order shown; picks the word.
	 * @param AgeSeconds Real seconds since the order was given.
	 * @param Settings Look of the ring.
	 * @param AllottedGeometry This widget's paint geometry.
	 * @param OutDrawElements Paint output.
	 * @param LayerId Lowest layer; the ring uses this layer and the two above it.
	 */
	void DrawMapOrderRing(const FVector2D& CenterInWidget,
	                      const FRTSMapOrderPing& Order,
	                      const float AgeSeconds,
	                      const URTSCombatPingSettings& Settings,
	                      const FGeometry& AllottedGeometry,
	                      FSlateWindowElementList& OutDrawElements,
	                      const int32 LayerId) const;

	void DrawMiniMapDisc(const FVector2D& CenterInWidget,
	                        const float Diameter,
	                        const FLinearColor& Color,
	                        const FGeometry& AllottedGeometry,
	                        FSlateWindowElementList& OutDrawElements,
	                        const int32 LayerId) const;
};

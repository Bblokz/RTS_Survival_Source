# Minimap controls: round turning map, zoom, camera drag, move orders

Players were confused because the minimap kept one orientation while they turned the camera, so left and right
on the minimap did not match left and right on screen.

## Behaviour

- **The map turns with the camera.** Each tick `UW_MiniMap` turns the map image (`MiniMapImg`), not the whole widget,
  by `-90 - view yaw` degrees (clockwise on screen), so the view's forward is at the top. The view yaw comes from the
  `PlayerCameraManager`, so the spring arm's offset is included. Map U runs along world +X and V along +Y, and at yaw 0
  the view's right is +Y, which an unturned map draws pointing down.
- **The frame stays put.** The glass overlay and the frame hit test use the image's untransformed
  layout rect (`GetMapFrameRect`). Icons, text, pings, wedges, routes and the camera frame are placed point by point
  through the image's geometry, so they turn with it. Directional icons add the map angle; upright icons and text
  stay upright.
- **Round minimap (default, `M_RoundSettings.bIsRound`).** A square that turns only looks right at 90° steps, so the
  small minimap is a circle. The image is scaled so its side equals the circle's diameter times the zoom
  (`MapRadiusShare` 0.925 of the half-size at zoom 1), and the material masks it to the circle (`RoundMask` in
  `M_UI_MiniMap`: `RoundMaskCenter` = view-centre UV, `RoundMaskRadius` = 0.5 / zoom, `RoundMaskFeather` ~1.25 px).
  So the map's corners are never shown at zoom 1. Icons, pings and routes are clipped to the circle by three stacked
  rotated clip squares (a 12-gon), and points outside the circle are not on the map for clicks.
  - TRAP: `M_UI_MiniMap`'s Opacity pin had `UseConstant` on, so the engine compiled 1.0 and ignored the wired mask
    (the map always drew opaque). `Source/Tools/RoundMiniMap/clear_minimap_opacity_constant.py` cleared it via
    `UMiniMapAssetTools::ClearOpacityConstant`; Python cannot reach that flag.
- **Zoom (round minimap only).** 1x to `MaxZoom` (4x). The view centres on the camera, held back so it never runs
  past the map edge. Ways to zoom:
  - `ZoomInButton` / `ZoomOutButton`: +/- `ButtonZoomStep` (0.5). 23 x 23 glass domes like the idle-unit buttons:
    green plus (`T_GlassButton_ZoomIn_n/h/p`), red minus (`T_GlassButton_ZoomOut_n/h/p`), drawn by
    `UISkins/_generator/glass_buttons.py` and imported by `Source/Tools/RoundMiniMap/import_zoom_glass_buttons.py`.
  - Edge scrolling stops while the cursor rests on the dial, + or - (they sit near the screen edge), as well as during
    a map drag or while the dial is held. `UW_MiniMap::RefreshCameraEdgeScrollSuppression` works it out from all of
    these each tick and tells the camera only when the answer changes, so the minimap and the tactical map (same
    class) never undo each other.
  - Mouse wheel over the circle or the dial: `ScrollZoomStep` (0.25) per notch.
  - `ZoomDial` (concept A's six-lobed gunmetal knob with a cream pointer, `M_UI_MiniMapZoomDial`): left-drag it
    up/down, or hover it and hold Ctrl: the cursor locks on the knob and moving the mouse up/down zooms
    (`DialZoomPerPixel` 0.01). Releasing Ctrl frees the cursor. Edge scrolling is paused while the knob is held. Only
    presses inside the knob's circle grab it.
  - The pointer turns from `DialStartAngleDegrees` (-25, the 1x tick) to `DialEndAngleDegrees` (115, the 4x tick),
    screen degrees clockwise from pointing right. C++ sets `DialAngle` on the knob material, which turns the lobes and
    the pointer while its light stays top-left (the image itself is not rotated).
  - `ZoomDialScale` (`M_UI_MiniMapZoomDialScale`): the tick arc, a major tick per zoom step and a minor tick between;
    C++ sets `DialStartAngle`, `DialEndAngle`, `ZoomSteps` (MaxZoom - 1) and `ZoomShare`, which lights the ticks up to
    the current zoom. The labels `ZoomDialLabel1..4` are plain TextBlocks placed on the major ticks by the layout
    script; if the angles or MaxZoom change, rerun it (or move the labels).
  - `ZoomLevelText` shows just the number, e.g. `2.5` (no room for an "x" on its plate).
- **Widget layout (`W_BP_MiniMap`).** A canvas root with separate elements, each bound by name (BindWidgetOptional)
  so it can be refined in the designer: `MiniMapImg` (fill), `MapOverlayLayer` (`UMiniMapOverlayLayer`, fill: paints
  icons/pings/routes so they sit under the glass), `MiniMapGlassPane` and `MiniMapBorder` (fill, glass materials from
  `MiniMap/RoundGlass/`, `InnerRadius` set from C++; the owner picked V2 Prismenring, `MI_MiniMapRound*_V2`), and `ZoomControls`, a fill
  canvas (SelfHitTestInvisible, collapsed when not round) holding the bottom-right zoom cluster: `ZoomDialScale`,
  `ZoomDial` (centred at (204, 204) on the glass ring, like concept A; the arc faces the corner so the labels clear the ring), `ZoomDialLabel1..4`, `ZoomOutButton` (by the
  1x end), `ZoomInButton` (by the 4x end), and `ZoomLevelPlate` + `ZoomLevelText` (a small dark rounded plate with the
  readout, size 8, in the widget's corner between the 2 and the 3, so it covers no map; the HUD's resource SizeBox
  paints over the strip below the widget, so nothing can hang out there). Built by `Source/Tools/RoundMiniMap/build_minimap_widget.py` (dial materials:
  `make_zoom_dial_materials.py`), which also sizes
  the HUD minimap to 240 x 240 and moves the full-map button out of the circle. Without the round elements (or with
  `bIsRound` off) the widget falls back to the square behaviour below. `-MiniMapBorderMaterial=<path>` and
  `-MiniMapGlassPaneMaterial=<path>` swap the glass for a run (for comparing versions).
- **Fit (square map only).** `M_RotationSettings.Fit` (Class Defaults of `W_BP_MiniMap`, MiniMap|Rotation):
  - `FitWholeMap` (default): the map shrinks just enough at each angle to stay whole inside the frame (71% at 45°).
  - `ConstantFit`: always 71%, so the map does not grow and shrink.
  - `ClipCorners`: full size; the frame cuts off the corners at diagonal angles.

  The open frame corners show what is behind the widget (the HUD plate). Nothing can be drawn under the image from
  `NativePaint`, because Slate paints a UserWidget's children before it calls `NativePaint`. Glass refraction on the
  map image fades out as the map leaves the axis, because it bends the map's own edges and not the frame's.
- **Start direction.** `EMiniMapStartDirection` is now only the fixed angle (`SetFixedMapAngle`), used when
  `bRotateWithCamera` is off.
- **Left mouse:** press to jump the camera, then drag to pan it (`OnMiniMapClicked` fires for each move; the UV is
  clamped to the map edge). Edge scrolling is paused while the drag lasts
  (`UPlayerCameraController::SetIsEdgeScrollSuppressed`).
- **Right mouse:** on release over the map, `ACPPController::IssueMiniMapMoveOrder` acts like a right click on open
  ground: it moves the selected units, or moves the rally point of a selected trainer, and Shift queues. Like a world
  right click, it first ends an active global ability, the sell mode or a building preview. Releasing off the map
  cancels the order. No orders while the game is paused, because world clicks do not trigger then either.
- **Order ring.** A map order that at least one unit accepts shows a small blue ring that expands once around the
  order's name ("Move", or "Rally" for a trainer's rally point) at the clicked spot, on the minimap and the tactical
  map. There is only one: `URTSCombatPingSubsystem::ShowMapOrder` replaces the previous order. Look and timing:
  Project Settings > Game > Combat Pings > Map Order.
- **Mouse capture.** Both presses capture the mouse, so their release never reaches the world behind the HUD. Presses
  on open frame corners are taken too. The widget makes itself `Visible` (hit-testable) for that.
- **Tactical map.** The large map (`W_FullMapView`) uses the same class but stays square, at zoom 1, with the
  minimap's fixed start direction (`SetIsTacticalMapView` turns the round elements off), so its A-H / 1-8 labels
  match the terrain. Its left-drag moves the camera, and right-clicking it gives move orders.

## A mission's own widget in the tactical map

A mission can show one widget of its own in the mission panel at the right, above the mission cards. It scrolls with them.
`UTacticalMapMissionWidgetSubsystem` (`GameUI/MiniMap/FullMapView/TacticalMapMissionWidgetSubsystem.h`, a world subsystem):

```cpp
static UTacticalMapMissionWidgetSubsystem* Get(const UObject* WorldContextObject);
void ShowMissionWidget(UUserWidget* MissionWidget);          // hand over; replaces an earlier one
void RemoveMissionWidget(const UUserWidget* MissionWidget);  // take back; nothing if another widget is shown by now
UUserWidget* GetMissionWidget() const;
void ShowPlaceMarks(TArray<FTacticalMapPlaceMark> PlaceMarks); // named places; empty takes them away
```

- Hand it over at any time, also before the map was ever open. The map picks it up when it opens and within 0.25 s while open.
- 332 units wide, any height. Collapse the widget while it has nothing to show; then it leaves no gap.
- The mission keeps updating its widget. The subsystem keeps it alive until it is taken back or the world ends.
- Never add it to the viewport as well. Buttons in it must not take the keyboard focus (`UWorldBuilderButton`), or the
  key that closes the map stops working.
- Place marks: a ring (radius 36 units) at a world location with a short name above it, in one colour. Only the tactical map
  shows them, never the small minimap. The mission replaces the whole list when a colour or place changes.
- Used by Warsaw (`Missions/Warsaw/Hud/WarsawMapPlate`).

## Test

`-MiniMapControlsValidate` (`GameUI/MiniMap/Tests/MiniMapControlsTestSubsystem.*`) runs headless with
`-game -RenderOffscreen` on `/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall`:

- **Rotation:** turns the camera to 0, 90, 180, -90 and 30 degrees. Each time it checks the map angle, checks that
  the camera frame's top edge points screen-right and lies above its bottom edge (a check that needs no direction
  convention), checks that points just inside the circle's rim are all on the map and a point outside is not, and
  checks a world -> screen -> UV round trip (skipped when the point lies outside the circle).
- **Drag:** drags with Slate mouse events and checks the camera follows and the selection stays.
- **Right click:** right-clicks a spawned Pz 38(t)'s target and checks for a move order, then that the tank drives
  there. A right click on an open frame corner must be swallowed.
- **Zoom:** moves the camera inside the map, then zooms with +, the mouse wheel, a left drag on the dial and the
  Ctrl lock (and checks that releasing Ctrl unlocks it). Zoomed, it checks the view is centred on the camera, the
  dial's angle (widget and knob material) matches the zoom, the circle is still full, a left press still jumps the camera, then zooms out with -.
- **Tactical map:** opens the tactical map at a 30° camera turn, checks it is square, unturned and at zoom 1, that
  the whole map is inside its frame, and gives a right-click order on it.

Output: `RTS_MINIMAP_TEST PASS/FAIL` lines, a `SUMMARY` (55 checks: the hover checks for +, -, the dial and the map were added), and screenshots in `Saved/MiniMapControlsTest/`
(`minimap_yaw0/yaw30/zoomed/order`, `tactical_yaw30/order`). Run it from PowerShell, not Git Bash: Git Bash rewrites the
`/Game/...` map argument into a file path.

# Main game UI: cost and optimisation

Scope: the in-game HUD (`UMainGameUI`, Blueprint `MainGameUI_HUD`). Goal: a cheaper frame with the same look, the same
animations and the same hover effects.

## What the HUD costs

Slate walks the whole widget tree twice per frame: once for layout (prepass) and once for paint. The HUD has about
1300 widgets in layout and 800-900 painted, and almost none of them change in a normal frame.
Hidden widgets still go through layout every frame; only Collapsed ones are skipped.

Slate time on the game thread, ms per frame (median of 800 frames, DebugGame, 1080p; before and after alternate inside one run):

| Map and HUD state | Before | After | Slate without the HUD |
|---|---|---|---|
| Test map, nothing selected | 2.66 | 0.74 | |
| Test map, units selected | 1.88 | 0.56 | |
| Test map, trainer selected | 2.36 | 0.67 | |
| Ger_MarderStugMission, nothing selected | 2.57 | 1.15 | 0.69 |
| Ger_MarderStugMission, units selected | 2.89 | 1.21 | 0.77 |
| Ger_MarderStugMission, trainer selected | 2.07 | 0.90 | 0.57 |

The game thread as a whole gets 1.4-2.0 ms shorter on the test map and about 1-1.7 ms on the mission map. At 4K: 1.75 -> 0.44 ms.
"Before" already contains change 2 below, because that one is compiled in; it saves about another 0.1-0.2 ms (compared
between runs, so less certain). The rest on the mission map is Slate outside the HUD, such as health bars and unit icons.

The render thread, the draw calls and the GPU cost of the HUD are the same before and after: the same picture is drawn.

## What changed

1. **Invalidation panel around the whole HUD** (`UMainGameUI::RebuildWidget`). Slate keeps the layout and draw data of the
   HUD and only redoes widgets that changed. The one widget that is still redrawn every frame is the minimap, which is
   volatile on purpose (`ForceVolatile` in `UW_MiniMap` and `SMiniMapOverlayLayer`).
2. **`meta=(DisableNativeTick)` on 23 widget classes without a `NativeTick`** (hotkey labels, training items, mission
   widgets, glass buttons, ...). They used to be ticked every frame to do nothing. Unreal still ticks such a widget while
   one of its animations plays, while it has latent actions, or when its Blueprint has a Tick event.
3. **Mission descriptions redraw every frame while they type** (`UW_Mission::RedrawDescriptionEveryFrame`), until 2 s after
   the last letter. The Proto text plugin fades its letters by the clock and does not tell Slate, so inside the panel the
   last letters stayed half faded. Not always on: Proto draws each letter as its own element, which costs roughly 0.2-0.6 ms
   with three descriptions open.

## Rules for new HUD widgets

- Change widgets through their setters (`SetText`, `SetBrush`, `SetVisibility`, ...). Writing into a brush or style struct
  directly does not tell Slate to redraw it. The HUD would keep the old picture.
- Material parameters (`SetScalarParameterValue`) and time-based materials need nothing: they update on the GPU.
- A widget with its own `NativePaint` / `OnPaint` that draws something different every frame needs `ForceVolatile(true)`.
- Proto text (`UProtoRichTextBlock`) that types letter by letter inside the HUD needs `ForceVolatile(true)` while it types
  and fades, and `ForceVolatile(false)` after that. Text in its own viewport widget (takeovers, cinematics) needs nothing.
- A widget class without a `NativeTick` gets `UCLASS(meta=(DisableNativeTick))`. Remove it when a `NativeTick` is added;
  without that the tick never runs. The flag is not inherited by child classes.

If something on the HUD looks frozen or stale, type `Slate.EnableInvalidationPanels 0` in the console. When that fixes it, a
widget changes without telling Slate (see the first rule). `Slate.InvalidationRoot.DumpUpdateListOnce 1` logs which widgets
are redrawn.

## Tried and not used

| Idea | Result |
|---|---|
| Global invalidation (`Slate.EnableGlobalInvalidation 1`) | Only ~0.1 ms better than the panel, but it covers every window and screen of the game; there are reports of wrong click areas. |
| Collapse hidden widgets that sit directly on a canvas | Same picture, but only ~0.05 ms on top of the panel. |
| Collapse every hidden widget | Moves other widgets (13,000-19,000 pixels differ), rejected. |
| Fewer draw calls (~205) | Needs merged textures or a different widget tree, so a risk for the look. Costs ~0.2 ms render thread and ~0.2 ms GPU in total. |

## How to measure

`Source/Tools/PerfAudit/run_ui_perf.sh` starts the game offscreen (it needs the GPU), selects nothing / units / a trainer and
alternates the variants inside one run, so other programs on the PC disturb all variants equally.

```
run_ui_perf.sh final1080 1080 "panel:Slate.EnableInvalidationPanels 1|before:Slate.EnableInvalidationPanels 0" -UiPerfShots=6 -UiPerfHoverSweep
ui_perf_report.py final1080             # medians per HUD state and variant
ui_perf_shots.py final1080 before       # what is animated, and what differs from "before"
ui_perf_hover.py final1080 before       # every HUD button hovered: differences from "before"
```

- Put the optimised variant first: the switch to each HUD state then happens with it on, so a stale widget shows.
- `-UISnapshotToggleMissions` opens other missions on a state change, so the typing text is in the first screenshots.
- `-UiPerfHoverSweep` hovers every HUD button and compares the widget under the cursor on an 8040-point grid.
- `RTS.UiPerf.HideHud`, `RTS.UiPerf.HideWorldWidgets` and `RTS.UiPerf.CollapseHidden` are extra commands for variants.

## Sources

- https://dev.epicgames.com/documentation/en-us/unreal-engine/optimization-guidelines-for-umg-in-unreal-engine
- https://dev.epicgames.com/documentation/en-us/unreal-engine/invalidation-in-slate-and-umg-for-unreal-engine

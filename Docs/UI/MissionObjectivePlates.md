# Mission objective plates (design A1-c)

The mission panel in the top left shows each mission as a gunmetal plate with a rendered metal emblem:
- **Major objective:** steel heater shield, chrome bevel rim, deep blue enamel, faceted chrome star, three rivets.
- **Bonus objective:** diamond plate standing on its point, chrome frame, green enamel, faceted steel diamond, four rivets.

The plate was picked from the sketch rounds on 2026-11-18 (canvas "Mission Overview Sketches", board A1-c). The emblems
(Major A + Bonus B of a 3 + 3 round, pick sheet `Saved/ObjectiveEmblemDesigns/ObjectiveEmblems_PickSheet.png`)
replaced the procedural enamel shield + glass icon on 2026-11-26. They are Blender Cycles renders, as in Company of
Heroes' objective markers: the 3D look is baked in, not shaded at runtime.

## No backplate (design B, default since 2026-12-02)

The owner wanted the list to take less space with the same text and emblem sizes. Three layouts were drawn
(`RTS_Shorts/Saved/ObjectiveListDesigns/ObjectiveList_Designs.png`). The owner picked B, with the knob moved a bit
further from the emblem so more of its art shows:
- **No gunmetal plate.** A soft dark scrim (`T_ObjectiveScrim`, a 9-slice box tinted by `ScrimColor`) keeps the title
  readable on bright ground. It starts under the emblem's middle and hugs the title.
- **The knob sits beside the emblem's lower-right corner**, not after the title. It stays in the same spot on every row,
  whatever the title length, and the title starts just past it. Both emblem shapes taper there, so the knob covers no art.
  `DockedKnobCenterRightOfBody` / `DockedKnobCenterAboveBodyBottom` (in knob sizes, from the body's lower-right corner)
  place it.
- **Clicks reach the map.** The scrim, stack and header row are self-hit-test-invisible, and a collapsed row has no
  minimum width. Only the title and the knob take clicks.

In the offscreen captures (Test_TrainingUI, RTS_ToCopySmall) the ground under the panel is black (fog of war), so
they show the knob and layout but not how the scrim reads on bright ground; check that in a real mission.

`bShowPlateBackplate` = true brings back the plate with the knob after the title. The scrim texture comes from
`Tools/MissionObjectivePlates/make_objective_scrim.py` (PIL), imported headless by `build_objective_scrim.py`.

## Emblem pipeline

1. `Source/Tools/MissionObjectivePlates/build_emblems_blender.py` (Blender 4.0; all six round-1 designs are in it):
   `blender.exe -b --factory-startup --python build_emblems_blender.py -- Saved/ObjectiveEmblemDesigns/Final MajorA,BonusB 256 1024`. Cycles on CPU,
   Standard view transform, transparent film, a shadow catcher bakes the drop shadow into alpha.
2. `Source/Tools/MissionObjectivePlates/crop_emblems.py` centres each body on a canvas with a 0.115 x body-height
   margin on every side (the shadow fades out at the edge) and scales it to 512 px tall:
   `Tools/MissionObjectivePlates/Emblems/T_ObjectiveEmblem_*.png`.
3. `Source/Tools/MissionObjectivePlates/build_objective_emblems.py`, headless like the material script, imports the
   PNGs (UI group, mips, BC7) and builds `M_UI_ObjectiveEmblem` (UI, texture x widget tint) with
   `MI_ObjectiveEmblem_Major` / `_Bonus`.

`EmblemMarginOfBodyHeight` in `W_MissionObjectivePlate.cpp` must match the crop margin. The emblem image is the body
plus that margin, pulled up-left by negative slot padding, so the plate layout is built around the body only.

## Marking a mission major or bonus

`FMissionWidgetState::ObjectiveType` (`EMissionObjectiveType`: Major / Bonus). On a mission in a mission manager it
sits under *Widget > Mission Widget State > Objective Type*.

`Major` is entry 0 and the struct default. Missions saved before the field existed therefore load as major; no mission
asset had to be re-saved. `RefreshMissionWidget` takes the type from the state it is given, so a mission that copies its
own `MissionWidgetState` before changing the title keeps its type.

## How it is built

`UW_Mission` builds the plate in C++ in `NativeOnInitialized`
(`Missions/MissionWidgets/ObjectivePlate/W_MissionObjectivePlate.cpp`). It then makes the plate the root of the
instance's widget tree.

**Moved from the Blueprint, not rebuilt:** `W_BP_Mission`'s own `M_RichTitle` and `M_RichDescription`. The rest of
the Blueprint layout (switchers, backplate, old buttons) stays off-screen. Its `OnChangeWidgetState` graph still runs and
does no harm. C++ always passes it `TS_None`, so its old `DetermineTextAnimation` (2 s / 3 s typing with a one-shot
sound) never runs.

**Description typewriter** (`Missions/MissionWidgets/W_MissionDescriptionTypewriter.cpp`): the first time a mission's
description shows (expanded at init, or the first knob click on a mission that started collapsed), it types in letter
by letter. One sound from `DescriptionTypewriterLoopSounds` (Project Settings > Mission Objective Plates; C++ default
`Mission_Title_Fast_OnGoing_3Sec` + `Mission_Title_Slowt_OnGoing_5Sec`) is picked at random and replayed back to back
until the last letter. The pace is `DescriptionLetterInterval` per letter, capped at `DescriptionMaxTypingSeconds`; a
mission's `TS_2Seconds` / `TS_3Seconds` sets the total instead. Collapsing, a description refresh, hide-all-UI or
freeing the widget shows the rest at once and fades the sound. Later expands show the text whole. The text is wrapped
with `UPauseSafeProtoRichTextBlock::MakeTypewriterText`, because Proto only types tagged runs. The sound is not a UI
sound, so it pauses with the game together with Proto's world-timer letters.

**The plate's buttons route through C++** (`OnClickedObjectiveToggle` / `OnClickedObjectiveConfirm`). They set the state,
update the plate, then fire the Blueprint event. The Blueprint's own buttons called that event without telling C++,
which is why they are not reused.

The parts:

| Part | Asset |
|---|---|
| Plate | `MI9_RTS_T_Sidebar_TopPanel_128x128_u_n`: the HUD sidebar frame with hatched chrome edges and dome bolts, as a 9-slice brush with `ImageSize` = `BrushSize` (128) and `Tiling` Both |
| Emblem (used while both instances load) | `MI_ObjectiveEmblem_Major` / `_Bonus` (see *Emblem pipeline*). The glass icon image is collapsed |
| Fallback shield, no icon | `M_UI_ObjectiveShield` → `MI_ObjectiveShield_Major` / `_Bonus`. Parameters: `EnamelTop`/`Bottom`, `BezelColor`, `BezelWidth`, `GlossIntensity`, hex nuts, drop shadow |
| Fallback glass icon, its own image over the shield | `M_UI_ObjectiveGlassIcon` → `MI_ObjectiveGlassIcon_Star` (`IconShape` 0) / `_Diamond` (`IconShape` 1). Colours: `GlassColor`, `DeepColor`, `RimColor`. Glass: `FacetStrength`, `GlowIntensity`, `SpecIntensity`, `StreakIntensity`, `Opacity`, `OuterGlow`, `ShadowOpacity`, `IconScale` |
| Expand / collapse knob | `M_UI_ObjectiveKnob`. Dynamic instances per button state (`PointUp`, `Hover`, `Press`) |
| OK / Next | `MI9_Theme01_T_Btn06_*` (normal / hovered / pressed) |
| Labels and untagged titles | Engine Roboto Bold (`RR_mainFont` only holds the Faster One display face). Tagged titles keep their `DT_RichText` row |

All new assets are in `/Game/RTS_Survival/Blueprints/Missions/MissionUI/ObjectivePlates`. That folder is in
`DirectoriesToAlwaysCook`, because only C++ settings name the assets.

**Rebuild the materials** with `Source/Tools/MissionObjectivePlates/build_objective_plate_materials.py`, headless:
`UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<file>`. Rebuilding resets hand-tuned
instance values.

**Settings:** *Project Settings > Mission Objective Plates* (`UMissionObjectivePlateSettings`) holds the asset slots,
label colours, title sizes, expanded width (540), minimum title width and the bonus indent.

**Switching off:** `bUseObjectivePlates` = false brings back `W_BP_Mission`'s own layout. So does a missing plate or
knob material, which also reports an error. Clearing either emblem slot (*Emblem* category) brings back the enamel shield
+ glass icon for both types.

## States

| State | Plate |
|---|---|
| Minimized (title view) | Title only. Major: no label. Bonus: inline BONUS label, indented. Knob points down. |
| Expanded | MAJOR / BONUS OBJECTIVE label, title, groove, description. Knob points up. |
| ExpandedNext | Like expanded, but the knob is hidden and an OK / Next button completes the mission (as in `W_BP_Mission`). |

## Clearing the ability sidebar

The global ability sidebar sits on the same screen edge as the list. While it is open and one of its slots (or its
arrow) lies over a mission, `UW_MissionWidgetManager::NativeTick` slides the whole list right, past the covered
parts. With the sidebar closed or hidden, or with no overlap (few abilities or few missions), the list stays put.
The test uses on-screen rects, so expanding a plate or changing resolution is covered. `UMainGameUI` hands the
sidebar to the list.

## Checking it

**Offscreen capture:** run `Test_TrainingUI -game -RenderOffscreen -UISnapshot -UISnapshotPreviewMissions
-UISnapshotToggleMissions`. It shows two major and two bonus preview missions. On the trainer captures it clicks every
knob once. `UISNAPSHOT mission widget` / `toggled mission` log lines give the type and state.
`-UISnapshotCollapseMission` collapses the first expanded plate.

**Known:** a `<Text_Armor>` tag in a description showed as raw text in the preview. The likely cause is that the
description's style set (`DT_AnimatedRichText`) has no `Text_Armor` row, which would mean it predates the plates;
this was not checked against the old layout. Descriptions use `<text>` tags.

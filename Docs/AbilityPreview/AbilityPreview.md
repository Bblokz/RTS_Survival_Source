# Commander ability preview

On the commander selection screen every kit ability is its own button: its worn steel plate lights up with a cream
outline on hover, a PREVIEW lamp fades in at its bottom right, and a click cuts the camera to a desert next to the hangar, where the ability is executed in the middle of
the view. Only the ability card (icon, title, tier, explanation) stays at the top of the screen and a BACK button at
the bottom; the commander screen is hidden behind them. Combat music plays during the preview; the transport loop of
the commander screen comes back with the hangar. When the ability is done (units landed, bombs down, area strafed) the
preview waits six seconds, counting down under the explanation, and returns to the hangar by itself.

A 3x SPEED button sits right of BACK (Space or gamepad Y too): it plays the preview three times faster through global
time dilation, so every timer of the ability speeds up with it, the six second wait included (the countdown shows real
seconds). The choice is kept for the next previews while the hangar is open; the hangar itself always runs at 1x
(`AAbilityPreviewDirector::SetPreviewTimeDilation`, reset in `StopPreview`).

## Code

`Source/RTS_Survival/FactionSystem/FactionSelection/AbilityPreview/`

- `AAbilityPreviewDirector` runs a preview. It copies the template from `DA_GlobalAbilitySystem` as the mission
  manager does, owns a `UGlobalAbilitiesManager` in preview mode (`SetupForAbilityPreview`: no panel, resources,
  requirements, cooldowns or aim; aircraft come in from `M_AircraftApproachDirection` at `M_AircraftSpawnDistance`) and
  calls `ExecuteAbilityAtLocation` on the ground under its actor, or `ExecuteAbilityAlongLine` across the view for
  strip abilities. It listens to `OnGlobalAbilityEnded`; instant abilities (the spies) count as finished after
  `M_SecondsUntilInstantAbilityFinished`, and `M_MaxPreviewSeconds` (90 s) is the safety net. Strafing copies strafe at
  most `M_MaxPreviewStrafeSeconds` (25 s; the templates strafe 120 s).
- While a preview runs it makes the sun the atmosphere light and thins and warms the height fog; both are put back on
  stop. `bM_SpawnSkyAtmosphere` (off) would also spawn a sky atmosphere: the camera looks down and shows no sky, and a
  runtime atmosphere without baked data counts as one unbuilt object next to the hangar's stationary sky light
  ("LIGHTING NEEDS TO BE REBUILT" in development builds).
- Every actor spawned during a preview within `M_CleanupRadius` of the centre (and every aircraft) is destroyed on
  stop; spawns of a stopped preview that arrive later (async loads) are destroyed on arrival. Pools, managers and
  projectiles are never touched (`KeptClassNameParts`).
- `UW_AbilityPreviewOverlay` is the preview's whole UI (Escape, Backspace and gamepad B go back too; Space and
  gamepad Y toggle 3x speed).
- `AFactionPlayerController::HandleAbilityPreviewRequested` / `HandleAbilityPreviewBack` swap the view target (hard cut
  with `SetGameCameraCutThisFrame`), hide and restore the commander screen, focus and music.
- `UW_CommanderAbilityRow` is the kit row button; `UW_CommanderSelectionMenu::PreviewAbilitySlot` opens a preview
  from code.

Shared code got only additive changes: `UGlobalAbilitiesManager::SetupForAbilityPreview`, a silent
`UGlobalAbility::EnsureIsValidPlayerController` for preview managers, `FRTS_Statics::GetIsInPreGameHangar` (the
"no ACPPController" reports of selectables, turrets, infantry weapons, the optimizer and command data stay quiet in the
hangar) and an async spawner fallback to the hangar controller's spawner in `FRTS_Statics::GetAsyncSpawner`.

## The desert

`Source/Tools/AbilityPreview/ability_preview_desert.py` builds it in `RTS_FactionSelection` at (200000, 0): a 441 m
landscape on `MI_RTS_Landscape_DesertPaintable` with five paint layers (Sand, DesertGravel, DesertRockDark,
ScorchSandyStone, Weedy), sculpted dunes, a rocky ridge behind the view and two mesas, a pond with a weedy, darker
shore and `M_SM_OasisWater`, red and orange stone decals (`FactionSelection/AbilityPreview/MI_AP_Decal_*`, tinted
children of the stone debris decals), dead trees, cacti, cactus bushes, rocks and dead shrubs, a nav bounds volume and
the placed `AbilityPreview_Director` (its camera component frames the view). The desert is lit dynamically, so its
primitives cast no static shadows (`ABILITY_PREVIEW_PATCH_SHADOWS=1` reapplies only that). Everything is labelled
`AbilityPreview_`; the script replaces it on a rerun. Run it in a throwaway full editor (commandlets crash saving
landscape maps); it rebuilds the navmesh, waits for it and saves.

## Screen sizes

The project scales UI by the shortest screen side (`UIScaleRule=ShortestSide`, 1080 = 1.0), so every screen is
1080 units high and a 4:3 screen such as 1920x1440 is only 1440 units wide. Without help the commander screen's
1920-unit layout overlapped there (the description plate covered both side columns).

`MenuLayout/FMenuDesignFrame` fixes this for the commander screen and the preview overlay: they build into its
canvas, which is never narrower than 1920 units. On narrower screens it is scaled down to fit and gets the extra
height. The commander screen hangs its header, side panels, portrait and description from the vertical centre, so the
extra height is shared above and below them. BACK and CONFIRM stay in the bottom corners. The overlay keeps its plate
at the top and BACK at the bottom. At 16:9 and wider nothing moves. The side panel art (`T_CmdSel_SidePanel_Left`,
`_Right`, 392x848 and 480x848) is drawn for its height, so the panels keep that height rather than stretching.

Look (2026-11-26, owner pick "steel and cream, detailed plates"): every plate, row, button and tier tag of the commander
screen is baked art loaded by `FCommanderSelectionLook` (`CommanderSelection/CommanderSelectionLook.cpp`). Change the
look in `Source/Tools/CommanderSelectionUI/make_commander_ui_art.py`, then run `run_import_commander_ui_art.ps1`.
Box-sliced pieces (buttons, kit rows, description well) are baked at 1 texel per UI unit, because Slate draws box slices
at the texture's own size; the rest is 2x. `run_commander_screen_capture.ps1` runs the test below for one ability and
writes the commander screen picture (`00_commander_row_hovered.png`).

Kit rows: the plate's edge and the 3 unit cream hover outline sit inside the row's 10 to 12 unit content padding; the
bottom 22 units keep room for the PREVIEW lamp.

Check a resolution offscreen (the monitors are 1080 high):
`UnrealEditor.exe RTS_Survival.uproject /Game/RTS_Survival/FactionSelection/RTS_FactionSelection -game -RenderOffscreen
-ResX=1920 -ResY=1440 -ForceRes -AbilityPreviewTest -AbilityPreviewTestOnly=GA_2xBf110Strafing`.
Verified 2026-11-08 at 1920x1080, 1920x1440 and 2560x1080.

## Targets

Attack aircraft get Soviet units (player 2) under their run, so the strafing and bombing have something to hit
(`AbilityPreviewTargets.h`, `UAbilityPreviewTargetsComponent` on the director). They spawn when the preview starts,
are tracked spawns (cleaned up with the rest) and are listed per ability in `M_AbilityTargetKinds`:

| Kind | Units | Abilities |
|---|---|---|
| Infantry | 5 squads (Mosin, SVT) | Bf 110 x2 (machine guns), incendiary Ju 87 ("deadly to infantry, harmless to tanks") |
| Infantry spread | 7 squads (Mosin, SVT) in lanes 0 to 6.5 m either side, line at least 24 m | Bf 109, Bf 109 x3 (machine guns) |
| Light vehicles + infantry | T-70, BA-11, T-26 at 2 m, 3 squads at 4.5 m on the opposite flank, line at least 24 m | Horten 229 (cannons), Ju 87 G (37 mm pods + MGs) |
| Light vehicles | T-70, BA-11, T-26 | (none listed; kept for edits) |
| Medium vehicles | T-34/76, T-34/85, T-34/76 | Ju 87, Ju 87 x3, Me 410 (bombs), Ju 390 carpet |

Unlisted abilities fall back by class: carpet bombing gets medium vehicles, strafing and incendiary get infantry.
Since the strafe gun's area damage (2026-11-22: MG near misses hit soldiers, cannon rounds with TNT splash), the
Bf 109, Horten and Ju 87 G previews spread soldiers wide of the line so the area of the strafe shows. Each set's
`SideOffsetsCm` places its units across the line (by index, repeated); an empty list alternates `M_SideOffset`.
`MinLineLengthCm` stretches the attack line about its middle (the preview's strafe lines are about 15 m, which
bunched 7 squads into one blob).

- Placement: strafing runs all start at the target (later runs head wherever the aircraft comes from), so the
  ability executes at the centre and the targets stand from 0.2 run before it to 0.55 run along the first run.
  Carpet bombing executes half a carpet before the centre. Strip abilities use the strip.
- Aircraft spawn along a 2.4 km line, not half the map (`M_AircraftSpawnLineHalfLength`,
  `UGlobalAbilitiesManager::SetupForAbilityPreview`), so every run follows the approach line.
- Carpet runs (fixed for missions too, 2026-11-08): `UGA_AircraftBombing::BuildCarpetEndLocation` measured the end
  from the bomber's spawn, so the bomber turned over the target and bombed back toward its spawn edge. Now the
  carpet runs straight on past the target for its length. `-CarpetBombingValidate` on UT_Nomadics checks it with the
  player's own manager: bombs past the target, none back toward the spawn, T-34s on the run hit.
- The targets keep out of the fog, hide their health bars and soldiers take the squad's owner
  (`FRTSUnitOwnerSpawning`). `ASquadController::SetAutomaticCoverBlocked` keeps the squads from walking to the
  pond's rocks for cover.
- Avoided units: the ZIS-5 truck (convoy prop with no unit subtype, logs errors) and the large mixed squad (more
  soldiers than its spawn grid).
- Before the strafe gun (2026-11-17) machine gun strafing barely hurt infantry: most 32 m traces ended in the air.
  The test still only logs the Bf 110's hits; the Bf 109 must hit.
- Test: `targets_match_ability`, `targets_spawned`, `targets_hit` (the most damage seen during the case) and, for
  the infantry spread and vehicles + infantry sets, `soldiers_hit` (at least one soldier damaged).
  The `targets=` summary also gives `soldierskilled` and `damage<dealt>_of_<total>` (health lost, a destroyed target counting
  its full health). 2026-12-03, one run each: Bf 110 512 of 6,080, Bf 109 119 of 8,640, Ho 229 239 of 4,705,
  Ju 87 G 490 of 4,705 (one vehicle destroyed); no soldier killed in any of them.
  `-AbilityPreviewTestBurst` takes a screenshot every 0.4 s.

## Ability endings

The return countdown (6 s) starts when the ability has visibly finished, which is not always when it reports its
end:
- **Nuke and V2** (`UGA_RadixiteNuke`) report their end at launch. The director waits until every `ARadixiteNuke` it
  spawned has detonated (reason `blast`).
- **Glider drops** (`UGA_GliderTankDrop`, 10 abilities) report their end when the tank drives out of the nose. The
  director waits until the tank is 12 m from the glider (or 6 s), hides the glider (no collision), pans the camera
  right over 2 s until the tank's stopping point (`AGliderTankDelivery::GetTankExitLocation`) is centred, and starts
  the countdown after the pan (reason `glider_pan`). The camera goes back when the preview stops.
- The test checks `warhead_landed_before_finish` and `glider_hidden_before_finish`.
- Burst screenshots slow an offscreen run to about 5 fps, and preview durations are measured in real time, so don't
  judge durations or countdowns from a burst run.

## Test

`-AbilityPreviewTest` on `RTS_FactionSelection` (non-shipping): walks to the commander screen, hovers a kit row, then
clicks every kit ability's row and checks the cut, the overlay, the combat music, the auto return six seconds after the
end (or BACK with `-AbilityPreviewTestManualBack`), the camera and music back in the hangar, leftovers and logged
errors. `-AbilityPreviewTestOnly=GA_A+GA_B` limits it; `-AbilityPreviewTestRepeat` runs every case twice in a row.
`-AbilityPreviewTestSpeedUp` clicks 3x SPEED in the first case, expects it kept in later ones and checks a 2 s linger
and the hangar back at 1x.
Screenshots and `results.txt` go to `Saved/AbilityPreviewTest`. Errors of known Blueprint content gaps of the dropped
units (they fire the same way in missions) are counted apart in the summary, not as failures.

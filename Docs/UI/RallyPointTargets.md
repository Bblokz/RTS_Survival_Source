# Rally point line and rally targets

A training building's rally point (`ARTSRallyPointActor`, `BP_RallyPoint`) is shown while the building is selected.

## Dashed line

A teal dashed line runs on the ground from the building's unit exit (the training mesh's spawn socket) to the marker.

- **How it is drawn:** instanced engine planes using `M_RallyPointLine`. Each dash is traced onto the landscape and
  tilted with the slope. Dashes are 160 cm long with 120 cm gaps, 44 cm wide, and stop 320 cm short of the marker.
- **When it is redrawn:** when the rally point is placed or moved, and when the building is selected again (nomadic
  buildings move). It never ticks.
- **Tuning:** `BP_RallyPoint`, category "Rally Line". The colour is the `Color` parameter of `M_RallyPointLine`.

## Black outline

The dashes and the marker have a black border like outlined text: teal fill, black edge. The border is a fixed number
of screen pixels (`OutlinePixels`, 2), so it stays the same thickness at every zoom.

- **Dashes:** `M_RallyPointLine` draws the border on the outer pixels of each dash.
- **Marker:** `BP_RallyPoint` uses its own copy of the move marker, `NS_RallyPointMarker` (from
  `NS_Targeting_Player_Movement_INF`, which normal move orders still use). Its sprites use `MI_RallyPointMarker_Circle`
  and `MI_RallyPointMarker_Arrow` (parent `M_RallyPointMarker`). The material grows the texture mask by
  `OutlinePixels` and draws the difference in black.
- **Marker size:** twice the move marker. `MarkerScale` (2) on `M_RallyPointMarker` enlarges each sprite around its
  centre. The Niagara component on `BP_RallyPoint` is scaled 2x so the arrow also floats twice as high.
- **Marker colour:** the particle colour times `MarkerBrightness` (0.6), drawn solid instead of see-through.
- **Rebuilding the materials:** `Source/Tools/RallyLine/create_rally_outline_materials.py`. Python cannot wire World
  Position Offset or set Niagara renderer materials; do those two steps in the editor.
- **Picture test:** `Source/Tools/RallyLine/rally_outline_picture.py`. It runs in a throwaway editor and renders over
  plain backdrops, because the landscape renders black in these runs.

## Rally point on a target

With a training building selected, a secondary click on one of these targets puts the rally point on it. Freshly
trained units then act on the target.

| Target | Action | Who does it |
|---|---|---|
| Resource (radixite, metal) | Harvest | Harvesters |
| Weapon pickup | Pick up | Squads that can pick up weapons |
| Capturable object | Capture | Squads that can capture, with enough soldiers |
| Scavenge object | Scavenge | Scavenger squads |
| Abandoned team weapon | Man it | Squads that may reman it |
| Transport, bunker, trench (cargo) | Enter | Squads |

- **Units that cannot do the action** walk to the rally point, as before.
- **Mixed selections:** if squads or other units are selected along with the building, they act on the target
  themselves, as before. Only a building-only selection puts the rally point on a target.
- **Where the marker goes:** to the ground under the click.
- **The action icon:** the command icon from the animated icon catalog (`DA_VeticalAnim_Icons`, the same artwork as
  the cursor icon) floats above the marker. Size and height are on `BP_RallyPoint`, category "Rally Action Icon".
- **The cursor:** while a training building is selected, hovering a target shows the same icon.
- **When the target is dropped:** the rally point becomes a plain move, and the icon goes away, when the target is
  destroyed or used up, or when the rally point is moved onto the ground. Picked-up weapons and captured objects
  (their Blueprint swaps in the captured version) are destroyed, which drops them. Used-up scavenge objects and
  re-manned team weapons are checked on select and on every spawn. The building itself is never its own target.
- **When the order is given:** vehicles get the order at once, replacing their spawn move. Squads get it when they
  would start their spawn move (0.5 s after spawning, `ASquadController::SetSpawnRallyOrder`), so their soldiers
  have loaded. If the player orders the unit first, the rally order is dropped.
- **Shared rules:** `FRallyPointActionHelpers` (`RallyPointAction.h`) holds the rules that the click, the cursor icon,
  the marker icon and the spawn order all use.

Attack and repair targets are left out. Right-clicking an enemy or a friendly unit with a building selected keeps its
old behaviour.

## Test

`RallyTargetTestSubsystem`, started with `-RallyTargetValidate`, runs on `RTS_ToCopySmall` (or move the HQ with
`-RallyTargetAt=X,Y`). Add `-RallyTargetShot=<folder>` and run with rendering to also save a picture with UI.

```
UnrealEditor-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -unattended -nosound -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -RallyTargetValidate -abslog=<file>
```

The test logs `RTS_RALLY_TEST`. It checks that:
- a harvester harvests the crystal;
- a tank and a squad walk to the rally point;
- a scavenger squad scavenges;
- a scavenger squad captures a 37 mm bunker and picks up an StG 44, and each used-up target clears the action;
- the icon shows and hides with the rally point;
- a destroyed target and a plain move clear the action.

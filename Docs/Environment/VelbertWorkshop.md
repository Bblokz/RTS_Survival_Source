# Velbert: the tank workshop in the hammer mills

What the player protects on `Ger_Velbert`: three old hammer mills in the Deilbach valley, used as a tank workshop, with yard and railway.
Assets: `/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/`. Code: `Source/RTS_Survival/Environment/Velbert/Workshop/`. Tools: `Source/Tools/VelbertMap/workshop/`.

## Actors
| Blueprint | Class | Tag | States |
|---|---|---|---|
| `BP_VEL_Mill_1..3` (stone + slate, brick + glass lantern, timber frame + forge bay) | `AVelbertMill` | `VEL_Mill_1..3` | 0 lit, 1 dark, 2 destroyed |
| `BP_VEL_Chimney`, `BP_VEL_GoodsShed` | `AVelbertMill` | none | whole or ruin |
| `BP_VEL_Evacuation` | `AVelbertEvacuation` | `VEL_Evacuation` | 0 under repair, 1 ready in the column, 2 gone |
| `BP_VEL_WorkshopYard`, `BP_VEL_Railway` | `AEnvironmentActor` | none | none |

## Rules
- A mill dies through the normal `TakeDamage` and sets state 2 by itself. The actor stays, so the mission can read it. The mission sets the same state with the same look.
- In play nothing raises a destroyed mill; only a call with `bInstant` (checkpoint) does, with full health. The mission registers the mills as targets, the mill does not.
- Look: components with the tag `Lit`, `Dark` or `Destroyed` (evacuation: `UnderRepair`, `Ready`, `Gone`) show only in that state. A component without such a tag is left alone.
- The vehicles of the evacuation are still meshes (`SM_VEL_Still_*`, all visible parts of the real vehicle Blueprint in one mesh). They have no health and no collision. 0 to 1 and 1 to 2 are drives;
  every other change is a jump. The actor ticks only during a drive. A vehicle more than 200 m from the camera only counts its way and is not moved; it is placed as soon as the camera comes nearer, and always at the end of its drive. The step `toned` gives them darker copies of their paint (`MI_VEL_Tone_*`), so that they do not outshine the mills at night.
- Shell holes: `UWallHoleDamageComponent` without a grid, every slot has a `_WallHoles` instance (`WallChunkDamage.md`).
- Keep free for heavy tanks: the lane x -8050..-6900 over the whole yard and the two level crossings (y -29630 and -25400). The rails lie 4.5 cm high there, 28 cm elsewhere.

## Change something
1. Places: `plan.py` (buildings, rails), `workshop_layout.py` (yard, vehicles, lamps, decals). `layout_look.py` draws the plan.
2. Models: `mill1.py`, `mill2.py`, `mill3.py`, `yard.py`, `rail.py` with `sh bl.sh <file> shots export tag=x`. Textures: `tex_gen.py`, `tex_decals.py`, then `pbr_gate.py`.
3. Unreal: `sh ue.sh build workshop_build.py WS_STEPS=textures,materials,meshes,holes,toned,mills,yard,railway,evacuation`; vehicles: `still_vehicles.py` with `WS_MODE=bake`.
4. Test: `sh ed.sh workshop_test.py test`; pictures: `KIND=gpu sh ed.sh workshop_pics.py pics TAG=x`. It uses the actors placed in the map. Fire and smoke of the ruins only show in a running game: `KIND=gpu sh ed.sh workshop_play.py play TAG=x`.
5. Tank tracks: `yard_prints()` in `workshop_layout.py` lays remains of 1 to 3 m along the ways the tanks drive, smears in the turns, and churned ground at the doors and where ways meet. No print crosses another. Pictures: `tex_prints.py`; plan without Unreal: `yard_plan.py`.
6. The map holds the assets: build every change with `WS_TRIAL=1` (folder `WorkshopTrial`; steps `roof,crack,fall,yard_decals,yard,mills`), look at it, then install. `workshop_build.py` refuses to write into the real folder unless `install_window.txt` names `vel-workshop`.
7. Smoke: `SMOKE` in `workshop_layout.py`, step `smoke`. A component's scale does not make the puffs bigger.
8. Fire of a fallen mill, version now in the game: `FIRE`, `BURNING`, `GLOW` in `workshop_layout.py`, steps `fire,mills`. Run `fire_places.py` first: it shows which floor of a ruin the camera can see and how high the rubble is.
9. The big fall (in the trial folder, waits for an installation window): `workshop_fall.py`, steps `fall,mills` with `WS_BIG=1`; `install_fall.sh` installs it. Parts with the tag `Burning` start only on a fall in play and end after `BurnSeconds`;
   a checkpoint shows the late state, tag `Destroyed`. The dust (`NS_VEL_Works_Dust_*`) is the last entry of `Blasts` and hides the change of the model. The stones come from `NS_VEL_Works_Stones`, a copy of the shared stone explosion without its blue smoke; chimney and goods shed use it too. Smoke must be paler than the night ground (linear colour above 0.04), darker smoke cannot be seen.
10. After importing a mesh again: `workshop_slots.py` compares every slot of the live meshes with the FBX files. Unreal keeps old slot names.
11. The dark state must stay below 0.5 % of pixels above 130. Roof slates, tin and cover boards are dull and sooty for that reason (`roof` step). A cover with a crack of light uses the lit `M_VEL_WorkCrack`; on the unlit glow material it was a black card.
12. Ground decals use the shared `M_BerlinRubbleDecal`, which has no metal output. Filings use `M_VEL_WorkFilings`, a copy that takes the piece mask (alpha of the NRS picture) as metal.
    `relief.py` measures tone, relief, roughness and metal of each lane of the `Metal` sheet on its own; a whole-picture check hides a flat lane.

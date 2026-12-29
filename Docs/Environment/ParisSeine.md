# Paris: the dry Seine and its bridges

Quay walls, stairs, the infantry strip, the sludge surface, two bridges and wrecks on the river bed of `Coop_Paris`.
Assets: `/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/`. Sizes and the look: `Docs/Campaign/ParisCoopBuild.md` section 5.

## Parts

| Part | Assets | Notes |
|---|---|---|
| Bir-Hakeim | `BP_ParisSeine_BirHakeim` | 94 x 10 m, deck 10 cm above the street with 3 m ramps at both ends. All vehicles cross. The metro viaduct is left at the ends and gone in the middle, so units stay visible. |
| Concorde | `BP_ParisSeine_Concorde` | 94 x 7 m, five stone arches. The fourth is broken: a 4.5 m wide timber and steel patch carries the lane. "10 T" signs and road paint at both ends. |
| Quay wall | `SM_PSeine_Quay_Plain`, `_A` (drain), `_B` (rings, ladder), `_C` (parapet), `_Broken`, `_Short` (6 m), `_End` | 12 m pieces, face at local X 0, +X to the river, street at Z 0, bed at Z -480. A pilaster hides each joint. |
| Stairs | `SM_PSeine_Stairs_A`, `_B` (damaged) | 5 m wide, 9.2 m into the bed, 30 degrees. Units walk on one smooth ramp. |
| Strip | `SM_PSeine_Strip_Duck`, `_Planks`, `_Rubble`, `_Mixed` | 8 x 5 m, top 19 cm above the bed. |
| Sludge | `SM_PSeine_Sludge_00` to `_09` | One sheet per 80 m, made for this river's curve. No collision. Matt brown-grey to black, no purple (that is the growth's colour). The texture has pale cracked plates; vertex colour R hides them in the middle of the river, so they show along the walls and the strip. |
| Loose things | `SM_PSeine_Barge_Bow`, `_Stern`, `ExcursionBoat`, `MetroCar`, `Anchor`, `Trunk_A`, `_B` | They stand at least 4 m from the lane. |

Materials: `MI_PSeine_*` are instances of `M_BerlinBrewery_Glaze`; vertex colour R is soot, B is dust. There is no new master material.

## Who may walk where

- `paris-terrain` owns the nav areas: the sludge is closed, strip and stairs are for infantry, Concorde is closed to medium and heavy tanks.
- Units need ground that blocks the `Landscape` trace channel. Decks, quay tops, stairs and strip use the `GroundNoBuilding` profile for that.
- The strip leaves the centre line at Bir-Hakeim (13 m north), because the stone centre pier stands on it.
- The bridges cannot be destroyed.

## Change something

1. `Source/Tools/ParisMap/seine/seine_line.py` is the only description of the river line, strip and stairs. The kit layout, the sludge sheets and the terrain agent's nav boxes read it.
2. Models: `ps_bridges.py`, `ps_kit.py`, `gen_textures.py` in `CustomMapItems/Environment/ParisSeine/`. Run `sh run_blender.sh ps_kit.py --export` (add `--render` for pictures).
3. Import: `ue_import.py`. For a few assets only, set `PS_ONLY=name,name`: it first checks that no other editor holds the files, and compares each mesh with the old one. It checks size and hull count of every mesh against Blender's `meshes.json` and prints `OK` or `MISMATCH`.
   `L.TRUE_SCALE = True` in `ps_kit.py` and `ps_bridges.py` keeps every picture at one scale in both directions; `ps_lib.py` without it stays as Warsaw uses it.
   Hull of the excursion boat: the painted side lies on the unrolled hull, so the name shows once a side.
4. Place: `place_kit.py` through `Saved/Paris/seine/place.py`. Without the editor, `python place_kit.py` prints counts and the distance of every loose thing from the lane.
5. Check: `session.sh` runs import, placement on an unsaved `Coop_Paris`, nav build, `req/nav_check.py` and `req/shots.py` in one lock slot.
   Without the graphics card: `CH=paris-seine-nav RHI=-nullrhi`, with `no_viewport.py` as the first request and without `shots.py`.

6. Walk it with real squads: `session.sh skip no_viewport.py open_saved.py stairs_east.py ...` (null graphics). `stairs_play.py` holds the routes: `stairs_east` and `stairs_west` turn along the quay at each stair top, `stairs_fallen_plus` and `_minus` start on the bed beside each stair, `stairs_metro` goes from the metro station to both banks. Every soldier is counted.

Two pieces have collision that you cannot see:

- `Stairs_A` and `_B`: a low guard along the brink, 2.9 to 6.6 m on both sides of the stair. Without it, soldiers who turn off the stair cut the corner and fall into the bed.
- `Quay_Broken`: the gap is a solid block with a ridge, so nobody stands in it.

`place_kit.py` sets the collision profile on every component. Keep that: without `GroundNoBuilding` on the stairs the infantry has no navmesh there.

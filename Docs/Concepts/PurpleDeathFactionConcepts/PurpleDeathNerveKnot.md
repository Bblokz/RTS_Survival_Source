# Purple Death: the Nerve Knot in the game

Built 30 December 2026 from sketch A, moving version C ("Listening feelers"), which the owner picked, with a wider light. The design of the
base is in [PurpleDeathBase.md](PurpleDeathBase.md); this page is about the finished building.

## What it is

`/Game/RTS_Survival/Buildings/PurpleDeath/NerveKnot/BP_PD_NerveKnot`: a plain building expansion that stands by itself, built up as
the [Living Heart](PurpleDeathHeart.md), with one extra component, `NerveKnot` (`UPDNerveKnotComponent`). Type `BTX_PD_NerveKnot` (177).

| Part | Asset |
|---|---|
| Net tower, knot, feelers, cords in the ground, 9 m high | `SM_PD_NerveKnot`, 21,600 / 10,900 / 5,200 / 2,400 triangles, 4 collision hulls |
| Materials | `M_PD_NerveKnot`, and `M_PD_NerveKnot_Glass` (see-through) for the glass of the knot |
| Skin | `T_PD_NerveKnot_D`, `_N`, `_M` (2048), 93 pixels to a metre |
| Movement and light | `T_PD_NerveKnot_Offset`, normals in `_Turn` (3657 x 510) |
| Ring of living ground | `SM_PD_HeartGround` of the Living Heart at 0.72 |
| What stays behind | `BP_PD_NerveKnotHusk`, `SM_PD_NerveKnot_Husk` |

## How it moves

There is no skeleton. A texture holds the way of every vertex from its place in the mesh, and in its alpha how brightly it glows, six moments a
second; the material goes over from one moment to the next.

| Clip | Length | Rows |
|---|---|---|
| Listening, a loop: crown and feelers lean to one side, hold, then turn to another; that side glows purple | 14 s | 0 to 84 |
| Researching, a loop: the crown sweeps right round | 8 s | 85 to 133 |
| Falling asleep: limp and dark | 4 s | 134 to 158 |

Waking is falling asleep backwards at double speed. Other changes of clip are mixed for 2 s: the feelers are long and would whip.

**The alarm** is no clip. The texture holds eight more shapes, which the shader mixes with the sine and cosine of the direction, so any direction
works. Red light and swelling start in the two or three cords on that side, then come the tower, the knot and the feelers. While it lasts, the
calm loop steps back. An enemy that is felt again keeps it alive, and one felt elsewhere turns it there by the shortest way.

`FPDKnotMotion` and `FPDKnotAlarm` are the clock, plain data without a world. The component writes them to custom primitive data 20 to 35, which are
the last free ones: pose and alarm, each of this frame and the last one, for motion blur.

The hard shell splits open where light passes and shows wet flesh, as in the sketch; the skin keeps the edge between the two for this.

At death it falls limp at one and a half times the speed, withers to grey in 3 s and is replaced by the husk, which has the shape in which it
lies asleep.

## Functions for the rest of the base

On the component `NerveKnot`, for Blueprint and C++:

| Function | What it does |
|---|---|
| `FeelEnemy(EnemyLocation)` | Starts the alarm in that direction, or keeps it alive. Call it again at least every 3 s while the enemy is felt |
| `OnAlarm(EnemyLocation)` | Told when a new alarm starts |
| `SetResearching(bool)` | The busy loop |
| `SetAsleep(bool)` | Falls asleep or wakes, for a building that has lost its ground. Asleep it feels nothing |
| `GetIsAsleep()` | Whether it lies still |

Console, for trying it: `PDKnot.Spawn` (middle of the screen, or `player x y yaw`), `PDKnot.Enemy 90` (direction on the map in degrees),
`PDKnot.Research 1` and `0`, `PDKnot.Sleep 1` and `0`, `PDKnot.Damage 0.5`.

## Placeholders

In `PDBaseData.h`: 0.8 times the health of a tier 2 building, 50 s to build, 1600 radixite. The footprint is 14.5 x 14.5 m
(`BxpConstructionRulesHelpers.h`).

## Not in it

- **What it does for the player.** Nothing calls `FeelEnemy` or `SetResearching` yet: finding enemies on the living ground needs growth per
  player, and the strains and late creatures are still a proposal.
- Eggs, placing on ripe ground, starving.
- Co-op: a guest sees listening and death by itself, but alarm, research and sleep only when something sends them.
- A row in the async spawner, an icon and a unit description.
- The collision hulls stand still and leave out the feelers.
- The husk has no collision and stays for the rest of the match.

## Making it again

`Source/Tools/PurpleDeathBase/knot/`, in this order: `meshes.sh` (movement, Blender, textures; `nobake` keeps the skin), `knot_sounds.py`,
`ue.sh ue_knot_assets.py`, `ue.sh ue_knot_bp.py uecp`. `PDK_ONLY` and `PDK_FRESH=1` as for the heart. `test.sh` runs the tests
`RTS.PurpleDeath.NerveKnot`; `film.sh null|still|film` plays it on `RTS_ToCopySmall`. `skin.py` uses the node helper of the chimney.

The sizes of the textures are written into the material and the Blueprint, so after new movement run both `ue_` scripts.

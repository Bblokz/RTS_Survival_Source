# Purple Death: the Nest in the game

Built 30 December 2026 from sketch E ("Cupped pegs") with version B ("Lit cups"), both picked by the owner. The design of the base is in
[PurpleDeathBase.md](PurpleDeathBase.md); this page is about the finished building.

## What it is

`/Game/RTS_Survival/Buildings/PurpleDeath/Nest/BP_PD_Nest`: a plain building expansion with one extra component, `Nest` (`UPDNestComponent`), and
two eggs, `Egg_1` and `Egg_2` ([PurpleDeathEgg.md](PurpleDeathEgg.md)). Type `BTX_PD_Nest` (171).

| Part | Asset |
|---|---|
| Body, pegs and cups | `SM_PD_Nest`, 7,860 / 3,870 / 1,900 / 900 triangles, 3 collision hulls, one material |
| Skin | `T_PD_Nest_D`, `_N`, `_M` (2048, 136 pixels to a metre; M = roughness, metal, where light comes out) |
| Movement | `T_PD_Nest_Offset`, turning of the normals in `_Turn` (3777 x 125) |
| Ring of living ground | `SM_PD_HeartGround` of the Living Heart at 0.42 |
| What stays behind | `BP_PD_NestHusk`, `SM_PD_Nest_Husk` |

## What the player sees

| Cup | Look |
|---|---|
| Egg grows | Dull red light that rises with the egg |
| Egg ready | Pale egg on purple light |
| Egg hatches | The cup presses three times, the egg tears open inside it after 1.6 s, the purple dies away |
| Empty | Slack and nearly dark |

A nest without living ground flickers, goes dark and sags in 4 s. Ripe eggs stay and can still be counted; growing ones pause.

The one change against the sketch: there the cup threw the egg out. The egg that was picked tears open where it lies, so the cup now only presses softly.

## How it moves

The texture holds **layers** and the material adds them up, so every state joins every other without a blend: idle, a clip for each cup, cut off,
and one row for the largest swelling of the heartbeat, times a curve. A cup follows the growth of its egg and not the time, so another growing
time needs no new clip. `PDNestMotion.h` has the clock as plain data.

The eggs are parts of their own. The component moves them with the same formulas as their cups.

## Functions

On the component: `SetConnected(bool)`, `HatchEgg()` (gives the egg; its `OnOpened` tells when the creature comes out), `GetNumRipeEggs()`, `RegrowSeconds`.

Console: `PDNest.Spawn`, `PDNest.Hatch`, `PDNest.Cut 1` and `0`, `PDNest.Damage 0.5`. `PDEgg.Grow 5` fills all cups in 5 s.

## Placeholders

In `PDBaseData.h`: 40 % of the health of a tier 2 building, 25 s to build, 400 radixite. The footprint is 9 x 9 m. An egg takes 45 s to come back.

## Not in it

- Spreading living ground, and telling the nest when it is cut off. Until then it counts as connected.
- What hatches, what it costs, and the waiting line. `HatchEgg` only opens the egg.
- The heartbeat of a real Heart: each nest beats by itself, 45 times a minute.
- Delivery of crystals: the bowl is there and stays empty.
- Co-op: a guest grows its own eggs; nothing sends hatching or being cut off yet.
- A row in the async spawner, an icon and a unit description.
- The husk and the ground have no collision.

## Making it again

`Source/Tools/PurpleDeathBase/nest/`, in this order: `meshes.sh` (Blender and textures; `nobake` keeps the skin), `nest_sounds.py`,
`ue.sh ue_nest_assets.py`, `ue.sh ue_nest_bp.py uecp`. `PDN_FRESH=1` makes meshes or Blueprint new. `test.sh` runs `RTS.PurpleDeath.Nest`,
`film.sh null|still|film` plays it on `RTS_ToCopySmall`. After new movement run both `ue_` scripts.

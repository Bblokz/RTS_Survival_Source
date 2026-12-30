# Purple Death: the Worm Well in the game

Built 30 December 2026 from sketch F ("Three leaning flask necks") with moving version B ("Swallowing"), both picked by the owner. The design
of the base is in [PurpleDeathBase.md](PurpleDeathBase.md); this page is about the finished building.

## What it is

`/Game/RTS_Survival/Buildings/PurpleDeath/WormWell/BP_PD_WormWell`: a plain building expansion that stands by itself, built up as the
[Cloud Chimney](PurpleDeathCloudChimney.md), with one extra component, `WormWell` (`UPDWormWellComponent`). Type `BTX_PD_WormWell` (174).

| Part | Asset |
|---|---|
| Necks, roots, earth and loose slabs | `SM_PD_WormWell`, 12,300 / 6,600 / 3,200 / 1,400 triangles, 7 collision hulls, one material |
| Skin | `T_PD_WormWell_D`, `_N`, `_M` (2048, 65 pixels to a metre; M = roughness, metal, occlusion) |
| Movement | `T_PD_WormWell_Offset`, normals in `_Turn` (2298 x 242) |
| Ring of living ground | `SM_PD_HeartGround` of the Living Heart at 0.8 |
| What stays behind | `BP_PD_WormWellHusk`, `SM_PD_WormWell_Husk` |

## How it moves

As the Cloud Chimney: a texture holds the way of every moving vertex, six moments a second, and the material goes over from one to the next.
Its alpha says how far the skin is stretched; there it gets paler, so the bulge is easier to follow.

| Clip | Length | Rows |
|---|---|---|
| Swallowing, a loop. The necks start at 0, 3 and 6 s; each narrows its mouth, and a bulge goes down and out along three roots | 16 s | 0 to 95 |
| Falling asleep: the necks run empty from the top and shut | 4 s | 96 to 120 |

The clock is the chimney's `FPDChimneyMotion`, with 0 rows for the release that the well does not have. A sleep may cut into a swallow: the two
are mixed for 0.8 s. At death it falls asleep faster, withers to grey in 3 s and is replaced by the husk.

## Functions

`SetAsleep(bool)` and `GetIsAsleep()` on the component, for a well that has lost its ground or its nest.

Console: `PDWell.Spawn` (middle of the screen, or `player x y yaw`), `PDWell.Sleep 1` and `0`, `PDWell.Damage 0.5`.

## Placeholders

In `PDBaseData.h`: 80 % of the health of a tier 2 building, its sight, 40 s to build, 1000 radixite. The footprint is 15.5 x 15.5 m.

## Not in it

- Unlocking Root Runner, Burrower and Lasher; eggs; growth per player; placing on ripe ground; starving.
- A movement for a worm that leaves. The swallowing runs all the time and means nothing for the game.
- Co-op: a guest sees swallowing and death by itself, but a sleep only when something sends it.
- A row in the async spawner, an icon and a unit description.
- The collision hulls stand still, also while it sleeps. Roots, earth and slabs have none. The husk has none either.

## Making it again

`Source/Tools/PurpleDeathBase/well/`, in this order: `meshes.sh` (Blender and textures; `nobake` keeps the skin), `well_sounds.py`,
`ue.sh ue_well_assets.py`, `ue.sh ue_well_bp.py uecp`. `PDW_FRESH=1` makes meshes or Blueprint new. `test.sh` runs `RTS.PurpleDeath.WormWell`,
`film.sh null|still|film` plays it on `RTS_ToCopySmall`. After new movement run both `ue_` scripts.

# Purple Death: the Cloud Chimney in the game

Built 30 December 2026 from sketch C, moving version C ("Swaying sheaf", deep red coiled thread), which the owner picked. The design of the
base is in [PurpleDeathBase.md](PurpleDeathBase.md); this page is about the finished building.

## What it is

`/Game/RTS_Survival/Buildings/PurpleDeath/CloudChimney/BP_PD_CloudChimney`: a plain building expansion that stands by itself, built up as
the [Living Heart](PurpleDeathHeart.md), with one extra component, `CloudChimney` (`UPDCloudChimneyComponent`). Type `BTX_PD_CloudChimney` (176).

| Part | Asset |
|---|---|
| Foot and seven net columns, 12 m high | `SM_PD_CloudChimney`, 27,700 / 13,500 / 6,000 / 2,400 triangles, 15 collision hulls, one material |
| Skin | `T_PD_CloudChimney_D`, `_N`, `_M` (2048). The seven columns share their place, so there are 105 pixels to a metre |
| Movement and light | `T_PD_CloudChimney_Offset`, normals in `_Turn` (3099 x 512) |
| Haze and spores of one crown | `NS_PD_ChimneyBreath`, `NS_PD_ChimneyBurst` |
| Ring of living ground | `SM_PD_HeartGround` of the Living Heart at 0.72 |
| What stays behind | `BP_PD_CloudChimneyHusk`, `SM_PD_CloudChimney_Husk` |

## How it moves

There is no skeleton. A texture holds the way of every moving vertex from its place in the mesh, and in its alpha how brightly it glows, six
moments a second; the material reads two moments and goes over from one to the other. All clips lie below each other in it:

| Clip | Length | Rows |
|---|---|---|
| Sway, a loop. Each crown lets a small cloud go once | 12 s | 0 to 71 |
| Release: it wrings itself, then blows seven large clouds after 2.2 s | 5 s | 72 to 102 |
| Falling asleep: limp and dark | 4 s | 103 to 127 |

Waking is falling asleep backwards at double speed. The clips begin and end in the same pose. When one is asked for in the middle of
another, the two are mixed for 0.8 s, so nothing jumps, whatever is asked in whatever order.

`FPDChimneyMotion` is the clock, plain data without a world. The component writes its pose to custom primitive data 20 to 27 (this frame and
the last one, for motion blur): row, row of the clip it leaves, share of that clip, withering. The still skin of the foot has no movement but
does glow; it reads the light of the column that stands next to it.

At death it falls limp at one and a half times the speed, withers to grey in 3 s and is replaced by the husk, which has the shape in which it
lies asleep.

## Functions for the rest of the base

On the component `CloudChimney`, for Blueprint and C++:

| Function | What it does |
|---|---|
| `Release()` | Wrings itself and blows. Asked while asleep, it does so after waking |
| `OnRelease` | Told when the first large cloud leaves: the moment to let the Spore Fog or a swarm appear |
| `SetAsleep(bool)` | Falls asleep or wakes, for a building that has lost its ground or its nest |
| `GetIsAsleep()` | Whether it lies still |

Console, for trying it: `PDChimney.Spawn` (middle of the screen, or `player x y yaw`), `PDChimney.Release`, `PDChimney.Sleep 1` and `0`,
`PDChimney.Damage 0.5`.

## Placeholders

In `PDBaseData.h`: the health, armour kind and sight of a tier 2 building, 45 s to build, 1500 radixite. The footprint is 14.5 x 14.5 m
(`BxpConstructionRulesHelpers.h`).

## Not in it

- Making the Spore Fog, swarms and Carrier; eggs; growth per player; placing on ripe ground; starving. They use the functions above.
- Co-op: a guest sees sway and death by itself, but a release or sleep only when something sends it. The sway starts at a different
  place in the loop on every PC.
- A row in the async spawner, an icon and a unit description.
- The collision hulls stand still: they follow the columns at rest, also while it lies asleep.
- The husk has no collision and stays for the rest of the match.

## Making it again

`Source/Tools/PurpleDeathBase/chimney/`, in this order: `meshes.sh` (sketch, Blender, textures; `nobake` keeps the skin), `chimney_sounds.py`,
`ue.sh ue_chimney_assets.py`, `ue.sh ue_chimney_bp.py uecp`. `PDC_ONLY` and `PDC_FRESH=1` as for the heart. `test.sh` runs the tests
`RTS.PurpleDeath.CloudChimney`; `film.sh null|still|film` plays it on `RTS_ToCopySmall`.

The sizes of the texture are written into the material and the Blueprint, so after new movement run both `ue_` scripts.

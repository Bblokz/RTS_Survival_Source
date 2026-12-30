# Purple Death: the Glass Kiln in the game

Built 30 December 2026 from sketch D ("Horn garden") with spine B ("Horn bow"), both picked by the owner. The design of the base is in
[PurpleDeathBase.md](PurpleDeathBase.md); this page is about the finished building.

## What it is

`/Game/RTS_Survival/Buildings/PurpleDeath/GlassKiln/BP_PD_GlassKiln`: a plain building expansion that stands by itself, with one extra
component, `GlassKiln` (`UPDGlassKilnComponent`), and a turret in the slot `HornBow`. Type `BTX_PD_GlassKiln` (175), weapon `PD_HornBow`.

| Part | Asset |
|---|---|
| Body: flesh, five plates, four socket horns, embers | `SM_PD_GlassKiln`, 8,300 / 4,500 / 2,100 / 1,000 triangles, 5 collision hulls |
| Bow | `SK_PD_HornBow`, 7,800 / 4,100 / 2,000 / 1,000 triangles, 12 bones; Blueprint `BP_PD_HornBow` (`APDHornBowTurret`) |
| Spine in flight | `SM_PD_KilnSpine` |
| Skins | `T_PD_GlassKiln_*` and `T_PD_HornBow_*` (2048): `D`, `N`, `M` (roughness, embers, shade), `L` (grooves, bud, embers) |
| Material | `M_PD_GlassKiln` for all of it; custom primitive data 20 to 23 = charge, red light, withering, breath |
| What stays behind | `BP_PD_GlassKilnHusk`: the grey body with its fallen bow |

## How the bow works

| | Seconds | Light |
|---|---|---|
| At rest, loaded | | none |
| Draws, once it has a target and looks at it | 1.2 | purple climbs in the grooves |
| Shoots; the cords swing past their rest | 0.35 | goes out |
| The next spine grows out of the bud | 6.8 | the bud glows red |

It lets the cords go in 0.8 s when the target is gone. `FPDHornBowMotion` is the clock, `UPDHornBowAnimInstance` sets the bones without an
Animation Blueprint. It holds its fire until the bow is drawn. Only the beam tips up and down (-25 to 12 degrees); the foot stays in the back.

Asleep: lights out, the bow hangs, nothing grows and nothing is shot. Death: the bow falls in 1.6 s, everything turns grey, and after 4 s the
husk stands there with its bow lying the way it fell.

## Functions

`SetAsleep(bool)` and `GetIsAsleep()` on the component, for a kiln that has lost its ground or its nest.

Console: `PDKiln.Spawn` (middle of the screen, or `player x y yaw`), `PDKiln.Target` (a T-34, same words), `PDKiln.Sleep 1` and `0`,
`PDKiln.Damage 0.5`.

## Placeholders

In `PDBaseData.h`: health and sight of a tier 2 building, 50 s to build, 1600 radixite. The bow: 1.6 times the damage of a Pak 40 shell, penetration
180 to 160 mm, range about 30 m as proposed with the sketch, dead ground of 11 m, turns 18 degrees a second, a shot every 8 s. Medium tanks reach 40 m,
so they can shoot the Kiln from outside its range.

## Not in it

- Unlocking the Ram and the other siege creatures; eggs; placing on ripe ground; starving.
- Co-op: a guest sees shots and death by itself, but a sleep only when something sends it.
- A row in the async spawner, an icon and a unit description.
- Bow and husk have no collision of their own.

## Making it again

`Source/Tools/PurpleDeathBase/kiln/`, in this order: `meshes.sh` (Blender; `nobake` keeps the skins), `kiln_sounds.py`,
`ue.sh ue_kiln_assets.py`, `ue.sh ue_kiln_bp.py uecp`. `test.sh` runs `RTS.PurpleDeath.GlassKiln`, `film.sh null|still|film` plays it on
`RTS_ToCopySmall`.

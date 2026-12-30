# Purple Death: the Living Heart in the game

Built 30 December 2026 from sketch H. The design of the base is in [PurpleDeathBase.md](PurpleDeathBase.md); this page is about the
finished building.

## What it is

`/Game/RTS_Survival/Buildings/PurpleDeath/Heart/BP_PD_Heart`: a plain building expansion that stands by itself, as the Soviet buildings
do, with one extra component, `Heart` (`UPDHeartComponent`). Type `BTX_PD_Heart` (170).

| Part | Asset |
|---|---|
| Body: chambers, vessels, bowl, cups, roots | `SM_PD_LivingHeart`, 46,000 / 20,000 / 8,000 / 2,800 triangles, 15 collision hulls |
| Three eggs, separate components | `UPDEggComponent` with `SM_PD_Egg`, tardigrade egg B: [PurpleDeathEgg.md](PurpleDeathEgg.md) |
| Radixite (amber) and metal in the bowl | `SM_PD_HeartLoad` |
| Small ring of living ground, about 11 m | `SM_PD_HeartGround` |
| What stays behind | `BP_PD_HeartHusk`: `SM_PD_LivingHeart_Husk` on the same ring, withered |

The body has the sockets `Egg_1` to `Egg_3` and `Bowl`.

## How it beats

The movement is in the material; there is no skeleton. Every vertex carries how far the forechambers, the main chambers and the running bulge
move it, the delay of that bulge, and the way to its place in the dead shape. `UPDHeartBeatComponent` keeps one phase and writes it to
all meshes, in custom primitive data 20 to 27 (this frame and the last one, for motion blur). The cups do
not beat, so the eggs only follow them when they sink.

A new rate changes how fast the phase runs and never its place, so nothing jumps. The three sounds of a beat are separate, and each
starts when the phase passes its movement, so they fit at every rate.

## Functions for the rest of the base

On the component `Heart`, for Blueprint and C++:

| Function | What it does |
|---|---|
| `SetBeatRate(BeatsPerMinute)` | Fixes the rate; 0 lets rest, attack and health decide again |
| `PlayHardBeat()` | Hurries through the running beat, then one larger beat |
| `SetEggCount(0..3)` / `GetEggCount()` | Which eggs are seen; it hatches nothing |
| `OnHeartBeat(bIsHardBeat)` | Told at every squeeze of the main chambers |

Console, for trying it: `PDHeart.Spawn` (middle of the screen, or `player x y yaw`), `PDHeart.Rate 90`, `PDHeart.HardBeat`,
`PDHeart.Eggs 2`, `PDHeart.Damage 0.5`.

## Proposal, not confirmed by the owner: what the beat tells

All of it is in `Settings` of the component, and each part can be switched off there.

| State | Beat |
|---|---|
| At rest | 45 a minute (decided) |
| Under attack, until 6 s after the last damage | 90 a minute |
| Below 33 % health | Uneven: each beat up to 45 % shorter or longer and up to 40 % weaker |
| Death | One squeeze of 0.55 s, held for 1.7 s, then it sinks to a grey husk in 1.6 s |

## Placeholders

In `PDBaseData.h`: health as the headquarters of the other factions, reinforced armour, 60 s to build, 1500 radixite. Sight is that of a headquarters.
The footprint is 22.5 x 22.5 m (`BxpConstructionRulesHelpers.h`).

## Not in it

- Growth per player. The ring is only a mesh, and the wave stops at its edge. To let it run on through the living growth, `M_PD_Ground`
  needs the place, phase and strength of the nearest heart.
- Recharging and hatching: the eggs can do both (`StartGrowing`, `Hatch`), but nothing calls it. Delivery and the Grazer.
- The claws of the cups lean over the egg, as in sketch H, so torn skin will pass through them. Leaning them out needs a new body mesh.
- The number of eggs in co-op: a guest sees the default until something sends it. Beat and death need no message.
- A row in the async spawner, an icon and a unit description.
- The husk has no collision and stays for the rest of the match.

## Making it again

`Source/Tools/PurpleDeathBase/heart/`, in this order: `meshes.sh` (Blender), `heart_sounds.py`, `ue.sh ue_heart_assets.py`,
`ue.sh ue_heart_bp.py uecp`. `PDH_FRESH=1` makes meshes or Blueprint new; the Blueprint must then follow the meshes. `remake.sh` does import,
Blueprint and shaders in one go, and `compile.sh` only the shaders: without it the first pictures show the grey default material. `test.sh` runs
the tests `RTS.PurpleDeath.Heart`; `film.sh null|gpu 1|2` plays the heart on `RTS_ToCopySmall`, and `clips.sh` puts it beside `H.mp4`.

`SM_PD_HeartEgg_A` to `_C`, the net eggs of sketch H, are no longer used in the game; `build_egg.py` still reads their files for the cups.

Traps:

- Blender 4.0 shares the data layers of a copied mesh, so writing one writes both. Copy first, then store.
- Unreal imports only the first vertex colours of a file. A second set in front of the blood weights left the vessels without blood.
- `RTS_ToCopySmall` shells a building of player 1 about 25 s after the start, also when all tanks and squads hold their fire.

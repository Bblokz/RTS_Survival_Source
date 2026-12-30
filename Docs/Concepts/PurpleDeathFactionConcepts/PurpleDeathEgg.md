# Purple Death: the egg in the game

Built 30 December 2026 from tardigrade egg B, "something stirs inside". The design of the base is in [PurpleDeathBase.md](PurpleDeathBase.md).

`UPDEggComponent` is a static mesh component: put it in a cup of the Heart or of a nest, with the mesh `SM_PD_Egg`. The pivot is the middle
of the egg, the skin has a radius of 1.14 m. It shows one egg and tells when it opens. What hatches, what it costs and how many eggs a
building may hold are for the building.

## Its life

| State | What is seen | Ends |
|---|---|---|
| `Empty` | Nothing in the cup | By `StartGrowing` or `SetRipe` |
| `Growing` | A small dark bag, pumped up in three strokes; pale only at the end | By itself, after the seconds it was given |
| `Ripe` | Pale; two bulges travel under the skin (4 s loop) | By `Hatch` or `Kill` |
| `Hatching` | Three jabs from inside, then the skin tears into four rags | `OnOpened` after 1.6 s: the creature can come out. Empty after 2.85 s |
| `Dying` | It sags into the cup | Empty after 1.05 s |

- `StartGrowing(Seconds, Progress)`, `PauseGrowing()` and `ResumeGrowing()` (an organ that sleeps without ground), `GetGrowth()`.
- `Hatch()` says no when the egg is not ripe. `Kill()` during the jabs stops the hatch, and `OnOpened` is never told.
- `OnStateChanged` tells every step once.

Console: `PDEgg.Spawn` (middle of the screen, or `x y`), `PDEgg.Grow 5`, `PDEgg.Pause`, `PDEgg.Resume`, `PDEgg.Hatch`, `PDEgg.Kill`.

## How it moves

Every vertex has a column in two textures (offset with the ripeness in alpha, and normal; 2204 x 220, 7.4 MB once for all eggs), every shape a
row. `M_PD_Egg` counts through the rows by itself. The component does not tick: it writes custom primitive data 28 to 35 only when something
changes, and timers end the clips. A new clip starts from the shape of that moment and blends in 0.25 s, so a hatch may cut into the loop.

The cups of the Heart do not move with the beat, so neither do the eggs. `MI_PD_Egg_HeartA` to `C` read the last value of the Heart's pose
(slots 20 to 27) and sink with their cup when it dies. A nest uses `MI_PD_Egg`.

## Not in it

- Creatures, costs, the queue and what a co-op guest is told.
- Sound, and a wet burst when the skin tears.
- The claws of the Heart's cups lean over the egg, so the rags pass through them. In the sketch the claws lean outwards.

## Making it again

`Source/Tools/PurpleDeathBase/egg/`: `build_egg.py` (Blender), `write_textures.py`, `bash ue.sh ue_egg_assets.py`. `test.sh` runs
`RTS.PurpleDeath.Egg`, `film.sh null|gpu` plays it on `RTS_ToCopySmall`.

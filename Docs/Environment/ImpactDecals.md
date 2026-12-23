# Shell craters (landscape impact decals)

Shells larger than 15 mm that hit a **landscape** leave a crater decal at the impact. Nothing else does: hits on
units, buildings, props, roads (spline meshes) and air bursts leave nothing. Works on every map with a landscape,
with no per-map setup.

## Code

| What | Where |
|---|---|
| Runtime pool | `Environment/ImpactDecals/LandscapeImpactDecalSubsystem.h/.cpp` (`ULandscapeImpactDecalSubsystem`, a world subsystem in every game world) |
| Tuning (bands, material, merge) | `Environment/ImpactDecals/RTSImpactDecalSettings.h/.cpp`: Project Settings -> Game -> RTS Impact Decals |
| User setting | `Game/UserSettings/GraphicsSettings/ImpactDecalsLevel.h` (Off / 50 / 100 / 200 / 400), Graphics -> "Shell Craters" combo (`M_ComboImpactDecals`, BindWidgetOptional) |
| Console variable | `rts.ImpactDecals` = most craters at once, 0 = off (removes the craters on the map and spawns none) |
| Benchmark | `Environment/ImpactDecals/Tests/ImpactDecalBenchmarkSubsystem.*`, runner `Source/Tools/ImpactDecals/run_bench.sh` |
| Art | `/Game/RTS_Survival/Materials/Decals/LandscapeImpacts/` (one material, 4x4 atlas), authoring in `Source/Tools/ImpactDecals/` |

Hooks (all call `ULandscapeImpactDecalSubsystem::RequestImpactDecal(context, calibreMm, location, normal, hitActor)`):
- `AProjectile::SpawnExplosionHandleAOE`: every projectile impact (normal is the Z axis of the impact rotation).
- `AProjectile::HandleTimedExplosion`: `RequestImpactDecalBelowExplosion` traces down `MaxTimedExplosionGroundGapCm`
  (150) and leaves a crater when the landscape is that close. Arcing artillery is timed to land on its target, so its
  explosion often comes from the flight timer before a trace touched the ground; without this, StartGame's backdrop
  battles left 0 craters from 72 such shells. Higher air bursts still leave nothing.
- `UWeaponStateTrace::OnAsyncTraceHitValidActor`: trace weapons (autocannons) that hit.
- `ABombActor::OnAsyncTraceComplete` and `AICBMActor::HandleImpact`: bombs, bomb rockets and missiles call
  `RequestBombImpactDecal(context, TNTExplosiveGrams, ...)` instead (bomb set, below); a charge of 0 falls back to the
  shell path by calibre. A bomb's calibre is TNT / 10 (a 250 kg bomb is "25 mm"), so the shell bands would draw a
  20 mm scuff for it.

`RequestImpactDecal` rejects in this order, cheapest first: calibre <= `MinCalibreMm` (15), `rts.ImpactDecals` == 0,
hit actor is not an `ALandscapeProxy`. Only then does it touch the subsystem. It snaps the crater height onto
`ALandscapeProxy::GetHeightAtLocation` (one map lookup + one heightfield sample): traces hit the landscape's simple
collision, which on Ger_MarderStugMission sat up to 90 cm off the drawn surface, enough for a thin small-calibre
crater box to miss the ground.

## How a crater is placed

1. Band = first of the 8 bands whose `MaxCalibreMm` covers the calibre (last band takes everything larger):
   20 / 34 / 50 / 75 / 88 / 112 / 150 / 240 mm design calibres, 40 / 70 / 110 / 240 / 330 / 450 / 600 / 850 cm
   (75 mm and up were 160 / 210 / 290 / 400 / 600 cm until 2026-11-09; enlarged and redrawn at the new size).
2. Size = band design diameter x clamp(calibre / design calibre, 0.8, 1.25) x random 0.92-1.08 x global multiplier.
   A calibre never borrows another band's art at a silly scale.
3. Projection along the landscape normal (thin box, 40-180 cm deep by band), random spin around it.
4. Decal Color picks the atlas cell: R = (cell + 0.5) / 16 (band b uses cells 2b, 2b+1), G = random variation, A = opacity.
5. Merge: a crater whose centre lies within 35 % of an existing same-or-larger crater's radius (and is not bigger than it)
   adds nothing, so a barrage on one spot does not stack overdraw or push out older craters elsewhere.

## Why it is cheap

- One shared material, no material instances or dynamic instances; per-crater variation is the Decal Color.
- A ring of `UDecalComponent`s on one transient owner actor, created once each up to the cap; when full the oldest is
  moved to the new impact (one render-state update at end of frame). No actor spawns, no garbage per crater.
- Cap change at runtime: shrinks to the newest N (destroys the rest); Off destroys all and the owner.

## Bomb craters

Aircraft bombs (250 / 400 / 500 / 1000), bomb rockets (700 - 5000) and missile warheads leave their own set, picked by
the weapon's `TNTExplosiveGrams` (Project Settings -> RTS Impact Decals -> Bombs):

| band | charge | design | decal box | projection depth | cells |
|---|---|---|---|---|---|
| K0 | <= 300 | 250 | 900 cm | 250 cm | 0-3 |
| K1 | <= 600 | 500 | 1200 cm | 300 cm | 4-7 |
| K2 | <= 1200 | 1000 | 1600 cm | 350 cm | 8-11 |
| K3 | heavier | 2500 | 2200 cm | 450 cm | 12-15 |

Size = box x clamp(cube root(charge / design), 0.8, 1.3) x random 0.92-1.08 (crater size follows charge^(1/3)).
Cells per band: round, lopsided (oblique fall), double, broken rim. `MI_BombImpactDecal` is a second instance of the
same master with the bomb atlas (`T_BombImpact_BCO` / `_NRS`); bomb craters share the ring and the cap with the shell
craters, and a recycled slot swaps its material only when it changes set. For merging, bomb craters rank above every
shell band: a shell landing inside a bomb crater adds nothing, a bomb on a shell crater is a new crater.
Art: `Source/Tools/ImpactDecals/gen_bomb_atlas.py`, three adversarial rounds in REVIEW_LOG.md (2026-11-09), sheets in
`Saved/ImpactDecals/bomb_final/`. The critics asked for larger bomb boxes (11-26 m); kept at 9-22 m, regenerate the
art with the new D in gen_bomb_atlas.py BANDS if they are raised.

Verified 2026-11-09 (DebugGame, Ger_Trains):
- `run_bench.sh sizes_trains -ImpactDecalBenchLive -ImpactDecalBenchSpawnFight` runs `RunSizeCheck` (random spread
  off): shells 20/37/50 mm = 40/76/110 cm (unchanged), 75/88/105/122/150/240 mm = 240/330/422/490/600/850 cm (was
  160/210/290/290/400/600); bombs 250/400/500/700/800/1000/1500/2000/3000/5000 = 900/1114/1200/1421/1485/1600/1856/2042/
  2338/2772 cm, all bomb set; a 150 mm shell inside a 500 bomb crater merges, a 250 bomb on a 240 mm crater is added;
  a recycled shell slot becomes a bomb crater. PASS (with eviction + menu).
- `-CarpetBombingValidate` (Ju 390, 20 x 250 bombs): every bomb that reached the ground logged
  `RTS_IMPACT_DECALS bomb crater K0 charge 250 diameter 832-962 cm`, 12 placed + 5 merged into the crater of the
  bomb next to it, the rest hit the tanks. (The carpet test ends with `exit`, so run it without the bench report.)

## Giant craters (B-4 203 mm and bombs from 1000 kg)

The B-4 howitzer and aircraft bombs of 1000 kg and more leave a crater from a third set (Project Settings -> RTS Impact
Decals -> Heavy), with longer streaks of thrown soil, ring cracks outside the rim, slumped walls and metre-sized slabs.

| band | weapon | design | decal box | projection depth | cells |
|---|---|---|---|---|---|
| H0 | shells of exactly 203 mm (only the B-4: field gun and pit) | 203 mm | 1600 cm (was 719) | 350 cm | 0-3 |
| H1 | bombs 1000 kg up to 1400 | 1000 | 3000 cm (was 1600) | 500 cm | 4-7 |
| H2 | bombs up to 2500 kg | 2000 | 3800 cm (1500 kg 3453, was 1856) | 600 cm | 8-11 |
| H3 | heavier bombs | 4000 | 4800 cm (3000 kg 4361, 5000 kg 5170; were 2338, 2772) | 700 cm | 12-15 |

- Other large shells (200, 210, 300, 320 and 380 mm) keep band 7 of the shell set.
- A bomb's `TNTExplosiveGrams` is its weight in kg, but a missile warhead's is real grams. So only the bomb weapon names
  (`GetIsAircraftBomb`) can pick a giant crater; warheads keep the ordinary bomb set.
- Giant craters share the ring and the cap, and rank above every other crater for merging. If the material is missing,
  heavy hits fall back to the ordinary craters.
- `MI_HeavyImpactDecal` is a third instance of the same master with `T_HeavyImpact_BCO` / `_NRS` (4096, 1024 px per cell,
  4.7 cm/px at the largest box). Art: `Source/Tools/ImpactDecals/gen_heavy_atlas.py`, import `ue_import_heavy.py`.
- Checks: `Source/Tools/ImpactDecals/run_heavy_checks.sh`.

## Art

`MI_LandscapeImpactDecal` (parent `M_LandscapeImpactDecal`, Deferred Decal, DBuffer colour + normal + roughness):
the texture samples are parameters `ImpactBCO` / `ImpactNRS` (shell atlas by default, bomb atlas on
MI_BombImpactDecal): `T_LandscapeImpact_BCO` (albedo + opacity, BC3 sRGB) and `T_LandscapeImpact_NRS` (normal XY, roughness,
soot mask, BC3 linear), 2048², 10.7 MB together. 262 PS instructions (a constant DBuffer decal is 219), 2 samples.
Band b uses cells 2b (round crater) and 2b+1 (oblique hit / grazing furrow for 20-37 mm).
Material params on the MI: Tint, ScorchColor, ScorchStrength, Opacity, NormalStrength, RoughnessMul, SlopeFadeStart/End
(receiver steeper than ~60° fades out, so vertical hull sides and cliffs stay clean; flat hull tops inside the thin box
still catch a crater).
Made procedurally (`Source/Tools/ImpactDecals/gen_atlas.py`, previews `preview.py`, UE import/material build
`ue_build_material.py`) over three adversarial review rounds: `Source/Tools/ImpactDecals/REVIEW_LOG.md`.
Contact sheet: `Saved/ImpactDecals/final/contact_sheet_all_bands.png`.

Each band is generated with its own parameters (from `Saved/ImpactDecals/r3/atlas_meta.json`), not one crater rescaled:

| band | design calibre | kind | crater dia / box | depth / dia | rays (count, length cm) | clods (count, size cm) | cell B |
|---|---|---|---|---|---|---|---|
| 0 | 20 mm | scuff | 0.21 | 0.18 | 8, 15 | 12, 0.8-2.6 | furrow |
| 1 | 34 mm | pit | 0.29 | 0.25 | 9, 27 | 18, 1.2-4.6 | furrow |
| 2 | 50 mm | pit | 0.31 | 0.18 | 10, 38 | 22, 1.5-6.0 | oblique |
| 3 | 75 mm | crater | 0.36 | 0.14 | 12, 56 | 28, 2.0-8.0 | oblique |
| 4 | 88 mm | crater | 0.39 | 0.15 | 14, 88 | 38, 3.0-11.0 | oblique |
| 5 | 112 mm | crater | 0.41 | 0.20 | 16, 122 | 52, 4.0-15.0 | oblique |
| 6 | 150 mm | crater | 0.47 | 0.26 | 18, 170 | 90, 6.0-32.0 | oblique |
| 7 | 240 mm | crater | 0.53 | 0.27 | 22, 255 | 140, 8.0-46.0 | oblique |

## Measured (2026-11-09, DebugGame, Ger_Trains, 1920x1080, shared machine)

`run_bench.sh final1 -ImpactDecalBenchProfileGPU`: 100 craters over 10 s, hold, 100 more (recycling), 100 in one frame,
for the pool and for the old way (UGameplayStatics::SpawnDecalAtLocation per crater + DestroyComponent of the oldest).

Game + render thread per crater, including the end-of-frame render state update and a render thread flush
(one-frame micro steps, median of 8; immune to other programs' frame noise):

| per crater | pooled | legacy |
|---|---|---|
| create (ring not full yet) | 11.6 us | 10.7 us |
| replace the oldest (steady state in a battle) | **2.8 us** | 10.6 us |
| 100 craters over 10 s, steady state | 0.028 ms per second | 0.106 ms per second |

GPU (ProfileGPU, DBuffer decal pass with 100 craters in view at RTS zoom): 0.02-0.12 ms.

Same bench on the **Development** editor build (`BIN=Development run_bench.sh dev_bench -ImpactDecalBenchProfileGPU`):

| per crater (median of 8) | pooled | legacy |
|---|---|---|
| create (ring not full yet) | 10.3 us | 8.4 us |
| replace the oldest | **2.9 us** | 12.1 us |
| 100 craters over 10 s, steady state | 0.029 ms per second | 0.121 ms per second |
| game thread per call inside the 10 s fill (no flush) | 67.5 us create, 19.6 us recycle | 74.7 us create, 82.1 us recycle |

ProfileGPU decal pass, Development: 0.02 ms for 79-89 visible craters, 0.21 ms for 72, 0.91 ms on the one capture
taken while the pass was first compiling/streaming (100 visible). The hold step (100 craters standing) added no
measurable game/render/GPU time for the pool (deltas -1 to -2 ms, i.e. noise); legacy hold +5.2 ms game p50 is the
same noise, not a real cost.

Oldest-first removal (`-ImpactDecalBenchLive`, `RunEvictionCheck`, Ger_Trains): cap 10, ten craters at known points
-> count 10; an 11th -> count 10, the first (oldest) gone, craters 2-11 present; cap lowered 10 -> 5 -> count 5,
the newest five kept. Both checks PASS.
Legacy decals also keep the engine default FadeScreenSize 0.01, which hid 25 of the 100 craters (all 20-37 mm) at this
zoom; the pool uses 0 so small calibres stay visible.

Whole-frame deltas (wall/game/render/GPU per step, in the log and `ImpactDecalBench_Frames.csv`) were swamped by other
sessions' game runs and builds on the same GPU (render baselines 7-43 ms between steps); use the micro and ProfileGPU
lines. Per-call game thread cost inside the 10 s fill (no flush, cold caches): ~70 us create, ~18 us recycle.

Live game checks (`run_bench.sh <name> -ImpactDecalBenchLive [-ImpactDecalBenchNoStart]`): the map's own fighting for
150 game seconds, counting shells over 15 mm that reach the landscape check, then the real escape menu widget's Shell
Craters combo is set to Off, 200 and back through the settings subsystem's Apply (runner restores GameUserSettings.ini):

| map | landscape impacts | other impacts (units, air bursts) | craters + merged | craters off landscape | menu |
|---|---|---|---|---|---|
| Ger_Trains | 64 | 182 | 41 + 23 | 0 | Off -> 0 and craters removed, 200 -> 200, restored |
| StartGame (backdrop battles, after the timed-explosion fix) | 55 | 197 | 55 + 0 | 0 | same, PASS |
| Ger_FirstMission (micro + picture, no fighting in 150 s) | traced 400/400 landscape points | - | renders on the desert landscape; mesh road lanes get none | 0 | - |
| Ger_Trains, **Development** build | 81 | 163 | 67 + 14 | 0 | PASS |
| StartGame, **Development** build | 29 | 144 | 29 + 0 | 0 | PASS |
| Ger_FirstMission, spawned tank fight | 24 | 155 | 24 + 0 | 0 | PASS |
| Ger_MarderStugMission, spawned fight | 273 | 892 | 263 + 10 | 0 (2 of 4 runs before the height snap: 1 crater 90 cm off) | PASS |
| Ger_MarderStugMission, spawned fight, after the height snap (x2) | 367 / 367 | 1014 / 910 | 350 + 17 / 348 + 19 | 0 / 0 | PASS |
| Ger_FirstMission / RedLine / Ger_DestroyT35, **Development**, spawned fight | 21 / 77 / 36 | 195 / 205 / 265 | 20+1 / 77 / 36 | 0 | PASS |
| Ger_MarderStugMission, **final Development build** (height snap), spawned fight | 319 | 919 | 303 + 16 | 0 | PASS |
| RedLine, spawned fight | 71 | 253 | 70 + 1 | 0 | PASS |
| Ger_DestroyT35, spawned fight | 30 | 360 | 30 + 0 | 0 | PASS |
| Ger_Trains, map fighting + spawned fight, with the eviction check | 76 | 183 | 76 + 0 | 0 | PASS (eviction + menu) |
| MainMap, **Development**, spawned fight | 16 | 172 | 15 + 1 | 0 | PASS |
| DesignBaseMap, **Development**, spawned fight (map has **no landscape**, static mesh floor) | 0 | 108 | 0 | 0 | correct: no craters; the bench's "hit the landscape" expectation does not apply |

`-ImpactDecalBenchSpawnFight` spawns 3 Panzer IV H vs 3 T-34/76 every 30 s (centre falls back to the middle of the
map's landscape). The off-landscape test compares each crater with `ALandscapeProxy::GetHeightAtLocation` (75 cm);
a first version that traced from above counted craters under trees, trenches and new wrecks as off-landscape.
"Other" hits are units, buildings, trenches, trees, roads (`BP_RoadSpline`) and timed air bursts.

Improvements over the old decal path, all measured or structural:
- recycling instead of spawn + destroy: 3.8x less CPU per crater in the steady state, zero UObject garbage;
- one material for all craters (cell picked by Decal Color): no MID per crater, no material swaps on recycle;
- transform + colour folded into one render state recreate per recycle;
- merge of craters landing inside a same-or-larger crater (no stacked overdraw under barrages);
- cheap rejection order in RequestImpactDecal (calibre, setting, landscape) before any lookup.

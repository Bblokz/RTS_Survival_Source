# Track bite

## Handoff to CODE

Spawn once at each outer edge, toward the rear half. Leave it there. X forward, Y outward, Z up.
Mirror **Y scale** on the left. Yawing 180 degrees would put the heavy end toward the front.
The truck uses a smaller uniform scale with the origin by its rear wheels.

The existing `RTS.ImpactVfx.BuildFromRecipe` creates a **Vector2D** for `sprite_scale_parameter`.
Its `user` block only sets existing parameters. FountainLightweight has no user colour.
Use these two replacements from the contract on **every** pooled spawn, before activation.

```cpp
Smoke.SetVariableVec2(TEXT("User.SizeScale"), FVector2D(Size, Size));
Smoke.SetCustomPrimitiveDataVector4(0, FVector4(Tint.R - 1.f, Tint.G - 1.f, Tint.B - 1.f, Tint.A - 1.f));
```

Also keep the signed component scale `(Scale, Side * Scale, Scale)` for positions.
The sprite scale stays positive. Tint is linear, with surface opacity folded into A.
Zeroed primitive data means white at full opacity. Explicit alpha zero is -1 in slot 3.
Only reference the final `/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/TrackSmoke/MoveStart/NS_MoveStartSmoke`
from settings. No cook directory, preview map or runtime selector.

## Shape and timing

All three trials use the same mixed exhaust and dust roll. Only luminance and optical density change.
Compare with Off to discount the existing driving dust. At 0.3–0.9 s look for about 230 cm along the track,
90 cm out and 65 cm high on the Panzer. The truck uses CODE's 0.65 wheel multiplier on its own axle scale.
Its actual ratio to the Panzer also depends on the respective widths. Check the fine folds at 8 m and the whole column at 35 m.

| Layer | Cards | Birth times in ms | X band in cm | Size in cm | Outward speed in cm/s | Rise in cm/s | Drag | Spin °/s | First cell |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Bite | 4 + 2 | 0, 65 | −42 ± 37 | 94–122 | 172–237 | 57–96 | 4.1 | −132…−62 | 31 |
| Wash | 3 + 2 | 25, 115 | 45 ± 42 | 100–126 | 119–161 | 58–84 | 2.9 | 51…105 | 35 |
| Veil | 3 + 2 | 48, 93 | 6 ± 9.5 | 68–83 | 147–182 | 54–79 | 3.3 | −45…42 | 42 |

The rear kicks out hardest and slows first. The wash rotates the other way and hangs on as the vehicle leaves.
The narrower axle veil joins them on the Opel and concentrates opacity in the middle on the Panzer.
Random size, phase by layer, angle, mass, speed and lifetime break up repeats. The cards roughly double in size.
Last particle death is at 2.075 s, last emitter end at 2.195 s. Thirty pairs use at most 960 sprites across 180 active emitters.
The builder checks the rotated corners against the original bounds (−230, −110, −115) to (255, 215, 160).

## Smoke texture and lighting

The Radix dumps in `Saved/MoveStartSmoke/logs/assets3.log` identify both references.
`NS_Track_Smokes` uses `M_TrackSmoke` and `Smoke2b_2K`. `NS_ExhaustTank` uses `M_SmokePuff1a` and `T_SmokePuff1a`.
The private material follows their unlit translucent shading and uses the track dust 8×8 SubUV flipbook.
It runs before DOF with a 16 cm depth fade. One blended SubUV node reads the alpha silhouette and the red channel for folds.
The end override of 61 keeps both samples in bounds after UE 5.5's 64/63 frame scaling.
The outer 8.5% of each cell fades to zero. Erosion starts at 40% of life and opens holes in the centre first.

Particle RGB supplies neutral grey. Mix in 30% of the ground multiplier and normalize the hue to preserve Rec.709 luminance.
EyeAdaptationInverse compensates camera exposure to target the stated linear smoke luminance before tone mapping.
Unlit colour goes to Emissive with ordinary translucent blending. There is no additive pass, light or bloom boost.
The shader turns optical depth into opacity with `1 − exp(−coverage × particle alpha × ground opacity)`.
Overlaps accumulate smoothly. Raising the centre density more than the outer density keeps C's thin edges.

## Offline check

Run `python -B Source/Tools/MoveStartSmoke/move_check.py` with desktop NumPy, Pillow and the local Windows cook.
Only this standalone run needs those dependencies. It writes `Saved/MoveStartSmoke/look/preview.png` and prints both
signed Michelson contrast (change in mean Y divided by the sum of the two means) and absolute-scale linear ΔY.
B must exceed 12% contrast and a .12 change in Y on sand, hull shadow and grass at 20 m.

| Strength | Smoke Y | Median centre peak on sand | Mean opacity at half radius, median start |
| --- | --- | --- | --- |
| A | .26 | .65 | .32 |
| B | .36 | .78 | .41 |
| C | .48 | .88 | .49 |

The raster decodes the red and alpha channels of the cooked 2048² BC3 top mip, blends animation frames and sums optical depth.
It samples 64 starts per strength at .1, .3, .45, .55, .65, .75, .9, 1.2, 1.6 and 2.2 s.
The peak is the maximum over time and the inner 27% of a projected 230 × 90 cm ellipse, measured per start at 20 m.
The half-radius ring spans .445–.555 at .55 s. One common seed close to all three profiles supplies the preview and contrast readings.
The alpha label is the individual sand frame's centre peak. The table above measures the full time interval.
At 15% opacity the median B footprint at .55 s reaches 95 cm outward and spans 234 cm along the ground projection.
The preview uses the same inner aperture at .55 s, the 1280 × 720 match projection at 50° down and a Panzer scale of 1.04.
Each pair shows 20 m at 60° horizontal FOV and 35 m at 72°, enlarged equally for inspection.

Sand and shadow swatches use linearized means from the Off frame with simulated ground detail.
At 20 m B changes centre Y by +.146 on sand, +.218 in shadow, −.224 on snow and +.1204 on grass.
Grass and snow are estimates because the match changes only the smoke tint. All four use the match tint and opacity values.
Point samples, independent random draws and flat backgrounds approximate the game. The preview has no hull, depth fade, mip filtering,
fog or filmic curve. Check actual apparent brightness against sunlit sand in the match.

## First use

In `20261228_120233_31421_gpu/game.log` both missing A takes dispatched, completed and returned four components.
The previous material already exported `bUsedWithNiagaraSprites=True`. A rendered on the next take.
That points to cold rendering resources. The uncooked DebugGame log lacks shader and PSO completion events for this
material, so it cannot identify which was late. UE 5.5 can skip creation of Niagara's scene proxy while the PSO is pending
(`NiagaraComponent.cpp`, CreateSceneProxy). The project enables that delay.

The builder verifies sprite usage and the hard material reference. `MaxPoolSize=60` retains thirty pairs.
`PoolPrimeSize=2` asks Niagara to initialize one pair early in the game world. PrimePool calls InitializeSystem,
which requests component PSOs through PrecachePSOs and the live sprite renderers. Simulation warm-up stays at zero
to preserve the first beat. Precache is asynchronous. Verify the first sand take after a cold launch, including a packaged build.
Guaranteeing a first draw on a still-compiling driver would require a loading-time readiness barrier in runtime code.

## Run from the project root

For this revision retire the three old trial systems and their shared material in MoveStart before rebuilding.
Use the editor status procedure in `CLAUDE.md` before each asset batch. These commands are for an owner-run, fresh commandlet
and a disposable GPU editor. Keep the target packages closed in other editors.

```powershell
& .\Source\Tools\AgentEditor\status.ps1
$Bin = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Script = (Resolve-Path .\Source\Tools\MoveStartSmoke\build.py).Path
& "$Bin\UnrealEditor-Cmd.exe" "$PWD\RTS_Survival.uproject" -unattended -nullrhi -nosound -NoLiveCoding -run=pythonscript "-script=$Script"
```

Look for `MaxPoolSize=60 PoolPrimeSize=2` on each verification line and `MOVE_SMOKE BUILD OK`.
The impact builder saves during creation. If a check fails, inspect the named field
and discard the failed new trial systems before retrying. All requested system names must be free.
An existing material is verified and reused unchanged. Delete it too if rebuilding a changed shader after retiring its systems.
The generated recipe and T3D exports are in `Saved/MoveStartSmoke/look`. The log also includes the existing Radix
read-only dumps of `NS_Track_Smokes` and `NS_ExhaustTank` for size and lifetime comparison.

```powershell
python -B .\Source\Tools\MoveStartSmoke\look.py
```

Desktop Python with Pillow launches the GPU editor and assembles one PNG per variant under a timestamped
`Saved/MoveStartSmoke/look` directory. Set `UE_GUI` to override the editor executable.
Use `look.py --sheet <run-directory>` to reassemble saved frames. The editor uses a temporary blank map and exits without saving.
The Panzer IV G and Opel supply truck retain their Blueprint scales. Track placement uses the rear 52% of the half length,
the truck uses its RL/RR axle. Both use the running gear half width divided by 140 and clamped to .55–1.5, then × .65 for wheels.

Each column pairs two square captures, one per vehicle, at 50° down from 20 m and 29° horizontal FOV.
The last row shows each left contact at 8 m during the same sand burst. Sand and grass use the ground settings defaults.
Snow has no surface enum, so the sheet uses a cool preview multiplier (1.35, 1.48, 1.60, .90).
The daylight rig uses neutral sand, directional sun, cool fill and ambient light. The launcher meters the actual clean PNGs,
adjusts manual exposure per camera and surface towards 120/255, then holds it across the variants. The accepted range is 90–150.
`MoveStartSmoke_Control.png` pairs those same sand views with the game’s NS_ExhaustTank at 0.7 s, raised clear of the wheels.
All four sheets are attempted even after errors. Missing frames are marked. See `report.txt` for the checks and faults.
The launcher gives the disposable editor 160 seconds, leaving time to compose, and returns 1 for any failed check.

### Reading a failed look run

The first run hit the missing override ensure in `EditorViewportClient.cpp:623`. In 5.5,
`LevelEditorSubsystem.cpp:254` only removes its own realtime override. Background throttling can still turn off realtime
(`EditorEngine.cpp:1768,1920`). In LEVELTICK_TimeOnly, world time advances while tick groups are skipped
(`LevelTick.cpp:1363,1400`), including the manager registered in `NiagaraWorldManager.cpp:387`.
The original log recorded no simulation age. The editor auto probe now records how far the first trial gets without help.

* Photos wait for compilation on activation, bypass pre-cull and scalability, and force solo with component tick disabled.
  Each step calls AdvanceSimulation once at 1/60 s (`NiagaraSystemInstance.cpp:959`). Desired age alone still needs a tick.
  The editor auto reference can stall in the background without failing the manually stepped photos.
* Search `editor.log` for MOVE_SMOKE, component names and System ExecutionState. Activation implies the asset and world
  passed the readiness checks in `NiagaraComponent.cpp:1290`. The transient debug cache reads actual age and available
  particle positions. Zero positions can also mean the GPU readback was unavailable. The native dump reports stateful counts.
* A static exhaust control casts doubt on the whole capture. If exhaust works and a trial is static, check its age, positions,
  visibility and bounds before reviewing the material. The compositor checks for patches of change in the first two columns.
* A final empty PIE map checks a pair per variant on normal world ticks with CODE's ManualRelease pool mode.
  The script checks activity at 0.35 s and completion at 2.5 s before releasing. A live PIE pair warrants runtime investigation.
  The exports have three enabled fixed-duration Once emitters. A disabled Fountain counts as complete
  (`NiagaraEmitterInstance.h:67`, `NiagaraStatelessEmitterInstance.cpp:197,273,413`, `NiagaraSystemInstance.cpp:2438`).


Review the 720 px originals for sharp edges, obvious twins, ground clipping and any late pop.
Check scale beside driving dust and exhaust in play, including on slopes, at 15–40 m and with a group starting together.

After selection, change only `PICK` in `move_recipe.py` to `"A"`, `"B"` or `"C"` and repeat the status and NullRHI steps.
This creates just the unsuffixed system and leaves the trials alone. The shared material and atlas follow its references.

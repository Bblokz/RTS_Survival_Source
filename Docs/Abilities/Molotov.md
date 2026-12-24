# Molotov (Soviet grenade subtype)

The molotov is a grenade subtype: `EGrenadeAbilityType::RusMolotov` (CustomType 6) on the normal `IdThrowGrenade` /
`IdCancelThrowGrenade` card entries. It runs through `UGrenadeComponent` like every other grenade; three opt-in grenade
settings make it a molotov. Existing grenades keep their behaviour because all three default to off.

| Setting (`FGrenadeComponentSettings`) | Molotov value | What it does |
|---|---|---|
| `DamageType` | Fire | Damage type of the impact and of the burn (default Kinetic). |
| `AttachedGrenadeEffect` / `AttachedGrenadeEffectScale` | `NS_Molotov_RagFlame`, 2.5 | Niagara on the grenade mesh's `GrenadeEffect` socket while held and in flight. It always points up (absolute rotation). |
| `BurnArea` (`FGrenadeBurnAreaSettings`) | 6 s, 1 s ticks, 20 damage, radius 200 | After the impact the area keeps taking damage (rear-armor AOE, shield source Flamethrower). When the burn ends, the impact Niagara is deactivated. |

A grenade actor whose fire is still burning is not reused from the pool (`AGrenadeActor::GetIsAvailableForThrow`).

## Anti-vehicle variant

`RusVehicleMolotov` is a second grenade component added when squad data loads for `Rus_Squad_Mosin`,
`Rus_Squad_MosinPTRS`, `Rus_Squad_LargeMixBasic` and their children. It keeps a separate 60-second cooldown.
The 900 cm range determines whether the squad needs to approach. When needed it walks to a point
675 cm behind the hull at cast time. Driving beyond 900 cm during the flank or montage does not cancel
the order, and the bottle keeps tracking beyond twice that range. The soldier and throwing hand must
still be within 30 degrees of the current rear axis. The target must still be hostile.
If a turn puts the squad outside the rear arc on arrival or at release, it walks to the updated rear
position under the same order. An interrupted windup returns the bottle and clears the provisional cooldown.
Losing the target, losing hostility or repeatedly failing to reach an unchanged point ends the attempt.
The bottle tracks the original vehicle and deals 100 direct kinetic
damage plus half of a healthy engine's maximum HP. The bottle tracks the engine fire socket and guarantees
ignition on a valid hit if the tank has an engine, enables engine fires and has a fire behaviour configured.
This also works on an already damaged engine. If the module damage started a fire, the bottle skips the
second ignition. The separate SmallOptim impact effect emits for 0.8 seconds without area damage.

`RTS.EnemyAI.VehicleMolotov` tests AI aim selection for a player tank, hold-position boundaries, mobile
flanking eligibility and ownership changes. It moves the tank beyond range after commitment, reverses
its heading and verifies that the regular Molotov rejects armor. It also checks damage, cooldown and assets.

Run `Tools/GrenadeBench/run_bench.sh VehicleVerify -GrenadeBenchOnly=VehicleMolotov_Mosin,VehicleMolotov_PTRS,VehicleMolotov_Mix` for the three squad
Blueprints against a stationary player Panzer IV. The benchmark supplies the combat target and invokes
the enemy grenade decision with the live command card. It checks the flank, release angle, tank identity,
impact health loss, engine damage, active engine fire and cooldown through recovery. Compare the explosion and end captures
in `Saved/GrenadeBench/VehicleVerify` to see the short flame.

Run `Tools/GrenadeBench/run_bench.sh VehicleMoving -GrenadeBenchOnly=VehicleMolotov_Driving` to test
all three squads against a moving Panzer IV. The benchmark checks the tank is moving and in range at
the order and measures the rear angle and distance at release using the tank's transform at that moment.
A throw that leaves the hand within range does not exercise this regression and fails the moving test.

Run `Tools/GrenadeBench/run_bench.sh VehicleTurnCheck -GrenadeBenchOnly=VehicleMolotov_Turning` to turn
the player tank during the approach and again during the throw animation. This checks command ownership,
the retained target, cooldown recovery and the final rear angle.

## Where it is set up

- `Rus_Squad_Mosin` has a `MolotovGrenade` component (2 throwers, 1 each, range 900, impact 30 fire in radius 200,
  armor pen 10/5/20, cooldown 25, card slot 7). `Rus_Squad_Mosin_Soviet` inherits it. Any other squad gets molotovs the
  same way: add a Grenade component and copy these settings.
- Card text and icons: `Buttons_DataTableb`, key 6 in the `CustomTypeMapping` of `IdThrowGrenade` and
  `IdCancelThrowGrenade` (`T_AB_Molotov`, `T_AB_CancelMolotov`).
- Fire grenades deal 3x damage to soldiers (`FireGrenadeInfantryDamageMlt` in `GrenadeComponent.cpp`), on the impact
  and on every burn tick; vehicles and buildings take the authored values. Against infantry that is 90 impact and
  60 per burn tick at the centre.
- Fire on infantry first fills their fire threshold (10 % of max HP, recovers 5/s). The impact fills it, so the
  burn ticks deal real damage.

## Assets

| Asset | Notes |
|---|---|
| `Meshes/Weapons/Grenades/Molotov/SM_Molotov` + `M_Molotov`, `T_Molotov_BaseColor/Normal/ORM` | 65 cm (grenade scale, about 2.2x real), base at the origin along +Z, `GrenadeEffect` socket on the rag. |
| `SpecialEffects/Molotov/NS_MolotovImpact` | Fireball burst (`NFire_Exp_03` cores and sparks), then a burning pool with dark smoke (`NS_SmokeyFire1`). Flames end around 6 s, smoke around 8 s. |
| `SpecialEffects/Molotov/NS_Molotov_RagFlame` | Copy of the M5 torch fire; sized by the component scale through the pack's `NM_Scale` module. |
| `Sounds/Explosions/Grenades/Molotov/Cue_MolotovImpact` | Random glass break mixed with a random fireball whoosh. |

None of the materials use DitherTemporalAA. The `*_DitherAA` fire systems and `Niagara_Splash_Flame_01` were left out
because they do.

**Niagara timing:** a copied emitter only obeys its own `Loop Behavior` / `Loop Duration` when its `EmitterState`
`Life Cycle Mode` is **Self** (`NewEnumerator1`). With System it follows the system and the copied fire loops forever.
In `ENiagara_EmitterStateOptions`, Loop Behavior `NewEnumerator1` is Once.

## Rebuilding the art

- Model, UVs, baked textures, previews and the icon render, headless:
  `Blender5.0.exe -b --factory-startup --python Source/Tools/Molotov/blender_build_molotov.py -- <out dir>`
- Icons on the red grenade hex plate: `python Source/Tools/Molotov/make_icons.py <exported T_AB_*.png dir> <icon_render.png> <out dir>`

## Play test

`-MolotovValidate` (`GrenadeComponent/Tests/MolotovTestSubsystem`, not in shipping) spawns an enemy-owned
`Rus_Squad_Mosin` and a player `Squad_Ger_Mauser` on the nearest navmesh. It orders the molotov and checks five things:
the rag burns in hand and in flight, the impact lands on the target, the target keeps losing health after the impact,
and the effect is over after the burn. It also saves pictures (`-MolotovDir=<folder>`).

```
UnrealEditor-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -unattended -nosound
  -RenderOffscreen -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -benchmark -fps=30 -MolotovValidate
  -MolotovDir=<folder>
```

The map needs a navmesh: the squad walks into throw range, and a squad that cannot path never throws.
`UT_B4Howitzer` has no navmesh. The thrower squad is the enemy one because soldiers keep their own Blueprint's owner
(player 1) and the grenade takes its targets from the squad's owner.

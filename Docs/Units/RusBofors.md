# Soviet Bofors 40 mm team weapon (carried by its crew)

`Squad_Rus_Bofors` ("Rus Bofors") is a five-man Soviet crew with a Bofors 40 mm on a wheel-less pedestal mount.
The gun cannot be pushed or towed: to move it, the crew lifts it about 35 cm, carries it at a walk and sets it
down before it deploys. Any infantry squad can re-crew an abandoned Bofors, as with every team weapon.

| | |
|---|---|
| Squad | `Squad_Rus_Bofors`, flak list, costs the same as the Flak 88 squad (cost not rebalanced) |
| Weapon | `Bofors_40MM_TW` |
| Training | `MediumFlakTeamWeaponTrainingTime` |
| Abilities | the team weapon list with `IdTowActor` replaced by `IdNoAbility` (no wheels, no tow) |
| Blueprint helper | `URTSBlueprintFunctionLibrary` Bofors training option |

## Assets (`/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Bofors40MM/`)

| Asset | |
|---|---|
| `Rus_TW_Bofors` | the gun: a copy of `Ger_TW_Flak37MM` with `SK_Bofors_WeaponSystem`, fires from `BulletLaunch0`, casings from `BulletOut0`, 37 mm auto sound, loader (−120, 95), spotter (−125, −110), commander (−320, −100), turret height 110, pitch −10..35, carry speed 90, deploy 2.5 s, dig-in mesh of the Flak 37. Still has the `TowedActor` component from the copy; nothing can hook it because tow is off the card |
| `Rus_TWSquad_Bofors` | the squad (5 × `Rus_Inf_Mosin`), a copy of `Rus_TWSquad_53K_45mm`; registered in the spawner's `SetupRusSquads` |
| `AnimBp_TW_Bofors` | a copy of the turret anim BP `AnimBp_Bofors` reparented to `TeamWeaponAnimationInstance` |
| `Montage_TW_Bofors_Settle` | the deploy/pack montage (a short settle on the base pose) |
| `Montage_TW_Bofors_CarryWalk` | FullBody loop of `AN_AirSupply_CarryBucket` (hands at the sides, as if holding a handle) |
| `SM_TW_Bofors_DeployLeg` + `DeployLeg_FL/FR/RL/RR` on the gun | the folding outrigger legs (see below); the mesh is a Geometry Script beam, hinge knuckle, foot pad and jack, painted from the base ring's patch of `M_Bofors` |
| `SM_Bofors_Wreck`, `DestroyedTW_Bofors` | a static copy of the gun mesh (normal paint, not burnt) and the scavengeable wreck |

The build script is `Source/Tools/BoforsTW/build_bofors_teamweapon.py` (headless `-run=pythonscript`; steps picked
with the env var `BOFORS_STEPS` = `montages,animbp,wreck,gun,squad,spawner`).

## Carrying (C++, usable by any pushed team weapon)

`ATeamWeapon::M_CarrySettings` (`FTeamWeaponCarrySettings`, category `TeamWeapon|Carry`):

| Field | Bofors | |
|---|---|---|
| `bCarriedByCrew` | true | only works with `PushedWeaponLeads` movement |
| `LiftHeightCm` | 35 | how high the gun rides while carried |
| `LiftSpeedCmPerSec` | 60 | lift and set-down speed |
| `CarrierPosts` | (55, ±122), (−55, ±122) | gun-local posts; given to operators first, then guards |
| `CarryWalkMontage` | `Montage_TW_Bofors_CarryWalk` | looped on carriers through the march montage system |
| `CarryWalkNaturalSpeed` | 80 | ground speed at play rate 1 (measured from the clip's feet) |

How it runs:
- `SetTeamWeaponState(Moving)` asks for the lift; every other state sets it down. The controller ticks
  `TickCarryLift`, which eases `M_CarryLiftCm` and re-runs `ConformToGround` (the lift is added on top of the
  ground height and slope tilt).
- The mover multiplies its speed by `GetCarryMoveSpeedScale()` (lift / full lift), so the gun only starts moving once
  it is up and stops while it comes down.
- `FTeamWeaponPushedCrewFormation` steers carriers onto their posts like operators, makes them face the gun's heading
  when they stand still, and starts/stops the carry walk with `USquadUnitAnimInstance::StartMarchAnimation(Montage,
  NaturalSpeed)` (the march system now takes an override montage and natural speed).
- Abandon and tow hook drop the lift at once (`DropCarryLiftInstantly`).
- A carry walk never switches to the rifle jog the march uses above 1.4x its natural speed: carriers catch up with
  their posts at up to 1.6x the gun's speed, and the jog would put the rifle pose back on. The loop speeds up to 1.8x
  instead (`USquadUnitAnimInstance::UpdateMarchPlayRate`).
- The fifth soldier (no carrier post) walks behind as a guard with his rifle.

## Testing

```
UnrealEditor-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/TestCover/TestCover -game -unattended -nosound -benchmark -fps=60 -RenderOffscreen -windowed -ResX=1280 -ResY=720 -B4HowitzerValidate -B4HowitzerSquad=/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Bofors40MM/Rus_TWSquad_Bofors.Rus_TWSquad_Bofors_C -B4HowitzerSquadReload=3 -B4HowitzerCapture=<folder>
```

Passes (2026-12-07, with legs): deploy, lift + carry 15 m + set down + redeploy in 23 s, attack ground, reload 4.2 s. Run it
from Git Bash with `MSYS_NO_PATHCONV=1`, or the `/Game/...` paths are rewritten and the map does not load.
In this test the player camera is not on the gun, so `URTSOptimizer` slows the out-of-view ticking and the gun moves
in steps with the crew stopping and hurrying after it; every pushed gun does that out of view.

## Folding legs (packed / deployed)

The gun mesh has no leg bones, so four `UTeamWeaponDeployLegComponent` legs (static meshes, no collision) sit on the
base ring (radius 46, below the turning platform, which starts 10 cm up) and fold in C++:
- **Deployed:** spread in an X (hinges and yaw at ±60° forward and ±120° back), foot pads and jacks beyond the
  platform. The X stays clear of the loader and spotter spots.
- **Packed** (moving, carried, towed): swung in to lie fore and aft under the gun.
- `ATeamWeapon::PlayDeployingMontage` / `PlayPackingMontage` call `FoldDeployLegs`, so the legs swing over 80 %
  (`FoldTimeFraction`) of the deploy/pack time, or snap when the montage is applied without waiting (start packed,
  tow hook). A pack during a deploy swings back from wherever the legs are.
- The legs are attached to the gun root, not the turret bone, so they stay put while the gun traverses.

Any team weapon without leg bones can use the component: add it at the hinge (mesh origin on the hinge) and set
`PackedRelativeRotation` / `DeployedRelativeRotation`.

## Not done / estimates

- Carrier posts and the bucket-carry pose are estimates: the hands hang at the soldiers' sides next to the mount, they
  do not grip a modelled handle.
- No dedicated Bofors crew-loading animation beyond what the Flak 37 copy gives.

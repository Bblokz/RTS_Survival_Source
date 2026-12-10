# Vehicle death blast

When a vehicle is destroyed, its explosion hits the infantry around it. Soldiers within reach of the hull take a
little damage, and the damage falls off with distance. The survivors are thrown flat for a moment. Bigger vehicles
reach further and hit harder.

Status: built 2026-12-10, not committed, not yet played by the owner.

## Where it runs

`ATankMaster::UnitDies` calls `OnUnitDies_DeathBlast` before the death Blueprint, because the Blueprint may destroy
the vehicle at once. The call goes to `FVehicleDeathBlast::Explode` (`Units/Tanks/DeathBlast`).

- It runs for every tank and armoured car, and for nomadic vehicles in truck mode. Nomadic vehicles deployed as
  buildings, and scavenged wrecks (`ERTSDeathType::Scavenging`), are skipped.
- It also runs when nobody sees the death, because it is gameplay. Only the fall clips depend on the soldier being on
  screen (see below).
- Only soldiers (`ASquadUnit`) are hit. Other vehicles, wrecks and walls are left to the vehicle's own Blueprint
  explosion, so one dying tank cannot set off a chain of deaths.

## Size, reach and damage

Settings: `UVehicleDeathBlastSettings` (Project Settings > Game > Vehicle Death Blast). The C++ defaults are the
shipped values.

- **Size** is the mean of the hull footprint's length and width, from the chassis mesh bounds in the vehicle's
  yaw-only frame. 270 cm counts as small (the Kubelwagen measures 273); 480 cm or more counts as large (the Maus
  measures 480, from a 607 x 353 cm footprint).
- **Reach** is measured from the edge of the hull, not from its centre, so a long hull hits soldiers along its whole
  side. It runs from 300 cm (small) to 900 cm (large).
- **Damage at the hull edge** runs from 15 (small) to 50 (large); basic infantry has 160 health. The damage falls off
  linearly to 0 at the reach (`DamageFalloffExponent` 1). Below 0.5 damage a soldier is only knocked over.
- **Ammunition cook-offs and fuel explosions** reach 1.25x as far and hit 1.25x as hard.
- Soldiers more than 4 m above or below the vehicle (on a roof, in a cellar) are out of the blast.
- Soldiers who are hidden, garrisoned, inside cargo or riding on a vehicle are not hit.
- **Both sides are hit** (`bHitsFriendlyInfantry`), the vehicle's own infantry too. Turn the setting off to hit only
  soldiers hostile to the vehicle's owner.

The damage is sent as an `FRTSBlastDamageEvent` with the hull centre as its epicentre. Soldiers it kills ragdoll and
are thrown away from the vehicle, like splash kills.

## Knocked down

Each squad with a surviving soldier in reach gets `UBehSquadKnockedDown`, a `UBehSquadSuppressed` child that lasts
3.2 s:

- **The whole squad** stops, holds its orders and cannot fire, exactly as when suppressed. Soldiers outside the reach
  go prone (they hit the dirt). Orders given during the knockdown start when it ends.
- **The soldiers in reach** face away from the blast and play the crew escape's hard landing (`LandHard`), then the
  shock-lying loop (`ShockLying`). For the last 1.5 s they play the stand-up clip (`ShockStandUp`), sped up or slowed
  down so they are standing when the behaviour ends. The clips run on the `FullBody` slot. They are stand-ins: no
  knockdown clip exists yet.
- The phases are timed from the behaviour's start, not from montage events. Soldiers off screen, whose animation does
  not tick, still end up standing.
- **Not thrown flat:** soldiers in a trench, at an emplacement or crewing a team weapon, machines (the vehicle crush
  `NotCrushableSubtypes`, such as walkers), and soldiers snapped onto a building's cover socket. They still take the
  damage, and their squad is still held.
- **A squad that is already suppressed or in shock** (a crew that just bailed out) only takes the damage. The crew
  escape owns the `FullBody` slot while it runs.
- The crews that bail out of the wreck appear after the blast, so the blast never hits them.

## Test

`Source/Tools/VehicleDeathBlast/run_vehicle_death_blast_test.ps1` (`-VehicleDeathBlastTest`, map tests only, on
RTS_ToCopySmall). A Kubelwagen and a Maus of player 1 are destroyed next to allied Mosin squads at three distances from
each hull: close, between the two reaches, and beyond both. A further squad is walking past the Maus when it blows up.

The test checks that:

- the Maus reaches further and hits harder than the Kubelwagen;
- exactly the squads in reach are damaged (by no more than the hull-edge damage) and knocked down;
- a soldier on 1 health dies;
- every knocked-down squad is up again afterwards (not suppressed, not prone);
- the walking squad finishes its move.

Log lines: `RTS_DEATH_BLAST` (one per blast) and `RTS_DEATH_BLAST_TEST`.

## HE shells knock soldiers down too

Added 2026-12-10, not committed, not yet played by the owner.

High explosive shells (`Shell_HE` only, not HEAT, APHE or AP) of 75 mm and up throw the soldiers around their impact
flat with the same `UBehSquadKnockedDown`. `AProjectile::SpawnExplosionHandleAOE` calls `FHEShellKnockdown::KnockDown`
(`Weapons/Projectile/HEShellKnockdown`) right after its splash, so every projectile impact counts: direct fire,
mortars, artillery and barrages, ground hits and timed bursts. Bombs, ICBMs, grenades, mines and the aircraft strafe gun
do not go through `AProjectile` and do not knock down.

- **No extra damage:** the shell's own splash does the damage, as before. It lands a moment later (async); a soldier it
  kills just stops his fall.
- **Radius** grows linearly with the calibre: 200 cm at 75 mm to 900 cm at 380 mm (the Sturmtiger), and stays at 900
  above that. 88 mm gives 230 cm, 105 mm 269 cm, 150 mm 372 cm, 210 mm 510 cm. That stays a little inside the HE splash,
  which reaches 3 cm per mm of calibre (225 cm at 75 mm, 450 cm at 150 mm, artillery x1.5).
- **Only soldiers hostile to the shooter** are knocked down, matching the splash (`bHitsFriendlyInfantry` off).
- Soldiers more than 3 m above or below the impact are left alone, so a shell bursting high in the air does nothing.
- The rest works as for the death blast: hidden, garrisoned and riding soldiers are not reached; trenches, emplacements,
  team weapon crews and machines keep their pose; a squad that is already suppressed or knocked down is left as it is.
- **Recovery window:** once a squad is up again it cannot be knocked down for 2 s
  (`UBehSquadKnockedDown::GetRecoveryWindowSeconds`), so steady HE fire cannot pin it for good. It still takes the
  splash damage. The window applies to every knockdown, vehicle death blasts too
  (`FInfantryKnockdown::StartRecoveryWindow`, started when the knockdown behaviour ends).

Settings: `UHEShellKnockdownSettings` (Project Settings > Game > HE Shell Knockdown). The shared parts (who a blast can
reach, handing out the behaviour) are in `FInfantryKnockdown` (`Behaviours/Derived/Suppression`).

Test: `Source/Tools/HEShellKnockdown/run_he_shell_knockdown_test.ps1` (`-HEShellKnockdownTest`, map tests only, on
RTS_ToCopySmall). It checks the radius curve, then lands shells beside Mosin squads by calling
`FHEShellKnockdown::KnockDown` directly (not through a real projectile): 75 mm knocks down a squad at 120 cm but not one
at 300 cm, 150 mm reaches 300 cm, 380 mm reaches 800 cm, 50 mm HE and 150 mm AP knock down nobody, a shell leaves its
shooter's own and allied soldiers standing, every knocked-down squad is up again afterwards, a 75 mm shell right after the squad stood up leaves it standing,
and one after the 2 s window knocks it down again.

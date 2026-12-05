# Freeze strike in missions ("Cold Mortar")

The Soviet counterpart of the German V2 rocket. On the world map the enemy builds freeze relays toward the player;
a mission fought on frozen ground gives the Soviet AI a strike weapon in that mission. It does not kill vehicles: it
pins them.

Status: C++ written, **not compiled and not seen in game yet** (2026-12-05). The frost materials are not built yet;
until they are, the strike uses the V2 rocket's orange warning ring.

## What the player sees

1. A warning ring appears on the ground around a group of the player's units, with a siren. Default 8 s.
2. In the last 2.5 s a frost shell falls into the ring.
3. The shell lands in a snow burst with a ring of smaller bursts and a ground ring running outward.
4. Every player **vehicle** in the ring is frozen in place: it cannot move or fire, its turrets turn slowly, its
   move buttons are hidden, and "Frozen!" rises over it. The order it was carrying out is dropped. Orders that can
   still be given (an attack, for instance) are meant to wait and run when it thaws. No damage.
   10 s at the centre, 5 s at the rim.
5. Every player **soldier** in the ring takes 120 damage (basic infantry has about 200 health).
6. The ground stays iced for 45 s as a mark, then the mark is removed.

Units that drove or walked out before the shell landed are untouched. Buildings, deployed nomadic vehicles (the HQ
included), aircraft and the Soviet side's own units are never affected.

## How it works

Code: `Source/RTS_Survival/Enemy/FreezeStrike/`.

| File | Role |
| --- | --- |
| `FreezeStrikeRules.h/.cpp` | Pure rules, no world needed: strikes allowed, when one may fire, target cluster, who is affected, freeze time. |
| `FreezeStrikeSettings.h/.cpp` | `UFreezeStrikeSettings`: every number and asset. Project Settings > Game > RTS Freeze Strike. |
| `FreezeStrikeSubsystem.h/.cpp` | `UFreezeStrikeSubsystem` (world subsystem): reads the mission context, runs the schedule, fires and applies the strike. |
| `BehVehicleFrozen.h/.cpp` | `UBehVehicleFrozen`: the freeze on a vehicle. |
| `Tests/FreezeStrikeRulesTests.cpp` | Automation tests `RTS.Enemy.FreezeStrike.*`. |

**Start.** `OnWorldBeginPlay` reads `FWorldMissionContext::FreezeStrikeCount` from the game instance. Strikes are
allowed only when the mission was launched from the world map (`GetIsCampaignOperation`), the running level is the
operation's level, and the count is above 0. Otherwise the subsystem starts no timer and loads nothing.

**Schedule.** One timer polls every 2 s. Mission time does not count in the pre-game hangar. Strike `i` (from 0) is
due at `FirstStrikeDelaySeconds + i * MinSecondsBetweenStrikes + jitter`, where the jitter is 0..60 s, seeded by the
operation seed, so a campaign turn replays with the same times. A strike also waits `MinSecondsBetweenStrikes` after
the one before it actually fired.

**Target.** Every player vehicle (weight 3) and soldier (weight 1) is a candidate. For each, the weights of all
candidates within the strike radius are summed; the heaviest group wins and the strike is aimed at its weighted
centre. A group below `MinClusterWeight` (6: two vehicles, or six soldiers) is not worth a strike: the strike is
kept and the search runs again 20 s later. The aim point is fixed when the warning starts.

**Strike.** The warning, the falling shell, the impact effects and the ground mark are an `ARadixiteNuke` (the V2
rocket's actor) with every damage set to 0 and frost visuals from the settings. When the warning time is over the
subsystem walks the player's vehicles and soldiers and applies the effect to those inside the ring. The actor is
destroyed when the iced-ground time is over.

**Freeze.** `UBehVehicleFrozen` is the existing crew stun (`UBehVehicleStunned`: vehicle set to idle, weapons locked,
turrets slowed, move abilities hidden) plus a command hold on the vehicle's queue. Turrets and weapons stop as well:
that is the stun as it already exists, and it avoids a second, half-different status.

## Numbers and where to tune them

All in Project Settings > Game > **RTS Freeze Strike** (saved to `Config/DefaultGame.ini`, section
`[/Script/RTS_Survival.FreezeStrikeSettings]`). Defaults are in `FreezeStrikeSettings.h`.

| Setting | Default | Meaning |
| --- | --- | --- |
| `FirstStrikeDelaySeconds` | 300 | Mission seconds before the first strike. |
| `MinSecondsBetweenStrikes` | 240 | Minimum time between two strikes. |
| `StrikeTimeJitterSeconds` | 60 | Random extra wait per strike, 0 to this. |
| `NoTargetRetrySeconds` | 20 | Wait after finding no group worth a strike. |
| `MaxStrikesPerMission` | 6 | Cap on `FreezeStrikeCount`. |
| `WarningSeconds` | 8 | Ring appears to shell lands. |
| `StrikeRadius` | 1600 cm | Radius of the ring and of the effect. |
| `VehicleFreezeSeconds` | 10 | Freeze at the centre. |
| `EdgeFreezeFraction` | 0.5 | Share of the freeze left at the rim. |
| `InfantryDamage` | 120 | Damage per soldier in the ring. |
| `IcedGroundSeconds` | 45 | Lifetime of the ground mark. |
| `VehicleTargetWeight` / `SoldierTargetWeight` | 3 / 1 | How much a unit counts toward a target group. |
| `MinClusterWeight` | 6 | Weight a group needs to be fired at. |
| `HqSafeRadius` | 0 cm (off) | Units this close to the player's HQ are never aimed at. |
| `ShellFallSeconds` / `ShellFallStartHeight` | 2.5 / 9000 cm | The visible fall of the shell. |
| `ShellScale`, `ShellRotation`, `ShellTrailScale` | 1.5, 0, 3 | Look of the shell. |
| `WarningInnerMarkerFraction` | 0.25 | Inner marker of the ring; visual only. |
| `ImpactEffectScale`, `ImpactRingEffectCount`, `ImpactRingEffectScale` | 4, 8, 2 | Size and number of the bursts. |
| `FlashColor`, `FlashIntensity` | pale blue, 8,000,000 | Light flash of the impact. |
| `DebugStrikeDelaySeconds` | 20 | Delay of the `-FreezeStrikeDebug` strike. |

Fixed in code (`FreezeStrikeSubsystem.cpp`, namespace `FreezeStrikeConstants`): the firing player (first AI
player), the 2 s poll, and where the ring bursts land (0.45 to 0.85 of the radius). The "Frozen!" text and the
0.25 s thaw precision are in `BehVehicleFrozen.cpp`.

## Assets

| Slot | Default | State |
| --- | --- | --- |
| `ShellMesh` | `SM_BombRocket_Rus_3000` | Exists. Its orientation in flight is unchecked: set `ShellRotation` if it falls sideways. |
| `ShellTrailEffect` | `NS_Rocket_Smoke_1` | Exists. |
| `ImpactEffect` / `ImpactRingEffect` | `NS_Explosion_Snow_1` / `NS_Explosion_Snow_3` | Exist. Scales are a guess. |
| `WarningSound` | `S_SirenStart` | Exists (the V2's siren). |
| `WarningAreaMaterial` | `M_TargetArea_FreezeStrike` | **Missing**: built by the setup script. Until then `WarningAreaMaterialFallback` (the V2's orange ring). |
| `ShockwaveMaterial` | `M_FreezeStrikeShockwave` | **Missing**: built by the setup script. Until then the V2's orange ground ring. |
| `IcedGroundDecalMaterial` | `M_FreezeStrikeIcedGround` | **Missing**: built by the setup script. Until then `M_GH_FrostDecal`, which was not checked in the editor. |
| `ImpactSound` | empty | **Missing**: no frost impact sound. Silent apart from the effects. |
| `WarningVoiceLines` | empty | **Missing**: no announcer line. The ring and the siren are the whole warning. |

Build the three materials with `Source/Tools/FreezeStrike/setup_freeze_strike.py` (headless, not run yet). The
settings pick each one up as soon as its package exists; no setting has to change.

**Packaged builds.** The asset defaults are set in the C++ constructor of the settings, which the cooker most
likely does not follow. The V2 materials and the siren ship anyway (the V2 ability references them). The three
frost materials, the shell mesh, the snow bursts and `M_GH_FrostDecal` ship only if something else references them
or their folder is cooked. Before a shipping test, add `DirectoriesToAlwaysCook` lines for
`/Game/RTS_Survival/Materials/AimMaterials/TargetAreas` and
`/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Snow`, and check the shell mesh. A missing asset is safe:
that part of the strike is not shown.

## Debug: a strike without the world map

Non-shipping builds only.

- Console command `RTS.FreezeStrike.Debug`: fires one strike now at the biggest group of player units (any size),
  else at the player's HQ, else under the camera.
- Command-line switch `-FreezeStrikeDebug`: the same strike, once, `DebugStrikeDelaySeconds` (20 s) after the map
  started.
- Command-line value `-FreezeStrikeCount=3`: runs the real schedule with 3 strikes on any map, as if the world map
  had launched the mission. Lower `FirstStrikeDelaySeconds` to see it sooner.

On a map without an enemy AI controller the infantry damage is credited to the player's controller.

A mission context filled by the PIE startup settings is not a campaign operation, so PIE gets no scheduled
strikes from it. Use the console command in PIE.

Tests: `RTS.Enemy.FreezeStrike` (rules and settings defaults; no map needed).

## Not done

- Nothing was compiled or run. The code was checked by reading only.
- No map test of the full strike (freeze applied, soldiers hurt, mark removed).
- First thing to play-test: the command hold on a vehicle. It has only run on infantry squads so far. Check that
  an attack order given to a frozen tank waits and then runs, and that the tank does not drive off.
- The freeze drops the vehicle's current order (the crew stun does that). A harvester or another vehicle that works
  on its own may stand idle after the thaw; not checked.
- The frost materials are not built; the impact sound and the announcer line do not exist.
- A frozen vehicle has no frost look of its own: only the "Frozen!" text, the status icon of the crew stun and its
  buff description.
- No minimap ping and no icon in the UI for an incoming strike.
- The AI fires at the biggest group it can find anywhere on the map; fog of war does not hide the player from it.
- Soldiers riding in a vehicle or sitting in a bunker get no special handling; what the damage does to them there
  was not checked.
- A vehicle that is already frozen ignores a second freeze (it does not extend the first).
- The enemy's own units are never affected, also when the player lures the strike onto them.
- A vehicle hit by a crew stun (`UBehVehicleStunned`) while frozen carries both; whichever ends first restores the
  turret speed early. Weapons and movement stay locked until both have ended.
- The world map side (relays, how `FreezeStrikeCount` is set) is separate work under `WorldCampaign/`.

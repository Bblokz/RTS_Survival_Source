# Field kit: Schiessbecher rifle grenades (Rifle-Grenade Volley)

Built 2026-12-15. This is a **field modification kit**; `FieldKit_TurretMG42Gunner.md` explains what a kit is.

When the kit is researched:

- Every **Kar98k** of the player (`Ger_Weapon_Kar98`) shows a new weapon mesh: the rifle with a Schiessbecher cup
  launcher (Gewehrgranatgeraet) clamped over its muzzle.
- The **Jager-Trupp** (Resistance) and the **Scavengers** get a new card, **Rifle-Grenade Volley**. These are the
  squads whose riflemen carry the Kar98k.

The request named "standard resistance infantry" and "their Kar98k". In the game, the Resistance Mauser squad carries
the C96 carbine (`Ger_Weapon_Mauser`), not the Kar98k. The kit therefore follows the rifle: squads with Kar98k riflemen
get the card.

## The volley

- Choose a location. Every Kar98k rifleman of the squad fires one rifle grenade. Soldiers with other guns hold fire, for
  example the MG 34 gunner of the Jager-Trupp. `URifleGrenadeComponent::GetCanUnitThrow` decides this.
- The rifleman plays `AN_RifleGrenade_HighAngleFire`:
  1. He raises the rifle to about 55 degrees in 0.6 s.
  2. He fires at 1.0 s.
  3. He takes the recoil, holds, and lowers the rifle by 2.3 s.
- The rifle stays in his hands, and the grenade leaves from the cup mouth (socket `BulletLaunch0`).
- The grenade flies a ballistic-looking arc that keeps a constant launch pitch. The apex is `distance * tan(55) / 4`,
  and the flight time follows from gravity. The grenade points along its flight. Fired from 25 m, it climbs about 9 m,
  so it drops over walls onto the defenders behind them.
- Before each grenade leaves, its path is traced in 16 segments on the Visibility channel. If a wall is in the way, the
  arc is raised in steps of 20 % until it clears, up to the height of an 80 degree launch. Defenders right behind a tall
  wall are still hit, by a steeper and slower lob (`AGrenadeActor::RaiseArcOverObstacles`).
- **Anti-personnel** (`SM_Ger_GewehrSprengGranate`): bursts where it lands.
- **Shaped charge** (`SM_Ger_GewehrPanzerGranate`): used when the order targets an enemy vehicle. It has armour
  penetration and a small blast.

### Proposed numbers

These numbers are proposals and wait for the owner's balance pass. They are in `RifleGrenadeSettings` in
`RifleGrenadeComponent.cpp`.

| Value | Proposal |
|---|---|
| Range | 3200 |
| Cooldown | 35 s |
| Anti-personnel | 60 damage, 320 radius, armour pen 15 (as the airburst frag; infantry armour stops pen 0) |
| Shaped charge | 150 damage, 120 radius, armour pen 40 full / 70 max, fall-off 5 |
| Research | 900 Radixite + 250 vehicle parts, like the other kits |

## Where to research it

The research is on the barracks **Sniper Loft** (`Ger_Bxp_BarracksSniperLoft`, component `RifleGrenadeKitResearch`).
It is offered for all German factions and needs no tier building. The research card uses
`T_TechIcon_FieldKitRifleGrenade`. Its source is `Source/Tools/FieldKits/icons/compose_rifle_grenade_icon.py`.

## Code

| What | Where |
|---|---|
| Technology | `Tech_FieldKit_RifleGrenadeVolley` ("Schiessbecher Rifle Grenades"), appended after the Zeiss kit |
| Effect | `UTE_RifleGrenadeKit`, BP `TEBP_Ger_FieldKitRifleGrenade`, entry in the controller tech map |
| Volley | `URifleGrenadeComponent` (a `UGrenadeComponent`), grenade type `RifleGrenadeVolley` (card key 15) |

`UGrenadeComponent` gained virtual hooks so that a grenade ability can fire from a weapon:

- `GetCanUnitThrow`, `PlayThrowAnimation`, `GetHidesWeaponWhileThrowing`;
- `GetReleaseDelaySeconds`, `GetPostReleaseHoldSeconds`;
- `GetGrenadeAttachParent`, `GetLaunchesFromAttachedPoint`, `GetLaunchSettings`, `OnGrenadeLaunched`.

It also gained two settings: `LaunchPitchDegrees` (constant-pitch arc) and `bOrientAlongFlight`.
`USquadUnitAnimInstance::PlayFullBodyAbilityAnimation` plays the clip as a dynamic montage in the slot named by
`CoverAnimations.ApproachMoveSlotName`.

`URifleGrenadeComponent::AddToEligibleSquad` gives the new component its squad before `RegisterComponent`, as the
vehicle molotov does. Registering on a squad that already plays begins play at once, and `BeginPlay` needs the squad
to cache the owning player. Without it the grenades belonged to player -1 and hurt no one.

Shared change: any lobbed grenade (`LaunchPitchDegrees` > 0) now traces its arc before launch, and
`AGrenadeActor::RaiseArcOverObstacles` raises it over walls. Pawns on the path are skipped (up to 8). A raised lob
leaves steeper than the 55 degrees the rifle shows.

## Assets and tools

All tools are in `Source/Tools/RifleGrenade`.

- `build_rifle_grenade_meshes.py` (Blender) builds the cup on `SM_Ger_InfWeapon_Kar` and the two grenades. All of them
  use the rifle atlas material.
- `setup_rifle_grenade_kit.py` sets up the Unreal side:
  - meshes, with sockets copied and `BulletLaunch0` moved to the cup mouth;
  - the weapon kit slot;
  - the firing clip, blended from `AO_Rifle_Centre` toward `AO_Rifle_Up`;
  - the effect BP, the icon, the button cards, the research, and the tech map.

  Run it with `run_rifle_grenade_editor.sh setup_rifle_grenade_kit.py shared`.
- Other Kar98k carriers (the Scavenger medic, the Burrower Kumpel rifleman and `Ger_Inf_Sniper`) also show the cup
  once the kit is researched. The Kar98 Sniper is its own class and is not affected.
  They do not get the card.

## Test and video

`-FieldKitRifleGrenadeValidate` (`UFieldKitRifleGrenadeTestSubsystem`) runs on RTS_ToCopySmall.

The scene has two Jager-Trupps 22 m before two Soviet wall pieces (7.4 m tall), and two Mosin squads 7 m behind the
wall. The test checks:

- the research, the card, the cup mesh on riflemen only, and that the MG 34 gunner holds fire;
- that the wall blocks the direct line of fire;
- for each of three volleys: the grenades fired, that every rifleman plays `AN_RifleGrenade_HighAngleFire`, the rifle
  pitch (about 61 degrees at the muzzle socket), the arc height, that grenades aimed behind the wall cross over it, and
  that the Mosins take damage.

The test switches off `URTSOptimizer` on all its soldiers. The optimiser judges by the player camera, which sees none
of them, and stops their animation, so the rifles would stay level. Gameplay is not affected: the release runs on a
timer.

The test also makes the Mosins hold fire. A player's own buildings do not block that player's shots, so in a rendered
run the Mosins shoot the Jager-Trupps through their own wall (69 hits, two riflemen dead before the second volley).
This is existing game behaviour and works against the kit's idea. It is noted here for a design decision.

It logs `RTS_RIFLEGRENADE ARC` (arc height, flight time, what raised the arc), `EXPLODED`, `POSE` and `JAGER_HIT` lines.
Last results: check mode 73/73 PASS, video mode 74/74 PASS.

To also film 20 s, add `-FieldKitRifleGrenadeVideo=<dir>`. It saves 600 frames at `-fps=30`; ffmpeg turns them into
an MP4. Between volleys the test skips the cooldown, so the film can show three volleys. Run both modes with
`run_rifle_grenade_test.sh [check|video]`.

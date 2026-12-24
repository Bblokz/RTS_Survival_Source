# Aircraft strafe gun

Every multi-socket aircraft MG is a `UWeaponStateAircraftStrafeGun`
(`Weapons/AircraftWeapon/AircraftStrafeGun/`). That covers every `SetupMultiTraceWeapon` in the aircraft Blueprints:
Ju 87, Bf 109/110, Me 410, Fw 189, Ho 229, Ju 390, Il-2, Pe-2 and Pe-8. `UAircraftWeapon::SetupMultiTraceWeapon`
creates it, so no Blueprint changed. `-AircraftStrafeLegacyGuns` brings back the old `UWeaponStateMultiTrace` and the
timer-driven strafe aim point, for comparisons.

## What was wrong (QA 2026-11-17)

1. **Strafes from far away never fired.** When the aircraft spawned out of direct dive range, its first attack path
   was only an approach leg with no dive point. When that leg completed, the strafe code treated the run as done,
   switched to hunting and never dived. The Bf 110 strafe (`GA_2xBf110Strafing`) did this every time on `UT_Nomadics`.
   It now re-plans the run until it has dived (`FAircraftStrafeState::bM_HasDivedThisRun`); `TotalStrafeTime` still
   ends it. This changes every strafe ability, with old and new guns alike.
2. **Fire ignored the nose.** `UAircraftWeapon::GetFireDirection` aims from the first muzzle at the target with no
   limit. During a strafe the target slid from the clicked point to the run end on a fixed 2 s timer
   (`StrafePointTotalLerpTime`), unrelated to where the aircraft was.
3. **Rounds ended in the air.** The multi-trace weapon traces only `WeaponData.Range` (MG 15: 3520 cm). Dives start up
   to 70 m out, so many rounds ended in mid-air and drew `NS_SmallArms_AirImpact` puffs in the sky.
4. **The spread was a cone at the end of the range** (`TraceBulletAircraftAccuracy` 1200 cm x 0.7 for the MG 15), not
   a pattern on the ground.
5. **Impacts came before their tracers.** The impact is drawn when the trace resolves; the pooled tracer flies at 75 m/s.
6. **The Ho 229 has no MGs in play:** its `Setup4xMG` graph is never called; it only fires the MK 108s.

## What the strafe gun does, per volley (all guns firing once)

- **Nose cone:** the gun line is the aim direction clamped to 10 degrees yaw, 35 degrees below the nose and 4 degrees
  above it.
- **Walking aim point:** during a strafe run, `AAircraftMaster::Strafe_TickTargetFromFlightProgress` aims where a gun
  line meets the run line, and only lets that point move forward. The line looks 20 degrees down, or as far down as the
  nose when the dive is steeper.
- **Steep, long dives:** `AAircraftMaster::Strafe_ApplyDiveProfile` sets each strafe run's attack dive, on top of the
  template's settings:
  - The dive bottoms out 6.5 m above the run's ground.
  - It starts at most 36 m out.
  - Dive strength is at least 6, so the lowest point lies at 6/7 of the way to the run's end.
  - The pull-out is at least 25 m longer.

  A Bf 110 now dives at about -17 degrees and bottoms out around 3 m above the target, where it used to stay level at
  22 m. Legacy guns keep the template dive.
- **Beaten zone:** each gun's round gets a landing point on the aim plane. Across the flight the spread is
  340 cm x inaccuracy x (distance / 30 m), 1 sigma, at least 160 cm. Along the flight it is that times
  1/sin(dive angle), capped at 3x. Wing guns keep their spacing.
- **Ground:** one async probe per volley under the aim point (static world only) gives the ground plane, its normal
  and its surface. Every impact of the volley is placed on that plane.
- **Units:** one overlap per volley around the zone finds enemy units (victim object type of the owning player).
  A round whose landing point is inside a unit's footprint (its local bounds, X/Y) traces once to that unit, for the
  armour check; that hit goes through the regular trace damage path. Other rounds do no traces. If something else is
  in front of the unit (a wall, the ground), the round stays a ground impact.
- **Extra spurts:** every round that lands adds 3 purely visual spurts around itself (45 % of the zone's spread).
- **Timing:** the tracer starts at once from the projectile pool. The impact (and damage) waits until it gets there.
  One non-looping timer per gun checks arrivals at 60 Hz.
- **No sky puffs:** a round that never reaches the ground draws nothing.
- **Sound:** a fire loop on the aircraft and an impact churn loop at the zone; see [Strafe sound](#strafe-sound).
- **Air-to-air** targets (an `AAircraftMaster`) keep the regular converging multi-trace fire.

Damage per round, rate of fire, ammo and armour penetration are the weapon's own. Hit chance now comes from the
footprint under the beaten zone instead of the end-of-range cone, so damage dealt changes; the strafe test logs it in
both modes.

## Area damage (2026-11-22)

Direct hits alone left infantry standing in the middle of a churned band: a soldier's footprint is about 1 m², so a
round had a 1-2 % chance to land on him. The band itself now does the damage.

- **Near misses (machine guns, no explosive filler):** every impact drawn on the ground, the round and each of its 3
  extra spurts, hits the **nearest** enemy soldier (`ASquadUnit`) within 90 cm x (calibre / 7.92)^0.6 for one round's
  damage (MG 15: 12, with the weapon's flux). Nearest only, so one spurt never hurts a packed squad at once.
  - The soldiers come from the volley's existing unit search (no new queries); positions are read when the tracer arrives.
  - Skipped: dead soldiers, soldiers seated in cargo (attached to a building or vehicle, which takes the hits),
    soldiers with collision off (not deployed yet), and soldiers more than 3 m above or below the impact. Not hidden
    ones: fog of war hides enemy soldiers that the strafe can still hit.
  - Every multi-socket aircraft MG is a strafe gun, so this holds for any MG ground attack, also enemy aircraft on
    the player's infantry. Cover and trenches give no reduction yet.
  - A round that hit a unit directly does no near-miss damage (it draws no spurts either).
  - Without the strafe impact system the spurts are not drawn, so only the round itself counts.
  - Vehicles never take near-miss damage: the armour check stays on direct hits.
- **Cannon splash (explosive filler, so the MK 108):** every round that lands deals rear-armour area damage
  (`FRTS_AOE::DealDamageVsRearArmorInRadiusAsync`, hostiles of the owner, destructibles too) around its impact:
  radius 90 cm x (calibre / 7.92)^0.6 (2 m for 30 mm), half the round's damage at the centre (MK 108: 40), falloff
  from the shrapnel particles, measured to each victim's nearest collision (`EAoeFalloffDistance::ClosestCollision`:
  to the actor origin, about 1 m above the ground for a soldier, a shell at his feet did a quarter of its damage),
  full damage up to the shrapnel pen (15 mm) and none from 1.5x it. A directly hit unit
  is left out, as it took the round. The cannon's spurts stay visual: no near misses. The weapon data's own
  `ShrapnelRange` (60 cm) and `ShrapnelDamage` (12.5) were too small to read as a 30 mm mine shell, so they are not used.
- Tuning: `AircraftStrafeGunSettings` in `WeaponStateAircraftStrafeGun.h` (`NearMiss*`, `CannonSplash*`).

Results 2026-11-22, `-AircraftStrafeTargets=Infantry` (two Mosin squads, 12 soldiers of 160 HP = 1,920 HP), one
30 s strafe window each:

| | Rounds landed | Area hits | Damage | Soldiers killed |
| --- | --- | --- | --- | --- |
| 2x Bf 110 (MG 15) | 411 (3,428 impacts drawn) | 88 near misses | 1,050 | 2 |
| 2x Ho 229 (MK 108) | 50 | 48 splashes | 1,024 | 3 |

Before, two Bf 110s did 0-49 damage to two BTRs in the same window, and an infantry estimate was a few hits per
soldier per pass. The Ho 229's first run measured to the actor origin: 53 damage from 42 splashes.
- Legacy guns and air-to-air fire are unchanged.

## Infantry damage raised (2026-12-03)

Strafes wounded whole squads but killed almost no one, and in the commander preview nobody died. At the user's
request:

- **Machine guns:** a near miss deals 2.4x one round's damage (`NearMissDamageMlt`; MG 15: 28.8 instead of 12).
- **Cannons:** besides the splash, soldiers inside it take 60 % of the round's damage at the centre, falling off
  linearly to none at the edge (`CannonInfantryDamageShareOfRound`; MK 108: 48 more at the centre). Vehicles take
  the same damage as before.

These started at 2x and 50 %; the user asked for another +20 % the same day.

Test map, `-AircraftStrafeTargets=Infantry` (two Mosin squads, 12 soldiers, one run each unless a range is given):

| | Before | 2x / 50 % | 2.4x / 60 % |
| --- | --- | --- | --- |
| 2x Bf 110 | about 1,000-1,250 damage, 2-5 killed | 1,670 damage, 8 killed | 1,567 damage, 6 killed (160 rounds, 33 near misses) |
| 2x Ho 229 | about 900 damage, 1-4 killed | 733-1,337 damage, 1-6 killed | 1,582 damage, 8 killed (30 rounds) |

Commander preview (`-AbilityPreviewTest`, 25 s strafe; damage of the targets' total health):

| | 2x / 50 % | 2.4x / 60 % |
| --- | --- | --- |
| Bf 110 | 443 of 6,080, 0 killed | 1,356 of 6,080, 19 soldiers hit, 1 killed |
| Bf 109 | 343 of 8,640, 0 killed | 236 of 8,640, 7 hit, 0 killed |
| Ho 229 | 512 of 4,705, 0 killed | 289 of 4,705, 7 hit, 0 killed |
| Ju 87 G | 763 of 4,705 (one vehicle) | 531 of 4,705 (one vehicle), 0 soldiers killed |

Both the test map and the preview vary a lot between runs, because where the rounds land decides the damage. In
the preview the strafe stops after 25 s (two passes per aircraft) and only a few rounds land within a near miss
of a soldier, so few soldiers die there at any of these values.

## Suppression (2026-12-03)

Every round that lands, from a machine gun or a cannon, also suppresses the squad of each enemy soldier within
300 cm x (calibre / 7.92)^0.6 of its impact or spurts (`ApplySuppression`, `SuppressionRadiusAtReferenceCalibreCm`).
The squad lies prone for 3 s and cannot move or fire; more impacts refresh the 3 s. Damage is unchanged. See
[SquadSuppression.md](../Squads/SquadSuppression.md) for the behaviour and its test.

## Strafe impact VFX

`UAircraftStrafeImpactBatcher` lives on `ASmallArmsProjectileManager`. It uses the same pattern as the trace impact
batcher: impacts of a frame go into two float4 user arrays (`StrafePositionAndCalibre`, `StrafeNormalAndSurface`),
plus a group offset and count, and are drawn by one system.

`NS_AircraftStrafeImpacts` (`/Game/RTS_Survival/ImpactSfxVfx/StrafeImpacts`, always cooked) is built headless by
`Source/Tools/AircraftStrafeQA/build_strafe_impact_vfx.sh` (C++ `RTS.StrafeImpactVfx.BuildNiagaraSystem` /
`PatchNiagaraSystem`, HLSL in `StrafeImpactHlsl/`). It uses the muzzle VFX materials.

| Emitter | Per impact | Look |
| --- | --- | --- |
| `Ground_Spurt` | 3 | Upright dirt column (custom-aligned sprites), thrown up 1-3 m, 0.9-1.7 s |
| `Ground_Debris` | 4 | Dark clods, ballistic, land around the hole |
| `Ground_Dust` | 1 | Haze growing to 2.3 m, drifts, 2-3.4 s |
| `Ground_Flash` | 1 | Bright additive kick at the spurt's base, 1-2 frames, on about half the impacts |
| `Unit_Spark` | 3 | Additive sparks, 1-2 frames, on unit hits |

**Bullet pocks** are deferred decals, not particles. `UAircraftStrafeImpactBatcher::AddBulletPock` keeps its own ring of
240 decals and recycles the oldest first, so a strafe never evicts the shell craters of `ULandscapeImpactDecalSubsystem`.
The pocks use the crater material's smallest band at 60 cm x (calibre / 7.92)^0.6. 60 % of the rounds that land leave
one; the extra spurts leave none. A pock holds for 14 s, then fades out over 8 s. The fade is the decal colour's
alpha, stepped by a 0.25 s timer. Two engine behaviours rule out the built-in fade:
- `UDecalComponent::SetFadeOut` sets a lifespan that destroys the pooled component.
- The crater material has no `DecalLifetimeOpacity` node, so an engine fade would do nothing.

The player's Shell Craters setting (`rts.ImpactDecals`) Off turns the pocks off.

Gotchas:
- **Sprite renderers must set their facing and alignment explicitly.** The UE 5.5 default is `Automatic`, which uses
  every declared `SpriteFacing` / `SpriteAlignment` attribute. With both declared as up, every quad collapsed to nothing.
- **Never remove an emitter handle by hand.** The system graph keeps stale emitter nodes and the system runs without
  emitters. Use `build_strafe_impact_vfx.sh rebuild` instead: it deletes the system and builds it fresh from the layer
  table.
- Impacts snap to `ALandscapeProxy::GetHeightAtLocation`. The ground probe hits the landscape's simple collision,
  which can sit up to a metre off the drawn surface.

Size and lifetime scale with calibre, (calibre / 7.92)^0.6. Dirt colour follows the ground surface: dirt, sand or stone.
Without the system (asset missing), ground rounds fall back to the regular trace impact.

## Strafe sound

The aircraft MGs fire RandomBurst volleys: every gun fires once per volley, many volleys a second, and every round draws
4 spurts. Before 2026-11-18 a volley played the Blueprint's single Puma MG shot and each gun played one sand thud per
0.12 s. That gave a few thin shots and a few thuds under a dense band of spurts.

`UAircraftGunAudioPlayer` (`Audio/AircraftGuns/`) now holds two looping voices per gun, each baked at the real rate of
fire:

- **Fire loop:** attached to the aircraft. It starts on the first volley and stays on while volleys keep coming. The
  player measures the volley interval while firing. When no volley comes for 2.5 intervals (clamped to 0.14 - 0.45 s),
  the loop fades out in 0.06 s and a fire tail plays: the last round and its echo. Each burst starts the loop at a random
  point and a random pitch (0.96 - 1.04).
- **Impact loop:** starts at the first round that lands. It follows the zone, and every arriving round pulls it 30 % of
  the way to that round. It ends when no round has arrived for the fire loop's gap plus one volley interval, with an
  impact tail: the last hits thinning out, then dirt pattering down. Stone ground switches to the hard loop, with more ricochets and less thud.
- **Unit hits:** a clang cluster (3 - 6 clangs and a ricochet), at most one per 0.12 s per gun. It plays on top of the
  regular per-round metal impact of the trace path.
- **Guns:** a weapon with 3 or more fire sockets (Bf 110) uses the "many guns" loops, at twice the density.

The player replaces the per-volley launch sound and the throttled impact sound. The muzzle flashes stay. Air-to-air fire
keeps the fire loop. `-AircraftStrafeLegacyGuns` keeps every old sound.

**20 mm cannons:** these are `SetupMultiProjectileWeapon` weapons in the 15 - 25 mm range: the MG 151/20 of the Me 410
and the Fw 189. They get the cannon fire loop (2 guns at 720 rpm). `Cue_Aircraft20mm_Impact` replaces their sand and
stone impact sound, so every projectile that lands plays a Minengeschoss crack-pop with dirt and a thud. The MK 108
(30 mm, Ho 229) is a strafe gun (below); the BK 5 and the bombs keep their Blueprint sounds.

**30 mm strafe cannon** (since 2026-12-23 a tank killer with its own fire mode, aim and round visual: `Horten229.md`)**:** the Ho 229's Blueprint sets up its MK 108s with `SetupMultiProjectileWeapon`.
`UAircraftWeapon::SetupMultiProjectileWeapon` turns every weapon that `UWeaponStateAircraftStrafeGun::GetIsStrafeCannon`
lists into a strafe gun instead, with the same sockets, VFX, burst settings and weapon data. So the cannon gets the
beaten zone, the impacts timed to its tracers, the dirt spurts and the pocks (both scale with calibre), and the steep
strafe dives. Since 2026-11-22 every round that lands also splashes (see [Area damage](#area-damage-2026-11-22)); the
projectile MK 108 did none (projectile shell splash starts at 45 mm).
`-AircraftStrafeLegacyGuns` brings the projectiles back. Strafe guns of 28 mm and up use the HeavyCannon sound set:
version A "Hammer" from `build_30mm_versions.py`, 600 rpm a cannon, with an impact churn of heavy HE bursts at about
13 a second. It plays 3.5 dB above the MG set.

**23 mm VYa-23 (Il-2, 2026-12-01):** `EWeaponName::VYa_23MM_Il2`, the second strafe cannon in `GetIsStrafeCannon`. The
Il-2 Blueprint sets it up with `SetupMultiTraceWeapon` (W1/W2, random bursts of 4-8, 0.1 s apart);
`UAircraftWeapon::SetupMultiTraceWeapon` gives any strafe cannon the owner fire direction and the cannon tracer, whichever
setup call the Blueprint uses. Sound: the `StrafeCannon` set (below). Data
(`InitAllGameLightWeapons`, after the MK 108): 23 mm, 10 g TNT, 46 damage, **130 mm pen (115 at max range)**, AP only,
0.4 s cooldown, 75 rounds, 6 s reload, accuracy 55, `AircraftSmallArmsRange`. The pen is far above the real gun (about
25 mm) by design: a Sturmovik pass must hurt heavy tanks through their side armour. Strafe dives hit side plates 30-39
deg down: a Tiger's 82 mm side reads 98-139 mm effective and the angle cuts pen by 13-26 %. Measured 2026-12-01
(`RTS_STRAFE_UNIT_HIT` lines): at 100 pen all 9 Tiger side hits bounced; at 130 a side hit at about 106 effective went
through (110 pen at angle) while 113 and 139 bounced. Of the earlier 9 hits about 7 would pass at 130. Direct hits go through the regular
trace path (plate, angle, side x1.5 kinetic damage); each landed round also splashes like the MK 108. Test against a heavy
tank: `-AircraftStrafeValidate -AircraftStrafeAbility=GA_2xIl2Strafing -AircraftStrafeClassMarker=Sturmovic
-AircraftStrafeTargetOwner=1 -AircraftStrafeTargetClass=TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerH1`
(`-AircraftStrafeTargetClass=` takes a path under `Blueprints/GroundVehicles/`).

**Il-2 attack run (2026-12-23).** The VYa-23 is a tank killer cannon now, like the MK 108 but weaker
(`FTankKillerCannon`, `GetVya23()` in `WeaponStateAircraftStrafeGun.cpp`). This replaces the numbers above: 150 rounds,
accuracy 78, and 1.3 times the damage from a round that gets through a vehicle's armour.

- **Whole dive:** both cannons fire a volley every 0.12 s and the MG 15 pair every 0.15 s for as long as the dive lasts,
  instead of one random burst (`FireAllGunsWithTankKiller`). The MGs keep their wide spread.
- **One vehicle each:** the cannons are held on a vehicle near the marked point, the second aircraft takes another one
  when there is one (`AAircraftMaster_CannonRun.cpp`, see `Horten229.md`).
- **Turns back at once** (`bReturnsAtOnce`): after the pull-out the aircraft picks the next enemy its player can see
  around the strafe line and dives again, about 10 s after the first dive ended. Vehicles no other aircraft has come
  first, then the other vehicles, then soldiers. With nothing in sight it hunts on its own as before.
- **Same dive on an attack order:** `CannonRun_GetPlannedAttackSettings` makes the Il-2 pull out halfway, as its strafe
  ability does. With the aircraft's own dive settings an order fired 74 rounds a pair instead of 44, the last of them point
  blank, and destroyed a Tiger in one pass.
- **Look:** the stream style `AircraftCannon23`, see `HQBulletStream.md`.
- **Rockets instead of bombs:** six RS-132s under the outer wings (sockets `R_1` to `R_6` on `SM_Sturmovic_Frame`).
  `FBombFXSettings::bM_IsRocket` turns a bomb bay into a rocket rack: `UBombComponent` fires `RocketsPerDive` (2) of them
  during the dive, once the target is within `MaxRocketAngleFromNoseDeg` of the nose, and nothing at the pull-out. A
  rocket flies straight, its scatter comes from the accuracy. Data `RS132_132MM_Il2`: 130 damage, 88 mm pen (through a Panzer IV's
  front, not a Tiger's side; a quarter of the damage when it bounces), 3.5 m splash, 24 s reload. The rack also works for a strafe ability with
  `bDropBombsAtPullOut` off, and does not fire at aircraft.
- **Trails:** the flame of the `NS_Rocket_Engine_*` effects points down; `M_RocketTrailRotation` turns it to the tail.
- **Assets:** `Source/Tools/Il2Rockets/ue_setup_il2_rockets.py` (headless DebugGame, under the data asset lock).

Test: `-Il2AttackRunValidate` flies a pair against a Panzer IV and a Tiger from five sides, and with plain attack orders.
A pair destroys a Panzer IV in one pass and takes about a third of a Tiger's health. `-Il2AttackRunOnly=N` flies one
trial, `-Il2AttackRunCapture=<folder>` saves pictures (rendered runs only), `-Il2CannonDamageMlt=` and
`-AircraftRocketDamage=` try other strengths. The AI players see through the fog of war, which runs on the graphics card:
in a `-nullrhi` run nothing is visible to them, so an aircraft only turns back when the test marks its target, as this
one does. The strafe QA (`-AircraftStrafeValidate`) does not: run it with graphics for the Il-2.

**23 mm volley set (`StrafeCannon`, 2026-12-01).** On the 30 mm loop (20 reports a second) the VYa-23 read as one more
machine gun next to the Il-2's MG 15 pair. Strafe cannons below `HeavyCannonFromCalibreMm` now use their own set
(`UAircraftGunAudioDataAsset::GetStrafeGunKind`; empty set = back to HeavyCannon), which plays **volley one-shots**
(`FireVolleyOneShots`: both guns ~40 ms apart, a deep report with a sub boom, 37 mm body and crack, plus slap-back, 1.3 s)
instead of a fire loop. The Blueprint fires random bursts (4-8 volleys 0.1 s apart), so `VolleyOneShotMinIntervalSeconds`
= 0.36 keeps a "BOM-BOM" every ~0.4 s, the cadence the owner picked by ear (candidate A, then "more bass"). Impacts: a
23 mm HE churn loop at about 5 a second + tails, the 30 mm set's metal clusters. `SC_AircraftGun_Fire` went from 10 to 16
voices. Build: `Source/Tools/AircraftStrafeAudio/build_23mm_volley.py` (candidates: `build_23mm_versions.py`), import:
`import_23mm_volley.py` (fills only `StrafeCannon`; `import_aircraft_gun_sounds.py` keeps it on a full re-run).

Which aircraft get what. All strafe MGs use the MG 15 weapon data, so the number of fire sockets picks the loop. The
gun sounds are made when the weapon is set up, and the strafe QA spawns every aircraft Blueprint and lists them
(`AIRCRAFT_GUN_AUDIO` lines, 2026-11-18):

| Aircraft | Gun | Sound set |
| --- | --- | --- |
| Bf 110, Bf 109 | MG 15, 4 sockets | MG, 4-gun loops |
| Ju 87, Ju 87 (airborne), Ju 87 G | MG 15, 2 sockets | MG, 2-gun loops |
| Me 410 (all three), Fw 189 | MG 151/20 | Cannon + 20 mm impacts; their BK 5 keeps its own |
| Ho 229 | MK 108 (30 mm), fired as a strafe gun | 30 mm set ("Hammer") |
| Il-2 (Sturmovik) | VYa-23 (23 mm) on W1/W2 + MG 15 on W3/W4 | Cannon: 23 mm volley set (`StrafeCannon`, 2026-12-01; was the 30 mm set); MGs: 2-gun loops. 2026-12-01: `Setup4xMG` now sets up two weapons, the VYa-23 strafe cannon on the inner sockets (2.5 m out) and the MG 15 pair on the outer ones (3 m out) |
| Pe-2 (both) | MG 15, 4 sockets | MG, 4-gun loops. Wired 2026-11-22: each Blueprint's `Setup4xMG` macro was never called; it now runs at the end of `BP_BeginplayInitAircraft` and fires from W1-W4 on the frame mesh (Pe-2 nose) instead of the shared Stuka rig |
| Pe-8 (all), Ju 390 (all) | MG 15 (unused) | Their `Setup4xMG` macro is still never called: bombers and transports stay gunless on purpose |

## Enemy Soviet strafes (2026-11-24)

The strategic AI (light/medium air strike bucket), the survival air raids and the attack-aircraft warnings listed
`GA_2xPE2Strafing` and `GA_4xPE2Strafing`, but `DA_GlobalAbilitySystem` had no template for them, so they never ran.
`Source/Tools/SovietStrafing/author_soviet_strafing.py` (headless DebugGame, under the data asset lock) now authors:

| Ability | Aircraft | Cooldown |
| --- | --- | --- |
| `GA_2xPE2Strafing` | 2x `Rus_PE2_Aircraft_Recon` | 210 s |
| `GA_4xPE2Strafing` | 4x `Rus_PE2_Aircraft_Recon` | 300 s |
| `GA_2xIl2Strafing` (new enum value, same hooks as the Pe-2 strafes) | 2x `Rus_Aircraft_Sturmovic` | 240 s |

(Since 2026-12-23 the Il-2 carries rockets, which it does fire in these strafes.)

Each is a copy of the 2x Bf 110 strafe (length, time, dive settings) with no resource costs (enemy abilities, as the
Pe-8 carpet bombing), the Soviet beacon marker and, for now, the Pe-2 recon icon.

**Guns only:** both airframes carry bombs (Pe-2 250 kg, Il-2 500 kg), and a strafe drops them at every pull-out. The new
`FAircraftStrafingGlobalAbilitySettings::bDropBombsAtPullOut` (default on, so the Ju 87 strafes keep bombing) is off
for these three: `AAircraftMaster` skips the pull-out bomb release for that aircraft's whole life.

**Ownership:** strafe abilities spawn aircraft with the Blueprint's owner (`GlobalAbilityHelpers::SpawnAircraftAtLocation`
sets none), so Soviet aircraft are enemy-owned. To test them, put the targets on player 1:
`-AircraftStrafeAbility=GA_2xIl2Strafing -AircraftStrafeClassMarker=Sturmovic -AircraftStrafeTargets=Infantry
-AircraftStrafeTargetOwner=1`. Results 2026-11-24 (no bombs dropped):
- 2x Pe-2: 284 rounds, 6 near misses, 73 damage.
- 2x Il-2: 204 rounds, 14 near misses, 168 damage.

After the first pass the aircraft hunt on their own: only 42 of the Il-2's rounds landed within 25 m of the squads,
and most of the rest hit the map's other player units.

| Asset (`/Game/RTS_Survival/Sounds/WeaponSounds/AircraftGuns`) | What |
| --- | --- |
| `DA_AircraftGunAudio` | `UAircraftGunAudioDataAsset`: MG set, cannon set, cannon calibre range, attenuation and concurrency. Set in RTS Audio Settings (`AircraftGunAudioData`) |
| `S_AircraftMG_FireLoop_Pair` / `_Quad` | 2 / 4 guns at 1050 rpm, 2.4 s seamless loops |
| `S_AircraftMG_ImpactLoop_Soft/Hard_Pair/Quad` | 26 / 46 hits a second plus ricochets, thuds and a sand churn bed, 3 s loops |
| `S_AircraftMG_FireTail_1-3`, `S_AircraftMG_ImpactTail_1-3`, `S_AircraftMG_MetalCluster_1-6` | burst ends, unit hits |
| `S_Aircraft20mm_FireLoop_Pair`, `S_Aircraft20mm_FireTail_1-3`, `Cue_Aircraft20mm_Impact` (8 waves) | 20 mm |
| `S_Aircraft30mm_FireLoop`, `_FireTail_1-3`, `_ImpactLoop`, `_ImpactTail_1-3` | 30 mm strafe cannon (unit hits use the MG clang clusters) |
| `Att_AircraftGun_Fire` / `_Impact` | spatialized, linear: full volume to 30 m / 25 m, silent at 150 m / 105 m |
| `SC_AircraftGun_Fire` / `_Impact` | 10 voices each, stop quietest |

Rebuild:

1. `python Source/Tools/AircraftStrafeAudio/build_aircraft_gun_sounds.py [preview]` renders every wave offline from the
   project's raw sound library (`D:/UE_Assets/Sounds`, through `_SfxBuilders/sfxlib.py`). The loops are built on a
   circular buffer, so they are seamless without a crossfade. With `preview`, it also writes
   `Saved/AircraftGunAudio/preview_*.wav`: a strafe pass run through the player's rules, next to the old sound.
2. `bash Source/Tools/AircraftStrafeAudio/run_import.sh` imports the waves in a DebugGame commandlet and makes the cue,
   the attenuations, the concurrencies and the data asset. A re-run skips unchanged waves but resets the data asset's
   values.

The strafe QA run checks the audio by counts, because a `-nosound` run cannot listen. The burst logic runs without an
audio device. The `STRAFE_AUDIO` line and its checks:
- one fire loop per burst, not per volley;
- every burst ends with a tail;
- the impact loop gets every round;
- a spawned Me 410's MG 151/20 has the cannon set and the 20 mm ground impact.

## Hunting dives after the first run (2026-11-25)

No strafe template sets `bRepeatRunsOverTarget`. After its first run the aircraft hunts nearby units until
`TotalStrafeTime` ends, as ordinary attack dives (`StartAttackActor`). In the commander preview the second and third
passes missed: every burst landed 10-20 m past the unit, with almost no error across the flight line.

**Why:** the fixed guns depress at most 35 degrees below the nose (`MaxDepressionBelowNoseDeg`). Hunting dives started
35-50 m above the unit, at the first run's 30-40 m distance, so the unit was 37-46 degrees below the nose. The guns sat
at their limit and fired long. The first run starts 26 m up. The aircraft was higher because terrain follow climbed for
ridges up to 140 m ahead, past the unit, and for the turn over lower ground. The attack path is planned at that cruise
height.

**Now** (`AAircraftMaster`, `Strafe_*` hunt functions, on while `bM_IsHuntingAfterStrafe`):
- **Height:** before each hunting attack is planned, the cruise height is set to the unit's ground + 26 m
  (`AircraftStrafeHeights::MinCruiseClearanceAboveTarget`).
- **Altitude hold:** while hunting, `TerrainFollow_SampleGroundWhileHunting` holds that height. It climbs only when
  ground within 1.5 s ahead comes closer than 15 m below the aircraft.
- **Dive profile:** each hunting dive uses the strafe ability's attack settings with the strafe dive profile for the
  unit's ground.
- **Gun-angle gate:** a hunting dive starts no closer than where the unit lies 32 degrees below the nose. Hunting dives
  start level, so at 25 m that is about 40 m out. Starting at 32 m put bursts 5-7 m long.
- **Retreat:** the hunt settings stay until the aircraft is gone. Its aggressive stance can still dive on a unit after
  the strafe timer sends it away. A cancelled single attack does not end the hunt (`TerminateAttackCommand`). A new
  strafe, a carpet run or return-to-base do.
- Air-to-air targets keep the aircraft's own settings.
- `-AircraftStrafeLegacyHunt` turns all of this off for A/B runs.

**Measuring:** while the shot recorder is on, `FAircraftStrafeShotRecorder::BeginDive` groups each aircraft's impacts by
dive. Each dive is scored against the hunted unit, or against the strafe line for a ground run. `LogDives` prints one
`RTS_STRAFE_DIVE` line per dive (impacts, share within 4 m, along/across miss, the dive's start geometry). The CSV
tags every round with its dive. `-AbilityPreviewTest` turns the recorder on for each case. It fails
`later_strafe_dives_on_target` when under half the later dives land on target. It fails `later_strafe_dives_fired` when
the Bf 109, Bf 110 or Horten case dives only once. `-AbilityPreviewTestLabel=_x` gives each variant its own CSV.
`-nullrhi -nosound -benchmark` runs the test headless; its music and six-second-linger checks fail there.

Preview results, later dives on target:
- Bf 109 + 2x Horten + 2x Bf 110: 0 of 6 before (the legacy switch in a later build: 1 of 7).
- With the height fix but no gate: 6 of 8.
- Final code, adding Ju 87 and Ju 87 G (the Ju 87 strafe ends before a second dive): 23 of 25 over three runs.

## QA test

```
bash Source/Tools/AircraftStrafeQA/run_strafe_qa.sh both
```

This runs `-AircraftStrafeValidate -AircraftStrafeAbility=GA_2xBf110Strafing -AircraftStrafeClassMarker=BF110Airborne` on
`UT_Nomadics`, first with `-AircraftStrafeLegacyGuns`, then without. Each run places two enemy BTR-152As on the strafe
line, measures every MG round for 30 s after the first (`FAircraftStrafeShotRecorder`), logs a flight-state line per
aircraft every 2 s, takes screenshots from a camera over the target, and writes
`Saved/AircraftStrafeQA/<label>.csv` plus `strafe_qa_compare.png` (top-down and side-view plots).

Strafe gun checks:
- at least 100 rounds
- 90 % or more land on the ground or a unit
- mean impact-vs-tracer timing error of 0.05 s or less
- every impact emitter spawned
- the batcher drew at least one ground impact per round
- bullet pocks were placed

Area damage checks (`STRAFE_AREA_DAMAGE` line: near-miss hits and kills, cannon splashes):
- MG strafe: no cannon splash; Ho 229 run: splashes and no near misses.
- `-AircraftStrafeTargets=Infantry` puts two enemy Mosin squads (`Rus_Squad_Mosin`) on the target spots instead of
  the BTRs; their soldiers must take damage (`strafe_infantry_takes_damage`).

Two values are only logged as `STRAFE_NOTE`, because neither works as a pass/fail check:
- **Off-nose share:** it counts beaten-zone spread and hunting-phase rounds, while the gun cone itself holds by
  construction.
- **BTR damage:** the MG 15 mostly bounces off a BTR-152, with old and new guns alike.

Before the first round, a 4.5 s showcase draws two walking bands (7.92 mm and 20 mm) next to the map's units and
screenshots them. It gives way as soon as the real strafe fires. `RTS_STRAFE_POCK` lines log every 40th pock.

Results 2026-11-17, Bf 110:

| | Old guns | Strafe gun |
| --- | --- | --- |
| Rounds that hit nothing | 85 % | 4 % |
| Impact before the tracer arrives | 0.43 s | 0.017 s |

The strafe gun run also: 470 pocks placed, peak 1,868 live strafe particles, mean frame 17.7 ms in DebugGame.

# Rifle-Grenade Gunner field kit

The owner asked for this kit on 2026-12-15 (phase 1 of the rifle-grenade turret plan). It is a German
mission-only upgrade, `Tech_FieldKit_RifleGrenadeGunner`. Once researched, a Jäger-Trupp rifleman with the
Schiessbecher Kar98k stands on the rear deck of every StuG III, Marder, Panzerjäger I and Wespe. He lobs rifle grenades
at enemy infantry on his own.

The kit is sold at the Sniper Loft (`Ger_Bxp_BarracksSniperLoft`), research slot 9, for the Breakthrough Doctrine,
Strike Division and Italian factions. Its research row key is 39 in `Buttons_DataTableb`. The cost is 900 Radixite and
250 parts. **The cost, slot, range and reload are placeholders: the owner has not balanced them.**

## How it plays

- **Targets:** infantry only. The gunner never fires at vehicles and ignores the host's orders.
- **Range and fire rate:** 20 m (`FieldKitWeapons::RifleGrenadeGunnerRange`). One grenade, then a 4 s reload of the cup.
- **Grenade:** the squad volley's anti-personnel Sprenggranate (`RifleGrenadeBalance.h`, shared with
  `URifleGrenadeComponent`). It deals 60 damage to soldiers within 3.2 m, with 15 mm of pen. It leaves no burning
  ground.
- **Over walls:** this is how the kit differs from the Puma's roof launcher. The weapon's arch settings have
  `bRaiseArcOverObstacles` set. `AProjectile::RaiseArcOverObstacles` traces the solved arc on the projectile's own
  trace channel and skips soldiers and vehicles on the way. If a wall or building is in the way, it raises the apex
  in steps until the arc clears, up to the height of an 80° lob. This is the rule the squad grenades follow. The Puma,
  the mortars and every other arched weapon leave the flag off and keep their own arcs.
- **Pose:** the gunner holds the rifle raised at 55° while he engages (`AEmbeddedGrenadeLauncherTurret::HighAngleAimPitch`).
  He lowers it 2.5 s after his last aim.

### Balance notes

- **Splash:** the fired shot carries the volley's numbers. `FieldKitWeaponData.cpp` divides them by the HE shell
  multipliers, and the test logs the result (fired damage 60, splash 60 within 320 cm, pen 15).
- **Direct hits:** the shot's direct-hit damage (60) and its splash use the projectile's own rules. A soldier hit
  directly can take both.
- **Out of reach:** a soldier standing right behind a tall wall can't be reached by any lob up to the 80° cap. That
  lob still fires and hits the wall, as squad grenades do.

## Rifle-Grenade Volley card (phase 2)

Every host with the gunner also gets a hand-aimed **Rifle-Grenade Volley** card (`EAimAbilityType::RifleGrenadeVolley`,
key 7 in the `IdAimAbility` and `IdCancelAimAbility` rows). It uses the squad volley's icons.

- **Where it lives:** `URifleGrenadeVolleyAimAbilityComponent`, added at runtime when a gunner with
  `bGivesHostRifleGrenadeVolley` mounts (`AEmbeddedGrenadeLauncherTurret::OnMountedOnHost`). Hosts built after the
  research get it too. It is not placed in any Blueprint.
- **How it plays:** the player aims it with the anti-infantry crosshair (3.2 m radius). The vehicle drives into range
  (32 m) if it has to. The gunner turns to the spot and raises his rifle
  (`AEmbeddedGrenadeLauncherTurret::AimVolleyAt`, through the turret's new `SteerTowardLocationWithoutTarget`).
  He then fires 3 grenades 0.7 s apart from his muzzle socket. The first leaves 0.8 s after the order. Each grenade
  waits until he faces the spot within 8°, for at most 1.5 s per volley. The vehicle is then free for its next order,
  and the card goes on a 35 s cooldown.
- **Which grenade:** if an enemy armoured vehicle is under the aimed spot, he fires shaped charges. These use the same
  search as the squad's sticky grenades (`UGrenadeComponent::FindOrderedTargetVehicle`). They follow the vehicle and
  stick to it: 150 damage, 1.2 m radius, 40–70 mm pen. Otherwise he fires anti-personnel grenades, which scatter up
  to 1.5 m around the spot: 60 damage, 3.2 m radius.
- **Reuse:** the card fires the squad volley's own `AGrenadeActor` grenades with the `RifleGrenadeBalance.h` numbers.
  It has its own small grenade pool, so the 2,000-line squad grenade component is unchanged. The asset paths are in
  `RifleGrenadeAssets`, which both volleys share. Grenades in flight finish if the vehicle dies.
- **If the gunner is gone:** the grenades leave from 3 m above the vehicle.
- **Enemy AI:** `UEnemyUnitAbilityAIComponent::TryUseRifleGrenadeVolley` handles enemy vehicles with the card. It
  fires shaped charges at the vehicle the unit fights, if that vehicle has enough health to be worth the cooldown.
  Against infantry, it picks the best spot among soldiers. Like grenades, it respects target claims, hold position
  and the walk margin, and orders through `AimAbilityBeforeActiveCommand`.
- **Placeholders:** 3 grenades, 0.7 s apart, 35 s cooldown and 32 m range (`RifleGrenadeBalance.h`).
- **Who gets it:** the kit tech only reaches the units of the player who researched it. An enemy vehicle has the card
  only if its own player has the kit. The AI path is tested by mounting the gunner on an enemy StuG by hand.

## Hosts

The mount (`RifleGrenadeGunnerMount`, `TANK_HULL_STATIC_MESH`) is on the base Blueprints. Variants inherit it, except
the Panzerjäger Laser, which is its own Blueprint. Variants that swap the hull mesh at runtime need the socket
`KitRifleGrenadeGunner` (the gunner's feet) on their own hull mesh too.

| Hull mesh | Feet (cm) | Notes |
|---|---|---|
| SM_StugIII_BaseMesh | (-232, 0, 131) | engine deck right behind the casemate, 35 cm into the deck, in sandbags and an opened hatch |
| SM_Marder_Hull | (-205, 55, 134) | free rear-right corner of the fighting compartment |
| SM_PanzerJager_Hull, _AmbushShield_Hull, _MobileBattery_Hull, _LaserAmmo_SDFence_Hull_AddOnPanels | (-110, 0, 87) | behind the gun shield, 35 cm into the deck, in sandbags and an opened hatch; socket X scale 1/1.15 undoes the hull's stretch |
| SM_Wespe_Hull, SM_Wespe_CamouflagedNest_Hull | (-160, 0, 133) | cramped between the four crew figures |
| SM_PanzerJager_Drehkranz_Hull (Turntable Magazine) | (-52, -79, 88) | left mudguard, ahead of the antenna box: the magazine fills the rear deck; no sandbags; same socket X scale |

### Sandbags (StuG III and Panzerjäger I)

The owner asked on 2026-12-16 for the StuG and Panzerjäger I gunner to stand further forward and lower, with sandbags
round him. He now stands 35 cm into the deck (lowered a further 15 cm the same day), rising out of an opened round hatch
inside a knee-high ring of sandbags. The hatch's dark opening and the bags hide where his legs meet the deck. The ring comes with the kit:

- **Mesh:** `SM_RifleGrenadeGunner_Sandbags`, 20 brown burlap bags in three layers (7, 7, 6) that step inward as
  they rise. Each bag is a filled pillow with a flat underside, a sewn seam at one end, a tied neck with a tuft at the
  other, and wrinkles. The ring is about 1.38 m across and 38 cm tall; the bags are 3,440 triangles (the owner found the first 13,800 too many), 4,480 with the hatch, with 3 LODs. The owner asked
  for browner, more detailed bags on 2026-12-16, replacing the first ring of grey loose bags.
- **Hatch:** a raised coaming round a dark opening, a hinge at the rear, and the lid standing open at the back and
  leaning on the top bags. The lid has a raised rim, a centre boss, six bolts, and an ivory inner face with a grab
  handle. It is part of the same mesh, about 1,000 of the 4,480 triangles, coloured by vertex colour through
  `M_RifleGrenadeGunner_Hatch`. When he aims straight back, his rifle can pass through the lid.
- **Textures and material:** `T_RifleGrenadeGunner_Sandbags_D` and `_N` are a tileable jute weave with earth stains
  and faded patches. `M_RifleGrenadeGunner_Sandbags` uses them with roughness 0.92. One texture tile covers one bag.
- **Rebuilding it:** run `sandbags/make_burlap_textures.py` (Python with numpy and Pillow), then
  `blender.exe -b --python sandbags/build_sandbag_ring.py -- Saved/FieldKits/RifleGrenadeGunner/Sandbags/SM_RifleGrenadeGunner_Sandbags.fbx`
  (Blender 4.0), then the `sandbags` setup step, which imports all three. `sandbags/preview_sandbag_ring.py` renders
  a Blender check picture.
- **Placement:** `AEmbeddedGrenadeLauncherTurret::HostSandbagsMesh` is placed at the hull socket
  `KitRifleGrenadeGunnerSandbags` when he mounts. It is fixed to the hull, so it does not turn with him, and it is
  removed with him.
- **Only these hosts:** only the StuG and Panzerjäger I hulls carry that socket. The Marder and Wespe gunners stand
  among the crew in their fighting compartments and get no ring.

Hosts covered (11): StuG III, Marder, Marder Dual Barrel, Panzerjäger I, Front Shield (Bugklappe),
Turntable Magazine (Drehkranz, no sandbags), Panzerjäger
Laser, Wespe, Camouflaged Nest, Radixite Howitzer, and a StuG built after research.

## Reauthoring

All tools are in `Source/Tools/FieldKits`. Run them in a throwaway editor, never the shared one.

1. Run `setup_field_kit_rifle_grenade_gunner.py` (steps `gunner sandbags sockets mounts effect`). It writes the
   gunner Blueprint, the sandbag ring, the hull sockets, the mounts and `TEBP_Ger_FieldKitRifleGrenadeGunner`.
2. Hold `Saved/AgentLocks/fieldkit_shared_assets.lockdir`, then run the same script with `shared` (icon, research,
   buttons, tech map, volley card rows). The `card` step copies the squad volley's icons from `IdThrowGrenade` key 15.
3. The icon comes from `icons/export_rifle_grenade_gunner_icon_meshes.py` (needs a rendering editor), then
   `render_rifle_grenade_gunner_icon.py` (Blender), then `compose_rifle_grenade_gunner_icon.py`. It shows the game's
   rifleman at the volley's fire frame (`AN_RifleGrenade_HighAngleFire` at 1.0 s). He wears a plain field-grey
   uniform, because his atlas is an ID mask. The icon has no vehicle deck.

## Verification

Run `run_field_kit_rifle_grenade_gunner_test.sh` (add `capture` for pictures). It runs
`-FieldKitRifleGrenadeGunnerValidate` on `RTS_ToCopySmall` and checks each host's gunner, weapon, raised pose and
target choice. The wall check works like this:

- Each gunner's near squad stands in a line 8 m behind him.
- A 9 m wall stands halfway between them.
- `default_lob_hits_cover_wall` proves the fixture blocks the default lob.
- `lob_raised_over_cover_wall` proves every lob was raised clear.
- `near_infantry_hurt` proves the grenades reached the squad.

The test then runs a volley card phase:

- `volley_card_only_on_kit_hosts` checks that every kit host has the card, including one built after the research,
  and that the control vehicle doesn't.
- Half the hosts aim the card at the enemy T-34 8 m away, and half at the squad 26 m away.
- `volley_fires_grenade_type_for_target` checks for 3 shaped charges or 3 anti-personnel grenades, as the target
  calls for.
- `volley_hurts_target` and `volley_card_on_cooldown` check the hit and the cooldown.

- `volley_gunner_faces_target` checks his heading at each launch.
- An enemy-owned StuG gets the gunner, and the enemy ability AI's `TryUseRifleGrenadeVolley` runs on it against a
  player host. `enemy_ai_orders_volley_at_player_vehicle` and `enemy_ai_volley_fires_shaped_charges` check the result.
- A `capture` run also saves `<Host>_Volley` and `<Host>_VolleyGunner` pictures while the grenades fly.

Last result: RESULT PASS 309/0 on 2026-12-16, headless and rendered. At launch the gunners faced the spot within
0.5–7°.

- All 22 lobs were blocked at the default apex, and all were raised clear.
- Each 3-charge volley took the T-34 from 720 to 539.

The enemy AI's choice of aim is unit-tested in `RTS.EnemyAI.RifleGrenadeVolley`
(`Enemy/EnemyUnitAbilityAI/Tests/RifleGrenadeVolleyAITests.cpp`). It covers:

- the target vehicle;
- the hold-position range and walk margin;
- claims;
- structures;
- friendly vehicles.

The squad volley's own test (`Source/Tools/RifleGrenade/run_rifle_grenade_test.sh`) still passes 73/0 after the shared
code moved.

# Field kit: Roof Grenade Launcher

Built 2026-12-03. This is a **field modification kit**: a technology the player researches in a building expansion during
a mission. It is never on the campaign tech tree and never saved (see `FieldKit_TurretMG42Gunner.md`). Once researched,
every Puma and Sd.Kfz. 234/3 on the field gets a scavenger with a grenade launcher, and so does every one built
afterwards. He fires incendiary rifle grenades at enemy **infantry** within 10 m by himself. The player cannot order him.

## Where to research it

Light Steel Forge → **Radix Fuel Expansion** (`Ger_Bxp_LFactoryFuelExpansion`), component
`RoofGrenadeLauncherKitResearch`.

- Available to both German factions.
- Slot 11 (slot 10 is the Radix Fuel Injection kit).
- Costs 900 radixite and 250 vehicle parts. This is a **proposal**, the same as the MG 42 kit; it is not balanced
  against the economy (the owner's economy rule: no rebalancing without OK).
- Research button: `Buttons_DataTableb` → `IdResearchTechnology`, key 30 (`Tech_FieldKit_RoofGrenadeLauncher`).
- Icon `T_TechIcon_FieldKitRoofGrenadeLauncher`: a PBR render of the game meshes (Puma turret close-up with the
  gunner) on the orange hex, with a large launch flash at the muzzle. This is the owner's pick: option D, which
  is option B on orange with the arc replaced by the flash. The vehicle camo is procedural and the soldier is
  untextured, because textures cannot be exported headless.

## Vehicles

All variants inherit the base vehicle's `KitGrenadeLauncherMount`.

| Vehicle (variants) | Gunner stands on (mesh, socket `KitGrenadeLauncher`) |
|---|---|
| Puma (DualBarrel, OverchargedBeam, RadixiteSniper) | turret roof hatch: `SM_Collision_PumaTurret`, `_Puma_DualBarrel_Turret`, `_Puma_RadixiteSniper_Turret` at (-35, 0, -24). The OverchargedBeam turret uses `SM_Collision_PumaTurret` |
| Flame Puma | turret roof hatch: `SM_Collision_FlamePumaTurret` at (-35, 0, -21) |
| Sd.Kfz. 234/3 (StummelAssault) | rear hull deck: `SM_Hull_Sdkfz_234_3`, `SM_Sdkfz234_3_StummelAssault_Hull` at (-170, 0, 160) |
| Sd.Kfz. 234/3 IncendiarySupport | rear hull deck: `SM_Sdkfz234_3_IncendiarySupport_Hull` at (-170, 0, 198) |

- On the Puma the socket sits 80 below the hatch top, so only his upper body shows. On the 234/3 it sits on the deck.
- Positions come from the meshes' vertices (`dump_roof_grenade_hosts.py`), not from actor bounds.
- The kit mounts add no offset (`MountLocalOffset` 0).
- The 234/3's open turrets (`EmbTurret_Sdkfz_234_3`, `_IncendiarySupport`, `_StummelAssault`) are in the mount's
  `TurretClassesWithoutMount`, so the gunner goes to the hull deck behind the open fighting compartment.
- The Puma's rear engine deck stays free for the Radix Repair Cell kit.
- Tank subtypes in the effect: `Tank_Puma` (all four Pumas), `Tank_FlamePuma`, `Tank_Sdkfz_232_3` (all three
  234/3s; the enum name says 232 but it is the 234/3).

## The weapon

`EWeaponName::RoofGrenadeLauncher_30MM_Incendiary` ("Roof Grenade Launcher"). It is a copy of the 234/3 incendiary
support's `FlameCharge_50MM_234` (HE that leaves burning ground), shrunk to a 30 mm rifle grenade. The data is in
`Weapons/WeaponData/FieldKits/FieldKitWeaponData.cpp` and is registered in `ACPPGameState` after VariantBatchFour.

| | Value (from the test's WEAPON line) |
|---|---|
| Range | 1000 (10 m) |
| Damage | 46.2 (35 % of the flame charge) |
| TNT | 14 g (35 %) |
| Shrapnel | 9 particles × 7 damage, 60 cm, 25 mm pen (35 % damage and count, 60 % range and pen). **Inert**: `AProjectile::HandleAoe` only deals shrapnel from 45 mm calibre up, and the grenade is 30 mm. The damage is the direct hit plus the burning ground |
| Clip | 2 grenades, 1.5 s apart, then a 6 s reload |
| Accuracy | 85: arch weapons scatter (100 − accuracy) × 8 cm per axis, so ±1.2 m, inside the fire radius. The flame charge's 10 (±7.2 m) missed almost every target at 8 m |
| Burning ground | 180 cm radius, 4 s, 12 damage/s, VFX scale 0.8 |

- The ground fire is the shared `ARTSFireManager` ground fire with the flame charge's armour falloff, so infantry and
  soft vehicles burn and tanks do not. It only hurts hostiles (`FAoeInstigator::HostilesOf`), and so would the
  shrapnel if it ran. So the gunner cannot hurt his own vehicle with splash or fire. The test refills the hosts'
  health, so it does not check whether a grenade can hit its own vehicle directly.
- One gunner keeps at most two fires burning at a time. The fire manager allows at most 24 ground fires in total.
- Launch sound `Cue_MortarLaunch`; impacts are the IncendiarySupport turret's `FlameImpacts`.
- The grenade lands where its target stood at launch. Infantry that keeps walking is mostly missed and only takes
  a few fire ticks; standing infantry takes about 150–230 of a Mosin squad's 960 HP per engagement (test).

## Pieces

- **`ACPPTurretsMaster`**: two virtual hooks; the defaults keep every other turret unchanged.
  - `GetCanEngageTargetActor`: `OnTargetsFound` skips targets it refuses.
  - `GetFollowsOwnerAttackOrders`: when false, `SetEngageSpecificTarget` and `SetEngageGroundLocation` keep
    auto-engaging instead of taking the host's order.
- **`FEmbeddedInfantryTurretSettings`** gained `bEngageInfantryOnly` (forces the Infantry target preference; only
  `ASquadUnit` targets), `bIgnoreHostAttackOrders` and `MinimumTargetRange`.
- **`AEmbeddedGrenadeLauncherTurret`** (`Weapons/Turret/EmbeddedInfantry`). An embedded infantry turret with an arching
  projectile weapon (`GrenadeWeapon`, pooled arch projectile from the launcher's `L_0` socket). Both settings are on
  by default.
- **Gunner `Ger_EIT_RoofGrenadeLauncher`** (`Blueprints/Turrets/EmbInfantryTurrets/German`). A copy of the MG 42
  scavenger (soldier, materials, anim Blueprint, transforms) holding `SM_Ger_InfantryWeapon_GrenadeRifle`.
- **Effect `TEBP_Ger_FieldKitRoofGrenadeLauncher`** (`TechTree/GerTechs/FieldKits`), a child of
  `UTE_EmbeddedGunnerKit` with its `Technology` and `TanksToApplyTo` set on the class defaults. It is mapped in
  `RTS_BP_PlayerController` → `GetPlayerTechs`.

## Tools (`Source/Tools/FieldKits`)

- `setup_field_kit_roof_grenade.py`: idempotent. Steps `gunner sockets mounts effect icon buttons research techmap`.
  - Run `run_setup_field_kit_roof_grenade.sh own` (gunner, sockets, effect) **before** `shared` (mounts, buttons,
    research, techmap). `mounts` and `techmap` now refuse to run when the gunner or effect Blueprint is missing. An
    earlier out-of-order run saved mounts with an empty turret class.
  - `shared` holds `Saved/AgentLocks/fieldkit_shared_assets.lockdir`. Every run holds the DebugGame lock and waits
    for other DebugGame editors (`roof_grenade_locks.sh`).
  - The techmap step calls `RTS.TechSetup.AddMakeMapEntries`; check `map_returned=1` in its RESULT line (until
    2026-12-03, `GetPlayerTechs` returned an unwired, empty map, so every tech was missing in -game).
  - The research step only adds or replaces its own component. It keeps the other kits' components and refuses if
    another component already uses slot 11.
- `run_field_kit_roof_grenade_test.sh [capture]`: runs `UFieldKitRoofGrenadeTestSubsystem`
  (`-FieldKitRoofGrenadeValidate`) on RTS_ToCopySmall. `capture` renders offscreen into
  `Saved/FieldKits/RoofGrenade/Capture`; check `nvidia-smi` first.
- `icons/export_roof_grenade_icon_meshes.py` (headless editor), `icons/render_roof_grenade_icon.py` (Blender, Cycles)
  and `icons/compose_roof_grenade_icon.py` (Pillow): the icon options and pick sheet.
  `compose_roof_grenade_icon.py <out> D` rebuilds only the picked icon. Copy `_D.png` to
  `icons/T_TechIcon_FieldKitRoofGrenadeLauncher.png`, then run `run_setup_field_kit_roof_grenade.sh icon buttons`.
- `dump_roof_grenade_hosts.py`: read-only dump of the hosts' meshes and vertices used for the sockets.

## Test

2026-12-03: **PASS, 186 checks**, research through the tech manager. Run in `-game` with `-benchmark -fps=30` and
captures.

- Before research, each of the 8 vehicles has one kit mount and no gunner; the Sd.Kfz. 231 control has neither.
- After research, each vehicle (and a Puma spawned after the research) has exactly one grenade gunner:
  - on the expected mesh (Puma turret collision mesh, 234/3 hull);
  - registered in the host's `Turrets`;
  - holding the launcher, with one weapon of range 1000 and the incendiary grenade;
  - with no collision or navigation.
- A repeated mount request adds nothing. The control gets none.
- With an enemy T-34 at 8 m and a Mosin squad at 15 m (held there; squads walk toward the hosts), plus an attack
  order and an attack-ground order on the T-34, the gunner fires no grenade and targets neither, and no ground
  fire starts.
- With a Mosin squad at 8 m (kept standing), every gunner targets only that squad and only within 10 m (farthest
  target at pickup: 7.2 m). The squad loses health, and ground fires burn (11 at the peak).
- The test keeps the hosts alive with `SetCurrentHealth(GetMaxHealth())`. `AddHealth(X)` raises **max** health:
  calling it every tick doubled max health until it overflowed and the hosts died. Other tests still do this; see
  the session notes.
- The host's own guns and the T-34's are silenced, so every shot and fire near a host is its gunner's.

Pictures: `Saved/FieldKits/RoofGrenade/Capture` (views per vehicle) and `RoofGrenade_Captures.png` (sheet, built
by `make_roof_grenade_contact_sheet.py`).
The Puma gunners stand in the turret roof hatch. The 234/3 gunners stand on the rear deck; on the IncendiarySupport
that is on top of the jerrycan stowage.

Not checked: how the launcher grip and aim look in motion (the gunner reuses the MG 42 scavenger's animation
Blueprint and weapon transform), and whether the fires look right at game camera distance.

# Field kit: Electric Turret Drive

Built 2026-12-03. This is a **field modification kit**: a technology the player researches in a building expansion
during a mission. It is never on the campaign tech tree and never saved (`Global_GetIsFieldModificationKit`). Once
researched, radixite-fed electric traverse motors make every turret of the eligible vehicles turn **33 % faster**,
for those already on the field and every one built afterwards.

## Where to research it

Light Steel Forge → **Radixite Reactor** (`Ger_Bxp_LFactoryRadixiteReactor`), component
`ElectricTurretDriveKitResearch`.

- Available to both German factions.
- Slot 11. The Reactor's kit slots are 10 (MG 42 hatch gunner), 11 (this kit) and 12 (Radixite Repair Cell).
- Costs 900 radixite and 250 vehicle parts. This is kit 1's price, a proposal until the owner sets one.
- Research button: `Buttons_DataTableb` → `IdResearchTechnology`, key = the enum value of
  `Tech_FieldKit_ElectricTurretDrive`.
- Icon: `T_TechIcon_FieldKitElectricTurretDrive`, composed from the in-game Pz III J render
  (`Source/Tools/FieldKits/icons/compose_electric_drive_icon.py`). Until it is imported, the setup script uses
  `T_TechIcon_InfantryKit` as a placeholder.

## Vehicles

These are the owner's picks. Variants share their base's `ETankSubtype`, so they are included automatically.

| Subtype | Blueprints |
|---|---|
| `Tank_Pz38t` | Pz 38(t), ATAmmoStock, Rocketeer |
| `Tank_PzII_F` | Pz II F, RadixiteAutocannon, SpacedArmor, Strike |
| `Tank_PzIII_J` | Pz III J, RadixiteCannon, RocketLauncher |
| `Tank_PzIII_J_Commander` | Pz III J Commander |
| `Tank_PzIII_AA` | Pz III AA, Drilling, Flak41 |
| `Tank_Puma` | Puma, DualBarrel, OverchargedBeam, RadixiteSniper |
| `Tank_FlamePuma` | Flame Puma |

Left out because they were not named: the Pz 38(t) R (rocket rack, no turret), the Pz 38(t) Railgun, and the
Sd.Kfz. 232/3.

## How it works

- **`UTE_ElectricTurretDrive`** (`TechTree/Technologies/FieldKits/ElectricTurretDrive`) calls
  `ATankMaster::SetFieldKitTraverseMultiplier(TraverseMultiplier)`. `TraverseMultiplier` defaults to 1.33 and can be
  set on the TEBP. The Blueprint is `TEBP_Ger_FieldKitElectricTurretDrive` (`TechTree/GerTechs/FieldKits`), and it
  is mapped in `RTS_BP_PlayerController` → `GetPlayerTechs`.
- **The tank keeps the multiplier** and pushes it to every turret, including in `SetupTurret`. That way turrets
  that register after the tech was applied, or are swapped at runtime, still get it.
- **`ACPPTurretsMaster::M_FieldKitTraverseMultiplier`** multiplies in `GetTurretRotationSpeed()`, on top of
  `RotationSpeed` and the module-damage traverse limit. `AEmbeddedTurretsMaster` uses it in its own rotation step.
- **Why it is not a `RotationSpeed` change.** The veterancy (`UTankExperienceBehaviour`), stun
  (`UBehVehicleStunned`) and low-energy behaviours cache an absolute turret speed and write it back later. A plain
  `RotationSpeed` boost would be wiped by the next level-up or the end of a stun.
  - Those three behaviours now cache `GetBaseTurretRotationSpeed()` (the raw `RotationSpeed`). They used to cache
    the effective speed, which also baked a damaged turret's module slow-down into the restored speed for good.

## Tools (`Source/Tools/FieldKits`)

- `setup_field_kit_electric_drive.py`: idempotent; steps `effect buttons research techmap`.
  - Run it in a headless DebugGame editor with `-DisablePlugins=Fab,BpGeneratorUltimate`; the command line is in
    its docstring.
  - The research step accepts the other kits' research components on the Reactor and only refuses a slot clash.
  - Re-run `buttons` after the icon is imported.
- `run_field_kit_traverse_test.sh` runs `UFieldKitTraverseTestSubsystem` (`-FieldKitTraverseValidate`) on
  RTS_ToCopySmall. It checks:
  - every eligible Blueprint's subtype and turret speeds (×1.33 after research);
  - the Pz III M and Pz 38(t) R controls are unchanged;
  - a Puma built after the research;
  - a Pz II F stunned at research time, once the stun has ended;
  - a Pz III J with a veterancy level before the research and a level-up after it.
- `icons/compose_electric_drive_icon.py`: three icon options plus a pick sheet in `Saved/FieldKits/Icons`. It uses
  `Saved/ClaudeExports/TechIcons/renders/PzIII_J_*`, captured from the game Blueprint by `ue_render_unit.py`.

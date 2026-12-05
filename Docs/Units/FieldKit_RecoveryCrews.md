# Field kit: Recovery Crews

Built 2026-12-03. A **field modification kit** (see `FieldKit_TurretMG42Gunner.md` for what a kit is). Once researched,
every Light Steel Forge and Medium Tank Factory of the player keeps a crew of **3 Scavenger repairmen** outside. The
crew repairs damaged vehicles within **28 m** of the factory. It cannot die, cannot be selected and never fires. It
leaves only when the factory packs up or is destroyed. Selecting a factory that has a crew shows its repair range as a
ground disc.

## Where to research it

Medium Tank Factory → **Schürzen Rack** (`Ger_Bxp_MedFactorySchuerzenRack`), component `RecoveryCrewsKitResearch`.

- Available to both German factions, slot 10.
- **Placeholder cost:** 900 radixite and 250 vehicle parts (the other kits' price) until the owner sets one.
- Research button: `Buttons_DataTableb` → `IdResearchTechnology`, key 32.
- **Placeholder icon:** `T_TechIcon_RepairUpgrade`.

## How it works

- `ETechnology::Tech_FieldKit_RecoveryCrews` is in `Global_GetIsFieldModificationKit`, so it is never saved or put on
  the campaign tech tree.
- `UTE_RecoveryCrewKit` (`TechTree/Technologies/FieldKits/RecoveryCrewKit`) applies to `Nomadic_GerLightSteelForge`
  and `Nomadic_GerMedTankFactory`.
  - It adds a `URecoveryCrewComponent` to each factory and calls `ApplyKit`. A second apply finds the component and
    adds no second crew.
  - Its Blueprint is `TEBP_Ger_FieldKitRecoveryCrews` (`TechTree/GerTechs/FieldKits`), mapped in
    `RTS_BP_PlayerController` → `GetPlayerTechs`.
  - The settings (`FRecoveryCrewSettings`) are on the effect Blueprint: crew squad class, range 2800 cm, search
    interval, post offset and disc type.
- **Crew lifetime** (`URecoveryCrewComponent`, bound to the factory's nomadic delegates):
  - The factory finishes deploying: the crew spawns. A factory already standing at research time spawns its crew at
    once. A truck gets its crew when it deploys.
  - A pack-up starts: the crew is removed. A cancelled pack-up brings a new crew.
  - The factory dies (`OnUnitDies`) or is destroyed: the crew is removed.
  - The crew vanishes while the factory stands (it should not): an error is reported and a new crew spawns.
- **Crew post:** beside the factory's unit exit (the trainer spawn point, 650 cm to the side, on the navmesh). The
  crew walks back there when it has nothing to repair.
- **Repair:** every second the crew picks the most damaged own tank or vehicle within range, except the factory
  itself and nomadic trucks that have deployed. It repairs with the Scavengers' own repair command (`IdRepair`), at
  the Scavengers' normal rate × 3 men. It drops a target that moves out past range + 3 m.

## The crew

- `Squad_Ger_RecoveryCrew` (`Squads/Ger/FieldKits/RecoveryCrew`) is a child of `Squad_Ger_Scavengers`. It keeps the
  Scavengers' squad data and repair command, and has 3 × `Ger_Inf_RecoveryCrewman`.
  - Its RTS component has `bSkipTechnologyUpgrades`, so researched infantry techs (such as the Burrower StG 44 kit's
    extra soldier) never change the crew.
- `Ger_Inf_RecoveryCrewman` is a child of `Ger_Inf_Scavenger`, with three overrides:
  - `UHealthComponent::bIsInvulnerable`: every hit and every fire does 0 damage.
  - `USelectionComponent::bNeverSelectable`.
  - `URTSComponent::bAddToGameState = false`: enemies never target or crush the crew, and the crew is not in the
    player's unit lists.
- After spawning, the crew is set to Hold Position and every soldier's weapon is locked
  (`AInfantryWeaponMaster::LockWeaponFire`). The crew never fires.
- All four flags are new C++ properties, off by default. No other unit changes.

## The range disc

- `ERTSRadiusType::FullCircle_RecoveryCrewYard` → `M_RecoveryCrewYardRadius` (`Materials/RadiusMaterials`). The
  mapping is on the `TypeToMaterial` line in `Config/DefaultGame.ini`.
- It is shown through `URTSRadiusPoolSubsystem` while the factory is selected **and** has a crew, so never before the
  research and never on a packed truck.
- **Look:** a yellow and black hazard band that creeps round the edge, a ring of track links inside it, three crew
  badges (crossed wrench and hammer) that circle slowly and pulse, and a faint olive wash. It is a Custom HLSL node,
  358 pixel instructions. Preview pictures: `Saved/FieldKits/RecoveryCrews/Preview`.

## Tools and test

- `Source/Tools/FieldKits/setup_field_kit_recovery_crews.py`: idempotent. Steps
  `crew effect material buttons research techmap`.
  - Run with `run_setup_field_kit_recovery_crews.sh [own|shared|<steps>]`. It holds the agent locks and uses a
    throwaway headless DebugGame editor.
  - The material step only replaces the shader code once the material exists.
- `UFieldKitRecoveryCrewTestSubsystem` (`-FieldKitRecoveryCrewValidate`, log `RTS_RECOVERYCREW_TEST`, runner
  `run_recovery_crew_test.sh`) runs on RTS_ToCopySmall. 2026-12-03: **PASS 42/42**. It checks:
  - No crew before the research.
  - 3 soldiers per crew: invulnerable, unselectable, not in the unit lists, weapons locked, no tech upgrades.
  - A second apply adds nothing.
  - The disc shows only while selected, and never on the truck.
  - The crew survives 10⁶ damage.
  - A tank at 22 m goes from 40 % to full in about 20 s; a tank at 62 m is untouched.
  - A truck factory gets its crew when it deploys.
  - Pack-up removes the crew; a cancelled pack-up and a redeploy bring a new one.
  - A destroyed factory takes its crew with it.

## Cooking

- The crew squad is reached only through the native default soft class, so `Squads/Ger/FieldKits/RecoveryCrew` is in
  `DirectoriesToAlwaysCook` (`Config/DefaultGame.ini`).
- The disc material is reached through the radius settings' `TypeToMaterial` in the ini, like the other discs.

## Open

- Cost and icon are placeholders.
- The disc was previewed only on its own (canvas draw), not in a running game on real terrain.
- The repair rate is the Scavengers' normal rate. The owner may want it faster or slower.
- Not seen in a played mission yet: crew walking, the disc on real terrain, crew animations while repairing.

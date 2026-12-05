# Field kit: Burrower StG 44

Built 2026-12-03. This is a **field modification kit**; `FieldKit_TurretMG42Gunner.md` explains what a kit is. When
the kit is researched, every **Scavenger** squad gets one extra soldier: a Burrower (the Berlin cellar miner body,
`SK_BurrowerKumpel`) armed with an **StG 44**. A squad of 5 becomes a squad of 6.

## Where to research it

Research it at the HQ, in the **Harvester Hub** (`Ger_Bxp_HQHarvesterHub`), component `BurrowerStG44KitResearch`.

- Both German factions have it.
- It uses slot 11. Fast Unload uses slot 10.
- **The cost is a proposal:** 900 radixite and 250 vehicle parts, the same as the other kits. The owner sets the real
  price.
- The research button is in `Buttons_DataTableb` → `IdResearchTechnology`, key 31.
- The icon is `T_TechIcon_FieldKitBurrowerStG44` (`Textures/GameUI/TechTree/GerTech`). It is option A with a yellow
  "+1", which the owner picked on 2026-12-03. Its source is `Source/Tools/FieldKits/icons/T_TechIcon_FieldKitBurrowerStG44.png`.

## Which squads

Only `Squad_Ger_Scavengers`, as the owner picked. Elite Scavengers and all other squads do not change.

## How it works

- `ETechnology::Tech_FieldKit_BurrowerStG44` is in `Global_GetIsFieldModificationKit`. Because of this, it is never
  saved and it does not go on the campaign tech tree.
- `UTE_BurrowerStG44Kit` is in `TechTree/Technologies/FieldKits/BurrowerStG44`.
  - It is a squad tech: `SquadsToApplyTo = {Squad_Ger_Scavengers}`.
  - Its `ApplyOnSquad_Internal` calls `ASquadController::AddFieldKitSoldier(KitSoldierClass)`.
  - Its Blueprint is `TEBP_Ger_FieldKitBurrowerStG44` (`TechTree/GerTechs/FieldKits`). The Blueprint is mapped in
    `RTS_BP_PlayerController` → `GetPlayerTechs`.
- Squads that are already in the field get the soldier through `GameUnitManager::ApplyTechToSquadsOfPlayer`. Squads
  trained after the research get him through `InitSquadData` → `CheckForUpgrades`.
- The kit soldier is `Ger_Inf_BurrowerKumpelSTG` (`Squads/Ger/Burrowers`). It is a copy of `Ger_Inf_BurrowerKumpel`.
  The only change is its Weapon child actor, which is `Ger_Weapon_STG44`.
  - The Weapon component is inherited. Edit it on the Blueprint's own override
    (`get_object_for_blueprint`), not with `get_object`. A change made with `get_object` does not stay on the copy.
- `AddFieldKitSoldier`:
  - It runs only once for each squad (`bM_HasFieldKitSoldier`), so a second apply adds nobody.
  - It waits, and tries again every second, while the squad is not fully loaded or while it is inside cargo.
  - It loads the soldier class asynchronously. Then it spawns the soldier the same way as a reinforcement:
    spawn grid, owner match, squad controller, `OnSquadSpawned`, `RegisterReinforcedUnit`.
  - It adds the class to the reinforcement roster (`AddExpectedSquadUnitClass`). If the Burrower dies, the squad
    counts him as missing and reinforces him like any other member.
  - It calls `OnSquadFullyReinforced(false)` to refresh the squad without playing the reinforced voice line.

## Tools and test

- `Source/Tools/FieldKits/setup_field_kit_burrower_stg44.py`. You can run it more than once with the same result.
  - Its steps are `soldier effect icon buttons research techmap`.
  - The icon step imports `icons/T_TechIcon_FieldKitBurrowerStG44.png` when that file exists.
  - Run it in a headless DebugGame editor, while you hold the shared kit asset lock.
- `Source/Tools/FieldKits/run_field_kit_burrower_test.sh` runs `-FieldKitBurrowerValidate` on `RTS_ToCopySmall`. Its
  log tag is `RTS_FIELDKIT_BURROWER`. The test makes two Scavenger squads and an Elite Scavenger control squad.
  Then it researches the kit through the tech manager and checks these items:
  - Each Scavenger squad has exactly one kit soldier.
  - The kit soldier has the StG 44 and belongs to the player.
  - The squad and its reinforcement roster each grew by one.
  - A squad trained after the research also gets the kit soldier.
  - A second apply adds nobody.
  - The control squad did not change.
  - A kit soldier that is killed counts as missing.

  Result on 2026-12-03: **PASS 40/40**.
- Icon:
  - `icons/render_burrower_stg44.py` renders the soldier in a headless `-RenderOffscreen` editor. It captures on
    post-tick callbacks after a wait. A single `-ExecCmds` script never ticks, so it captures the grey default
    material.
  - `icons/compose_burrower_stg44_icon.py` makes options A, B and C, plus a pick sheet. The owner picked option A.
    To import it again, copy `T_TechIcon_FieldKitBurrowerStG44_A.png` into `icons/` and run the setup steps
    `icon buttons`.

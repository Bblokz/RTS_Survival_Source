# Field kit: Radixite Repair Cell

> **Status 2026-12-03 12:45:** setup RESULT PASS; validate test **PASS 228/228** (12:40, and again in the capture
> run at 12:43). Captures in `Saved/FieldKits/RepairCell/Capture`, contact sheets `RepairCell_Contact_*.png`.

Built 2026-12-03. This is a **field modification kit**: a technology the player researches in a building expansion
during a mission. It is never on the campaign tech tree and never saved (`Global_GetIsFieldModificationKit`). Once
researched, a caged radixite cell sits on the engine deck of every eligible vehicle. After **10 s out of combat** the
vehicle repairs its own hull up to **60 % of max health**. This applies to vehicles already on the field and to every
one built afterwards.

## Where to research it

Light Steel Forge → **Radixite Reactor** (`Ger_Bxp_LFactoryRadixiteReactor`), component
`RadixRepairCellKitResearch`.

- Available to both German factions.
- Slot 12. The Reactor's kit slots are 10 (MG 42 hatch gunner), 11 (Electric Turret Drive) and 12 (this kit).
- Costs 900 radixite and 250 vehicle parts. This is kit 1's price, a proposal until the owner sets one.
- Research button: `Buttons_DataTableb` → `IdResearchTechnology`, key = the enum value of
  `Tech_FieldKit_RadixRepairCell`.
- Icon: `T_TechIcon_FieldKitRadixRepairCell`, the owner's pick A (2026-12-03): green hex, close-up of the cell,
  wrench badge. It is made by `Source/Tools/FieldKits/icons/compose_repair_cell_icon.py` and saved as
  `icons/T_TechIcon_FieldKitRadixRepairCell.png`. The setup's `icon` step imports it.

## Vehicles

These are the owner's picks. Variants share their base's `ETankSubtype`, so they are included automatically.

| Subtype | Blueprints |
|---|---|
| `Tank_PzII_F` | Pz II F, RadixiteAutocannon, SpacedArmor, Strike |
| `Tank_Puma` | Puma, DualBarrel, OverchargedBeam, RadixiteSniper |
| `Tank_FlamePuma` | Flame Puma |
| `Tank_PzJagerLaser` | PzJäger Laser |
| `Tank_PzIII_J` | Pz III J, RadixiteCannon, RocketLauncher |
| `Tank_PzIII_J_Commander` | Pz III J Commander |
| `Tank_PzIII_AA` | Pz III AA, Drilling, Flak41 |
| `Tank_Pz38t_R` | Pz 38(t) R, IncendiarySalvo, PrecisionMissile |

The Pz II H Flammpanzer (`Ger_Vehicle_PanzerII_HFire`) is not a child of the Pz II F, but at runtime it reports
`Tank_PzII_F`. The first test run gave it a cell, so it is listed in the TEBP's `ExcludedVehicleClasses`
(`excluded_classes` in the placements JSON). The PzJäger I and its children are not laser variants and do not share
`Tank_PzJagerLaser`.

## The effect

- **Repair:** 2 % of max health per second (`RepairFractionOfMaxHealthPerSecond` 0.02), so 0 → 60 % takes 30 s. It
  repairs only up to 60 % (`RepairCeilingFraction` 0.6). At or above 60 % nothing happens, and it never lowers
  health. All three numbers are TEBP settings.
- **Out of combat:** 10 s (`OutOfCombatSeconds`) since the vehicle last fired or was hit.
  - `URTSComponent::SetUnitInCombat(true)` now stamps the world time on every call: every shot through
    `OnFireWeapon` and every hit through `UHealthComponent::TakeDamage`. `GetSecondsSinceLastCombatEvent()` reads it.
  - The existing `GetIsUnitInCombat()` flag was not usable: it drops 5 s after the *first* shot or hit of a fight and
    is not refreshed while it is up.
  - Hull weapons used to mark nothing. `UHullWeaponComponent::PlayWeaponAnimation` now calls
    `SetUnitInCombat(true)` too, like turret shots.
- **Hull only.** The cell calls `UHealthComponent::SetCurrentHealth`, which updates the health bar and the healing
  notifications. It does not use `Heal()`, because that also sends module-repair receipts.
- **Stops for good on death.** The cell checks every 0.5 s. When the vehicle is dying or at 0 health, the timer is
  cleared and the cell hidden. A wreck is never repaired.

### Other repair systems (checked)

- **`Tech_RepairUpgrade`** only makes repair squads repair other units faster. It adds to the cell without
  conflict: the cell stops at 60 %, and the squads still repair to full.
- **Crew repair** (`VehicleModuleBalance.h` `CrewRepairSeconds`) repairs damaged modules (tracks, engine, gun) on its
  own timer. It never touches hull health, so the two cannot double up.
- **Pz III J Commander self-repair.** The Commander Blueprint has its own `Behaviour_TickRepair_SelfRepair` and
  `BP_Beh_PulseRepair`. In the test they healed it from 20 % to 91 % in 20 s, inside the cell's 10 s quiet time and
  past 60 %. The cell stacks with them, which is harmless: it only adds below 60 %, and only out of combat. On the
  Commander, though, the kit is mostly the look. Taking the Commander off the kit would need the owner's OK, since the
  vehicle list was the owner's pick.

## The cell

- **Mesh:** `SM_FieldKit_RadixRepairCell` (`TechTree/GerTechs/FieldKits/RadixRepairCell`), modelled in Blender by
  `repair_cell/model_radix_repair_cell.py`. It is about 53 × 27 × 25 cm and 3120 triangles: a bolted steel plate, a
  glowing glass core between two end caps, a steel guard cage with a handle, and a terminal box with two armoured
  cables at +X.
- **Materials (existing ones only):**
  - Slot `Steel`: `M_BF_Crane_PaintedSteel`, the tiling German field steel. The tank atlases need atlas UVs the cell
    does not have.
  - Slot `RadixGlass`: `MI_SD_RadixiteGlow`, the Radixite Reactor's own glow.
- **No collision, no navigation effect, no decals, own bounds** (`bUseAttachParentBound` false). It is hidden
  until placed, and the default look of every vehicle is unchanged until the research.
- **Placement is data.** `FRadixRepairCellSettings::Placements` lists one transform per **hull mesh asset**,
  relative to the hull mesh component.
  - Variants share subtypes and some share hulls, so per-subtype data cannot place them, while a hull mesh is unique
    per shape.
  - No shared hull mesh or vehicle Blueprint is edited.
  - Hull swaps at runtime are covered: every 0.5 s the cell re-resolves the visible mesh component whose asset has a
    placement, and re-attaches when the component or asset changed.
  - A hull without a placement hides the cell and logs one error after 5 s; the repair still works.

### How the spots were chosen (`repair_cell/solve_repair_cell_placements.py`)

Inputs come from three runs:
- the runtime mesh dump (`run_repair_cell_test.sh dump`, then `parse_repair_cell_dump.py`);
- hull triangles and turret vertices (`probe_repair_cell_assets.py`);
- turret bones and vertex weights (`probe_turret_bones.py`).

Each vehicle family gets one shared spot. Where the variants' hulls differ too much, each hull gets its own. A spot
must pass these checks:

- **Deck:**
  - The cell is tilted onto a plane fitted to the hull's top surface; engine decks slope toward the tail.
  - Up to 20° tilt; gaps under the plate up to 6 cm (3.5 cm on average) over grilles and louvres.
  - Within the engine-deck height band around the turret ring, which keeps it off track guards.
  - No hull vertex rises into the cell (antennas, poles, hatches, stowage).
  - The deck must go on around the cell, so it never sits on a drum or hangs over an edge.
- **Keep-outs:**
  - the MG 42 kit gunner on the Pz 38(t) R deck (`KitGunner_38t` at (-112,-11), 42 cm; his MG swings far above the
    cell);
  - hull MGs;
  - the Commander's flag pole.
- **Turret sweep:**
  - Everything that turns with the turret is swept through 360°: casing, guns, crews, rockets.
  - Gun, rack and mount vertices (by dominant bone: `B_Mantlet`, `B_Elv`, `B_Mount` and their children) pitch about
    that bone through the Blueprint pitch range:
    - tank guns −15..20 (`InitChildTurret` pins);
    - laser −8..15;
    - Werfer rack −20..55; its rear dips when it elevates;
    - AA −10..85.
  - The cell must clear the casing at any yaw and the guns at 0° pitch, with 5 cm clearance.
  - The rest of the depression range is reported, not required. A long barrel traversed straight back and fully
    depressed would also hit the bare deck on most of these hulls.

| Hull mesh | Spot (x, y, z) | Rotation (p, y, r) | Scale | Gun first touches the cell at |
|---|---|---|---|---|
| `SM_PZIIF_Fenced_Hull_AddOnPanels`, `_SpacedArmor_` | (-155, 85, 122) right rear deck | (9, 0, 0) | 0.85 | −10° (2 cm guns); autocannon never |
| `SM_PumaHull` | (-118, 0, 159) | (0, 90, 0) | 0.9 | −7.5° to −10° |
| `SM_Puma_OverchargedBeam_Hull` | (-217, 3, 158) | (0, 90, 10) | 0.9 | −5° (the bare deck at −12.5°) |
| `Sm_ArmoredPuma_Hull` (Flame Puma) | (-112, 0, 159) | (1, 0, 0) | 0.63 | −2.5° |
| `SM_PanzerJager_LaserAmmo_SDFence_Hull_AddOnPanels` | (-159, 0, 109) | (1, −90, −8) | 0.74 (×1.15 hull) | never |
| `SM_PanzerIII_SDFence_Hull_AddOnPanels` (J, RocketLauncher, AA, Drilling) | (-228, 0, 142) | (0, −90, −16) | 1.0 | −5° (J, AA); never (rockets, Drilling) |
| `SM_PzIIIAA_Flak41_SDFence_Hull_AddOnPanels` | (-228, 0, 143) | (0, −90, −16) | 1.0 | never |
| `SM_PZIII_Commander_SDFence_Hull_AddOnPanels` | (-241, 12, 147) | (6, 90, 6) | 1.0 | never |
| `SM_PanzerIIIJ_Radixite_Hull` | (-222, 0, 144) | (18, 0, 0) | 0.85 | −2.5° |
| `SM_Hull_PZ38_T`, `SM_Hull_Pz38tRockets_IncendiarySalvo` | (-168, -14, 115) | (1, −90, −19) | 0.85 | never (the rack clears it) |

The solver also writes top-down height maps with the footprint (`Saved/FieldKits/RepairCell/topdown/`).

## Pieces

- **`UTE_RadixRepairCellKit`** (`TechTree/Technologies/FieldKits/RadixRepairCellKit`) adds or finds the
  `URadixRepairCellComponent` on each eligible tank and starts it with the TEBP's `CellSettings`. A repeated apply
  adds nothing. Its Blueprint is `TEBP_Ger_FieldKitRadixRepairCell` (`TechTree/GerTechs/FieldKits`), and it is mapped
  in `RTS_BP_PlayerController` → `GetPlayerTechs`.
- **`URadixRepairCellComponent`** owns the cell mesh component, the 0.5 s timer (weak-this lambda) and the
  placement. It stops on death and in `EndPlay`.

## Tools (`Source/Tools/FieldKits`)

- `setup_field_kit_repair_cell.py`: idempotent; steps `mesh effect icon buttons research techmap`.
  - `mesh` imports into a fresh asset only, never over an existing one.
  - The research step accepts the other kits' research components on the Reactor and only refuses a slot-12 clash.
  - `buttons` falls back to `T_TechIcon_InfantryKit` while the icon texture does not exist.
- `run_setup_field_kit_repair_cell.sh [own|shared|<steps>]` runs it headless. It holds
  `debuggame_build.lockdir`, and also `fieldkit_shared_assets.lockdir` for the shared steps, and waits for other
  DebugGame editors.
- `run_repair_cell_test.sh [dump|capture]` runs `UFieldKitRepairCellTestSubsystem` (`-FieldKitRepairCellValidate`)
  on RTS_ToCopySmall. It checks:
  - no cell before the research; the kit is in the controller's tech map and gets researched;
  - exactly one cell on each of the 20 variants and on a Pz II F built after the research, attached to that
    vehicle's own hull mesh: visible, the right mesh, no collision, no navigation effect, own bounds;
  - a repeated start adds no second cell;
  - the controls get no cell (Pz II H Flammpanzer, PzJäger I, Pz III M, Pz 38(t));
  - the Pz III J Commander (own self-repair) carries the cell and ends at or above 60 %;
  - after a hit to 24 %: no repair during the 10 s quiet time, then repair to exactly 60 % and never above;
  - a Puma hit at 84 % stays put;
  - a killed Pz II F is never repaired and its cell is hidden;
  - a Pz III J hit again while repairing waits another 10 s.
  - `dump` lists vehicle classes and every host's runtime meshes. `capture` renders three views per vehicle to
    `Saved/FieldKits/RepairCell/Capture`.
- `repair_cell/`: the Blender model, CPU preview and icon renders, the probes, the dump parser and the placement
  solver.
- `icons/compose_repair_cell_icon.py`: the three icon options (A was picked) plus a pick sheet.

## Known limits

- The cell is always rendered while the vehicle is alive, including in fog of war, like other hull parts.
- A gun traversed straight back and depressed below the angle in the table passes through the cell for that moment.
- The Flame Puma's cell is shrunk to 0.63 to fit under the flame projector.

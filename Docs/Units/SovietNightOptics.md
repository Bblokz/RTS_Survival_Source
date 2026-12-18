# Soviet night optics

The **Fedorov**, **SVT-40** and **Mosin sniper rifle** get a night scope with a phosphor green lamp.
The optic changes the look of the gun. Range, sight and accuracy stay the same.

| Gun | Example squad or soldier | Weapon Blueprint | Default mesh |
|---|---|---|---|
| Fedorov | Tucha-12T, `Rus_Squad_Fedrov` | `Fedrov/Rus_Weapon_Fedrov` | `SM_Rus_InfWeapon_Fedrov_Avotmat` |
| SVT-40 | `Rus_Squad_SVT`, Hazmat Engineers with the SVT | `SVT/Rus_Weapon_SVT` | `SM_Rus_InfWeapon_SVT-40` |
| Mosin sniper | `Rus_Inf_MosinSniper` | `Mosin/Rus_Weapon_MosinSniper` | `SM_InfWeapon_MosinScope` |

The weapon folders are under `/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/Russian`.
Each complete kit mesh sits beside its default mesh and adds `_Night` to the name. The ordinary Mosin keeps its own mesh.

## How to unlock it

When a Research Center (`BTX_RusResearchCenter`) finishes construction, its **owner** gets the optics for the
rest of that match. Soldiers already on the field switch over and new soldiers get them too. Losing the building
does not take them away. There is no research button, cost or technology entry.

- `ABuildingExpansion::OnFinishedExpansionConstruction` calls `UNightOpticsUnlockSubsystem::NotifyExpansionBuilt`.
  The world subsystem remembers which players finished a center.
- Each of the three weapons uses `FieldKitMeshUnlock = OwnerResearchCenter`, `FieldKitMeshTechnology = Tech_NONE`
  and its own `FieldKitMesh`. The weapon checks the squad when its owner is set and when the subsystem refreshes it.
- [German Zeiss optics](FieldKit_ZeissOptics.md) still use player research.

### Mission Blueprints

Use the **Field Kit | Night Optics** nodes to equip units without building a center.

- `UnlockNightOpticsForPlayer(WorldContextObject, Player)` equips all eligible squads of that player, including later
  arrivals. Use the owning player number on the RTS component. The world context comes from the mission.
- `UnlockNightOpticsForSquad(Squad)` takes the squad controller. Its soldiers and later reinforcements get the kit.
  Other squads of that player stay as they were.

## The green light

The textures and material instances live in `Russian/NightOptics`. Their parent materials live in
`German/ZeissOptics`. The setup saves only the Soviet assets.

| Mesh slot | Material |
|---|---|
| `WeaponAtlas` | Slot 0 of the default gun, with the original sockets copied to the mesh |
| `ZeissOptic` | `MI_SovietNightOptic_<Label>` inherits `M_ZeissOptic` |
| `ZeissIRLens` | `MI_SovietNightLens` inherits `M_ZeissIRLens` |
| `ZeissIRBeam` | `MI_SovietNightBeam` inherits `M_ZeissIRBeam` |

The labels are `Fedorov`, `SVT40` and `MosinSniper`. Each optic uses `T_SovietNightOptic_<Label>_BaseColor`
(sRGB) and `T_SovietNightOptic_<Label>_ORM` (linear masks). The lens and beam override `LampColor` with linear
RGB (0.10, 1.0, 0.22). The fake beam uses the same UV fade as Zeiss. The slung weapon can hide it by setting
`BeamIntensity` to zero.

## Tools and test

Run the scripts in `Source/Tools/WeaponOptics` with the DebugGame lock. Hold the shared field kit asset lock for setup too.

- `run_setup_soviet_night_optics.sh` copies `setup_soviet_night_optics.py` to `Saved/FieldKits` and runs it in
  a headless DebugGame editor. It reads the three `_Night.fbx` meshes and six PNGs from
  `Saved/ClaudeExports/WeaponOptics/final_soviet`.
  - The steps are `textures materials meshes weapons`. Pass step names to repeat only those steps.
  - Tune `LAMP_INTENSITY` (4) and `BEAM_INTENSITY` (0.25) at the top of the Python file and rerun `materials`.
  - The mesh step disables automatic collision and checks the gun section against the default for scale, offset
    and handedness. A mismatch fails setup before the weapons step.
  - Look for `SOVIET_NIGHT_SETUP RESULT PASS` in `Saved/FieldKits/SovietNightOpticsSetup.log`.
- `run_soviet_night_optics_test.sh` runs `-SovietNightOpticsValidate` on `RTS_ToCopySmall`.
  - Player 2 starts with all three default guns. For the sniper, the test fills a Mosin squad with
    `Rus_Inf_MosinSniper` soldiers before spawning finishes.
  - The real Research Center Blueprint starts and finishes construction. The test checks the night meshes and
    beam material on existing squads and a new SVT squad, then destroys the center and adds a Fedorov squad.
  - Player 1 keeps the Fedorov, FG 42 and StG 44 defaults. Player 3 keeps both Fedorov squads on defaults until
    the mission call equips just one.
  - Look for `RTS_SOVIET_NIGHT_OPTICS RESULT PASS n/m` in `Saved/FieldKits/SovietNightOpticsTest.log`.

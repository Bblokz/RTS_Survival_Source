# The Rotunda: HQ of Shield (Rails)

Player and enemy have it in place of the Keyhole Shed. Design: [ShieldRailHQ.md](ShieldRailHQ.md), Round 2, number 3.
Hall, door, exit track, stores and drop-off are those of the shed: [ShieldRailBuilt.md](ShieldRailBuilt.md), [ShieldRailStorage.md](ShieldRailStorage.md).

## What stands on it

| Part | Does |
|---|---|
| Derrick on the dome | Swings slowly with a load. While a building of this player goes up within 120 m, or a bay serves a unit, it turns faster and lowers its load over the yard and the bays. Only for show. |
| Bofors on the tall rear tower | The gun the HQ always had, base and turret moved together. |
| Hatch with sandbags on the low tower | Three hazmat soldiers with SVT-40 and one with a bazooka. They fight by themselves and are lost with the HQ. |
| Two places at the right side | One repair bay and one medical bay, bought in the Depot, tab Buildings. |

## The bays

- One of each per HQ. A bay goes straight onto its place; there is no placing step.
- The crane car makes it 1.6 times as fast. A base has one as soon as it has a track, so not before the first depot. Right click on the tile cancels it and gives everything back.
- A bay can be sold, and bought again after it was lost. When the HQ is destroyed, its bays go too.
- The enemy buys the repair bay and then the medical bay, once barracks and factory stand, with points that nothing else waits for.
- The enemy sends idle units within 80 m that are below 60 % health into a free bay (`SkirmishRailBayPatients`, not reviewed). Guns and squads
  that hold a post stay.

| Not reviewed by the owner | Player | Time | Enemy |
|---|---|---|---|
| Repair bay | 400 Radixite, 300 metal | 40 s | 14 points |
| Medical bay | 300 Radixite, 150 metal | 30 s | 10 points |

All numbers: Project Settings > Game > RTS Shield Rails.

## Code (`Buildings/ShieldRail/`)

| Part | Does |
|---|---|
| `AShieldRailShed` | Dresses the HQ on every machine, so a co-op guest needs no message for it. |
| `UShieldRailDerrick`, `FShieldRailDerrickMotion` | The moving crane, and its round as plain data. It stays between -100 and -40 degrees. |
| `ShieldRailHatch`, `UShieldRailHatchPost` | Adds the four soldiers when the HQ stands. The HQ Blueprint is shared with other Soviets, so they are not in it. |
| `ShieldRailHQBays` | The two places, and the way in for vehicles. |
| `UShieldRailHQBaysComponent` | Starts, cancels and loses bays, for player and enemy. |
| `IShieldRailHQBay` | What a bay can do with a unit. |

Model: `_AssetSource/ShieldRail/build_rotunda.py`, import `ue_import_rotunda.py`, menu rows `ue_add_bay_rows.py`.

## Look (2026-12-29)

Camouflage, bare concrete, shutters and sandbags of the HQ, the storage, the crane yard, the cart and the roundhouse have one master:
`ShieldRail/Materials/M_ShieldRail_Painted`. It paints a camouflage or a plain colour on concrete or steel and adds the wear: chips along
edges, water and rust runs from the upper edge down, rust at bolts, dust at the foot and on roofs, sun-bleached patches, a shade of its own
for every plate.

| Instance | Is | On |
|---|---|---|
| `MI_ShieldRail_DropCamo`, child `_RotundaCamo` | Shield camouflage on concrete | HQ, crane yard, roundhouse |
| `MI_ShieldRail_CamoSteel` | Shield camouflage on riveted steel; chips shine | cart, both crane trolleys, foot of the yard crane |
| `MI_ShieldRail_ShedCamo` | as `DropCamo`, other tiling (was red Forge camouflage) | storage bins of the HQ |
| `MI_ShieldRail_ShedConcrete`, child `_DropConcrete` | bare concrete with formwork joints | pillars, roofs, floors |
| `MI_ShieldRail_ShedDoor` | painted corrugated steel | shutters of HQ, roundhouse, 180 mm turret, B-4 mound |
| `MI_ShieldRail_Sandbag` | sacking | HQ |

- Values to change: `ChipAmount` (0 = none), `EdgeWear`, `RustAmount`, `RunAmount`, `FootAmount`, `DustAmount`, `Fade`, `PanelVariation`,
  `BareMetal` (1 = steel below the paint, 0 = concrete), `BareRoughness`. The old names `SandStrength` and `Metallic_Multiplier` do nothing here.
- Textures: `ShieldRail/Textures/T_RailPaint_*`. `_N` normal (DirectX), `_M`: R where paint chips first, G roughness, B rust, A dirt in joints.
  `Macro`: large clouds and water runs.
- The meshes have two extra UV channels: metres to the top and bottom edge of the face, and to its two sides. The chips and runs need them.
  **A new import of a mesh takes them away, and puts the concrete camouflage back on the steel parts: run `ue_apply.py` after it.**
- Files, in `_AssetSource/ShieldRail/Look/buildings/`: `bake.py` (textures), `painted.hlsl` (the shader), `inputs.py` (all values),
  `ue_build.py` (textures and master), `ue_apply.py` (instances and meshes), `ue_verify.py` (check), `preview.py` (a wall without the editor).

## Tests

- Rules and collision: `Tools/ShieldRail/run_shield_rail_tests.ps1` (`RTS.ShieldRail.Rotunda`, `RTS.ShieldRail.HQBays`).
- A match as player: `Tools/SkirmishAI/run_skirmish_ai.ps1 -Suite ShieldRailPlayer -RailMap SK_Greenhouse -RailBays`. It buys both bays
  through the menu, lets every soldier in the hatch fire, sends in a damaged tank and squad, sells one bay, loses the other, buys both
  again, and destroys the HQ. Without `-RailBays` the match also measures that the crane speeds up a bay.
- The enemy: `-Suite ShieldRails` also demands both bays, and that the AI sends a damaged tank and squad there by itself.

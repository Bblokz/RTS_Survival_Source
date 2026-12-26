# Stores and cranes of the rail HQ (Keyhole Shed)

The yard before the command block has stores for vehicle parts, radixite and metal, two harvester bays and two cranes.

| Part | Where |
|---|---|
| Code | `Buildings/ShieldRail/Storage/`; the shed (`AShieldRailShed`) keeps an `FShieldRailStorage` while the HQ stands |
| Numbers | `ShieldRailStorageLayout` and `_AssetSource/ShieldRail/build_storage.py`: change both |
| Settings | Project Settings > RTS Shield Rail Storage (extra storage, unreviewed; meshes) |
| Meshes | `Content/.../Buildings/ShieldRail/Storage/SM_RailStore_*`; trolley, rope and grab come from the German HQ |
| Paint | `MI_CraneTeam_RailStore`, an instance of the crane metal; colour in primitive data 4-7 |
| Import | `ue_import_storage.py` (`STORAGE_REDO=1` makes the meshes again) |
| Tests | `RTS.ShieldRail.Storage.*`; `-ShieldRailStorageValidate` on `RTS_ToCopySmall` |

- The station is an `AResourceUnloadStation` that the shed links to the HQ's drop-off, as the Soviet refinery does. The
  storage itself is that of the Soviet HQ (1000 / 500 / 250).
- No harvester carries vehicle parts. A small hoist lifts a crate from the pad beside the hall when they come in; the
  parts are stored before it moves.
- An AI's HQ stores nothing (its harvesters go to its refineries). It gets the same yard with still cranes and stores that
  look half full.
- The bays open vehicle lanes in the HQ's footprint. `PlaceBuilding` resets that footprint, so the shed tells the stores.
- Harvesters line up beyond the loop, at X 3150, and reverse over the track.

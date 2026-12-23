# Breakthrough Communication Center, Metal Vault, Gamma Facility and Airbase

The four Breakthrough buildings that stand on site instead of driving up as a truck (only the HQ is nomadic). They are still
`ANomadicVehicle` Blueprints, copied from the Strike buildings, with `bStartAsConvertedToBuilding` on: that keeps the
subtypes, costs, training, resource and aircraft logic. The Strike Blueprints are untouched.

Everything is made by `Tools/BreakthroughBuildings/ue_bf_four_blueprints.py` (headless, safe to rerun). Folder per building:
`/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/Breakthrough<Name>/`.

| Blueprint | Copied from | Attached on its sockets |
|---|---|---|
| `BF_CommCenter_Truck` | `Ger_CommunicationCenter_Truck` | `Attachment_BF_CommCenter_Array` on `BeamArray` (the antenna, turns at 5 degrees per second) |
| `BF_MetalVault_Truck` | `Ger_MetalVault_Truck` | Stock meshes at 10, 25, 50, 75 and 100 %; harvester crane `BP_BF_MetalVault_CraneStation` |
| `BF_GammaFacility_Truck` | `Ger_GammaFacility_Truck` | `Attachment_BF_GammaFacility_Dressing` on `Nav` (crystal core, lamps) |
| `BF_Airbase_Truck` | `Ger_Airbase_Truck` | `Attachment_BF_Airbase_Dressing` on `Nav` (bombs, field supply, lamps), radar, two banners; dome `SK_BF_Airbase_Dome` |

- **No baked deploy:** `DeployAnimationData` is None, the Strike data shows the Strike meshes. The mesh simply stands during the build time.
- **Death:** `BP_OnUnitDies` plays smoke and sound and removes the actor. The Strike truck wreck nodes are still in the graph, unwired.

## Shell holes
Each Blueprint has a `WallHoleDamage` component (`UWallHoleDamageComponent`, no grid). Holes go through the concrete, trim, team paint and,
on the Gamma Facility, the solar panels. The other slots (vault floor, crane steel, electric parts, ochre shells, glass) stay whole, and so do the
attached parts, the crane and the dome. How the hits get there is in `Docs/Environment/WallChunkDamage.md`, "Nomadic buildings".

## Test
`Tools/BreakthroughBuildings/run_holes_test.sh <log>` runs `-NomadicHolesValidate` (`Units/Tanks/WheeledTank/BaseTruck/Tests/NomadicHolesTestSubsystem`)
without a graphics card: every building is spawned with a yaw of 90 and hit through `TakeDamage`.

## Open
- Vehicle parts have no drop pose in `ASkeletalCraneUnloadStation`; the crane only unloads metal to a store.
- No faction entry and no unit card uses these Blueprints yet.

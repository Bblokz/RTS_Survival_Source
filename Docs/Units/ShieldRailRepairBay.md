# Shield rail base: repair bay "Roll-over rings"

Built 2026-12-26 from R1 of `Saved/Concepts/ShieldRailHQ2`. It stands on the plate of the HQ, at the place in `ShieldRailHQBays`.
**(u)** marks a number nobody has reviewed. They are in `UShieldRailRepairSettings` (Project Settings > RTS Shield Rail Repair Bay).

## What it does

| Order | What happens |
|---|---|
| 1 | The player right-clicks the bay with damaged vehicles, or an idle damaged vehicle stands within 16 m of the way in (u) |
| 2 | The vehicle drives to the place beyond the track and turns its nose outwards |
| 3 | The bay reverses it over the track and the ramp into the cradle. Six clamps close |
| 4 | The two rings roll it 48 degrees. The work stand and the low trolley come to it. They weld: 30 health per second (u) |
| 5 | Men back, rings back, clamps open. The vehicle drives out level and goes aside |

- The real vehicle is rolled, not a copy.
- One at a time. The others wait beside the way in, clear of the track.
- It also repairs broken modules. When nothing gets better for 8 s (u) the vehicle leaves.
- Too long, wide or high for the rings: repaired where it stands, beyond the track, with 20 health per second (u). The largest hull is 825 x 456 x 425 cm.
- A vehicle that is on its way is given up when it has not got on for 45 s, or after 10 minutes (u).
- After another order a vehicle does not come back by itself for 20 s (u).
- A waiting vehicle that the game sends aside for another one keeps its place in the row when it drives back to where it stood. If it stays aside, that cannot be told from a short order of the player: the bay lets it go, and it may come back by itself after those 20 s.
- Refused with a text on screen: not damaged, dug in, in tow, bay not finished.

## When something comes in between

| Event | Result |
|---|---|
| Frozen by the enemy | It is let out and stands there until it thaws; then it may come back by itself |
| Another order, or stop | Everything goes back in order, the vehicle drives out and then follows the order. At most about 20 s |
| The vehicle dies | Its wreck lies beside the way in, so the bay stays free. The rings go back empty |
| The bay is destroyed or sold, or the HQ is lost | The vehicle stands level on free ground before the bay at once |

## Code (`Buildings/ShieldRail/RepairBay`)

- `FShieldRailRepairCycle`: the movements. Knows nothing of the world; unit tests break it off at every moment.
- `FShieldRailRepairPath`: where a vehicle stands at each point of the way, over ground, ramp and cradle, and in the rings.
- `FShieldRailRepairHold`: **the only code that takes a vehicle over.** Chassis anchored (as for a bridge layer), turrets asleep, orders on hold. `Release` gives everything back.
- `UShieldRailRepairBayComponent`: who comes, who waits, the repair. It is on the Blueprint `Rus_Bxp_RailRepairBay`.
- `FShieldRailRepairRig`: the moving meshes, sparks and sound. At rest in a menu or while it is built the bay is one mesh (`SM_RailRepair_Whole`).
- **Sizes stand in `ShieldRailRepairLayout.h` and in `_AssetSource/ShieldRail/RepairBay/build_repair_bay.py`. Change both together.**

How another order is noticed: while the vehicle is held, the bay's own turn order and the drive aside wait in its queue. When something else is in front, or nothing, somebody
gave it another order or stopped it. A plain turn order from the player looks the same; the vehicle then follows it after the repair.

From the harvesters: the guided slide into the bay (`UHarvester::TickDockAlignment`) is the model for the drive in. Their unload station itself is not reused, because it
belongs to cargo and cranes.

## Right click on a bay (both bays of the HQ)

`ACPPController::IssueCommandWithBayOrders` asks `FShieldRailHQBayOrders` whether the clicked building has a component with `IShieldRailHQBay`. If not, nothing changes. If it has,
each selected unit is offered to it; the rest of the selection gets the ordinary command. With Shift held the click is an ordinary order.

The mesh of the bay is solid only at its sides. An invisible floor over the whole place blocks the line of sight of the cursor (`ECC_Visibility`) and nothing else; a click on
a tank in the rings meets the tank. The selection box of the building has no collision: its profile would stop every soldier.

In a co-op match the bay works on the host. A guest's click on it is an ordinary order to go there; a damaged vehicle that then stands before the bay goes in by itself.

## Tests

- `RTS.ShieldRail.RepairBay.*`: unit tests.
- `Tools/ShieldRail/run_shield_rail_repair_test.ps1`: a match with the bay on the HQ, broken off in every phase. `-Fleet`: every Soviet vehicle once. `-Shots`: pictures.

## Look (2026-12-29)

Materials, edge data and how to rebuild: see *Look* in [ShieldRailMagazine](ShieldRailMagazine.md). Here:

- The camouflaged parts (rings, cradle, clamps, stand, cabin) are painted steel: `MI_RailRepair_CamoArmor`, in place of the concrete camouflage
  `MI_ShieldRail_DropCamo`. The concrete is `MI_RailMag_Concrete`. Slot names did not change.

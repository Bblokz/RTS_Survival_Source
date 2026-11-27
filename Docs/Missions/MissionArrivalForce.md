# Mission arrival force (opening HQ + columns)

A mission's opening force instead of the player profile's start units: the HQ truck spawns and deploys at once, and per
faction a list of units drives in from map-edge entry points to spots round the HQ. First used on Ger_Berlin
(`DA_Berlin_ArrivalForce`, BerlinMissionScripting.md section 15). Built 2026-11-26.

## Setup

1. Turn on `DoNotLoadProfileUnits` on the map's `RTS_PLayerStart`. Without it the profile's HQ is taken over (no second
   HQ, no second profile start) but the profile's start units still spawn.
2. Make a `UMissionArrivalForceData` asset next to the map:
   - **HQ:** `bSpawnHQ`, `HQLocation` (z 0 = traced), `HQYaw`, `bDeployHQAtOnce`.
   - **Columns:** `EntryPoints` (spawn location, gather location, start delay), `SpawnIntervalSeconds`,
     `SpawnSideOffset` (units appear alternately left and right of the entry point), `SlotSpacing`, `SlotsPerRow`.
   - **Units:** `StrikeDivisionUnits` and `OtherFactionUnits` (Breakthrough and every other faction). Each line: a
     vehicle or squad picker, an optional `ExactClass` (a unit variant Blueprint, e.g. `Ger_Vehicle_JagdPanzerIV70_Siege`;
     empty = the player's own variant pick), `Count`, `EntryPointIndex`.
3. In the first stage's `BP_OnMissionStart`: `StartArrivalForce(Asset)` (on `UMissionBase`; runs
   `UMissionArrivalForceSubsystem::StartArrivalForce`, once per world).

## What happens

- The HQ spawns for player 1, is registered (`RegisterPlayerHQ`) and gets the profile start (`MissionOnHqSpawned`, no
  bonus: start resources and HQ cards). Half a second later it gets `CreateBuildingAtLocation` on its own spot.
- Unit k of a column spawns at `StartDelaySeconds + k * SpawnIntervalSeconds`, facing its gather point, and moves to
  slot k: rows of `SlotsPerRow` across the drive direction, filling backwards from the gather point. Squads wait until
  every soldier has spawned (up to 15 s).
- Harvesters (units with a `UHarvester`) also drive to their slot, then get `HarvestResource` on the nearest Radixite
  once the HQ (their drop-off) has finished deploying.
- Log lines: `RTS_ARRIVAL start <asset>, faction <n>` and `RTS_ARRIVAL HQ deployed, <n> harvesters start`.

## Notes

- Keep gather spots and slots off the HQ footprint: the scripted deploy does not push units off it.
- With profile units off, the player controller no longer reports a missing HQ at the start
  (`bM_IsHQDeliveredAfterStart`).
- Code: `Missions/ArrivalForce/` (`MissionArrivalForceData`, `MissionArrivalForceSubsystem`); builder
  `Tools/BerlinMap/mission/build_arrival_force.py`; PIE check `pie_arrival_force_check.py`.

# Vehicle nav footprints: keeping tanks out of bases

Tanks drove through deployed nomadic buildings, building expansions (BXPs), socket expansions such as the HQ flak
platform, and field defences. This page explains what now keeps them out, where trained units and harvesters are let
through, and how to stress-test a base headless.

## Why vehicles went through buildings

- The navmesh uses `RuntimeGeneration=DynamicModifiersOnly`. Deployed buildings and placed BXPs are not geometry the
  navmesh is rebuilt from. Many of them changed nothing on the vehicle navmeshes, and the hand-placed nav blockers on
  the nomadic HQ covered only part of the building.
- Tank paths call `SetIgnoreInvalidation`. A building that appeared after the path was planned did not cause a repath.
- `UTrackPathFollowingComponent` steers straight at the next path point. A vehicle that avoidance or a collision
  pushed 4–8 m off its path drove a straight line to that point, through whatever stood between.

## How it works now

### Footprint component

`URTSVehicleNavFootprintComponent` (`Navigation/VehicleNavFootprint/`) is a `UNavModifierComponent`.

1. It takes the ground-level simple collision of its source meshes (pieces whose bottom is at most 300 cm above the
   ground).
2. It builds convex pieces and pads them by **130 cm**. The padding exists because a hull reaches further than its
   navmesh agent radius: a Tiger's corners are about 380 cm from its centre, but the heavy agent radius is 200 cm.
3. It cuts **keep-clear lanes** out of the pieces. A lane is plain open ground at normal cost for every agent: training
   exits, the drop-off point, the unload crane's overflow point and every unload bay. (Until 2026-12-03 training and
   drop-off lanes were a costly area, cost 50; it lay over the HQ's unload bays and kept harvesters out, so it was
   removed.)
4. It marks the result as `UNavArea_RTSVehicleBlocked`. That area is Null for every agent with a radius over 80 cm (the
   LightTank, MediumTank and HeavyTank navmeshes) and Obstacle for infantry, so infantry still walk around buildings
   as before.

When it is turned on, `URTSVehicleNavFootprintSubsystem` repaths every moving vehicle whose remaining path crosses the
new footprint. It does this at 0.6 s and again at 2 s, to cover the navmesh tile rebuild.

### Who turns it on

| Owner | Hook | Lanes |
|---|---|---|
| Nomadic building (HQ, factory, barracks, refinery, metal depot, Breakthrough HQ, …) | `FNomadicVehicleNavFootprint` from `ANomadicVehicle` deploy and pack-up | Training lane: spawn socket to rally point. If the rally point lies inside the mesh bounds, a second lane runs from it to the nearest side. The drop-off point and the crane's overflow point to the nearest side, and each unload bay of `M_UnloadStationClass` (read from the class defaults, because the crane spawns after the footprint): 660 cm wide, from 300 cm behind the bay's pick point to 600 cm past its approach point. |
| Building expansion, socket expansion, field defence | `FBuildingExpansionNavFootprint::EnableOnPlacement` / `RefreshAfterMeshChange` | Inherits the owner building's lanes, so an expansion never closes a training exit |
| Parachuted building (field workshop, bunker drop) | `UGA_BuildingParachuteDrop::SetExpansionAirborne` calls `RefreshAfterMeshChange` on landing (2026-12-24). The footprint made in the aircraft has no pieces, because every mesh is more than 300 cm above the ground, and it does not follow the owner's moves; until then vehicles drove through every dropped building. Landing also has to call `SetNavigationRelevancy(true)` on nav modifiers: `SetCanEverAffectNavigation(false)` in the air clears the flag they report, and switching it back on does not restore it. The field workshop also adds its welder cranes (`IncludeAttachedActors`, 2026-12-24), which stand outside the building mesh. Known problem: a tank that cuts a corner into the padding beside the workshop can turn back and forth there for up to 20 s until the unstuck teleport frees it (1 of 3 runs of `-FieldWorkshopValidate` with the cranes included, check `tank_does_not_get_stuck_on_workshop`); not yet explained | None |
| Truck (undeployed nomadic) | none: the footprint is off | — |

The hand-placed nav blockers on the nomadic HQ are still in place, but the footprint now blocks vehicles from the
whole building; the blockers are no longer what keeps vehicles out.

### Driving changes (`UTrackPathFollowingComponent`)

Every vehicle whose AI controller derives from `AAITrackTank` uses this path following, including nomadic trucks
(`AAINomadicVehicle`). Harvesters drive with it too. The changes therefore apply on every map.

- **Line check to the next path point.** Every 0.25 s the vehicle raycasts its own navmesh from where it stands to
  the point it steers at. If the line is blocked, it gets a new path from its current location, at most once per second
  (`TryRepathWhenLineToTargetLeavesNavMesh`). This is the fix for vehicles that were pushed off their path.
- **Corners are accepted only when the next line is clear.** The tank Blueprints set
  `VehiclePathPointAcceptanceRadius` to 400 cm (the C++ default is 50). A tank counted a corner as reached from 4 m
  away and steered straight at the next point, across the building it was bending round. `HasReachedCurrentTarget`
  now accepts a corner early only when the line from the vehicle to the next point stays on its navmesh, or when the
  vehicle is within 150 cm of the corner.
- **Speed is capped near the navmesh edge.** `CapSpeedByNavMeshAhead` limits the speed to 1.2 × the free navmesh
  distance along the heading, never below 100 cm/s. It applies only when the hull points more than 15° away from
  where it wants to go and that edge comes before the point it steers at. A tank that overshoots a corner slows down and turns before its centre leaves the navmesh.
- **A new path is followed from the start.** The engine resumes a replaced path where the old segment's navmesh
  polygons recur. On open ground those polygons are large, so a repath could resume two corners further on, and the
  tank cut both corners through a building. `DetermineStartingPathPoint` now starts at point 0, or at point 1 when
  the vehicle is nearer to it.
- **Off the navmesh, back onto it.** Every 0.25 s the vehicle checks whether its centre is still on its own navmesh,
  within 40 cm. If it was shoved or drifted off, it steers at 200 cm/s or less to a point 150 cm past the nearest
  navmesh along its way (`SteerBackOntoNavMesh`). It does not drive on at speed or pivot in a building's padding.
- **No shoving another vehicle into a building.** Building meshes are not solid to driving hulls: the nomadic
  building mesh is QueryOnly once deployed. A vehicle that leans on a wedged vehicle therefore stops pushing when that
  vehicle has less than 200 cm of navmesh behind it, and backs off instead (`GetWouldPushBlockerOffNavMesh`). While
  backing off, a vehicle needs navmesh behind it for 0.6 s at its current speed.
- **Avoidance push stays on the navmesh.** The lateral push that avoidance adds is probed on the vehicle's navmesh. A
  push towards a building flips to the other side or drops to zero (`KeepPushOnNavMesh`). Backing off also checks the
  navmesh behind the vehicle.
- **Unstuck moves stay on the navmesh.** `GetUnstuckLocation` used to pick a spot 300 cm to the side, checked only
  with a visibility trace, so it could pick a spot inside a building. It now takes a side or back spot only when
  that spot can be reached on the vehicle's navmesh. A vehicle off its navmesh is sent to the nearest navmesh point.
- **Unstuck teleport and free-spot search use the vehicle's own navmesh.** On the infantry navmesh a building is
  walkable, so these could put a vehicle inside one.
- **Deployed nomadic buildings are not vehicles for avoidance.** Their truck has no collision once deployed.
  `URTSVehicleAvoidanceSubsystem` skips them, so vehicles no longer wait for or flock around a building's hidden truck.

## Stress test

`-VehicleBaseNavValidate` (`Navigation/VehicleNavFootprint/Tests/VehicleBaseNavTestSubsystem`, map-test builds only)
builds a base on an open flat area of `UT_Nomadics`:

- Buildings: HQ, refinery, barracks, Breakthrough HQ (yawed 45°), and a medium tank factory that deploys while the
  fleet is driving.
- Expansions: the HQ flak platform on socket 0.
- Field defences: a Flak 88 pit and a Flak 88 bunker.

Then:

- **Static checks.** Every footprint piece is off all three vehicle navmeshes. Nine routes per agent have complete
  paths that stay an agent radius clear of every building. Training spawns, training exits and rally points connect
  to open ground, and the harvester reaches the drop-off.
- **Fleet.** 18 tanks (Panzer 38(t), Panzer IV H, Tiger H1, Panzer II F, Panther G), two per route, cross the base. The
  clip oracle overlaps each hull box (shrunk by 120/80/40/0 cm) against every building mesh. A hull 40 cm or more
  inside a building fails the test.
- **Trained units.** Tanks are trained from the HQ, the Breakthrough HQ and the factory. Each must leave its building
  and drive to open ground.
- **Every expansion class.** Every Blueprint under `/Game/RTS_Survival/Blueprints` whose native parent is
  `ABuildingExpansion` (expansions, socket expansions, pits, bunkers) is loaded. Its building mesh is stood on flat
  ground, and its footprint must have at least one piece. A mesh modelled more than 300 cm above its origin stands on
  its owner (the Communications Center's requisition office), so it is listed as `raised_on_owner` and skipped. A
  footprint that covers less than 30% of the mesh bounds is
  listed as `low_coverage`, which does not fail the test. Nomadic buildings get their building mesh at runtime, so only
  the five in the base are checked.
- **HQ pack-up.** After the fleet run, the HQ with its flak platform packs up. The platform must be gone, the HQ
  footprint must be off, and the ground both blocked must be open again on all three vehicle navmeshes. Probes within
  450 cm of a building still standing are skipped.
- **Unload bays.** The base has a metal depot as well. For every bay of the HQ, refinery and metal depot cranes,
  points every 100 cm from the pick point to 200 cm past the approach distance must lie on the light and medium
  navmeshes at the default area cost (`unload_bay_open_ground`).
- **Harvest loop.** Four Panzer I harvesters work fields outside the base (two for the HQ's two bays, one each for the
  refinery and the metal depot) at 2x time dilation. Each must unload at a crane twice, harvesting in between
  (`harvester_unloaded_and_went_back_to_harvest`), use the crane of the building nearest its field, never need an
  unstuck move, and keep its hull out of buildings except in the bay. Every crane must unload a harvester.

Run it (DebugGame editor build, headless):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Source/Tools/VehicleBaseNav/run_vehicle_base_nav_test.ps1 -Log D:/UE5Projects/RTS_Survival/Saved/VehicleBaseNavTest/run.log
```

Options: `-Map`, `-At "X,Y"` (base anchor), `-TimeoutMinutes`. The log prefix is `RTS_VEHICLE_BASE_NAV`. When a hull
clips, a `clip` line reports the vehicle's speed, yaw, avoidance mode and push, its distance off its path, the path
points and the steering target.

## Adding a new building type

- A nomadic building or a BXP gets its footprint automatically from its building mesh's simple collision. A mesh
  with no simple collision falls back to its bounds box. A mesh whose simple collision all starts more than 300 cm
  above the ground blocks nothing: give it a ground-level collision element. The stress test's expansion sweep fails
  such a BXP by name.
- If units must drive through part of the mesh, place the spawn and rally sockets. The training lane is cut from them.

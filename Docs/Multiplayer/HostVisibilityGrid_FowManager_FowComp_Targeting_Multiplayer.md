# Host CPU visibility grid: AFowManager, UFowComp, targeting (phase 1 part 4, steps 1-4)

Date: 2026-12-17. Paths relative to `Source/RTS_Survival/`. Background: `FowManager_FowComp_Visibility_Multiplayer.md`
(option A), `HostModel_Design_Multiplayer.md`.
Status: built as a shadow system. Nothing in gameplay reads the grid. Not compiled or run when this note was written.

## How fog works today
- One `AFowManager` (`FOWSystem/FowManager/FowManager.h/.cpp`) keeps two lists: `M_ActiveFowComponents` (give player 1
  vision) and `M_PassiveFowComponents` (hidden and shown by player 1's fog; those with behaviour
  `Fow_PassiveEnemyVision` and a radius also give "the enemy" vision).
- `UFowComp` (`FOWSystem/FowComponent/FowComp.h/.cpp`) holds `VisionRadius` and an `EFowBehaviour`. The behaviour is
  picked by the caller of `StartFow` with "owner == 1" and swapped on an owner change (`OnOwnerOwningPlayerChanged`).
- Vision is a circle on the ground: radius only, XY only, no line of sight.
- The manager ticks every 0.1 s on the game thread, sends positions and radii to Niagara and gets the answers back some
  frames later (`ReceiveParticleData_Implementation`). That needs a renderer.
- Results: `UFowComp::OnFowVisibilityUpdated` hides or shows AI-side actors (`SetActorHiddenInGame`, tag
  `IsHiddenByFog`) and tags player-1 units `IsInEnemyVision`.
- `MapExtent` is half the side of the square map, set per map in the fog manager Blueprint; the manager's actor
  location is the map centre.

## Who reads it in gameplay
`RTSIsVisibleTarget`, `RTSIsVisibleTargetOfOwner`, `RTSGetVisibleToMask` in `Utils/FunctionLibary.cpp` (about 376-466):
a human viewer sees what is not hidden; all AI players share one view (the `IsInEnemyVision` tag) and always see each
other. Also `RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.cpp:191` and the spies ability. None of these
were changed.

## What was added
| Piece | Where | What it is |
| --- | --- | --- |
| `FRTSVisibilityGrid`, `FRTSVisionSource` | `Game/Players/Visibility/RTSVisibilityGrid.h/.cpp` | Plain square grid, one byte per cell, low 4 bits = `FRTSPlayers::GetPlayerBit`. `Init`, `Clear`, `StampCircle`, `GetMaskAtLocation` (0 off the map). A cell is covered when its centre lies within the radius. Default 256 x 256 cells |
| Vision owner | `UFowComp::GetVisionOwner`, `SetVisionOwner`, `GetIsVisionSource` | Cached owner index of the player that sees through the component |
| Source list | `AFowManager::AppendVisionSources` (const) | Appends location, radius and owner of every participant that gives vision |
| `URTSHostVisibilitySubsystem` | `Game/Players/Visibility/RTSHostVisibilitySubsystem.h/.cpp` | Dormant world subsystem; when active it rebuilds the grid every 0.2 s and answers queries |
| Tests | `Game/Players/Visibility/Tests/` | Automation tests `RTS.Visibility.Grid.*`, map tests `-HostVisibilityGridValidate` and `-HostVisibilityGridCompare` |

### Vision owner rule
- Read from the owning actor (`FRTSPlayers::GetOwningPlayerOfActor`, which also asks parent actors) each time the
  component joins the fog, and written again on every owner change of the actor's RTS component.
- When that gives no player 1-4 (no RTS component, neutral owner 0, unset owner 222) the behaviour decides:
  `Fow_Active` -> player 1, anything else -> `RTSPlayers::FirstAIPlayer` (2). This is what the fog on screen does today.
- `SetVisionOwner(Player)` overrides the actor for good. Nothing calls it yet.
- A source is: radius > 0 and behaviour `Fow_Active` or `Fow_PassiveEnemyVision`. Plain `Fow_Passive` gives nobody
  vision, as today.

Ownerless sources and what they get:

| Source | Behaviour | Vision owner |
| --- | --- | --- |
| `APlayerStartLocation`, `ASurvivalStartLocation` | Active | 1 |
| Ore heap station while neutral (owner 0) | Active | 1 |
| Global ability vision bubble, flare projectile, glider delivery of player 1 | Active | 1 |
| The same three of an AI player | PassiveEnemyVision | 2, also when player 3 or 4 fired it (needs `SetVisionOwner` at those call sites; files of other sessions, not touched) |
| Enemy ammo bearer route | Passive | not a source |

### Subsystem
- Created for every world like the other subsystems in `Game/Players`, with empty arrays. `OnWorldBeginPlay` reads a
  cached command-line flag; without the switch nothing else happens: no cells, no timer, no tick.
- Active: a looping 0.2 s timer on the game thread. Each call finds the fog manager if it has none
  (`FRTS_Statics::GetFowManager`), sizes both grids from the manager's location and `MapExtent` once, then: clear the
  build grid, stamp every source with its owner's bit, swap build and published.
- Queries (const, read the published grid): `GetIsActive`, `GetMaskAtLocation(FVector)`,
  `GetIsLocationVisibleToPlayer(FVector, Player)` (ORs allies through `FRTSPlayers::GetFriendlyMask`),
  `GetSourceCount`, `GetRebuildCount`, `GetLastRebuildMicroseconds`, `GetMaxRebuildMicroseconds`,
  `GetTotalRebuildMicroseconds`, `GetCellSize`.
- `URTSHostVisibilitySubsystem::GetIfActive(WorldContext)` returns null after one counter test when no grid is active.
- The place where a host turns the grid on for a second human is marked in `OnWorldBeginPlay`.

## Single-player cost (no switch)
- `UFowComp`: one `int32` and one `bool` more per component. One owner lookup each time a component joins the fog,
  only on maps with a fog manager (unit base classes: up to three casts and a pointer read; other actors: one
  component search per actor in the parent chain). One integer write per owner change. No per-tick work.
- `AFowManager`: one function nobody calls. No new state.
- `URTSHostVisibilitySubsystem`: one small object per world, one virtual call at world begin play. No allocation of
  cells, no timer.
- Test subsystems are not created without their switch and are stubs in Shipping.
- With the grid on: 2 x 64 KiB of cells, and per rebuild one pass over the fog participants plus the stamping. The
  compare test prints the measured rebuild time.

## Switches
| Switch | Effect |
| --- | --- |
| `-HostVisibilityGrid` | Turns the grid on. Nothing reads it |
| `-HostVisibilityGridValidate` | Grid on, plus the validation test. Map RTS_ToCopySmall, `-game`; meant to run under `-nullrhi` too. Quits by itself. Not in Shipping |
| `-HostVisibilityGridCompare` | Grid on, plus the shadow comparison. Any map, needs a renderer (`-RenderOffscreen`). Does not start or quit the game: combine it with a scenario that plays, or play by hand. Not in Shipping |

Automation tests (editor): `RTS.Visibility.Grid.InsideOutsideEdge`, `.OutsideMap`, `.TwoPlayersOverlap`,
`.RadiusSmallerThanCell`, `.Clear`.

### Reading `-HostVisibilityGridValidate`
- `RTS_HOST_VIS_TEST CHECK PASS|FAIL <name> <details>`: `grid_active`, per tank (`player_`, `enemy_`) `vision_owner`,
  `own_spot_seen`, `seen_at_half_radius`, `unseen_at_one_and_a_half_radius`, `half_radius_visible_to_owner_query`;
  `off_map_unseen`, `far_point_unseen`, `player_moved_new_spot_seen`, `player_moved_old_spot_unseen`,
  `player_destroyed_spot_unseen`.
- `RTS_HOST_VIS_TEST SETUP FAIL <reason>`: the check could not be made; counts as failed. `no_fog_manager` = the map
  has none. `tank_fog_sources_not_registered` = the tanks never joined the fog within 90 s (if this shows only under
  `-nullrhi`: the fog manager dropped its lists without Niagara, see `AFowManager::OnInvalidNiagaraDraw`).
  `..._covered_by_other_source` = another vision circle of the same player covers the spot the check needs.
- `RTS_HOST_VIS_TEST RESULT PASS|FAIL passed=N failed=M`, then the process exits.
- Probe spots are picked against the fog manager's own source list, so the map's start location and units do not
  spoil the checks.

### Reading `-HostVisibilityGridCompare`
Every 10 game seconds and when the world ends:
`RTS_HOST_VIS_COMPARE samples=.. match=.. edge=.. stale=.. gross=.. sources=.. rebuild_us_avg=.. rebuild_us_max=..`
- One sample = one fog participant in one of the once-per-second passes.
- Passive participants (hidden and shown by the fog; skipped while hidden for another reason): "not hidden" against
  "the grid has a bit of player 1 or an ally at its spot".
- Active participants (player 1's): tag `IsInEnemyVision` against "the grid has a bit of another player".
- `edge`: the unit is within 1.5 cells + 200 cm of the rim of the deciding circle (the circle of the viewing side it
  lies deepest in, or, outside all, the nearest one).
- `stale`: the unit or the deciding source joined the fog or moved more than a cell in the last 5 s.
- `gross`: everything else. The first 20 get a line
  `RTS_HOST_VIS_COMPARE GROSS actor=.. owner=.. vision_owner=.. kind=passive|active hidden=.. enemy_vision_tag=..
  mask=.. fog_seen=.. grid_seen=.. nearest_source=.. nearest_source_distance=.. nearest_source_radius=..`.
- Expected sources of gross lines: the GPU reveal radius differing from `VisionRadius` (decision 2), allies' vision in
  team games (the fog on screen ignores it, decision 4), vision bubbles of AI players 3-4, a fog readback that hangs.

## Later steps
1. Multiplayer-only reads in `RTSIsVisibleTarget`, `RTSIsVisibleTargetOfOwner`, `RTSGetVisibleToMask`,
   `RTSTargetAcquisition.cpp:191` and the spies ability: when `GetIfActive` returns a grid, the answer for a human
   viewer other than the local one comes from the grid. Single player keeps the current path.
2. Turn the grid on from player registration instead of the command line.
3. Phase 2: hiding moves off the replicated `bHidden`; each client hides locally; the host sends a client only what
   that player's mask shows.

## Open owner decisions
1. What do AI players use while the grid is active: keep the GPU tag, a shared union from the grid, or an own view
   per AI player?
2. Which edge rule if the GPU reveal radius differs from `VisionRadius`: plain radius, a calibrated factor, or a
   conservative rule?
3. Knockdown and vehicle crush skip fog-hidden soldiers: leave it, fix it for multiplayer only, or fix it in single
   player too?
4. Allied vision in co-op: should the host's own fog picture show what its allies see?

# P2 • Soviet command in Coop_Berlin

## Runtime

The released listen host owns a shared FCoopEnemyPolicy for one match. Start validates the frozen setup, enemy seat, map, required services and source identities before deferred controller initialization. The policy preselects a weighted personality option, uses Shield and Normal build focus, starts one HQ and orders the Soviet opening through the training bank and existing trainers. Harvesters keep their authored opening. A cached pointer enables Enemy hooks in the single playing world. Stop removes manager listeners and destroys the controller. Guests consume host state through P1 and M2.

The host calls BeginStep with absolute released play milliseconds and a simulation tick. It updates live HQs, advances the latched phase on the next tick, checks claims, dispatches jobs and tracks rail progress. EndStep checks runners before the eight-minute exception, retries quarantined handoffs and publishes rail changes. A hold preserves this object. The S7 world hold must also pause native timers and defer gameplay callbacks.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Use one deferred skirmish controller in slot 3 throughout the match | Component initialization and purchases need the frozen options from release | Swapping controllers or activating standalone skirmish |
| Bind scripted units and paid jobs by ticket and canonical group | Sharing a player index grants no command rights and partial delivery can cross discovery | Recruiting all Soviet actors |
| Keep home army CV and pressure in separate ledgers | A defending unit costs army CV while only an offensive commitment consumes attack headroom | Multiplying pressure by economy bonuses |
| Keep script compositions immutable through deferral | Fixed CV and sector assignments allow an exact paired subset and prevent rerolls | Dropping a blocked wave or admitting one side first |
| Submit one-shot wave requests with movement held until both shares are ready | Native supply and spawn handling can complete synchronously or in either order | Independent repeating spawners |
| Preserve the original alarm fact across the phase change | Mission cues and reconnect need the same cause and time | Reconstructing the alarm from current vision |
| Feed both managers and the accepted S4 execution | The baseline ability ownership test can omit seat 2 and retries can repeat input | Discovery from preview or sight |
| Use callbacks in CoopEnemySources.h for the shared contracts | The scratch baseline predates the parallel implementations | Duplicating the stage graph, resolver or protocol |

## Authority and limits

- While Undetected, construction, paid production, local paths and patrol ownership are checked in Enemy. The bank clamps to 40. The home limit rises in two-minute steps until minute eight. The armament budget includes existing armed sites and mounts. The AI has no start search, supply assault or outbound strike in this phase.
- ArmWatch uses owner 3 and the supplied fallback settings. A living runner at the forecourt, a surviving runner after 150 seconds or an accepted matching aircraft strip latches AlarmRaised. The 480-second check chooses by CV difference, route length and ID. A single surviving group can split. Alarm processing takes precedence.
- Handoff fences patrol claims before native release, clears fallback state, removes old formation, retreat and direct control membership, and tries direct registration under a ticket. Late deliveries follow the same path. Attacks and fixed posts remain independent. Advancing or engaged transfers cost pressure immediately.
- ActiveWar drops the home ceiling. Pressure increases at 240, 480 and 720 seconds after alarm. Script reservations look ahead 30 seconds in due order with rail, sortie, muster and repeat as tie breakers. The subset search retains both sectors in a deferred remainder and applies the 60% sector limit until one HQ remains. Charges survive order changes. Death, cancellation, exit, effect end or confirmed home idle releases them. Global abilities use OnGlobalAbilityEnded. Cold Mortar retains its ticket through the later of final thaw and iced-ground expiry.
- P2 manages three ground patrols, pad flights, factory repeat, runway, muster and counterattack departures. P3 supplies compositions, loaded class exceptions, CV and transport capacities. P1 owns preparation, objective clearance, durable phase and cues. P4 owns the HQ lifecycle and camera. P5 owns content validation and the copied map.

## Attackers that stand still

Read `COOP_ENEMY` in the host log after a match. `stood` reports every stop longer than 20 seconds that has ended, with its length and the number of orders it took. `sent on` and `rescue` report the help a unit got.

| Cause | Where | Remedy |
| --- | --- | --- |
| A column waited at each route point for all its members | Rail groups | `CoopRouteWork`: every unit has its own reachable spot, and the column moves on after 25 s |
| Two of every three battalion tanks appeared in the harbour basin (Z -470). `GetNextSpawnLocation` spreads them 4.5 m, the quay edge is 0.9 m from the spawn point, and the river bed ends dead under the Moltke bridge at (16340,-12616) | Heavy tank battalion | `FCoopVehicleRescue::FindMusterSpawn` takes only free places with a full heavy-tank path to the muster. `RTS.Coop.BerlinMap.SavedLevel` checks four spawns |
| The battalion waited for tanks that never came | Heavy tank battalion | `CoopMuster.cpp`: it leaves after its wait |
| A tank held a valid order but did not drive, most likely behind another vehicle. A new order restarted the vehicle's own wait, so its own rescue never ran. The blocker was not identified | Rail tanks | `FCoopVehicleRescue::Free` after 45 s: out of a dead end, or 8 to 30 m further along its path |

`AEnemyBattalionMuster` is shared, so single-player Berlin very likely has the basin spawn too. It was not changed there.

## Proof and remaining work

Run `python -B -m unittest discover -s Tools/Multiplayer/coop/P2 -v`. The comparator tests exercise the four cases, all aircraft and runner variants and rejection of invalid evidence. The C++ automation group `RTS.Coop.Enemy` covers the 20 limit pairs at breakpoints, pressure accounting and rollback, composition feasibility, strip geometry, clocks, patrol choice, script priority and ownership transitions.

The scratch change cannot activate itself. Shared-file call sites, the binding provider, S4 execution serial, S5 HQ services, S6 visibility, S7 hold, harvester resource filtering, parachute landing and the small-map fixture services require the integrator. Exact calls, editor work, case timing and run commands are in Saved/Multiplayer/codex/m3/integrate_P2.md. No new P2 wire type is required.

No editor assets were inspected or changed. The copied map must confirm the first air delay, Ironman settings, home volume, routes, wave supply, loaded classes and timer suppression. No build, UE automation or world run was performed under the scratch-worktree rules. Verify native delayed callbacks, unit pursuit at the home boundary, failed training/spawn cancellation, factory loss during delivery, handoff while paused, actual aircraft exit and final train clearance on the merged build. Run solo Berlin and slot-2 standalone regressions as well.

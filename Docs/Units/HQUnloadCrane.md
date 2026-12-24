# HQ unload crane (loop monorail)

Harvesters no longer just hand their cargo over at the Strike Division HQ. They reverse into one of two bays in front of
the truck nose. An overhead loop rail carries one trolley per bay, and each trolley lifts the cargo out of the hopper in
chunks and drops it into the radixite or metal bin. The bins' storage-level meshes and the harvester's cargo meshes work
as before. A "+ amount" pop-up shows over the bin on every landed load.

Design history: concept sheets and rough models in `_AssetSource/HQUnloadCrane/` (`build_monorail.py`, model B "loop" picked
2026-11-23).

## Pieces

| What | Where |
|---|---|
| Station actor | `RTS_Survival/Resources/UnloadStation/ResourceUnloadStation` (`AResourceUnloadStation`) |
| Types (bay/bin settings, trolley state, end reasons) | `Resources/UnloadStation/UnloadStationTypes.h` |
| Harvester side | `UHarvester`: states `MoveToUnloadBayApproach`, `ReverseIntoUnloadBay`, `CraneUnloading` |
| Drop-off side | `UResourceDropOff::DropOffResourcesFromCrane`, `SetUnloadStation` / `GetUnloadStation` |
| Spawn | `ANomadicVehicle::M_UnloadStationClass`, spawned in `CreateBuildingAttachments`, removed with the attachments |
| Meshes + Blueprint | `/Game/.../ChildBlueprints/SKDFZ-7/UnloadCrane/` (`SM_HQUnload_*`, `BP_HQUnloadStation`) |
| Mesh source | `_AssetSource/HQUnloadCrane/export_unload_assets.py` -> `export/*.fbx` |
| Metal | the refinery tanks' metal, `M_RefineryCrane_TankMetal` (see `RefineryUnloadCrane.md`); `Source/Tools/UnloadStation/ue_apply_tank_metal_hq_depot.py` sets it. The rope keeps its own steel |
| Team colour | `MI_CraneTeam_*` on the rail (cross beams), trolley box and grab head; `Source/Tools/UnloadStation/ue_team_color_cranes.py`, see `Docs/Rendering/TeamColorShaders.md` "Unload cranes" |
| Import + hook-up | `Source/Tools/UnloadStation/ue_import_unload_station.py` (headless, DebugGame) |
| Test | `Resources/UnloadStation/Tests/UnloadStationTestSubsystem` (`-UnloadStationValidate`) |

## How it works

- The station is attached to the HQ building mesh, so its frame is the building mesh's frame (cm). Rail, bays and bin
  fallbacks are authored there. The C++ defaults hold the HQ's values; the Blueprint only sets the meshes.
- **Rail.** `RailControlPoints` are densified with Catmull-Rom exactly as `build_monorail.py` builds the rail mesh, so the
  spline sits on the mesh. Rail centre height 480 cm.
- **Bays.** Each bay has a pick point (where the harvester's cargo socket `Crystals` must stand), a dock yaw and a run
  direction. Each bay's trolley only uses its own stretch of the loop: bay L (Y -205) runs against the rail direction to the
  bins on the outer leg; bay R (Y 262) runs along it, back across the hood to the bins on the inner leg. The stretches
  never overlap, so both bays unload at the same time without traffic logic. Bin stops are found at BeginPlay: the first
  pass of the rail over each bin socket (`Radixite`, `Metal`) in the bay's run direction.
- **Harvester route.** At `MoveToDropOff`, if the drop-off has a station with a free bay, the harvester reserves the bay
  nearest to it, drives to a point 9 m ahead of the bay, then reverses in with the track path follower's force-reverse.
  A short guided slide (teleport-lerp, at most 13 m, about 2.6 m/s and 90 deg/s) lines it up exactly.
- **Waiting for a bay (2026-12-06).** A crane drop-off never takes cargo the instant way (owner's rule: more drop-off
  buildings must matter for income, not only storage). When every bay is taken, the harvester joins the station's queue
  (`JoinWaitQueue`, status `WaitForUnloadBay`), drives to its waiting slot and asks `TryReserveBay` every 0.5 s. Free
  bays go to waiters in queue order, before harvesters that just arrived. Slot 0 is the overflow point on single-bay
  stations, else `WaitingPoint` (HQ: station frame (1700, 1500), beside bay R's lane, outside the building's +Y side);
  further slots line up `WaitingSlotSpacing` (800 cm) further from the station. A harvester whose route into the bay
  fails (no path, approach not reached, slide too far) gives the bay back and queues again; after 3 failures in one trip
  it blacklists that drop-off for a while and looks for another one. `HarvestAIAction_DropOffResources` refuses cargo a
  crane unloads as a safety net.
- **Refused cargo (2026-12-06).** A crane drop-off refuses cargo its crane has no bin for
  (`UResourceDropOff::GetAcceptsHarvesterCargo` → `AResourceUnloadStation::GetRefusesHarvesterCargo`): the refinery
  takes only radixite, the metal depot only metal, the HQ both. Harvesters skip a refusing drop-off when they look for
  one, and one already heading there looks again, so metal goes to the HQ or a metal depot (and queues there when its
  bays are busy). With no drop-off that takes it, the harvester stops with its cargo on board ("No Drop-Offs
  Available!"). Player storage is unchanged; the refinery has no metal storage and the depot no radixite storage, so
  nothing is stranded. The closest-drop-offs search (`UGameResourceManager::UpdateDropOffDataOnAsyncThread`) copies
  `GetHarvesterCargoCapacity`, so refusing drop-offs never fill its 8 result slots. A station set up without
  bays refuses nothing (old drop-off point). The Soviet refinery has bins for both.
  Enemy AI harvesters use the same code, so their income also waits on bays.
- **Unload.** The cargo is split into `TripsPerUnload` (3) chunks. Per trip the trolley runs to the bay, lowers, grabs (the
  pooled crystals (Pz I cargo mesh) or ingots (Pz IV cargo mesh) appear in the jaws), hoists, runs to the bin, lowers and opens. At that moment the chunk is
  credited through the drop-off and taken off the harvester in one step. The load in the air is only visual: if the
  harvester leaves (dies, is towed or stunned) or the station goes (pack-up), nothing in flight is credited and the rest
  stays on board.
- **Interrupting an unload.** A new order without Shift interrupts both harvesting and manual Return Cargo,
  including while reversing into the bay. The harvester releases its bay, hides the progress bar and follows the
  new order immediately. Delivered resources stay credited. Cargo still on the crane remains on the harvester
  until delivery. Shift-queued orders wait for the active command to finish.
- **Queue feedback and orders while queued (2026-12-09, owner's request).** Joining the queue shows a green "Waiting
  for Drop-Off" pop-up (`Text_GBeh`, human player only, same spam guard as the red text). Two orders do not reset a
  queued harvester (`GetIsWaitingInUnloadQueue`: status `WaitForUnloadBay` with a slot, not while still driving in):
  - Return Cargo (not shift-queued): `ICommands::ReturnCargo` asks `TryAbsorbReturnCargoOrderWhileQueued`. The harvester
    keeps its queue place and running command and shows the green pop-up at once (no spam guard).
  - Harvest a resource of another type: `ICommands::HarvestResource` calls `OnHarvestOrderInterruptsCommand` before the
    reset. `ExecuteHarvestResourceCommand` then dumps the cargo on board as a pack (`TryDumpCargoForPendingResourceSwitch`,
    station captured when the order arrived) and drives to the new resource. The pack goes 9 m across the station's
    waiting line (station → slot 0; not the drop-off point, which is slot 0 at single-bay stations), the side away
    from the station first, at least 6 m from waiting slots 0-3 and every bay approach. Only the command started in
    the same frame as the order may dump (`FHarvesterQueueDumpOrder`), so a refused or held order leaves nothing stale.
  When storage is full at every drop-off that takes the cargo, the search failure shows green "Waiting for Drop-Off:
  Storage Full" instead of the red "No Drop-Offs Available!" (red stays for no drop-off that takes the cargo at all).
- **Spreading over free bays (2026-12-09, owner's request: harvesters jammed at one station while another had free
  bays).** Harvesters compare drop-offs by when they could start unloading, not by distance alone:
  `UHarvester::GetEstimatedSecondsUntilUnloadAt` = the larger of the drive time (straight line x 1.3 at the track path
  follower's desired speed, 400 cm/s fallback) and `AResourceUnloadStation::GetEstimatedBayWaitSeconds`. That wait
  works out when each bay frees up (docked: cargo left x unload time; still on the way: 12 s docking + the unload). Then
  every harvester ahead of the asker takes the first free bay in turn. Ahead means waiters before it in the queue, or,
  for a harvester not yet queued, all waiters plus harvesters driving in that are closer (`RegisterInboundHarvester`,
  purged by `GetIsDrivingInToUnloadStation`). This happens at four points:
  - The drop-off search (`AsyncOnReceivedDropOffs`) picks the quickest of the closest 8.
  - Arriving to find every bay taken (`TryStartUnloadStationRoute`, or the poll for a harvester that drove in) looks
    once before queueing.
  - A queued harvester looks every 2 s (`TryDivertWhileWaitingForBay`).
  - A Return Cargo order on a queued harvester looks at once, with a 3 s margin instead of 10 s. Only when nothing is
    quicker does it keep its place, as before.

  `TryDivertToQuickerDropOff` only leaves for another crane drop-off of the player within 150 m, at most 2 times per
  trip (reset when the cargo is gone or the command ends). A player-picked drop-off is never left. The FIFO order
  in `TryReserveBay`, the claim radius and the unload times are unchanged. Tuning constants: `HarvesterUnloadPrivate`
  (Harvester.cpp) and `BayDockingSeconds` (ResourceUnloadStation.cpp). The log shows `RTS_HARVESTER ... leaves ...
  for a free bay at ...`.
- **Progress bar.** From docking until the unload ends, the harvester fills the `ActionProgressBar` in its health bar
  (`UW_HealthBar`, optional widget, collapsed by default; the harvesters use `W_BpHealthBar_Harvester`). The fill is the
  larger of the cargo already credited and the time since docking against `GetExpectedUnloadSeconds` (the station's last
  measured unload, `ExpectedUnloadSeconds` 37 s before the first). Time alone stops at 97 %, so the bar is full only when
  the last load lands; it never goes down during one unload. Any end (empty, bin full, station gone, bay released) hides it.
  During the unload the whole health bar is shown even when the harvester is not selected or damaged
  (`UHealthComponent::SetHealthBarForcedVisible`); hiding all game UI still hides it, and afterwards the unit's normal
  health bar settings apply again.
- **Full drop-off text (2026-12-23, owner's request).** The health bar of a building with a drop-off shows the red line
  "Drop-Off Capacity Full!" under the bar while harvesters can no longer deliver at least one of their resources there.
  - Counted: radixite and metal, if this drop-off accepts them (`GetAcceptsHarvesterCargo`) and has storage for them.
    Vehicle parts do not count, because no harvester brings them.
  - Shown only while the drop-off is active (deployed, not a truck), and only to its owner and allied human players.
  - `UResourceDropOff::RefreshDropOffFullText` runs on every storage, owner, crane and active change; nothing ticks.
    `UW_HealthBar::SetDropOffFullTextVisible` builds the text block on first use, so widget Blueprints need no edit.
  - While the text shows, the whole health bar stays up (`SetHealthBarForcedVisible`), as during a harvester's unload.
- **No garrison on the HQ.** The nomadic HQs have no `UCargo`, so squads cannot enter them. Their health bar Blueprint
  (`W_HealthBarWithIconGarrison`) still contains seat text and squad slots; `ANomadicVehicle::HideCargoUI` hides those at
  BeginPlay. Refilling squads next to the HQ (`UReinforcementPoint`) does not use the garrison.
- **End.** Cargo empty: the harvester goes back to harvesting while the empty grab returns. Bin full: it looks for another
  drop-off with what is left. Station gone: same.

## Tuning (BP_HQUnloadStation / C++ defaults)

`TripsPerUnload` 3, `TrolleySpeed` 380 cm/s, `HoistSpeed` 190 cm/s, `GrabSeconds` 0.45, `ReleaseSeconds` 0.35. One trip on
bay L takes about 9 s, so a full unload adds about 30 s plus docking to a harvest cycle compared with the old instant drop-off.
To make up for that, harvesters carry and cut three times as much since 2026-11-24 (`HarvesterYield` in `Harvester.h`):
cargo capacity x3 (Blueprint `SetupHarvester` values and tech capacity upgrades) and every harvest operation takes
`AmountPerHarvest` x3 from the resource (so fields run dry three times as fast in cuts). An unload still takes 3 trips,
each carrying a third of the larger cargo. See `Docs/Balance` before touching harvest numbers again.
Exception since 2026-11-29: the Pz I harvester passes `bUseExactCargoCapacity` to `SetupHarvester`, so its base cargo is
exactly the Blueprint value (200 radixite, 100 metal). Its tech capacity upgrade and its cuts are still x3.
2026-12-09 (owner's eco change): cargo space and cuts doubled for every harvester, so a full load takes the same number
of cuts. Cargo and `AmountPerHarvest` are now x6 (Pz I base cargo x2:
400 radixite, 200 metal; its upgrade x6). The unload time stays the same, because every station splits the cargo into
`TripsPerUnload` chunks (metal depot: `BarsPerUnload` bars), so each chunk carries twice as much.
Unload time follows the cargo fill (owner asked 2026-12-09): a harvester docking 50 % full unloads in 50 % of a full
unload's time. It makes the same trips, and its bay's rig runs at `1 / fill` (`FUnloadBayState::RigTimeScale`, set in
`OnHarvesterDocked`, on top of the Fast Unload multiplier; trolleys, their falling loads, and the one-bay rigs: bucket
elevator, Soviet crane). The fill is floored at `MinUnloadTimeFraction` (0.1, so at most 10x speed). The progress bar
expects `GetExpectedUnloadSeconds() x GetUnloadTimeFraction()`. Unloads of any fill that make the full trip count update
the measured full-unload time, read on the bay's own rig clock (full-cargo seconds).

## Headless test

```bash
MSYS_NO_PATHCONV=1 UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -unattended -nosound -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -UnloadStationValidate -abslog=<file>
```

Spawns an unpacked `Ger_HQ_Truck` at `-UnloadStationAt=X,Y` (default 16796,-15808) and two Pz IV harvesters with full cargo
(450 radixite, 225 metal). Checks: both dock (cargo within 1.2 m of the pick point, facing away from the HQ within 12 deg),
both bays docked and both trolleys working at the same time, exactly the cargo credited, radixite in at least 3 chunks,
bays released. Then a third trip: the HQ packs up while a load is in the air; cargo on board + credited must equal what
it carried. Logs `RTS_UNLOAD_TEST check=PASS|FAIL` and `RTS_UNLOAD_TEST RESULT`. Pictures (needs rendering, drop
`-nullrhi`, add `-RenderOffscreen`): `-UnloadStationCapture=<folder>`.

All three stations check that a Shift-queued move waits until unloading finishes (dock drift <= 30 cm).
Before the pack-up check, a regular move interrupts the second crane trip. The test checks that movement starts,
the bay and progress bar clear, and cargo and storage stay unchanged. The harvester then returns to unload.
`-UnloadStationCaptureEvery=2`
adds the first two views as `seq_NNN` frames every 2 s while a bay is docked, to review the rig frame by frame.

Progress bar (all three stations): every docked harvester must show the bar while unloading, its fill never drops and
reaches at least 0.6, and it is hidden once the harvester is empty (`unload_progress_*` checks); the health bar holding
it is visible the whole time (`unload_health_bar_shown`).

More switches:
- `-UnloadStationHarvester=PzI` uses the Pz I harvester instead of the Pz IV.
- `-UnloadStationAhead=<cm>` starts the harvesters further out (default 2600). Further out, the
  `docked_without_stall` check (16 s) fails on the longer drive only.
- Mission maps work too: the test unlocks a mission's locked pause (takeovers). For example, the Intro HQ spot with
  harvesters starting below the hilltop:
  `/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission ... -UnloadStationHarvester=PzI -UnloadStationAt=1450,300 -UnloadStationAhead=7000`.

**Approach height (fixed 2026-11-25).** The dock transform takes the harvester's own height. On Ger_IntroMission the HQ
stands on a hilltop, so a harvester coming up from a field got an approach point below the plateau. Most likely its
navmesh query (50 x 50 x 250 cm) then found nothing (the play log only showed the bay reserved and released in the
same frame; the old code logged no reason), `MoveToLocation` failed and the harvester fell back to the old instant drop-off. Now `GetApproachLocation` uses the station's height and the harvester projects
the point onto its own agent's navmesh (`GetUnloadApproachOnNavMesh`, 150 x 150 x 800 cm). If a move still fails, the
log has `RTS_HARVESTER ... no path to unload bay` with the approach point and the move result.

## Known limits

- During the guided slide the tracks do not animate (the harvester is moved, not driven).
- Rail and posts have no collision and no nav effect: units drive through the portal feet and the spider post.
- The portal feet stand in the sandbag row next to the truck nose. Bay R used to hold sandbags (the nose pile and the
  arc of a sandbag emplacement, up to 75 cm high). They were cut out of `HQ_BuildingMesh` on 2026-11-24
  (`Tools/UnloadStation/ue_cut_hq_bayr_sandbags.py`): the emplacement now opens toward the bay, only its flat floor
  boards (<= 14 cm) remain in the bay, and bay R docks in about 10 s like bay L. The reverse stall check (moves < 25 cm
  and turns < 10 deg for 1.5 s -> guided slide) stays as the fallback for anything else in a bay.
- Only the Strike Division HQ and refinery have stations (the refinery's knuckle boom: `RefineryUnloadCrane.md`).
  Other drop-offs (harvester hub, other factions) are unchanged.

## HIGH

1. **Guest can interrupt host-owned units through towing.** `Game/Net/Orders/RTSOrderExecutor.cpp:129–130`, `Units/Tanks/TankMaster.cpp:2398–2420`. An allied host vehicle passes `not bHostile`. Towing forcibly detaches it, clears its commands and attaches it to the guest vehicle. Require control of both actors or explicit allied consent. Recheck ownership when attachment occurs.

2. **Forged towing subtype bypasses team-weapon handling.** `Game/Net/Orders/RTSOrderCodec.cpp:184–189`, `RTSOrderExecutor.cpp:72–76`, `Units/Tanks/TankMaster.cpp:2676–2692`. The guest supplies the subtype. Any value other than `TowTeamWeapon` takes the ordinary vehicle branch, even for a team weapon. Derive the subtype from the target and enforce crew and cargo requirements on the host.

3. **Rally orders bypass target authorization.** `Game/Net/Orders/RTSOrderActions.cpp:157–160`, `GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.cpp:172–194,213–225`. `EnterCargo`, harvest and pickup pass the default target check. A guest can specify an enemy transport or retain a target that subsequently disappears into fog. Spawned units execute directly through `ICommands`. Apply the same target validation at rally assignment and execution.

4. **Enemy-occupied neutral buildings admit guest squads.** `Game/Net/Orders/RTSOrderExecutor.cpp:65–69,124–125`, `Player/CommandTypeDecoder/PlayerCommandTypeDecoder.cpp:452–468`. The normal decoder attacks enemy occupants. The host validator checks vacancy, capacity and carrier ownership, omitting occupant allegiance. A neutral building with spare capacity passes. Validate its occupants before accepting or executing entry.

5. **Arbitrary retreat destinations.** `Player/CPPController.cpp:6960–6998`, `Game/Net/Orders/RTSOrderExecutor.cpp:227–233`, `Units/SquadController.cpp:1927–1929`. The UI restricts retreat to the HQ. The host accepts any grounded point and applies retreat behaviour while moving there. Resolve the issuing economic owner's living HQ and calculate the destination on the host.

6. **Invalid pack-up transition can manufacture building state.** `Game/Net/Orders/RTSOrderExecutor.cpp:338–342`, `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp:1126–1152,1189–1226`. An already-mobile truck qualifies for `ConvertToVehicle`. Execution enters `CreatingTruck`, and cancellation restores `Building` and building attachments without normal placement. Require the deployed state and legitimate pack-up eligibility before enqueue and execution.

7. **Unrestricted idle command bypasses mandatory command completion.** `Game/Net/Orders/RTSOrderExecutor.cpp:300–303`, `Player/PlayerCommandRouter/RTSPlayerCommandRouter.cpp:585–596`, `Interfaces/Commands.cpp:3634–3656`. A guest can directly terminate a harvester's locked unload or clear a disabled queue. Restrict idle requests to the intended cancellable nomadic transitions and preserve mandatory completion rules.

8. **Training queue can exhaust the owner mirror and fail the match.** `Game/Net/Orders/RTSOrderActions.cpp:181–185`, `GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp:436–466`, `GameUI/Coop/RTSOwnerCapture.cpp:112,285–303`, `Game/Net/Start/RTSMatchStart.cpp:296–299`. Repeated legitimate purchases accumulate without a practical queue limit. Each consumes a job row and payment rows. Exceeding 8,192 rows makes capture fail. Enforce queue and aggregate mirror capacity before accepting additional jobs.

9. **Opening the host technology tree can prevent research.** `GameUI/MainGameUI.cpp:67–78`, `Player/CPPController.cpp:2061–2072`, `Game/Net/Orders/RTSOrderSession.cpp:336–339`. Opening the tree requests a world pause. On a pauseable listen server, every research submission then fails the paused-world check. Disable automatic menu pauses in co-op and retain the independent reconnect freeze.

10. **Asynchronous technology completion mutates the frozen world.** `Player/PlayerTechManager/PlayerTechManager.cpp:112–117,458–488`. A pending asset load can finish after the disconnect cut, remove pending research, grant technology and modify existing units. Route the completion through the resume fence, with exactly-once continuation after release.

11. **Reconnect proof accepts unapplied object state.** `Game/Net/Resume/RTSResumeReplica.cpp:382–392,412–428`. Object facets are verified by installed version, then the original received body is reused. A component with incorrect contents and the expected version passes. Re-encode actual component state for comparison.

12. **Owner snapshot proof does not verify installed gameplay or HUD state.** `Game/Net/Resume/RTSResumeBindings.cpp:297–307,361–369,411–414`. Readback is constructed from the received mirror before presentation. Missing equipment, unresolved actors or failed queue installation can still produce the expected proof. Read back the applied replica and require all mandatory bindings.

13. **Takeover technology UI remains tied to P1.** `TechTree/TechItem/TechItem.cpp:140–155,163–178,237–258`, `Game/Net/Resume/RTSControlGrant.cpp:86–89,107–116`. Focus changes the economic owner of source-free requests, while existing technology widgets retain their P1 manager and researched flags. P1 having a technology can prevent purchasing it for P2. Rebind all economic UI on focus changes and refresh from the focused seat.

## MEDIUM

14. **Research authorization depends on loaded widgets.** `Game/Net/Orders/RTSOrderActions.cpp:266–303`. The host searches every loaded technology-tree Blueprint class. An unrelated tree can supply a technology, duplicate definitions reject legitimate requests, and an unloaded tree supplies nothing. Use an authoritative catalogue scoped to the owner's faction and loadout.

15. **Spies infiltration has no guest request path.** `GlobalAbilitySystem/GlobalAbilities/SpiesInfiltration/GA_SpiesInfiltration.cpp:46–49`, `GlobalAbilitySystem/GlobalAbilities/GlobalAbility.cpp:56–63,78–84`. The immediate ability calls local execution directly, which connected clients block. Route instant global abilities through the order session with an explicit targetless form.

16. **Spies use obsolete visibility and player masks.** `GlobalAbilitySystem/GlobalAbilities/SpiesInfiltration/GA_SpiesInfiltration.cpp:29–42,77–94`. AI spies exclude P2 through `HumanPlayerBit`. Human spies check `IsHidden()` although S6 conceals primitives per viewer. Use the actual opposing human mask and authoritative visibility grid.

17. **Production mine detection has no C++ caller.** `Game/Net/Vision/RTSVisionBindings.cpp:171–175`, `Game/Net/Vision/RTSMineKnowledge.h:19–30`. The only discovered calls granting mine knowledge are smoke fixtures. Ordinary sight correctly leaves hostile mines concealed, but gameplay cannot grant detection through this implementation. Connect actual detector and scripted reveal events to the host grant path.

18. **Multi-unit rotation loses individual facings.** `Player/CPPController.cpp:5857–5874`, `Game/Net/Orders/RTSOrderResolver.cpp:384–395`, `RTSOrderExecutor.cpp:246–251`. Each unit calculates its own facing toward the clicked point. Encoding retains only the first yaw and distributes it to everyone. Send the clicked point and reconstruct each facing.

19. **Patrol and march formations collapse.** `Player/CPPController.cpp:6625–6642`, `Game/Net/Orders/RTSOrderResolver.cpp:384–395`. Individual formation destinations are averaged into one location. Every squad receives that centroid. Reconstruct the formation on the host as for normal movement.

20. **Movement anchors escape map validation.** `Game/Net/Orders/RTSOrderCodec.cpp:56–58`, `RTSOrderFormation.cpp:14–17,69–71,115–139`. The destination is grounded, but the optional drag anchor supplies an unchecked length. Planned soldier destinations also escape the squad-anchor navigation check. Bound drag geometry and validate generated member positions.

21. **Queue revisions do not identify weapon or expansion layouts.** `Game/Net/Orders/RTSOrderResolver.cpp:47–96,202–226`. The capability fingerprint covers squad membership, trenches and trainers, omitting weapons and expansion slots. A stale request can resolve against a replacement mounting or changed socket layout. Include those identities and revisions in the fingerprint.

22. **Reconnect overwrites existing pause and input ownership.** `Game/Net/Resume/RTSFreezeGuard.cpp:8–24`, `RTSResumeSession.cpp:318–319`. Release unconditionally clears the world pauser and enables host input. A disconnect during an existing pause or cinematic can resume gameplay or unlock controls prematurely. Preserve and restore the preceding pause and input state.

23. **Reconnect credential is exposed during initial LAN admission.** `Game/Net/Lobby/RTSCoopLobby.cpp:354–363`, `Game/Net/Resume/RTSReturnStorage.cpp:30–51`. The raw return secret travels in the initial grant. DPAPI protects saved credentials, while the initial Null transport remains observable. Use authenticated encrypted transport or an independently authenticated pairing mechanism.

24. **Owner capture performs unbounded work on the host.** `Game/Net/Players/RTSOwnerSession.cpp:136–145`, `GameUI/Coop/RTSOwnerCapture.cpp:96–112,177–194,283–303`. Every available capture scans bindings, enumerates equipment and drains and reconstructs training queues. Idle or unchanged state still incurs this work. Track dirty owners and producers and capture immutable queue snapshots at a bounded cadence.

25. **Vision rebuilds the entire picture every post-actor frame.** `Game/Net/Vision/RTSVisionStage.h:18–36`, `RTSVisionView.cpp:36–46,276–325,342–362`. This includes scanning 65,536 exploration cells, stamping sources, copying the grid, rebuilding icons and traversing components. Introduce measured budgets, dirty regions and separate presentation cadence.

26. **Mission restoration smoke check is self-fulfilling.** `Game/Net/Resume/RTSResumeSmoke.cpp:234,271–274`, `RTSResumeStream.cpp:88–91`. The fixture writes a one-byte mission payload and immediately verifies its length. It cannot establish restoration of a mission, objectives or scheduler timers. Test actual provider state and independent guest readback. Berlin-specific implementation remains S8 scope.

27. **Vision comparator accepts globally visible terrain.** `Tools/Multiplayer/compare_net_smoke_live.py:104–119`, `Game/Net/Smoke/M3/RTSLiveFixture.cpp:314–334`. Both peers can report all five points visible and pass because only the lowest three visibility bits are required. Assert independently expected hidden cells and fail on unmatched settled observations.

28. **Known-error allowances can conceal regressions.** `Tools/Multiplayer/m3_m2_known_errors.txt:26,35–43`, `derive_m3_error_limits.py:11–16,22–41`. The allowance includes hundreds of missing laser systems and missing infantry weapons, controller and minimap references, with additional combat headroom. Historical occurrence alone does not establish harmlessness. Separate verified fixture deficiencies from gameplay errors and retire allowances for fixed paths.

## LOW

29. **P2 tanks eject Soviet crew bodies.** `Units/Tanks/TankMaster.cpp:1759–1761`. The death visual selects German crew exclusively for player 1. Resolve the owner's faction through the slot table.

30. **Mission global abilities lack a P2 manager path.** `Missions/MissionManager/MissionManager.cpp:464–478`. An ability requested for P2 misses the P1 branch and has no corresponding enemy controller. Resolve the human seat's ability manager explicitly before initializing the ability.

31. **Standalone missing-manager validation remains permissive for paid orders.** `Interfaces/Commands.cpp:534–572,1497–1511`. The current free-order change preserves the standalone manager lookup. However, an invalid human manager still logs and returns `NoError` before inspecting cost. This is existing behaviour, not a confirmed M3 regression. Distinguish legitimate AI/preview exemptions from missing human economy state.

32. **Verification limits.** Read-only static review only. No build, PIE, two-process execution, Blueprint asset inspection or profiling. I could not establish exhaustive input coverage, credential recovery across machines, double-disconnect behaviour, specialized projectile restoration, cover/veterancy completeness, or justification for every historical error. I found no added `RTS_SURVIVAL_API` exports or newly added files of 700 lines or more in the reviewed diff.
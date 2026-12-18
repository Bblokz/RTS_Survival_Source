# M2 event stream • core stage 1 hand-back
Paths below are relative to RTS_Survival/Game/Net unless prefixed with Tools. Both peers need protocol 8.
## Changes and decisions
- State/RTSNetMoveEntry.h and RTSNetMoveBatch.h bump 7 to 8 and assign kinds 3–6. State/RTSNetMatchBootstrap.h owns FRTSNetHostEvents. Events/RTSNetHostEvents.cpp filters at collection so the hook can snapshot the slot before reuse. U uses source or aim within 300 m by default with 20% exit margin. A bypasses distance. Notices select the recipient controller.
- State/RTSNetStateChannel.cpp and _Events.cpp integrate RunMovePass, RunEventPasses, TrySendBatch, OnBatchesAcked and ClientReceiveState. Reuse the D21 budget and unreliable RPC to avoid a separate reliable backlog. In order, roster/world, A, movement, LW every second frame, bursts, cosmetics. Lower priorities wait if movement still has units left. State/RTSNetPassStats.h tracks Events.
- Events/RTSNetEventSender.cpp Add/BeginFrame/Stage/Commit/NoteBatchesAcked send A on two successive eligible frames even on a fast ack. Retry after clamp(1.5 RTT + 30 ms, 60, 400). 24 sequences per batch, 256 batch slots, 4096 waiting then reliable reset. Stage commits only after budget acceptance. U expires at 250 ms for bursts, 400 for strafe, 150 for knockdown per §2.8.
- Events/RTSNetStateSender.cpp Set/Prepare/Stage/Commit keep one dirty value per key so new state supersedes an unacked value. Feed one Look field per Set. An ack for an older batch cannot clear a newer value.
- Events/RTSNetClientEvents.cpp Receive/Draw/Reset preflight the whole batch before ack. Heap and sequence window each cover 2048 entries, up to 256 held. Unknown targets get 1 s. Known pending deaths wait. Timed A can play end-only. Death always plays in full even late or on reset. Notices play immediately.
- State/RTSNetStateChannel.cpp Tick_ClientSide draws after both movement passes using State/RTSNetClientUnits.cpp GetRenderHostSeconds, avoiding a second clock query. State/RTSNetClientRuntimeActors.cpp FindEventTarget distinguishes pending from gone. Soldier resolution uses slot generation and a departed-list seam.
- The stream defaults off per §4.5. Use -RTSNetEventsOn on both peers. -RTSNetEventsOff wins. Host options include -RTSNetEventCopies=1..3 and -RTSNetEventsDropBreaks. FRTSNetRole gates network paths. No gameplay file, Blueprint API or module export changed.
## Protocol 8 • Events/RTSNetAddress.h, RTSNetEventTypes.*, RTSNetEventWire.cpp and _Shells.cpp
Widths are bytes, little endian, unspecified widths are one. Header epoch, stampMs4, batch2, count, kind. Kinds 3 and 4 append roster generation. Address is unsigned LEB128 of (id << 2) | tag. Pawn 0, soldier 1 with id (squad << 5) | slot, runtime 2, map 3. Zero means absent. Weapon is mount bits 0–2 and index bits 3–5.
- Kind 3 uses type, [A sequence2], [original generation if type bit 7 set for A with soldier address], age, address, body. Age is floor(ms/2) or FF + ms2 from 510 ms, saturating at 65535. No length. Body max 40. Entries below exclude batch header and batch generation.
- 01 TraceBurst has weapon, rounds, [5 ms interval for multiple], aim4 (yaw12 pitch10 range10 in 32 cm). Example 01FE890309051478563412.
- 02 ShellLaunch puts shot2 before owner, then weapon, kind/shell nibbles, point7, yaw2 pitch2 speed2 (2 cm/s), [homing address], extras in enum order (0/2/2/4/7/1/7/5/1/2/7), flightMs2 (zero unbounded). Point uses the default keyframe grid 20/20/16.
- 03 ShellImpact omits primary address. Shot2, result/surface nibbles, point7, oct normal2, flags, [target if bit 7], [yaw2 pitch2 if bit 6]. Explicit flags avoid guessing optional fields. Flight time adds two launch bytes and flags add one impact byte over §2.12.
- 04 Death has flags, yaw, seed2. Soldier replaces seed with pitch/speed and damage. Map adds crusher speed2. Aircraft flag 0x80 replaces yaw and seed with seed2 and velocity6. Soldier example 84341207FF58028903020A0B0C.
- 05 Break has facet, version2, delta. Hole index + packed5 + yaw, chunks count + list, breaches18, slots11, instances4, segments3, stage1, ice5. 06 OneShot has kind, param, point7.
- 07 AbilityCast omits address. Flags (line, direction, must arrive), ability, player, cast, point7, [end7], [direction]. 08 PlayerNotice has kind, line. 09 GrenadeThrow has throw2, settings, point7, durationMs2. 0A GrenadeExplode omits address and has throw2, point7.
- 0B StrafeVolley has weapon, aim7, ground2, seed2. 0C Knockdown has yaw. 0D CrewEscape has squad address, seed2, survivors. 0E/0F/10 are A*/U/timed A probes with id4.
- Kinds 4–6 start with address and use the batch stamp. SoldierState flags, [yaw], [reload], [activity and optional extra] 89038C2D328009. MountAim flags, [goal address or point], [yaw] A801891208. Look mask, [extension], fields in bit order A801012C01 (health), 870180020402640800 (timer). Look and mount use local roster generation for soldier references.
## Host interface • Events/RTSNetEventNotes.h
All static FRTSNetEventNotes functions below return void unless shown. Include complete weapon/projectile types at template call sites. Supply World in Impact and Cast. Use the world overload for a null source.
```cpp
SetWeaponReader(FRTSNetWeaponSource (*)(const UWeaponState&))
FRTSNetAddress AddressOf(const AActor&)
NoteTraceBurst(const UWeaponState&, int32, float, const FVector&)
uint16 NoteShellLaunched(const AProjectile&, const FRTSNetShellLaunch&)
uint16 NoteShellLaunched(const AActor&, const FRTSNetShellLaunch&)
NoteShellImpact(uint16, const FRTSNetShellImpact&)
NoteDeath(const AActor&, const FRTSNetDeathLook&)
NoteBreak(const AActor&, uint8, uint16, TConstArrayView<uint8>)
NoteObjectState(const AActor&, uint8, TConstArrayView<uint8>)
NoteOneShot(ERTSNetOneShot, const AActor*, const FVector&, uint8)
NoteOneShot(UWorld*, ERTSNetOneShot, const AActor*, const FVector&, uint8)
NoteAbilityCast(const FRTSNetAbilityCast&)
NotePlayerNotice(uint8, ERTSNetNoticeKind, uint8, const AActor*)
NotePlayerNotice(UWorld*, uint8, ERTSNetNoticeKind, uint8, const AActor*)
NoteGrenadeThrow(const AActor&, uint16, uint8, const FVector&, float)
NoteGrenadeExplode(const AActor&, uint16, const FVector&)
NoteStrafeVolley(const AActor&, uint8, const FVector&, int16, uint16)
NoteKnockdown(const AActor&, uint8)
NoteCrewEscape(const AActor&, const AActor&, uint16, uint8)
DestroyOrLinger(AActor&)
```
## Client interface • Events/RTSNetEventPlayers.h
- FRTSNetEventPlayers::Register(ERTSNetEventType, ERTSNetAddressKind, FRTSNetEventPlayer). Register once at startup for each pair. Absent addresses use Pawn. Default is quiet except native death dispatch. FRTSNetEventPlayArgs::Resolve(FRTSNetAddress) const returns AActor*. Body and Event are borrowed during dispatch.
- Each of these FRTSNetEventPlayers functions has signature void(const FRTSNetEventPlayArgs&), also the player callback signature.
- Play, PlayTraceBurst, PlayShellLaunch, PlayShellImpact, PlayDeath, PlayBreak, PlayOneShot, PlayAbilityCast, PlayPlayerNotice, PlayGrenadeThrow, PlayGrenadeExplode, PlayStrafeVolley, PlayKnockdown, PlayCrewEscape.
- RTSNetEventWire.h provides bool FRTSNetEventWire::ReadLaunch(const FRTSNetEvent&, FRTSNetShellLaunch&) and bool ReadImpact(const FRTSNetEvent&, FRTSNetShellImpact&). FRTSNetEventBytes reads other bodies.
- FRTSNetFacetHandlers::Register(ERTSNetFacet, FRTSNetApplyFacet), Apply(ERTSNetFacet, AActor&, uint16, TConstArrayView<uint8>). Callback void(AActor&, uint16, TConstArrayView<uint8>).
- FRTSNetReadState is int32(*)(const AActor&, uint8, TArrayView<uint8>). FRTSNetApplyState is void(*)(AActor&, TConstArrayView<uint8>, float). Look handlers must filter unsupported actor classes.
- FRTSNetLookFields::Register(ERTSNetLookField, FRTSNetReadState, FRTSNetApplyState), TConstArrayView<FRTSNetStateFns> Get(ERTSNetLookField).
- FRTSNetSoldierStateFns and FRTSNetMountAimFns each expose Set(FRTSNetReadState, FRTSNetApplyState) and FRTSNetStateFns Get().
- FRTSNetRemnantDressing::Register(FHandler, FHandler), Set(AActor&, const FRTSNetDressingBlock&), Apply(AActor&, const FRTSNetDressingBlock&). Both handlers are void(*)(AActor&, const FRTSNetDressingBlock&).
## Package methods • Events/RTSNetPackageInterfaces.h
Defaults are optional C++ contracts. Owners must declare or inherit the methods in their gameplay classes and register adapters. Unmarked returns are void.
- A • IRTSNetSoldierPresentation has int32 NetCopy_ReadCombatState(uint8 Out[5]) const, NetCopy_ApplyCombatState(const uint8*, int32, float). IRTSNetSquadPresentation has uint8 NetCopy_ReadSquadMode() const, NetCopy_ApplySquadMode(uint8).
- B • IRTSNetWeaponPresentation has NetCopy_PlayBurst(int32, float, const FVector&, float), NetCopy_SetLoopFiring(bool, const FVector&), bool GetIsReloading() const, float GetReloadSecondsLeft() const. Bind SetWeaponReader for bursts.
- B • IRTSNetMountPresentation has int32 NetCopy_ReadAim(TArrayView<uint8>) const, NetCopy_ApplyAim(TConstArrayView<uint8>, float). IRTSNetProjectilePresentation has NetCopy_Launch(const FRTSNetShellLaunch&, UWeaponStateProjectile*, float), NetCopy_Impact(const FRTSNetShellImpact&, float).
- B • IRTSNetModuleReader has uint32 GetModuleChangeCounter() const, int32 NetCopy_ReadModules(TArrayView<uint8>) const. C • IRTSNetRepairPresentation has NetCopy_ShowRepairLook(bool).
- C and all overrides • Events/RTSNetDeathLook.h declares native IRTSNetDeathLook::NetCopy_PlayDeath(const FRTSNetDeathLook&, float). D owns local routing in existing Game/Players/RTSPlayerStates.h, static int32 FRTSPlayerStates::GetLocalPlayer(const UObject*) and bool IsLocalPlayer(const UObject*, int32).
- Smoke/RTSNetSmokeEventLines.h provides FRTSNetSmokeEventLines::NoteOwnFire(const UWorld*), Object(const UWorld*, FRTSNetAddress, uint8, uint32), Sound(const UWorld*, FName). B must wire the fire counter. Zero in ev_core alone cannot prove gameplay gates.
## Verification and limits
- Events/Tests/RTSNetEventWireTests.cpp and RTSNetEventDeliveryTests.cpp add RTS.Net.Events.{KnownBytes, Shells, Malformed, Sender, Bounds, Playout, HoldCapacity, LatestWins, Ack250, Relevance}. Python checks passed from Source with `python -B Tools/Multiplayer/events_model.py --check` (17 vectors and loss model) and `python -B Tools/Multiplayer/compare_net_smoke_events.py --self-test`. PowerShell parser passed.
- Orchestrator must build UE5.5 RTS_SurvivalEditor Win64 Development, run RTS.Net.* and verify standalone emits zero events. No Unreal or build run here. Compile risks include UHT for the native death interface and reset RPCs, templated gameplay hooks and concurrent channel changes.
- Run `.\Tools\Multiplayer\run_net_smoke.ps1 -Label ev_core -Seconds 60 -DriveEvents` and repeat with `-Label ev_core_loss10 -BadLine loss10` replacing the label. Smoke/RTSNetSmokeVehicleDrive.cpp tracks near pawns, RTSNetSmokeEventLines.cpp drives 20 s at -EventsPerSecond 20 by default. Inspect STATE_CHECK ev_core, EVT_HOST and EVT_CLIENT in the run output.
- The comparator checks all A once, U ≥98% clean or ≥85% loss, stale U expiry, latest LW per unit, draw order, render p95 ≤20/150 ms, byte estimate and own_fire_calls. Repeat slice 5 -DriveScale -Seconds 110 with separate labels and both -ExtraHostFlags and -ExtraClientFlags set to RTSNetEventsOff then RTSNetEventsOn. Compare baseline bytes and host cost, idle increase ≤0.02 ms.
- Stage 2 still owns polls, world record 0x04, map lookup/checksum, removed actors, linger and remnant hold. RTSNetHostEvents.h has FRTSNetMapIds::Find/Resolve and FRTSNetObjectStates::Note/Resync stubs. RTSNetEventPlayers.h has FRTSNetClientDeaths::EndActor(AActor&) and AActor* FindDeparted(UWorld&, FRTSNetAddress, int64). State/RTSNetClientSquads.h has HoldShowUntil(const AActor&, double). DestroyOrLinger currently calls Destroy. Stage 2 must defer removal until the death event plays.

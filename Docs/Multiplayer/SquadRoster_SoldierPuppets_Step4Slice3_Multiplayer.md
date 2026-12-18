# Squad rosters and soldier puppets: step 4 slice 3 (multiplayer)

Status: written 2026-12-17 with the code, in two rounds. **Round 1** was compiled and run by the coordinator
(section 11): it compiled, 106 of 107 unit tests passed, the net smoke `s4_slice3` passed all but two checks.
**Round 2** (the fixes of section 11) **was not compiled or run in Unreal**; what was run for it is Python only
(section 9). Slice 3 of `UnitMovementReplication_Step4_Plan_Multiplayer.md`: the soldiers of squads
exist and move on the client as local puppets, built from a roster the host sends and moved by keyframes through
the slice 1 channel (`NetStateChannel_Clock_Acks_Step4Slice1_Multiplayer.md`) with the slice 2 sender
(`VehicleKeyframes_Channel_Step4Slice2_Multiplayer.md`). Paths are relative to `Source/RTS_Survival/` unless they
start with `Tools/` or `Docs/`. `Engine:` = `Engine/Source/Runtime/Engine/` of the source engine (5.5).

## 1. What exists

| Piece | File | What it does |
| --- | --- | --- |
| `FRTSNetSquadSlotId` | `Game/Net/State/RTSNetSquadSlotId.h` | Pure. Squad id + slot as one unit id for the movement entries |
| `FRTSNetRosterSlots`, `FRTSNetRosterDiff`, `FRTSNetRosterWire`, `FRTSNetHostRoster`, `FRTSNetClientRoster` | `Game/Net/State/RTSNetSquadRoster.h/.cpp` | Pure. Slot numbering, the roster table of the host per client, its messages, the client's table and what changed |
| `FRTSNetClientSoldierTable` | `Game/Net/State/RTSNetClientSoldierTable.h/.cpp` | Pure. Client: one timeline per squad slot; routes the entries of a soldier batch |
| `FRTSNetHostSquadSetup`, `FRTSNetHostSquads` | `Game/Net/State/RTSNetHostSquads.h/.cpp` | Host, one per client. Switches soldier replication off and squad replication on, keeps the roster in step with each squad's soldier list, feeds the soldier sender |
| `FRTSNetClientSquads` | `Game/Net/State/RTSNetClientSquads.h/.cpp` | Client. Reads roster messages and soldier batches, finds the squad actor, loads the soldier class, builds, draws and removes puppets |
| `ARTSNetStateChannel` (edited) | `Game/Net/State/RTSNetStateChannel.h/.cpp` | Second sender for soldiers, the reliable roster RPC, client routing of soldier batches |
| `ASquadController` (3 insertions), `ASquadUnit` (3 insertions) | `Units/SquadController.h:553-570`, `.cpp:4041-4075`, `Units/Squads/SquadUnit/SquadUnit.h:589-590`, `:1663-1664`, `.cpp:3144` | The host-driven entry for puppets (section 6) |
| Unit tests | `Game/Net/State/Tests/RTSNetSquadRosterTests.cpp` | 8 tests under `RTS.Net.State.` (section 8) |
| Byte model | `Tools/Multiplayer/squad_roster_model.py` | Independent Python model of the slot id and roster bytes; `--check` compares it with the arrays in the test file |
| Smoke drive | `Game/Net/Smoke/RTSNetSmokeSquadDrive.h/.cpp`, `RTSNetSmokeSquadLines.h/.cpp` | Host spawns squads, marches them, kills one soldier; both sides log `SQUAD`, `SOLDIERS`, `SQUADS`, `TRACK` lines (inside `RTS_WITH_MAP_TESTS`) |
| Smoke checks | `Tools/Multiplayer/compare_net_smoke_squads.py`, `run_net_smoke.ps1 -DriveSquads` | Five checks (section 8) |

No new UCLASS, no new replicated property, no `RTS_SURVIVAL_API`. One new RPC on the existing channel class.

## 2. Design choices

**Soldiers are not replicated (host).** `FRTSNetHostSquadSetup::TrySetUp` calls `SetReplicates(false)` on every
`ASquadUnit` that is not a map actor, from the channel's spawn hook and, for the actors already in the world, when
the channel begins play. It is only reached from `ARTSNetStateChannel`, which exists only on the host of a
networked match, so a standalone game never runs it. An actor that is not initialized yet (a deferred spawn, the
training-held soldiers) goes on a pending list the channel works off every host tick: the engine refuses the call
before initialization, and passes such an actor over itself (section 5).

**Soldiers placed in the map stay engine actors and get no slot.** The client loaded its own copy with the map; a
puppet beside it would be a duplicate, and destroying map actors on the client is a change of its own. They are
counted apart in the smoke lines. This is a gap for maps with placed squads (section 7).

**Squads: runtime-spawned squads become replicated actors, map-placed squads are matched by name.** A squad
spawned during play gets `bAlwaysRelevant`, 1 update a second and `SetReplicates(true)` (D19: a squad is near no
viewer). The client finds it by its `FNetworkGUID`. A squad placed in the map is *not* switched to replicated:
`SetReplicates(true)` on a map actor after the client loaded its own copy is the known risk, and both sides
already hold the actor under the same name (`GetName()` of a net-startup actor is stable), so the roster names it
by that text once. Nothing about a map squad changes on the host.

**The roster rides the state channel, not a replicated property of the squad (deviation from D19).** D19 said
"the roster travels as replicated data of the squad actor". Reasons to carry it as a reliable RPC of
`ARTSNetStateChannel` instead:
- `ASquadController` needs no replicated property, no `GetLifetimeReplicatedProps`, no OnRep: zero change to the
  gameplay class for the roster, and a single player match cannot be touched by it.
- Map squads are not replicated at all (above), so a replicated property would not reach them.
- The roster is per client anyway (ids are small numbers handed out per channel; the fog slice will want to tell
  each client a different set), and the channel already has the send budget and the stats.
- Late join works the same way: the channel is created per client, and its roster starts empty, so everything is
  "unsent" and goes out in the first messages.
What D19 wanted is kept: reliable, late-join safe, the squad actor itself replicated and always relevant.

**Slots.** A squad has up to 32 slots (`FRTSNetSquadSlotId::MaxSlots`). A soldier gets the lowest number never
used in that squad; a death leaves a gap; a reinforcement gets a new number. Only when all 32 were used is a free
number taken again: the one free longest, at least 10 s (`FRTSNetRosterSlots::ReuseWaitSeconds`), and never while
the client still holds it as live (the removal was not sent yet). So a number never means two soldiers to the
client at once. The class of a slot never changes while it is live.

**Movement: a second `FRTSNetMoveSender` on the same channel.** Soldiers use the slice 2 sender unchanged, with
their own settings (30 cm moving tolerance, 60 cm standing, 10 degrees yaw) and their own batches (entry kind
`SquadSlotPrediction = 2`). Vehicle and soldier passes alternate which goes first each frame so neither starves
the other of the budget. A soldier joins the sender only after the roster message with its slot went out; the
client refuses to acknowledge a batch with an entry for a slot it does not know, so the host resends.

**Client puppets.** Per live slot the client resolves the squad actor, loads the soldier class by path (found in
memory, else `UAssetManager::GetStreamableManager().RequestAsyncLoad`; the class must be a child of
`ASquadUnit`), waits for the first keyframe and then calls `ASquadController::SpawnHostDrivenSoldierPuppet`. At
most 16 puppets are built per frame. The puppet's `CharacterMovement` tick is switched off; no AI controller
exists on a client (`APawn::SpawnDefaultController` returns there, section 5). Each frame the puppet is placed
from its timeline, the sample's velocity is written into `CharacterMovement->Velocity` (what `GetVelocity`
answers) and `ASquadUnit::UpdateAnimationStateFromVelocity()` is called. A puppet that stands where it was put is
not touched. **The squad controller's tick stays off on the client** (as its BeginPlay gate left it): the channel
calls the animation update itself, so no UI or tick of the squad was needed for this slice.

**Team weapons.** `ATeamWeaponController` is an `ASquadController`: its crew goes through the same roster and
puppets with no edit to `TeamWeaponController.cpp`. The gun (`ATeamWeapon`) can be made a replicated, always
relevant actor with engine movement from outside, but `ATeamWeapon::BeginPlay` (`Units/TeamWeapons/TeamWeapon.cpp:121-133`)
and its turret base classes have no client gates, so a client copy would run host logic. It is therefore **off by
default** and switched on with the host command line `-RTSNetTeamWeaponGuns` for trying. Without it the client
shows the crew and no gun (section 7, section 10).

## 3. Wire formats

All numbers "varint" are the LEB128 form of `FRTSNetUnitIdWire` (7 bits a byte, low first).

**Squad slot id** (the unit id of a soldier movement entry): `Value = SquadId << 5 | Slot`, written as a varint.
Squad ids start at 1 and are handed out per client, lowest free first. 1 byte for squads 1-3, 2 bytes up to
squad 511, 3 bytes beyond (limit 2^23 - 1). Value 0 is "no soldier".

**Soldier movement entry**: the slice 2 entry unchanged (`FRTSNetMoveEntry`), in a batch whose header says entry
kind 2 (since round 10 with one byte before its first entry, protocol 4: section 19.1). Protocol version 2 -> 3 (`FRTSNetWireSetup::CurrentProtocolVersion`), so an old client refuses the setup
instead of reading soldier batches as vehicles. Cost: 13 bytes + id for one keyframe (a stop), 23 + id for two (a
march): 14 / 24 bytes for the first three squads, 15 / 25 up to squad 511. Known bytes of one entry for squad 3
slot 5: `65341205910140CEFF5300010002` (`move_entry_model.py`).

**Roster message** (`ClientReceiveRoster`, reliable, at most 900 bytes payload):

```
byte    format version (2 since round 7, section 16)
then records until the end:
  0x01 class:    index varint, path length varint, path UTF-8 (at most 400 bytes)
  0x02 squad:    id varint, flags byte (bit0 identity follows, bit1 key is a map name)
                 [bit0: owner byte, then (bit1) name length varint + UTF-8 (at most 255) | net id varint]
                 live mask varint (bit n = slot n), hidden mask varint (a subset of the live mask),
                 then one class index varint per live slot, ascending
  0x03 removed:  id varint
  0x04 map squad removed: name length varint + UTF-8 (at most 255)
  0x05 reset:    roster generation of this message, varint (format 3, section 20); the client forgets every
                 squad and class before it reads on and counts on from that generation
```

A message is applied whole or not at all. A squad record always carries the squad's full live mask and classes,
so it is its own diff base: the client compares with what it has. The identity is sent once per squad, a class
path once per client. Order in a message: classes, removals, squads; a record that does not fit ends the message
and goes in the next. Costs (model): a six-soldier runtime squad of one class after its identity is known is
an 11-byte record since format 2 (12 with the version byte when alone in a message); its first record about 15 plus the class path once (a Blueprint class path is 80-120 bytes); a death
is the same record with one bit less. The known 130-byte message of the tests holds two classes, a map
squad, a runtime squad, an update with one hidden soldier, a removal and a removed map squad.

**Reliable traffic**: at most 2 roster messages per frame, and none while the channel's actor channel has 64 or
more reliable bunches under way (`UChannel::NumOutRec`; the engine closes the connection at 512,
`RELIABLE_BUFFER`), the connection is not ready, or the send budget has fewer than 916 bytes. A held message is
built later with the then-current state, so held changes merge.

## 4. Flow

Host, per frame (`ARTSNetStateChannel::RunMovePass`): `FRTSNetHostSquads::Update` names squads (map name, or net
id once the squad's actor channel to this client is open), syncs each squad's members with
`ASquadController::GetSquadUnitsForNetRoster()` (left out: map soldiers, and soldiers hidden without collision,
which is how training-held and cargo soldiers look), reads position, yaw and velocity of each member whose slot
was sent, runs both sender passes, then `SendRosterIfDue`.

Client: `ClientReceiveRoster` -> `FRTSNetClientSquads::ReadRosterMessage` (slots added to and removed from the
soldier table; a removed slot's puppet is removed at once through `RemoveHostDrivenSoldierPuppet`). Soldier
batches -> `ReadMoveBatch`. Per frame `Tick` builds and draws.

## 5. Engine facts

- `AActor::SetReplicates`, `Engine:Private/Actor.cpp:4086-4148`: on an initialized authority actor, false sets
  `RemoteRole = ROLE_None` and takes the actor off the network object list; on an actor that is not initialized
  it sets the fields but logs a warning (`:4145`). Hence the pending list.
- `SetRemoteRoleForBackwardsCompat` is protected (`Engine:Classes/GameFramework/Actor.h:540`), `bReplicates`
  protected, `bAlwaysRelevant` / `bOnlyRelevantToOwner` public (`Actor.h:286`, `:290`).
- The net driver removes an actor with `RemoteRole == ROLE_None` from its list
  (`Engine:Private/NetDriver.cpp:5079-5083`) and skips actors that are not initialized (`:5097`). So a soldier
  whose replication was switched off before the next replication pass is never sent, and a soldier spawned
  after the join never gets an actor channel. A soldier that already had a channel to a client (cannot happen
  with this code: the channel object sets soldiers up before the client's first replication) would have it
  closed and its client copy destroyed.
- `APawn::IsNetRelevantFor`, `Engine:Private/Pawn.cpp:1241-1252`: a hidden pawn without collision is not
  relevant. A training-held soldier (deferred, hidden, no collision) is therefore not sent in the frame between
  its spawn and its set-up either.
- `APawn::SpawnDefaultController` returns on `NM_Client` (`Pawn.cpp:359-364`): a puppet gets no AI controller.
- Spawn order: `Engine:Private/LevelActor.cpp:731-765`; the world's actor-spawned delegate fires before
  `FinishSpawning` of a deferred spawn. `AActor::IsNetStartupActor`, `Actor.cpp:652`.
- `UChannel::NumOutRec`, `Engine:Classes/Engine/Channel.h:90`; `RELIABLE_BUFFER` 512,
  `Engine:Classes/Engine/NetConnection.h:77`; `UNetConnection::FindActorChannelRef`, `NetConnection.h:685`.
- `FStreamableManager::RequestAsyncLoad` (`Engine:Classes/Engine/StreamableManager.h:511`),
  `FStreamableHandle::HasLoadCompleted` (`:97`), `GetLoadedAsset` (`:233`); `UAssetManager::GetStreamableManager`
  (`AssetManager.h:62`).

## 6. Edits to existing gameplay files, each with its standalone argument

All are pure insertions (git: 75 lines added, none removed, in the four files).

1. `Units/SquadController.h:553` `GetSquadUnitsForNetRoster()`: a const inline getter of `M_TSquadUnits`.
   *Standalone:* nothing calls it in a standalone game (only `FRTSNetHostSquads`, `FRTSNetClientSquads` and the
   smoke, all behind the channel); it changes no state.
2. `Units/SquadController.h:564`, `.cpp:4041` `SpawnHostDrivenSoldierPuppet`: returns null unless
   `FRTSNetRole::GetIsConnectedClient(*this)`. Then: the existing `SpawnSquadUnitOfClass`, the puppet mark, the
   owner (`FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner`), `SetSquadController(this)`, add to `M_TSquadUnits`.
   No `OnAllSquadUnitsLoaded`, no tick change. *Standalone:* its first statement returns; and nothing calls it.
3. `Units/SquadController.h:570`, `.cpp:4065` `RemoveHostDrivenSoldierPuppet`: returns unless connected client
   and the soldier carries the puppet mark; then removes it from the list and destroys it. *Standalone:* same.
4. `Units/Squads/SquadUnit/SquadUnit.h:589-590`, `:1663-1664`: `SetIsHostDrivenPuppet` / `GetIsHostDrivenPuppet`
   and `bool bM_IsHostDrivenPuppet = false` (not a UPROPERTY, not saved). *Standalone:* only
   `SpawnHostDrivenSoldierPuppet` sets it, which returns before that off a client. One bool per soldier, placed
   after an existing bool.
5. `Units/Squads/SquadUnit/SquadUnit.cpp:3144`: in `EndPlay`, before the block that reports the soldier's end to
   its squad: `if (bM_IsHostDrivenPuppet) { return; }`. Without it the removal of a client's last puppet would
   run `UnitInSquadDied` and destroy the client's squad actor. *Standalone:* the flag is always false; one
   untaken branch per soldier end. Everything above it in `EndPlay` (ragdoll count, cover, timers) still runs
   for a puppet.

Not gameplay classes: `RTSNetMoveBatch.h` (entry kind 2), `RTSNetMoveEntry.h` (protocol 3),
`RTSNetStateChannel.h/.cpp` (members, RPC, passes; four original lines replaced: the client tick call now shares
one local time with the soldiers, the one `RunPass` line became the two alternating passes, the batch header
takes the pass's entry kind), `RTSNetSmokeSubsystem.cpp` (+2), `RTSNetSmokeSpawnProbes.cpp` (+45),
`compare_net_smoke.py` (+3), `run_net_smoke.ps1` (two switches, echo filter, check names).

## 7. What stays wrong on the client

- A dead soldier's puppet just vanishes: no death animation, ragdoll or corpse. Weapon state, aiming, firing,
  cover stance, crouch, hidden-in-building state and health are not sent. Yaw is the actor's yaw only.
- Soldiers in cargo or held for training are hidden without collision on the host: they have no slot. Each time
  one comes back out it takes a new slot number; a squad that mounts and dismounts often runs through its 32
  numbers and then reuses the longest-free one (10 s wait).
- The client's squad actor stays where it was spawned with its tick off; anything that reads the squad's own
  location, formation or UI state there is stale. Its soldier list holds the puppets.
- Soldiers placed in the map stay engine-replicated copies and are outside the roster; a map squad that is
  destroyed on the host leaves its client copy standing unless the engine removes it. Two map squads with the
  same name in different sublevels would be confused (first match wins).
- A squad's owner is sent once with its identity; a later change of owner is not resent.
- Team weapons: crew only, no gun, unless `-RTSNetTeamWeaponGuns`.
- A roster message the client refuses (cannot happen with matching builds) leaves its slots without puppets and
  their batches never acknowledged; counted (`roster_refused`), not repaired.
- A puppet is spawned locally, so it has `ROLE_Authority` on the client: any `HasAuthority()` test in soldier
  or weapon code passes for it. The project's gates use `FRTSNetRole::GetIsConnectedClient`, which holds for a
  puppet, but every authority test in code a puppet runs is unchecked. The gate 3 probes (client-side damage,
  run-over) may now pick a puppet as their soldier; expected to hold for the same reason, not run.
- Not verified, all need a run: `ASquadUnit::BeginPlay` and the Blueprint BeginPlay of soldier classes on a
  client (cover subsystem registration, voice-line timers, the data callback of `SetSquadController`); the
  Blueprint BeginPlay of a replicated runtime squad on the client; a selected puppet that is removed (the
  selection may dangle); child actors of a puppet (weapon) at removal.

## 8. Checks, how each can fail, blind spots

Unit tests (`RTS.Net.State.`), all in `RTSNetSquadRosterTests.cpp`: `SquadSlotId.Wire` (known bytes of seven ids
from the Python model, round trip, invalid ids), `Roster.SlotNumbers` (deaths leave gaps, reinforcements get new
numbers, reuse only after all were used and the wait), `Roster.Wire` (the 112-byte known message, every cut
prefix refused unless it ends on a record boundary, oversize texts), `Roster.Diff`, `Roster.HostToClient`
(host table through messages into a client table), `Roster.ManySquadsAndSlotReuse`,
`Roster.SlotReuseWaitsForTheClient`, `SoldierEntry.Routing` (a known 14-byte entry lands on its slot's timeline;
an entry for an unknown slot makes the batch unacknowledged while known ones still apply). Each compares against
bytes or values typed in from the independent model, so a change of the C++ format fails them.

Smoke (`run_net_smoke.ps1 -DriveSquads`, `-Seconds 90` or more): 8 s after the host's first tick of the drive,
and not before a client joined, the host spawns two player-1 squads beside its camera anchor and one player-2 squad far (15000 cm or more) from the
joined view, marches them between lane ends (player 1 through the command router, player 2 through `ICommands`),
and 12 s after the first squad's first order kills one of its soldiers with `TakeFatalDamage()`. No host-side
reinforce call exists that needs neither a reinforcement point nor resources, so the smoke **kills only**.

| Check | Fails when |
| --- | --- |
| `state_squads_arrive` | a squad the host asked for never got its `spawned` line (no id for the client), fewer than 2 squads spawned, none of player 1 or none of player 2, or a squad has no client `SQUAD` line with its actor and one puppet per slot within 6 s of the host's `spawned` line |
| `state_soldiers_match_roster` | a settled client `SQUAD` line of a driven squad has a mask no host line near it had, fewer puppets than slots, or a different number of soldiers in the squad actor's list; last masks differ; no kill happened; the killed slot is still drawn or in the client's mask 4 s after the kill |
| `state_soldier_position_cm` | p95 above 60 cm or max above 200 cm between the puppet and the host's soldier at the host time the client drew for, while the host's soldier moves; fewer than 200 samples or 30 of a marching squad; a puppet row not placed from keyframes. Bound: 30 cm send tolerance + 1 cm grid + clock + a frame of log lag + the straight line between two 5 Hz host points (reasoning in the script) |
| `state_soldiers_not_engine_replicated` | any host `SOLDIERS` line shows a non-map soldier replicating or with an actor channel to the client; the client has a soldier that came from the engine or that it spawned outside the roster; no puppets; too few lines |
| `state_soldier_bytes` | more than 150 bytes per moving soldier second (about 74 expected), more than 27 bytes per entry, or under 60 soldier seconds of movement |

All five fail on a `SQUADDRIVE failed` line; none is written when the host ran without the switch (the run script
then does not ask for them). The client writes `SQUAD` lines for at most 48 squads (spawned squads first, newest
first) and `TRACK` lines for at most 120 puppets of spawned squads; what was cut shows as `squad_lines_cut=` in
its `SOLDIERS` line and as `SQUADTRACKS ... cut=1` lines, which the comparison reports. On a map where more than
that many runtime squads exist the driven squads could still lose rows and fail falsely.
The comparison was tried on 16 synthetic logs (one passing, one per failure above):
each gave the expected PASS/FAIL pattern. That proves the script, not the game.

`gate5_no_squad_soldier_spawned_on_client` and `gate5_no_gameplay_actor_spawned_on_client_by_itself`: a local
soldier is now passed over only when the state channel's puppet list holds it (or its carrier). Only a roster
message of the host fills that list, so a soldier the client spawns any other way (the squad's own loading, a
reinforcement, a field kit, a direct call of `SpawnSquadUnitOfClass`) still fails both. The removal watch
(`gate5_no_gameplay_actor_removed_on_client_by_itself`) passes over a destroyed soldier that carries the puppet
mark. Blind spot: code that called `SetIsHostDrivenPuppet(true)` on a self-spawned soldier and destroyed it
would slip through the removal watch (the spawn checks would still catch it while it lives).

Blind spots of the smoke: one PC (clocks equal, no loss); no reinforcement; no cargo or training; no map-placed
squads unless the map has them; yaw reported, not judged; animation not looked at; three squads say nothing
about the reliable buffer under hundreds of squads (the unit tests cover the message size limit only).

## 9. What was run

- `python Tools/Multiplayer/squad_roster_model.py --check`: the 9 known byte arrays in the test file equal the
  model (7 slot ids, the 112-byte roster message, the 10-byte six-soldier squad). This compares typed arrays
  with the model; the C++ was not run.
- A Python port of the roster reader on every prefix of the known message: whole-message boundaries at 1, 35,
  65, 87, 103, 109, 112 bytes, as the test expects.
- `move_entry_model.py` for the soldier entry bytes (14 / 25).
- `compare_net_smoke.py` with the squad module on 16 synthetic `results.txt` files; `ast.parse` of the Python
  files; the PowerShell parser on `run_net_smoke.ps1` (0 errors). No Unreal process was started.

## 10. Proposals for files of other sessions (not edited)

`Units/TeamWeapons/TeamWeaponController.cpp` and `Units/TeamWeapons/TeamWeapon.cpp`:
1. Client gates in `ATeamWeapon::BeginPlay` and its tick / turret base classes (`AEmbeddedTurretsMaster`,
   `ACPPTurretsMaster`), as `ASquadController::BeginPlay` has: then the gun can be replicated by default and
   `-RTSNetTeamWeaponGuns` dropped.
2. In `ATeamWeaponController`: anything that spawns the gun or attaches crew to it in BeginPlay or on
   `OnAllSquadUnitsLoaded` should return on a connected client (the client's controller copy is a shell; the
   crew are puppets).
3. A host-driven entry to bind the replicated gun to the client's controller copy (`SetHostDrivenGun(ATeamWeapon*)`),
   so selection and UI can find it; and the gun's deployed / packed state and yaw as replicated or channel data.
4. Crew puppets stand at their keyframes; the carried-gun and push animations need the crew role per slot (one
   byte per slot in the squad record would do; the format version allows it).

`AAircraftMaster.cpp`: untouched and not needed by this slice.

`ASquadController` follow-ups for a later slice (this session's files, left out to keep the edit minimal): a
death entry for puppets (`KillHostDrivenSoldierPuppet` with the death type), and a host hook when a squad's
owner changes.

## 11. First run (round 1) and what round 2 changed

Run by the coordinator: build, unit tests, `run_net_smoke.ps1 -Label s4_slice3 -Seconds 90 -DriveVehicles
-DriveSquads`. The GPU was nearly full from other work during the run (the host took 82 s to be ready): the
checks are correctness checks, not timings. Passed: `state_squads_arrive` (3 of 3 within 0.8 s, puppets 4/6/4),
`state_soldiers_match_roster` (228 lines, none bad, the kill), `state_soldiers_not_engine_replicated` (31 host
soldiers, none replicating, 31 puppets), `state_soldier_bytes` (71.0 bytes per moving soldier second, 24.6 per
entry, 2.64 entries a second, 17 roster messages of 1028 bytes together).

**Unit test `Roster.HostToClient` failed: the test was wrong.** It expected 7 bytes for a three-slot squad
record; the writer gave 8. The model (`squad_roster_model.py`) says 8: version, record kind, id, flags, mask,
three class indices. The test forgot the version byte. Now 8.

**`state_movement_bytes` failed: accounting.** `MoveBytesSent` counted the soldiers' batches too (143767, of
which 73781 soldiers'). `ARTSNetStateChannel::TrySendMoveBatch` now counts each sender's bytes apart. With the
first run's numbers the vehicles alone are 69986 bytes in 630.6 vehicle seconds = 111 bytes a second (limit 150).

**`state_soldier_position_cm` failed (p50 48.9, p95 137.8, max 229.4 cm): the host's soldiers move in steps.**
Evidence from the run's TRACK lines:
- The error is all along the line of march (across: 1 cm median), and the client is *ahead*: squads 7 and 8
  between 0 and about 95 cm (median 37 to 58), squad 6 between -67 and 187 cm.
- Host track of squad 6 (far): 235 of 399 moving rows show the same place as the row before; the soldier jumps
  250 cm about every 0.5 s while it reports 500 cm/s. Squads 7 and 8: 100 cm per 0.2 s row.
- `URTSSquadUnitOptimizer` sets the tick interval of a soldier's CharacterMovement to 0.2 s out of the host's
  view and 0.5 s far out of it (`DeveloperSettings.h:2364`, `:2368`). 0.2 s x 487 cm/s = 97 cm, 0.5 s x 500 = 250.
So the host's truth is a staircase. The channel read it every frame: between two ticks the soldier "stood"
while reporting its speed, the send rule saw it fall up to a whole step behind its own prediction and corrected
the client back; the client then ran on at the reported speed until the next correction. The client was a
sawtooth 0 to one step ahead of the staircase (median half a step: 49 cm), and it showed speed spikes (251,
1830, 3162 cm/s in the far squad's rows). Not a clock offset (vehicles through the same clock: p50 4 cm), not
the yaw, not a late draw.

**The fix (host): `FRTSNetSteppedMotion`** (`Game/Net/State/RTSNetHostSquads.h`, pure, unit test
`RTS.Net.State.SoldierSteppedMotion`). Between two ticks of a soldier's movement the host takes it to walk on
from its last step at the speed it reports; at the next tick its real place is read again. A soldier that
misses its tick by more than half an interval (blocked, or the interval changed) is read where it stands. A
soldier in view ticks every frame and is read as before. The sender so sees an even walk and sends when the
walk really changes, not at every step.

**What the client should show, and what the check now measures.** The client is to show the soldier walking
evenly from step to step, not copy the steps. The host's TRACK lines now carry `step_t` (the host time the
soldier's place was last new), `fx fy fz` (where the sender was told it is) and `tick` (the interval). The
check's reference is the straight line between the host's steps: the places the soldier really was, at the
host times it got there. Bounds unchanged (p95 60 cm, max 200 cm). A synthetic log with a stepping host and an
evenly walking client passes; one where the client copies the steps fails.

**Expected after the fix** (a small model of the mechanism, `step_sim.py` in the session scratchpad, not a
run): p50 10 to 20 cm, p95 30 to 45 cm. What is left is the send tolerance (30 cm) being reached slowly because
a soldier makes 487 cm/s while it reports 500 (3 cm per 0.2 s step, 7 per 0.5 s step), plus starts and turns.
Entries per moving soldier second should fall well below the 2.64 of the first run. Not known until run: the
max at the start and end of a march of a far soldier (one 0.5 s step is 250 cm; rows around a step with no
speed are not judged).

Left open: time dilation (the tick interval is game time, the wait rule is in host seconds: under slow motion a
far soldier is read standing again before its tick comes); sending the speed a soldier made over its last step
in place of the speed it reports would take out the slow drift.

## 12. Second run (round 2) and what round 3 changed

Run by the coordinator (`s4_slice3b`, same switches): 108 of 108 unit tests; `state_movement_bytes` passed
(105.8); `state_soldier_bytes` 24.9 bytes per moving soldier second (was 71.0), 0.91 entries a second (was
2.64); `state_soldier_position_cm` still failed: p50 2.2, p95 262.0, max 405.2 cm; the near squads were right
(p95 26 and 27 cm), the far squad (0.5 s steps) p95 325.9. **Round 3 was not compiled or run in Unreal.**

What the far squad's rows say:
- Its movement really ticks every 0.5 s: time between steps p5 0.490, p50 0.500, p95 0.507 s. The wait rule of
  `FRTSNetSteppedMotion` (1.5 intervals) was not the cause. The soldier makes 500 cm/s, as it reports.
- The client draws what the host tells it: client against the host's own estimate (`fx fy fz`) p50 0.9 cm,
  p95 15 cm. Across the line of march 0.7 cm.
- 1730 rows lie in steps that ended where the soldier's reported velocity pointed when they began: p50 0.9,
  p95 3.4, max 23.1 cm. All 467 rows over 60 cm lie in the other 534 rows: steps in which the course changed.
- The drive caused those: it counted a squad's wait from the order, not from the arrival, so on the short far
  lane it turned the squad around at full run every 2.0 s (the host's order lines: 706.4, 708.4, 710.4, ...).
- What happens at such a turn: the order reaches the soldier between two ticks of its movement. The movement's
  velocity only changes when it ticks, so the host keeps reading "500 cm/s east" until the next tick, and that
  tick then moves the soldier the whole 0.5 s along the new course (step at 41.605 at x -1092 facing east,
  step at 42.104 at x -1341). The host itself learns where the soldier went during that half second only at
  its end. The client, 0.1 s behind, has walked east to x -890 by then and is pulled back: 250 cm one way plus
  250 the other is the 405 cm.

So the time stamps, the step times and the reference are right; the error is real, and it is one no client can
avoid with what the host knows: a soldier far out of the host's view that changes course is shown on its old
course for up to one tick of its movement and then corrected. For a 0.5 s stepper at a run that is up to
250 cm of wrong way, 500 cm against the truth after a full turn-about.

Round 3:
- The drive now counts the wait from the arrival (3 s), so a squad walks to its lane end, stands, and starts
  back from a stand. Starts and stops are steps next to a standing step and were never judged.
- The check keeps its bounds (p95 60, max 200 cm) for every row of a soldier in view and every row of a step
  whose course the host knew. Rows of a stepping soldier's step that ended more than 30 cm (the send tolerance)
  from where its reported velocity pointed are counted apart: each must stay within twice the way of its step
  plus 30 cm, and they may be at most 15% of all rows, so the class cannot swallow the check. The host's TRACK
  lines carry `vx vy` for this. On the second run's log (without `vx`, velocity taken from `fx`) the check
  gives: known course n=2985 p50 2.1 p95 11.8 cm, max 213.5 (two steps of odd length, 0.67 and 0.37 s, whose
  velocity that log does not tell); course changed 702 rows = 19%, max 405.2, none over its bound. It still
  fails on that log, for the share and the two rows: the old drive's turns at full run.
- Expected on the next run: known-course rows p50 about 2 cm, p95 10 to 20 cm, max under 70 cm (the near squads'
  worst of this run); course-change rows a few percent (squads forming up). Bytes: the sender is unchanged;
  fewer turns should lower the 0.91 entries per moving soldier second a little.

Open decision (not built): how a far soldier's course change should look. Three ways, by cost: (a) leave it:
a pull-back of up to two steps, only for soldiers the host has far out of its own view; (b) the host reads
the movement a soldier was asked for (its path following's direction) between ticks, which shortens the wrong
stretch to the time until the host notices, and still jumps; (c) the client draws soldiers whose movement
steps one tick interval later than the rest (0.2 or 0.5 s more delay): no wrong way at all, exact truth, but
those soldiers are shown later, and the host must send the interval. (c) is the only one that removes it.

## 13. Third run (round 3) and the client's view on the host (round 4, decision A3)

The open decision above is taken: decision A3 in `DecisionLog_WhileOwnerAway_Multiplayer.md`. In a networked
match the host does not throttle the movement of units a client looks at. Units in no player's view stay
throttled. Accepting the error and drawing stepping soldiers a step later were rejected.

### Third run (`s4_slice3c`): why 36% of the far squad's rows were "course changed"

Known-course rows were as expected (2125 samples, p50 2.1, p95 2.4, max 24.5 cm). The check failed on the share
of course-changed rows: 788 = 27.1%, of them 717 of the far squad. The cause is not the classification, not
formation shuffling and not acceleration. It is what a soldier with a 0.5 s movement tick does at its goal:

- Far squad (tick 0.50 on all 906 host lines): 853 moving steps, 298 of them (35%) with the reported velocity
  turned about against the step before, all 298 within 400 cm of a lane end, in runs of up to 7 steps. One
  step at 500 cm/s is 250 cm; the soldier oversteps the goal, turns, oversteps it again: 2459.9 -> 2229.7 ->
  2476.2 -> 2225.5 cm on the lane, with speed 500 reported throughout, for the 2 to 3 s until the next order.
  Only 27 host lines of that squad show it standing. 298 steps of 0.5 s at one client row per 0.2 s are about
  745 rows: the 717 counted.
- Near squads (tick 0.20, 50 cm a sub-step): 0 and 2 turned steps of 829 and 256; their course-changed rows
  (53 and 18, worst 16.5 and 23.9 cm) are squads forming up.

So the rows were real course changes, each seen by the host only at the end of its step. It is also a fault of
the game itself that single player has: a far-throttled squad does not come to rest at its goal. Not touched
here (the optimizer's far settings are gameplay tuning); with A3 it no longer happens where a player looks.

### What was already there, and what round 4 adds

Phase 1 step 2 (commit 58362c5c) had prepared the host side: `URTSPlayerViewsSubsystem` holds views of players
on other machines (`SetRemotePlayerView`), `URTSOptimizer::GetOptimizationDistanceToCamera` tests a unit against
every stored view with the same cone-and-distance rule as the host's own camera, and the two soldier seen-tests
ask `GetIsInAnyRemoteView`. Nothing had ever stored a view. So **no optimizer file was edited**; round 4 only
feeds the subsystem.

How the optimizer decides, as read: each `URTSOptimizer` runs a timer every 0.25 to 0.5 s (random per unit).
It asks the subsystem for the view list (the host's camera read at that moment, plus stored remote views), and
per view: in the cone of the camera's field of view = in view; else within 4000 cm of the camera = in view; else
within 8000 cm = out of view close; else far. In view by any view wins; else the nearest view decides close or
far. There is no frustum and no far limit: the cone has no end.

- `RTSNetViewReport.h`: `FRTSNetViewReport` (place, yaw, pitch, field of view) and the pure `FRTSNetViewRule`:
  when the client sends (every 0.25 s; sooner, but not under 0.1 s, after a move of 500 cm or a turn of 5
  degrees), when the host takes one (not within 0.08 s of the last), what the host refuses
  (`GetIsReportUsable`), what it cuts a report to (`ClampToGameCamera`), the view it makes (`TryMakeView`),
  and the cone test.
- `ARTSNetStateChannel::ServerReportView` (unreliable server RPC): `FVector_NetQuantize` place, yaw and pitch as
  16 bits each, field of view as one byte. The client sends its first player controller's view point
  (`GetPlayerViewPoint`, camera manager's field of view) from the channel's tick.
- Host: rate rule first, then the usable test, one line trace for the ground under the camera, `TryMakeView`,
  then `SetRemotePlayerView(slot, view)`. The slot is the channel's: 2 for the first client, 3 and 4 for
  further ones. The view is cleared when the channel ends and when no report was taken for 3 s.
- `-RTSNetNoClientView` (host): reports are taken and held (and logged) but not given to the subsystem.

Validation and what a client could abuse:

- Refused: a number that is not finite, a camera outside the wire box of the map (the same box positions are
  quantized in), a camera with no ground ever found under it. Counted in `ViewReportsRefused`.
- Cut to what the game's camera can show (counted in `ViewReportsClamped`): the field of view to 5..100
  degrees (the game has 90); the height to 6000 cm above the ground under the camera (the camera arm is 4800 cm
  at its longest, `RTSCameraDeveloperSettings`); the tilt so that the view's upper edge is 5 degrees or more
  below the horizon (the game's flattest tilt, 52 degrees down, leaves 7). The cone test has no far end, but a
  view cut this way meets the ground at most 6000 / tan 5 = 68600 cm ahead: what the real camera shows at
  full zoom-out and flattest tilt, a little more. So a client that lies about its camera can make the host
  un-throttle the units in one such wedge, the same wedge an honest client can look at. That costs the host
  the game's normal in-view cost for those units. It gives the client no information.
  **Corrected in round 7 (section 16, decision A4):** "changes no outcome" was wrong as round 4 built it. The
  stored view also reached every other reader of "in a view" on the host: the optimizer's level (animation,
  shadows, turret and hull presentation, sounds), the death seen flag with its crew and debris bursts, and the
  two gameplay shortcuts of soldiers. Since round 7 a client's view counts for the movement tick and for those
  two shortcuts only; with them a client that lies about its camera can make soldiers in its wedge walk into
  cover instead of being placed there, which costs time on the way, and nothing else.
  On a small map that wedge can still be most of the map: so can the real camera's.
- The ground trace is one line trace per taken report, 12 a second per client at most. A camera beside the
  map (no ground under it) is measured against the last ground found.
- Rate: 12 reports a second are taken at most, the rest are dropped before anything is read. One view per
  client is stored, whatever it sends.

Bytes: `FVector_NetQuantize` at this map's coordinates is about 8 bytes, the angles 4, the field of view 1:
13 bytes of payload, with the engine's bunch header about 20. At 4 a second about 80 bytes a second client to
host while the camera stands, up to 10 a second (200 bytes) while it moves. Estimate; not measured.

Host CPU:

- Single player and a host without clients: unchanged code path. The subsystem holds no remote view;
  `RefreshLocalViewAndGetViews` tests `M_NumRemoteViews > 0` once per optimizer timer run and the list has one
  entry, as before round 4. Nothing new runs per unit. The channel does not exist outside a networked match.
- Networked: one more cone test (a subtraction, a normalization, a dot product) per unit per optimizer run,
  per client. No world lookup: the optimizer caches the subsystem pointer (it did already).
- The real cost: units in a client's view and not in the host's now run at in-view settings on the host.

What each level switches off, and what of it a client can see:

| Level | Soldiers | Vehicles | Seen by a client |
|---|---|---|---|
| Out of view, close (under 8000 cm) | movement tick 0.2 s (4 sub-steps); other ticking components 0.33 s (base interval 0) or twice their interval; skeletons only tick montages; no shadows | actor tick unchanged; turret actors 0.2 s; ticking components 0.33 s or twice their interval; skeletons only tick montages; no shadows | the soldier's place (steps); a turret's aim once turrets are sent |
| Out of view, far | movement tick 0.5 s (2 sub-steps); components 1 s or five times their interval; skeleton tick off unless a montage must end | the vehicle actor's own tick 0.5 s; turret actors 0.5 s; components 1 s or five times; fire feedback (recoil) reset and asleep; skeleton tick off | the same, coarser; the vehicle's place if its movement runs in the actor or a component tick |

Read from `RTSOptimizer.cpp`, `RTSSquadUnitOptimizer.cpp`, `RTSTankOptimizer.cpp`. Which vehicle components
tick at which base interval was not traced. The vehicle position check of slices 1 and 2 passed with far
vehicles, so their hulls did not show steps like the soldiers'; no step analysis was made for them. With a
stored view they are un-throttled in a client's view like soldiers, by the same test.

Not separated: a unit only a client looks at is treated as **fully in view** on the host, animation settings
and shadow flags included, not only its movement tick. Separating them needs a fourth level in
`URTSOptimizer` (movement at base interval, skeleton and primitive settings as out of view close), about 30
lines in `RTSOptimizer.cpp` and `RTSSquadUnitOptimizer.cpp`. The extra host cost of not doing it: the anim
graph of those soldiers ticks (the shadow flags cost nothing, the host does not render them). Proposed as a
follow-up once the cost is measured with a real army; the movement tick alone is what the network truth needs.

### The smoke test

- The client is a spectator far from everything (third run: 39000 cm from the near squads). With
  `-NetSmokeDriveSquads` it now puts its camera once 5000 cm above the second player's driven squad, looking
  straight down (`RTSNetSmokeSquadCamera.cpp`, line `SQUADCAMERA placed|failed`). That is the far squad:
  outside the host's view at the far level (0.5 s steps) unless the view report works. The two squads beside
  the host's camera stay outside both views (0.2 s steps). The host also keeps the far lane 15000 cm from its
  anchor.
  This is the other way round from "near squads in the client's view, one squad in no view". Reason: only
  the far squad makes the position check fail without the view report; the near squads' 0.2 s steps stay
  under 25 cm even at their turns, so with them in the client's view the check would pass with the report
  switched off. Still true: a squad only the client sees, and squads nobody sees.
  Side effect: the spectator's place is the client's view point for the engine's relevancy on the host. Squad
  actors are always relevant and soldiers are not replicated, so the squad checks do not depend on it; the
  vehicle drive's `view_dist` values are taken before the camera moves.
- `VIEW` lines once a second: the host's (held, applied, age, the report, counts), the client's (what it sent).
- Host soldier `TRACK` lines add `views= cv= hv=`: whether the optimizer's rule puts the soldier in the
  client's view and in the host's own.
- `state_client_view_reaches_host`: from 2 s after the camera was placed, every host VIEW line holds a view
  within 50 cm and 1 degree of one the client logged within 1.6 s; at most 5% of the lines older than 1 s;
  nothing refused and nothing cut (the test's camera is inside the limits). It passes with
  `-RTSNetNoClientView` too (the view reaches the host; `given_to_the_optimizer_in=0` says it is not used).
- `state_soldiers_in_client_view_not_throttled`: host rows of soldiers in the client's view and not the
  host's: at most 2% with a tick interval above 0.15 s, 200 rows or more; rows in no view: 90% or more still
  throttled, 50 rows or more (the saving is kept). Fails with `-RTSNetNoClientView`.
- `state_soldier_position_cm`: rows of soldiers in any view are judged strictly, all of them: p95 60, max 200,
  no course-changed class. Rows in no view: known-course rows against the same bounds, course-changed rows
  within their bound, their share told and not judged. Rows between a host line in view and one out of view are
  not judged (counted). Fails with `-RTSNetNoClientView`: on the third run's log with the far squad marked as
  in the client's view the new check gives in-view p95 353.6, max 497.9 cm.
- Blind spots: the views in the log are computed by the test with the optimizer's rule, not read from the
  optimizer; the tick interval is the proof that the optimizer agreed. One client only. A moving client
  camera is not driven. In-view soldiers were never measured before (all three squads were out of view in
  every run so far): expected p50 a few cm, p95 under 30 cm, worst at a sharp turn about 120 cm (section 8),
  but this is the first run that will tell.

Run both: `-DriveVehicles -DriveSquads -Seconds 90`, and the same with `-ExtraHostFlags RTSNetNoClientView`
(expected: the position check and the not-throttled check fail, the rest pass).

Unit tests: `RTS.Net.State.ViewReport.Containment`, `.Validation` (refusal, the cuts of width, height and
tilt, the far edge of a cut view, angle packing), `.Rates`. Python: 26 made-up logs for the
compare script give the expected pass and fail pattern, among them view switched off, camera not placed, view
never held, wrong view, old view, client sees nothing, host sees everything, view cut by the host. Not compiled, not run in Unreal.

## 14. Fourth run (round 4) and what round 5 changed

Runs `s4_slice3d` (view on) and `s4_slice3d_off` (`-RTSNetNoClientView`). The view report did what it should:
on, in-view rows p95 9.1 / max 17.3 cm and no throttled row in the client's view; off, p95 341.5 / max 407.6
and all throttled.

### `state_soldiers_match_roster` failed in both: the test's layout and the check, not the roster

- The map's enemy bombers (two `Rus_PE2_Aircraft_3x250` of player 2) attack the player's flak position at
  about (-21000, -7000 to -8700). The near lane on that side (y -9829) lies beside it. On: the Jager squad
  there lost its last three soldiers within one second at 17607672-673 (`SOLDIERS total=23` to `20`). Off:
  it went from 4 soldiers to 1 in one second at 17607808.7, before the drive's kill was due, hence
  `kill=none`. The third run already showed it (that squad ended with 1 soldier, hp 14.6); it just survived.
  Two driven vehicles died in the same way (Luchs N:56, Puma N:76) and left `Squad_Ger_TankCrew` squads.
- The whole-squad removal works. Host: `squads=6 named=6 soldiers=23` at 17607672.062, `squads=5 named=5
  soldiers=20 roster_messages=8 roster_bytes=708` at 17607673.074 (one message of 3 bytes: the removed
  record). Client: last `SQUAD ... squad=7 mask=14 puppets=3` at 17607671.606, no line of squad 7 after it,
  puppets 23 to 20 at 17607672.609.
- The "bad" lines were another squad. 39 s later a tank crew squad (N:90, crew of a destroyed driven vehicle)
  was given the freed id 7 (ids are reused 10 s after the removal was sent, by design). Host:
  `squads=6 named=6 soldiers=20` at 17607712.268, `soldiers=21` at 17607719.291; client: `squad=7 mask=0
  puppets=0 has_actor=0` from 17607711.647, `mask=1 puppets=1 has_actor=1` at 17607719.663. Both sides
  agree: the crew soldier is hidden without collision for 7 s after the wreck (left out of the roster by
  `GetIsSoldierLeftOut`), and the client looks its squad actor up only when it has a puppet to hang on it
  (`has_actor=0` with mask 0 is that, not a missing actor). The check compared these lines with the dead
  squad's host lines, of which there were none.

Changed:

- Drive: both near lanes on the side away from the flak position (`NearSideOffsetsCm` -5200, -6600 first).
  The kill takes the first marching squad of player 1 with 3 soldiers or more, not blindly the first squad.
  New: 45 s after its first order one squad of player 1 is wiped (`SQUADDRIVE wipe`), so the whole-squad
  removal is tested in every run and not only when a bomber helps.
- Check: a driven squad whose host lines stop 3 s or more before the host's last has ended. Its client lines
  are judged only up to its end; from 3 to 9 s after it the client must hold no SQUAD line and no puppet row
  of that id (later the id may name another squad); the client must have had it before. The check needs one
  ended squad or more, the wiped one among them. The kill is judged within the squad's life.
  On the fourth run's logs: `squads_ended=1 [7:host_last=17607672.1:client_last=17607671.6:
  client_lines_after=0:puppet_rows_after=0]` and the same for squad 6 of the off run; no bad lines. Those
  two logs still fail the check as a whole (no wipe line; the kill of the on run had 2 host lines left).

### `state_client_view_reaches_host`

- 26 to 36 refused reports: all before the camera was placed (`refused=27 .. 35` while `held=0`, then
  `accepted=2 refused=36` and 36 to the end). The spectator starts at (13200, -33250, 1112): no ground
  under it (round 4 refused that) or outside the wire box. Round 5: a camera without ground under it is no
  longer refused (measured against the last ground found, before any against the bottom of the box). A
  camera outside the box stays refused, and the check counts refusals only while it judges.
- The unmatched line (`17607736.3:-1cm`) was the host's last VIEW line, 1.67 s after the client's last
  (17607734.682): the client had left. Host lines after the client's last are no longer judged.
- With `-RTSNetNoClientView` the check passes, as meant: the view reaches the host, `given_to_the_optimizer_in=0`
  tells that it is not used. It failed in the off run only on the refusals. Both logs pass the new check.

### Soldier bytes: 3.29 entries per moving soldier second

Per second of the log (host SQUADS lines), all entries come in the second a squad sets off:

    second  entries  far squad moving  yaw step of its soldiers per 0.2 s (median, max)
    666        98         4.8              67.2  112.3
    667-668     0-6       6.0               0
    672       120         6.0              17.0  128.9
    673-674     0         6.0               0
    678        92         4.8              70.6  109.4
    684        93         6.0              34.7  128.5

A march costs nothing between start and stop; a stop costs one entry (10 entries of 15 bytes for 10
soldiers). A start costs 90 to 130 entries for 10 soldiers, of which the four throttled ones take about 1.5
each (their rate was 0.9 per moving second before and after): 13 to 15 entries per in-view soldier per
start. An in-view soldier that sets off the other way turns its body through 180 degrees in about half a
second, moving from the first frame (speed under 400 cm/s in every row where yaw and course differ by more
than 10 degrees: 84 of 1397 moving rows of the far squad). The yaw rule sends at every 10 degrees with the
yaw rate forced to 0: up to 18 entries for one turn-about. A throttled soldier makes the same turn in two
or three steps. The split between yaw and position (the acceleration ramp, about 2 to 3) was not logged.

- Built: `FRTSNetSoldierFacing` (pure, `RTSNetHostSquads.h`). A soldier faster than 50 cm/s is sent as
  facing its course (the direction of its velocity) while it faces it within 10 degrees or has been off it
  for 0.8 s at most (it is turning there). Off course for longer (walking backwards, pushed), and standing,
  it is sent as it really faces. The client is unchanged: it turns the puppet between two keyframes.
  Visible difference: at a start the puppet turns over the time between two keyframes instead of the
  soldier's half second. Position is untouched, so the position check is not affected. Unit test
  `RTS.Net.State.SoldierFacing`.
- Built: `SOLDIERWHY` line (the soldier sender's reason counters) and `reasons=[...]` in
  `state_soldier_bytes`, so the next run tells the split.
- Expected: 3 to 5 entries per in-view soldier per start instead of 13 to 15; in this drive (a start every
  6 s, far more often than a player's army) about 1.0 to 1.5 entries per moving soldier second, 25 to 40 B/s.
  An estimate until the reasons are logged.
- Proposed, not built: (1) the 30 cm position tolerance widened to 60 cm while a soldier's speed changes by
  more than 50 cm/s between reads (the ramp lasts 0.25 s; error bounded by 60 cm for that long) if
  `sent_position` still dominates the starts; (2) starts of the soldiers of one squad already share batches
  (entries per batch); nothing to gain there.

## 15. Fifth run (`s4_slice3e`): 15 of 16 pass, and the one that did not

- `state_client_view_reaches_host` failed on `cut_to_the_game_camera=25`. All cuts are from before the camera
  was placed: host VIEW line at 17608467.869 `accepted=24 clamped=24`, camera placed at 17608468.085, next
  line 17608468.871 `accepted=29 clamped=25`, and 25 on all 84 lines after it. The spectator's start looks
  level with the horizon (pitch 0); since round 5 such a report is taken and tilted down to 50 degrees
  instead of refused. The check now counts cuts, like refusals, only while it judges
  (`cut_to_the_game_camera_while_judged=0 cut_in_all=25`); on this run's log all 16 checks pass.
- Soldier entries, 812 in 573 moving soldier seconds (1.39 a second, 36.5 B/s), 172 legs of 14 soldiers:
  `first=31 position=327 yaw=188 stopped=175 running_out=91`. Per leg per soldier: 1.9 position, 1.1 yaw,
  1.0 stopped, 0.5 running out.
  - yaw 188: one per start. Below 50 cm/s a soldier is sent as it faces (the old course); above, as its new
    course, half a turn away: one entry, which also carries the new velocity. Not turns while standing (323
    degrees in all for the in-view squad over 90 legs, none for the throttled squads) and not the 0.8 s rule
    (a soldier is off its course for about one 0.2 s row per leg).
  - stopped 175: one per leg.
  - running out 91: not long marches. A prediction reaches 4.0 s, which is also the most the wire's time
    field holds (`FRTSNetMoveEntry::MaxPredictionSeconds`), and a new one is sent when less than 0.3 s is
    left. A leg takes 3.4 to 3.5 s; by the track rows only 3 stretches of movement were longer than 3.7 s.
    Read from the rule, not measured: after a stop the client holds a standing keyframe that ends now, so a
    soldier that then moves faster than 10 cm/s without leaving its 30 cm tolerance (settling into
    formation) is "moving with a prediction that is running out" at once. A longer prediction would not
    change that and needs a wider time field. If it is to be cut: a higher moving speed for soldiers (50
    instead of 10 cm/s) so that a nudge inside the tolerance sends nothing; at most 91 of 812 entries (11%).
    Not built.

## 16. Round 7: the adversarial review (decision A4 and nine more findings)

Nothing of this round was compiled or run (no Unreal process allowed). Python models and the comparison's
synthetic cases were run; numbers below are from those or are expectations, and say which.

### 1. A client's view on the host: movement and nobody-looks shortcuts only (A4)

Round 4 was the first caller of `SetRemotePlayerView`, so every reader of "in any view" went live. Now there
are two questions. `URTSPlayerViewsSubsystem::RefreshAndGetLocalView` is the host's own camera alone;
`GetIsInAnyRemoteView` is the stored views (their cones; no 4000 cm rule). Readers, as classified:

| Reader | Asks | Why |
|---|---|---|
| `URTSOptimizer::GetOptimizationDistanceToCamera` (the level: ticking components, skeleton ticks, shadows, fire feedback) | local | presentation |
| `VehicleFireFeedbackComponent.cpp:54`, `WeaponData.cpp:2892` (camera shake hint) | level, so local | presentation |
| `StandaloneTurret.cpp:559-575`, `:1054-1062`, `SovietShrapnelTurret.cpp:414-418` (aim presentation, rotation sound, presentation tick) | level, so local | presentation |
| `TankMaster.cpp:1775` death seen flag (crew escape proxies, debris bursts, `WreckRegularDeath.cpp:339-351` burst slots), `:1751` and `CrewEscape:1642` logs | level, so local | presentation |
| `SquadUnit.cpp:85-97` `GetWasSquadUnitMeshRecentlySeenByAnyPlayer` -> `:1072-1077` walked cover approach, `:1584-1588` unseen teleport | any view (unchanged) | gameplay shortcut because nobody looks |
| Movement tick: soldier `UCharacterMovementComponent` interval and simulation steps; any `UMovementComponent` among an optimizer's ticking components (wheeled `UChaosTankMovementComponent`); `URTSTankOptimizer`: the owner's actor tick | any view (new hook) | the one thing another machine sees |

How: the optimizer keeps one level per unit, from the local view. `OptimizeTick` also asks
`RefreshIsInRemoteView()` and calls the new virtual `UpdateMovementForRemoteView(bool)` when that answer
changed, and again after a level change while a remote view holds the unit (the level just wrote its own
movement settings). The soldier's override sets the movement interval with the cooldown
(`SetComponentTickIntervalAndCooldown`), so a soldier a client starts to look at does not first finish a
0.5 s wait.

Vehicles, traced: tracked tanks are moved by `UTrackPathFollowingComponent` on their AI controller, which no
pawn optimizer throttles, so they need nothing; `UTrackPhysicsMovement` does not tick; `ATankMaster::Tick`
only turns the hull on the spot, covered by the tank optimizer's override. `ATankMaster` creates a plain
`URTSOptimizer` in C++; no C++ user of `URTSTankOptimizer` was found, it may be live only through Blueprints
(not verified: Content is not searched). The teleports at `TrackPathFollowingComponent.cpp:2297` and
`AITankMaster.cpp:804` do not depend on a view.

*Standalone:* `GetNumRemoteViews()` is 0, so `RefreshIsInRemoteView` is one comparison, no owner location is
read and the hook is never called. `RefreshAndGetLocalView` returns the same single view the old call
returned. **One line of `RTSOptimizer.cpp` was replaced, not inserted**: the call in
`GetOptimizationDistanceToCamera` (`RefreshLocalViewAndGetViews` -> `RefreshAndGetLocalView`), and one
comment line in the header was reworded. Everything else in the six optimizer files and the two subsystem
files is insertion (160 lines).

### 2. Client puppets ran game logic

- `SpawnHostDrivenSoldierPuppet` now spawns deferred, sets the puppet mark (and the owner on the RTS
  component, where the class has it at that time) before `FinishSpawning`, and adds the soldier to the squad's
  list before `SetSquadController` (the idle voice timer reads the index).
- `ASquadUnit::BeginPlay`: a puppet returns before the cover subsystem registration (the last block).
  `UpdateAutomaticCover` is only called for registered soldiers (`CoverFinderWorldSubsystem.cpp:2541`), so it
  needs no gate of its own.
- Overlaps: `SetGenerateOverlapEvents(false)` on every primitive component of a puppet, before and after
  `FinishSpawning`. Selection, the cursor and weapons use traces against the query collision and its channel
  responses, which are left as the class has them; only the begin/end overlap handlers stop firing. A hidden
  puppet (below) has its collision off entirely.
- Unit counts: kept symmetric instead of skipped. The soldier's `URTSComponent` is added by the Blueprint
  (`HpCharacterObjectsMaster.cpp:58` finds it by class), so today the owner cannot be set before `BeginPlay`
  and the puppet registers with the Blueprint's owner; `MatchSoldierToSquadOwner` -> `ChangeOwningPlayer`
  then moves the entry to the real owner. New: a destroyed puppet deregisters
  (`RTSComponent->DeregisterFromGameState()` in the puppet branch of `EndPlay`, for `Destroyed`, when it was
  added and has an owner). So the client's unit manager holds each puppet once under the squad's owner.
- Not done, noted: health bars show the Blueprint's maximum health (health is a later slice); fog of war for
  puppets is the later client-fog step.
- Gate 5 (`RTSNetSmokeSpawnProbes.cpp`): an actor a puppet owns or carries only counts as the puppet's own
  part when it is a child-actor-component part (`GetParentComponent() != nullptr`); anything else is
  `spawned_by_puppet_code`, listed by class and failing the check. What a soldier legitimately carries today
  are components (weapon meshes), no actors, as far as the C++ shows; a Blueprint that spawns and attaches an
  actor in `BeginPlay` would be listed, and then needs either its class named here or a gate.
  Removals: a map squad the client destroys on the host's word (below) is not "removed by the client".

### 3. Slots of hidden soldiers; squads above 32

A soldier out of sight (in a vehicle or building, held for training: hidden and without collision) keeps its
slot. Roster format 2: the squad record carries a hidden mask. Host: `FRTSNetHostSquads::SyncHiddenMembers`
sets it and takes the soldier out of the movement sender; it re-enters once the roster message that shows it
again went out (`GetIsSlotSentShown`), so its first keyframe is where it came out. Client: `SlotHidden` hides
the puppet, turns its collision off and drops its keyframes; a hidden soldier is neither built nor drawn;
`SlotShown` waits for the first keyframe and shows the puppet there (as a jump).
`squad_roster_model.py --cycles`: a squad of six that mounts and dismounts every half second used all 32
numbers and left 4 soldiers without a slot before; now 6 numbers, none refused.
A refused soldier is offered again after 0.5 s, not every frame (no `GetPathName` per frame).

Squad size: no maximum exists in code (`M_InitialSquadUnitClasses` is a Blueprint list, field kits add
soldiers). The cap stays 32 per squad (the slot is 5 bits of the unit id); a larger squad logs one warning
and the client is shown the first 32. Widening changes every soldier entry's id; not done without a squad
that needs it.

### 4-6. Stepped motion and facing (pure rules in `RTSNetHostSquads.h`)

- Step interval: `FRTSNetSteppedMotion::FStep` remembers the movement interval observed at the soldier's last
  real step and uses it until the next real step. Before, an interval that the optimizer had just set to 0
  stopped the extrapolation while the old wait was still running: the soldier was fed as standing at full
  reported speed for up to 0.5 s. Since finding 1 resets the cooldown when a client's view takes a soldier,
  this stall could now only come from the host's own camera taking it; the rule covers both.
- Game time: the wait is compared in game time (`WallSpeedScale`), and a blocked soldier is fed at most 1.0
  interval ahead (was 1.5; the 1.5 remains the wait before it counts as blocked).
- Facing: course facing only above 150 cm/s; the off-course timer starts over only after 0.3 s on course.
- A soldier whose remote role came back (re-possession, `SquadUnit.cpp:2889`) is set up again in
  `ReadMember` (`SoldiersSetUpAgain`).

### 7. Roster repair, map squads

- `0x04`: `URTSNetMatchBootstrap` records the names of map squads destroyed on the host
  (`OnActorDestroyed`, from the host's own login on, networked host only). Every channel feeds them to its
  roster, so a late joiner gets them in its first message, and a squad that dies later is told the same way.
  The client destroys its copy (the squad takes its soldiers along). Limit: a map squad destroyed before the
  host's own login is not recorded.
- Resync: `ServerRequestRoster` (reliable). The client asks when a roster message was refused, or when
  movement for unknown slots kept arriving for 3 s (`FRTSNetRosterResyncRule`); at most every 5 s. The host
  answers at most every 4 s per client: every soldier leaves the sender, the roster counts as unsent and its
  next message starts with `0x05`. The client then drops every squad row and puppet and builds them again:
  a visible flicker, on a path that needs a refused reliable message to happen at all.

### 8-10. Smaller ones

- View slot: `AddRemotePlayerView` takes the first free place; no view is stored when none is free.
- Roster before movement: when a roster message waits, one goes out before the movement passes; if the
  budget does not hold one (916 bytes), the movement passes are skipped for that frame
  (`MovePassesHeldForRoster`).
- No ground under the camera and none known yet: a second trace from the top of the wire box at the camera's
  place clamped into the box; still nothing: the report is refused. No view far under the map.
- Join: puppets are built within 2 ms per frame (`PuppetBuildBudgetSeconds`) instead of 16 per frame. Not
  measured; if a spawn costs about 1 ms, that is 2 to 3 a frame, 300 soldiers in 2 to 3 s at 60 fps, and one
  a frame (5 s) if a spawn alone exceeds the budget. `build_ms` and `build_ms_worst_frame` in the client's
  SOLDIERS line give the real cost.
- Bytes: (iii) the soldiers' moving speed is 50 cm/s (was 10), expected to remove most of the 91
  "running out" entries of run 5 (11% of entries; from the rule, not measured). (i) no change: the yaw
  entries of run 5 are one per start, which is the start notification; the client draws the keyframe's yaw.
  (ii) not built: neither the soldier nor the squad knows its arrival time reliably, and the entry would
  replace the one "stopped" entry per leg, not save one.
- For slice 5: group a batch's entries by squad (the id's squad part repeats).

### Checks added or changed

- Unit tests: `RTS.Net.State.Roster.HiddenSlots`, `.ResetAndMapSquadRemoved`, `.ResyncRule`
  (`RTSNetRosterHiddenTests.cpp`); `RTS.Net.State.SoldierFacing.Hysteresis`,
  `.SoldierSteppedMotion.GameTime`, `.SoldierSteppedMotion.StepInterval` (`RTSNetSoldierMotionTests.cpp`);
  the known roster bytes are format 2 (`squad_roster_model.py --check`: all same).
- Smoke: the client moves its camera once, 22 s after it placed it, above the largest squad of the host's own
  player (`SQUADCAMERA moved`); host TRACK lines carry `level` and `rv`, and `cv` is the cone alone.
- `state_soldiers_in_client_view_not_throttled` (unchanged rule, skips the 3 s after the move): tick 0 in the
  client's view.
- New `state_host_presentation_follows_host_view`: of the rows only the client looks at, at most 2% at the
  in-view level and 98% or more at an out-of-view level while their movement ticks every frame. Expected:
  0% and 100%. With round 4's code (level from any view) every such row would be at level 1.
- New `state_soldier_enters_view_cm`: the rows of the 3 s after the move and every row between a host line
  in a view and one out of it, judged like the position check, p95 per squad. Expected: as the position
  check (run 5: p95 6.7 cm in a view). Blind spot, stated: because a client's view now resets the movement
  cooldown, the stall of finding 4 cannot occur at this entry even without the remembered interval; the
  check fails on stalled data only in the synthetic case (`enter_stall`: p95 over 60 cm), the unit test is
  what pins the rule.
- Synthetic cases (33, all as expected), among them `presentation_follows_client`, `no_level`, `no_move`,
  `enter_stall`. Logs of earlier runs fail the two new checks (no `level`, no `moved`), as they should.

## 17. Sixth run (`s4_slice3f`, round 7 built) and what round 8 changed

17 of 18 state checks passed; 2 of 116 unit tests failed. Round 8 was not compiled or run.

- Unit test `SoldierFacing.Hysteresis` line 60: the test was wrong. A soldier that was off its course for
  longer than a turn takes and faces it again for a moment is sent as it faces (5 degrees, inside the 10
  degree tolerance of its course) until it stayed on course for 0.3 s; the test expected the course itself.
- Unit test `SoldierSteppedMotion.GameTime` line 130: the test was wrong. At double speed one interval of
  0.5 game seconds is 0.25 wall seconds: 250 cm at 1000 cm per wall second, not 500.
- Yaw entries 332 for 122 legs (run 5: 188 for 175): the rule. A start, as the TRACK lines show it
  (`Q:6:0` at t=27.73: 56 cm/s facing 27 degrees, 0.2 s later 332 cm/s facing 157, then 500 facing 180):
  the soldier turns about while it runs up. Between 50 cm/s (moving for the send rule) and 150 cm/s (course)
  it was sent as it faced, mid-turn, and then as its course: two to three yaws per start. Now
  (`FRTSNetSoldierFacing::UpdateHasCourse`): a soldier that leaves a stand has its course from its first
  moving read for 0.5 s (`StartSeconds`); after that only above 150 cm/s. A shuffle is sent as a course for
  its first half second, then as it faces; a soldier that slows down gets no start. Expected: one yaw per
  start again.
- Position in a view p95 17.7 cm (run 5: 6.7): not the camera move (squad 6 before the move has the same)
  and not rows of acceleration. It is the half second after each start: the last entry of the start (the yaw
  at 150 cm/s) carried a velocity from mid-acceleration (441 cm/s for a soldier that then marches at 500),
  and the puppet fell 17 to 25 cm behind before the 30 cm tolerance sent the correction (drawn speed 441,
  then 748 to catch up). Inside the send tolerance; median unchanged at 2.1 cm. With one yaw at the first
  moving read the later entries of a start are position entries again, as in run 5; expected to fall back,
  not proven without a run.
- `state_clock_within_ms`, one sample 56.9 ms behind, at 17611968.508: the client's first frame after one
  frame of 1.38 s (no client line between 967.130 and 968.508). That frame is the engine spawning the
  replicated vehicles and squads of the drives with their classes loaded on the spot (client.log frame 803:
  `FlushAsyncLoading`, then the BeginPlay lines of T-26, Panzer IV, T-34...). Not the puppets: they were
  built after it, 30.8 ms for 14 in all, worst frame 6.1 ms (so one spawn is about 2.2 ms and the 2 ms budget
  builds one to three a frame). No reset, no request, no map squad removed. Run 5 has the same frame at
  0.79 s. The next sample, one second later, is within 10 ms; position rows are only judged from 2 s after
  the camera was placed (970.7), so no judged row was drawn with it. Proposal, not built: the comparison
  leaves out a clock sample whose STATE line came more than 0.25 s late (a long client frame) and counts it;
  the clock filter itself should stay as it is.
- `resends=30`: all between the SQUADS lines of 965.66 and 969.67, none later: the host's acknowledgements
  stalled with that client frame (`rtt_max_ms` 1208 to 1306 at 968 to 969) and its resend rule fired.

## 18. Seventh run (`s4_slice3g`, round 8 built) and round 9 (smoke and comparison only)

116 of 116 unit tests; 17 of 18 state checks. Round 9 changed no gameplay or State file and was not compiled.

- `state_soldier_enters_view_cm` had 10 rows: the camera moved at 776.96, the moment the squads' leg ended
  (order at 773.38, a leg takes 3.5 s; next order 779.4), so the squad stood for 2.5 of the 3 judged seconds.
  Run f had 116 rows by luck of timing. Now the client's camera waits, after its 22 s, until the target squad
  was seen standing and then sets off (more than half its puppets drawn faster than 200 cm/s): about 3 s of
  march are left. After 15 s without a start it moves anyway. Target: a squad of the host's own player that
  never lost a soldier (the drive kills in one squad and later wipes that one), then the larger. Expected:
  about 100 rows; the minimum of 20 stays.
- `state_clock_within_ms`: a sample whose STATE line came more than 0.25 s after its second is skipped and
  listed (`skipped=N [...]`); more than 2 skipped fail. On the logs of runs e, f, g: one skipped each (the
  frame in which the engine spawns the drives' actors: 0.43, 0.59, 0.45 s late), all three pass; run f's
  -56.9 ms is that sample.
- Yaw entries, 298 for 160 starts (run e: 188 for 172). Read from the host's TRACK lines:
  - 160: one per start (the course from the first moving read).
  - 34 or more: one soldier, `Q:6:4`, after the camera left its squad. Its movement ticks every 0.5 s then;
    it overruns its goal by a step of 250 cm and walks back and forth over it for the rest of the run,
    reversing its course every step. Nobody sees it. (The third run had the same; it is the game's own
    behaviour for a soldier at a 0.5 s tick, not the channel's.)
  - Not standing turns after arrival: 15 such turns in 156 stops, 213 degrees in all.
  - The rest, about 100, 0.65 per start: by inference the turn before the start. A soldier that ticks every
    frame begins to turn before it is faster than 50 cm/s (run f: 27 degrees turned at 56 cm/s), so a standing
    yaw goes out, then the course. Only soldiers in a view tick every frame, about 60% of the starts here;
    run e had none of it because the course began at 10 cm/s. Not visible directly: the lines are 0.2 s apart.
    Proposal (State file, not edited this round): let `FRTSNetSoldierFacing::StartSpeedCmPerSecond` be 10
    instead of 50, so the course of a start is sent while the send rule still counts the soldier as standing.
- `teleport=4`: counted at 814.9 (2) and 838 to 839 (2), each two seconds after squad 6 stopped: the times
  `Q:6:4` alone still steps to and fro. A step measured against a reported velocity that points the other
  way reads as a jump. By timing; the entry reasons are not logged per soldier.

## 19. Round 10: the second adversarial review

Not compiled, not run. Rounds 9 and 10 are built together. Backups: `p2s4_before\slice3_round10\`.

### 19.1 Roster generation (a keyframe that was acknowledged, then dropped)

The fault: a keyframe batch is unreliable, a roster message reliable. A batch could overtake the message
that showed its soldier again (or the reset record); the client took and acknowledged the keyframe, and the
late message then emptied the timeline. A standing soldier sends nothing more, so its puppet stayed away
until the soldier moved.

- Generation = the number of roster messages the host built for this client (`FRTSNetHostRoster::GetGeneration`;
  every built message is sent) = the number the client received (`FRTSNetClientSquads::GetRosterGeneration`,
  counted also for a message it cannot read). Every message counts, not only those that change a slot: a
  plain count cannot go wrong between the two sides.
- Wire, protocol 3 -> 4: a batch of entry kind 2 carries one byte between its 9-byte header and its first
  entry: the lowest byte of the generation it was built under (`FRTSNetMoveBatchWriter::TryAppendRosterGeneration`,
  `FRTSNetRosterGeneration::ToWire` / `FromWire`). The reader takes the generation with that byte nearest to
  its own; right while the two are less than 128 roster messages apart. Batches of vehicles are unchanged.
- Client (`FRTSNetClientSoldierTable::ReadMoveBatch`): a batch of a generation the client has not reached is
  not read and not acknowledged (`batches_ahead_of_roster`); the host sends its soldiers again. Each soldier
  remembers the generation that gave it its slot or showed it again (`SinceGeneration`). An entry of an older
  batch, and an entry for a hidden soldier, is passed over (`entries_of_earlier_roster`); its batch is still
  acknowledged. `SetSoldierHidden` still empties the timeline: every keyframe in it is of an older generation
  now, because nothing newer could have been read.
- Host (`FRTSNetMoveSender`): a row has a serial that changes when the unit is added again or reset; a sent
  entry remembers it, and an acknowledgement for another serial is ignored (`EntriesAckedForEarlierStay`).
  Before, a late acknowledgement of the old stay could mark the new record's first keyframe as delivered
  (both stays start at sequence 0).
- Tests: `RTS.Net.State.Roster.Generation` (host count; roster first; batch first, then the resend; an old
  batch after the return; an entry for a hidden soldier), `RTS.Net.State.MoveSender.AckOfEarlierStay`, known
  bytes of a soldier batch in `RTS.Net.State.SoldierEntry.Routing` against `squad_roster_model.py`
  (`SoldierBatch`, 24 bytes), `FromWire` across the byte's wrap.
- The byte cannot be misread: the channel holds roster messages back at 64 reliable bunches under way
  (`MaxReliableBunchesUnderWay`), so host and client are never 128 messages apart.
- A roster message that is lost holds up every soldier batch built after it until the engine sent it again
  (about a round trip); the host sends those soldiers again. A client whose count ever differed from the host's would refuse every soldier batch;
  `batches_ahead_of_roster` in the SOLDIERS line would grow without end. Nothing repairs that: it cannot
  happen by loss, only by a bug.

### 19.2 The rest

- Optimizer hooks (`URTSOptimizer`, `URTSSquadUnitOptimizer`, `URTSTankOptimizer::UpdateMovementForRemoteView`):
  the cooldown is reset only when a client's view is gained; when it is lost the plain interval is set, so
  the long wait starts after a step of the short one. The tank's actor tick gets
  `PrimaryActorTick.UpdateTickIntervalAndCoolDown` when gained. Never called in a single-player game.
- `SetOptimizationEnabled(false)` clears `bM_IsInRemoteView`.
- `URTSPlayerViewsSubsystem`: `FillLocalView` holds what both refresh functions did first;
  `RefreshAndGetLocalView` no longer appends and cuts. `GetIsInAnyRemoteView` tests against the cone to the
  screen's corners (half the horizontal view, a 16:9 screen assumed, 2 degrees added: 50.9 for a view of 90)
  and counts everything within `DistanceAlwaysConsiderUnitInFOV` (4000 cm) of the camera. The view list
  itself keeps `CosHalfFov`. The map test `PlayerStatesTestSubsystem::CheckRemoteViews` stood its "behind"
  point 3000 cm from the camera: now 6000, with a point close behind and one at a corner added.
- Roster resync: the stretch of unknown slots is kept per squad id (`FRTSNetRosterResyncRule::FClientState::UnknownOfSquad`).
- Puppet builds: a soldier outside this player's view may use half of the frame's 2 ms; the other half is
  kept for soldiers that may be on screen (a 60 degree cone, or within 4000 cm). Not a strict order.
- Selectability: `USelectionComponent` starts selectable; only `bNeverSelectable`, `OnSquadSpawned(true)` (a
  host path a puppet never takes) and death switch it off. So a puppet is selectable from its build; no call
  was needed in `SpawnHostDrivenSoldierPuppet`. Added: a puppet hidden by the roster is unselectable until it
  is shown again (`SetPuppetHidden`). The client does not know when the host holds a soldier unselectable for
  another reason (spawn delay, parachute); for the command phase. Logged: `selectable=`, `hidden_selectable=`
  in the client's SOLDIERS line, `selectable=` per puppet in its TRACK lines.
- `FRTSNetSoldierFacing::StartSpeedCmPerSecond` 50 -> 10. A soldier that creeps between 10 and 50 cm/s without
  setting off is now sent facing along that creep for half a second, as one between 50 and 150 was before.
- Smoke: a fourth squad stands 2600 cm behind the anchor as the host's camera looks (lane `host_view`),
  under the host's camera and off the vehicle lanes; the client's camera only goes to squads it saw march.
  The host's `cv` asks the gameplay's own query now. The host's vehicle TRACK lines end in
  `views cv hv optimizer level rv mvt_tick actor_tick`. Tanks have an optimizer in C++ (`ATankMaster` creates
  a `URTSOptimizer`).
- Comparison: `state_soldier_enters_view_cm` judges only soldiers with `cv=0 hv=0` at their last host line
  before the move and `cv=1` at a line of the 3 s after it, every row against 60 / 200 cm, 15 rows or more.
  `state_host_presentation_follows_host_view` asks level 2 or 3 and `rv=1` of the rows only the client sees,
  50 rows or more at level 1 in the host's view when a `host_view` squad was spawned (else it says NOT
  JUDGED). The rows of the driven vehicles are told in that line and not judged: the vehicle lanes lie in the
  host's view or in nobody's, and a vehicle that crosses a view's edge does so on every leg while the optimizer
  follows up to half a second late. The soldier batch header counts as 10 bytes.

### 19.3 For later

- Two squads of the map with the same actor name in different sublevels are one name to the roster.
- Squads of owner 0.
- `RTSNetStateChannel.cpp` is at 707 lines.

## 20. F1-F4: four defects of the roster and soldier stream, fixed

Found by reading, none seen in a run. Tests first (`Tests/RTSNetRosterRepairTests.cpp`, 8 tests), then the
fixes. Nothing was compiled or run. Roster format 2 -> 3, protocol version 4 -> 5 (F2); `squad_roster_model.py
--check`: all 11 same.

### F1. A soldier that came back before the client was told stayed frozen

A soldier that goes out of sight leaves the soldier sender (`TakeOutOfSender`); when it is back, `ReadMember`
adds it again. When both happen before a roster message went out (hidden and shown within the wait for room to
send), the roster's sent state never changed, the client was told nothing and kept the soldier's timeline. The
new sender record started at epoch 0, sequence 0: the timeline took every prediction of it for an old one
(`IgnoredStale`), the batch was acknowledged all the same, the host stopped resending. The puppet stood still
until the soldier's next teleport or roster change.

Fix: the epoch is carried over. `FRTSNetMoveSender::GetEpochAfter(UnitId)` is one after the record's epoch (the
same step `FRTSMoveSendRecord::Reset` makes, one byte, wraps); `TakeOutOfSender` stores it in
`FMember::NextStayEpoch` before it removes the unit, and `AddUnit(UnitId, RoundTripSeconds, FirstEpoch = 0)`
starts the new record with it. The client takes a new epoch as a new stay and jumps the puppet there. When the
roster did tell the client (hidden, shown), the client's timeline was reset and any epoch is taken: the carried
one does no harm. Every way out of the sender goes through `TakeOutOfSender`; a member row lives as long as its
slot. Vehicles call `AddUnit` without the epoch and are unchanged. No wire change.

Tests: `MoveSender.EpochCarriedOver` (the record without the epoch is ignored by the timeline, the record with
it is taken; epoch 255 -> 0). The wiring in `FRTSNetHostSquads` needs actors: covered by the smoke run only, and
no smoke drive hides and shows a soldier within one roster wait.

### F2. A client that counted fewer roster messages than the host never asked

A batch built under a roster generation the client has not reached is not read (section 19.1). When the two
counts differ for good, every batch is "ahead", nothing is read, nothing is acknowledged, and the resync rule
saw none of it: it only looked at unknown slots, which a batch that is not read never reports. And a request
would not have helped: the reset answer was counted as one more message on both sides, the gap stayed.

What can make the counts differ: every message the host builds is sent reliably, so only a message the client
does not count. `ClientReceiveRoster_Implementation` returns before counting when the channel does not see
itself as a connected client; otherwise a bug. The other direction (client ahead of host) needs the client to
count a message the host never built, which nothing does; it would show as entries passed over
(`EntriesOfEarlierRoster`) and is repaired by the next reset like the first. Not covered beyond that. The byte
on the batch is right while the sides are less than 128 messages apart; a gap is repaired long before.

Fix, two parts:
- `FRTSNetRosterResyncRule::NoteAheadOfRoster` / `NoteInStepWithRoster`: the client asks for the roster when
  batches ahead of the roster kept arriving for `AheadOfRosterSeconds` = 3 s with no batch
  in step between them (the first version also ended a stretch after a 1 s pause, which made the rule never
  fire for soldiers that stand: section 21, M1). One batch in step ends the stretch: a roster message that was only late (a lost packet
  sent again) asks for nothing. 3 s as for unknown slots; shorter would turn a bad second of the line into a
  full roster resend, which rebuilds every puppet.
- The reset record carries the roster generation of its message (`0x05`, generation as varint; the host writes
  `M_Generation + 1`, the message is counted right after). The client takes it over before it carries out the
  message's changes, so every soldier is held "since" the right generation, and drops the batches it kept. From
  there both count alike again. The full number, not the byte: nothing to guess.

Rejected: taking the generation from the next batch after a reset (a batch from before the reset or after a
later message would set the wrong number: the race the generation exists for); the generation in every roster
message (1-2 bytes per message for something only a bug needs; the reset is sent rarely).

Tests: `Roster.ResyncAheadOfRoster` (the rule alone), `Roster.GenerationMismatchRepair` (host roster and
`FRTSNetClientSquads`: one message never delivered, no batch acknowledged for 3 s, the request is due, the
resend makes the counts equal, the next batch is read and acknowledged and the soldier has its keyframe, later
messages keep the counts equal), `Roster.Wire` (known reset bytes, a reset without generation is refused).

### F3. A batch ahead of its roster message is kept, not dropped

Before: dropped, and the host sent its soldiers again after the resend wait (0.25 s at least, doubling). A
soldier that was just shown or added has an empty timeline for that time, so its puppet appeared late; under
loss of the reliable packet every soldier batch of that moment was lost with it, since the generation is one
number for all squads.

Now `FRTSNetHeldSoldierBatches` (new, pure) keeps the newest 8 batches that were ahead, each for at most 1 s, as
they came off the network. After every roster message `FRTSNetClientSquads::ReadHeldBatches` reads the ones that
are no longer ahead, oldest first, through the same reader as a fresh batch, so the rules for hidden soldiers,
earlier roster and stale sequence numbers apply. A kept batch is never acknowledged, also not when it is read
later: the host sends its soldiers again and that batch is acknowledged, so the host's records need no new
rule and the state channel is not touched. Kept batches are dropped on a reset record and when the host's
clock starts a new time base.

Chosen for accuracy (the soldier is where the host has it up to the resend wait earlier). Cost: one copy of at
most 900 bytes per batch that is ahead, 7.4 KB per client channel once the first batch was kept, nothing
before; nothing on the host, nothing in single player. Rejected: drop and rely on the resend plus F2's request
(simplest, but the late puppet is visible exactly when a soldier appears); acknowledging a kept batch when it is
read (saves one resend, needs the batch number kept and an acknowledgement sent from the roster RPC).

Limits: 8 batches and 1 s. A client with more soldier batches per second than that under a late roster message
keeps the newest; the rest is resent as before.

Tests: `Roster.HeldBatches` (order, 8 at most, 1 s, refusals), `Roster.BatchAheadIsHeld` (kept through a message
it does not wait for, read by its own; a soldier hidden by that message takes nothing; a message later than the
hold reads nothing and the resend is taken), `Roster.HeldBatchGenerationWrap` (generation 255 -> 256, byte 0).

### F4. Small ones

- A soldier batch of the generation byte alone, or without bytes, was refused without a count:
  `FRTSNetClientSquadsStats::MoveBatchesTooShort`.
- Only the squad of the last unknown slot of a batch reached the resync rule. The table now lists the squads of
  the last batch, each once, at most 8 (`GetUnknownSquadIdsOfLastBatch`, a fixed array), and every one is noted.
- Bytes behind the last entry the header counts were not looked at. Now counted
  (`BatchesWithTrailingBytes`) and the batch is not acknowledged: the header counted fewer entries than were
  written, whose keyframes the rest holds is not known, and an acknowledgement would tell the host they
  arrived. The writer cannot produce such a batch (it refuses an entry beyond the count's limit). The vehicle
  reader (`FRTSNetClientUnits`) has no such check yet: not edited here.
- The serial bump in `FRTSNetMoveSender::ResetUnit` is kept. It is not needed for correctness
  (`FRTSKeyframeSendRules::NoteAck` already refuses an acknowledgement of another epoch) but it keeps
  `EntriesAcked` from counting such an entry; `MoveSender.ResetTwiceThenAck` pins both. The serial is 32 bits
  and counts rows ever added: it does not wrap in a match.

New counters are not in the smoke lines yet (`MoveBatchesTooShort`, `HeldBatchesRead`, the held batches' stats,
`BatchesWithTrailingBytes`); `batches_ahead_of_roster` counts as before, once per batch on arrival.

### Files

Edited: `RTSNetMoveSender.h/.cpp`, `RTSNetHostSquads.h/.cpp` (F1); `RTSNetRosterResync.h`,
`RTSNetSquadRoster.h/.cpp`, `RTSNetHostRoster.cpp`, `RTSNetClientRoster.cpp`, `RTSNetMoveEntry.h` (F2);
`RTSNetClientSquads.h/.cpp` (F2, F3, F4; 577 lines); `RTSNetClientSoldierTable.h/.cpp` (F4);
`Tests/RTSNetSquadRosterTests.cpp` (known bytes, 679 lines); `Tools/Multiplayer/squad_roster_model.py`. New:
`RTSNetHeldSoldierBatches.h/.cpp`, `Tests/RTSNetRosterRepairTests.cpp`. No file of slice 4 and no state channel
file was edited. All of it runs on a net channel only: single player is unchanged.

### Smoke coverage of F1-F4 (added later)

The counters of these fixes are in the smoke lines and in the detail of `state_soldiers_match_roster`, and `-DriveHideShow` hides and shows one soldier (`state_soldier_shown_again`): see section 18 of `RuntimeSpawnsRemovals_Step4Slice4_Multiplayer.md`.

## 21. Second review of F1-F4: M1, M5, L2, L6

Not compiled, not run in Unreal. No wire byte changed (protocol 5, roster format 3). The parts of the same review
that concern the world records and the channel (M2, M3, M4, L4, L8) are in section 19 of
`RuntimeSpawnsRemovals_Step4Slice4_Multiplayer.md`.

### M1. The resync rule never fired for soldiers that stand

A soldier that stands is sent once and then again only while it is unacknowledged, with a wait that doubles from
0.25 s up to `FRTSKeyframeSendRules::MaxResendWaitSeconds` = 2 s. Both stretches of the resync rule ended after a
pause of 1 s (`AheadOfRosterGapSeconds`, `UnknownSlotGapSeconds`), so with only standing squads in view every
batch started a new stretch and the 3 s were never reached: the client never asked.

- Ahead of the roster: no gap rule any more. The client asks when at least `MinAheadOfRosterBatches` = 2 batches
  ahead arrived, the first at least `AheadOfRosterSeconds` = 3 s ago, with no batch in step since. Only a batch
  in step (or a reset) ends the stretch. A batch that was kept and is read when its roster message arrives also
  counts as in step.
- Unknown slots: `UnknownSlotGapSeconds` = `MaxResendWaitSeconds + 1.0` = 3 s, with a `static_assert` that it is
  larger than `MaxResendWaitSeconds`, so the two cannot drift apart again.
- Test: `RTS.Net.State.Roster.ResyncAtResendTimes` runs a real `FRTSNetMoveSender` for one standing soldier
  nobody acknowledges at 30 passes a second for 14 s, takes the times it sent, checks that pauses longer than 1 s
  occur and none longer than the cap, and feeds those times to both rules: each must ask between 3 s and 8 s.
  With the rule as it was, neither asks (worked through by hand and with a few lines of python on the
  schedule below; the fix and the test were written together and not compiled, so the test was not seen to fail). `Roster.ResyncAheadOfRoster` lost its "a pause starts a new stretch"
  assertion and got "one batch alone never asks, the second does however long after".
- The ahead rule now has no way to tell "two stray batches 3 s apart with nothing between" from a real
  mismatch; that asks once for nothing. Accepted: with nothing in step in 3 s there is nothing else to go by.
- Time to the request at the standing pace: sends at 0, 0.25, 0.75, 1.75, 3.75 s, so 3.75 s.

### M5. Entries passed over for a shown soldier for too long

A client that counted more roster messages than the host, or one half a turn of the generation byte (128
messages) apart, reads every batch as "built before this slot got its soldier" and passes the entry over
(`EntriesOfEarlierRoster`); that is silent, acknowledged, and the soldier never moves. Nothing known produces
it; this is the guard.

- `FRTSNetClientSoldier` counts the batches in a row whose entry for it was passed over while it is not hidden
  (`NumPassedOver`, `PassedOverSinceSeconds`); an entry that is taken and a hide/show clear it, and so does a slot that is added anew.
- `FRTSNetRosterResyncRule::GetIsPassedOverTooLong`: `MinPassedOverBatches` = 2 or more, the first
  `PassedOverSeconds` = 3 s ago or more. Then the client asks for the roster (`NoteRefusedMessage`; the request
  interval of 5 s still limits it); the reset answer carries the host's count and every soldier is held since it.
- That rule alone has the flaw of M1 in a weaker form: a passed-over entry does not keep the batch from being
  acknowledged, so the host takes it for delivered and a soldier that stands is never sent a second one. So a
  second rule runs once per frame (`FRTSNetClientSquads::CheckSoldiersNeverTaken`, from `Tick`): a shown
  soldier that took no entry at all since its slot got it or it was shown again (`bHasTakenEntry`) and whose
  first passed-over entry is `PassedOverSeconds` old asks with that one entry
  (`FRTSNetRosterResyncRule::GetIsNeverTakenTooLong`). The search over the soldiers only runs while some soldier
  without an entry has a passed-over one (`bM_HasSoldierToWatch`); in a match without the fault it never runs.
- Why "took no entry": a late entry of the slot's earlier use that arrives after the soldier's own (packets out
  of order) must not ask. Known cost: a soldier that is shown again outside the client's view gets no entry of
  its own; if one entry of its earlier use was still under way, the client asks once after 3 s, and the host
  sends the whole roster once for nothing.
- A hidden soldier's entries are passed over for as long as it is hidden and never ask.
- Counters: table `EntriesPassedOverNotHidden`, client `RosterAskedForPassedOver` (not in a smoke line yet).
- Tests `RTS.Net.State.Roster.PassedOverAsksForRoster` (batches) and `Roster.NeverTakenAsksForRoster` (one
  entry and the frame; the out-of-order case asks for nothing).

### L2. A kept batch knows its clock

`FRTSNetHeldSoldierBatches::FBatch` holds the clock epoch of its batch header (`ClockEpoch`; `Hold` and
`FRTSNetClientSquads::ReadMoveBatch` take it, the channel passes `Header.ClockEpoch`). When kept batches are read,
one of another epoch than the client's is dropped (`HeldBatchesOfOtherClock`). And the check for a new clock
epoch (`FRTSNetClientSquads::NoteClockEpoch`, public so that a test can call it) moved in `Tick` before the early
return for "no soldier held": the kept batches of the old time base are dropped also while the table is empty.
Test `RTS.Net.State.Roster.HeldBatchOfOtherClock`.

### L6. An entry whose unit id is no squad slot

`FRTSNetClientSoldierTable::ReadMoveBatch` noted squad 0 as unknown when `TryFromUnitId` failed (the slot id
was left as it was built). Now such an entry is counted (`EntriesWithoutSlotId`), the batch is not acknowledged,
and no squad is noted: there is none, and a roster resend would not repair it. Test
`RTS.Net.State.Roster.EntryWithoutSlotId`.

### More tests

- `RTS.Net.State.Roster.HeldBatchesInOrder`: two batches (sequence 10 and 11) overtake their roster message; the
  message reads both in the order they came, the soldier stands where 11 has it, and a batch with sequence 9 that
  arrives after is stale and changes nothing.
- The host wiring of F1 (`FRTSNetHostSquads` giving a soldier back to the sender with the carried epoch) has no
  unit test: everything `FRTSNetHostSquads` offers takes actors, a `UWorld` or a `UNetConnection` (`AddActor`,
  `AddAllOf`, `Update`), so it cannot be driven without a world. The smoke step `-DriveHideShow` (`state_soldier_shown_again`, `carried_epoch_adds`) covers that wiring.

### Accepted, not done

L1, L3, L5 and L7 of the second review are accepted as they stand and were not changed in this round.

### Files

`RTSNetRosterResync.h`, `RTSNetClientSoldierTable.h/.cpp`, `RTSNetHeldSoldierBatches.h/.cpp`,
`RTSNetClientSquads.h/.cpp`, `RTSNetStateChannel.cpp` (one argument more at the call);
`Tests/RTSNetRosterRepairTests.cpp` (helpers moved out, one assertion changed), new
`Tests/RTSNetRosterRepairTestBench.h` and `Tests/RTSNetRosterRepairTimingTests.cpp`. All of it runs on a net
channel only: single player is unchanged.

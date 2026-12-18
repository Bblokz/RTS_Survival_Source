# Actors created during a match appear on the client (phase 2 step 4 slice 6, multiplayer)

The review fixes have not been built or run in Unreal. The
python models were run; they prove that the byte arrays in the unit tests equal the model, not that the C++
writers do. Blueprint behaviour could not be looked at (editor bridge down). Paths are relative to
`Source/RTS_Survival/` unless they start with `Tools/` or `Docs/`. Line numbers are of the working tree.

## 1. The design question: engine replication (A) or own world records with local copies (B)

Chosen: **B for every kind.** No kind is replicated by the engine in this slice.

| | A: engine replication | B: reliable world records + host-driven local copy |
|---|---|---|
| Host cost per frame for a standing actor (a standing trench or barrier line is the exception in B: it is read once a second, see kind 11) | An actor channel each; the net driver's consider list and priority pass look at every non-dormant actor at its update rate. With dormancy the actor is skipped, but every state change must wake it (`FlushNetDormancy`) from gameplay code, in ~15 classes | No standing actor reread. A rotating cleanup checks up to eight weak pointers per frame |
| Bytes for a mine | Channel open + class NetGUID export (path, once per class) + spawn transform + initial property block: about 60 to 90 B the first time, about 30 to 40 B after; plus channel close on removal | 23 B in a world message (21 B body); class path told once per client; removal 5 B |
| 200 mines in one frame | 200 channel opens, limited by the engine's own bunch budget, competing with the pawns' channels in the same pass | 4693 B = 6 world messages of at most 900 B, one per frame: 6 frames at 60 fps = 0.1 s. With the class path in every record it would be 22400 B |
| Late join | The engine opens every channel again | The feed starts with live IDs in creation order |
| Host gameplay on the client by accident | `OnRep_` callbacks, `PostNetInit`, `BeginPlay` with `ROLE_SimulatedProxy`; every class needs replicated properties for status, owner, meshes: about 15 classes touched deeply, Blueprint-facing | The copy is the class spawned locally and marked BEFORE `FinishSpawning`; it gets its looks through `NetCopy_` functions that only the copy table calls |
| State with no property | Trench and wire pieces, component meshes made at runtime, concealment per viewer would need custom replication anyway | One `Extra` blob per kind (at most 640 B) |
| Actor references | Free (NetGUID) | Not needed by any kind of this slice: a copy stands alone. An expansion's owner building is not told (see limits) |
| Order against class loading | Engine async load of the class delays the channel (slice 4) | The path is told before the first record that needs it; the copy waits for its class, until the load finishes |

Why B wins on the two design criteria: (1) accuracy: B can carry exactly what the player sees, also state that
is no property (pieces of a line, a runtime-made mesh component, "concealed from the others"); (2) cost: bounded
cleanup for hundreds of standing actors, and 23 B instead of a channel per mine.

What A would have done better, said plainly: movement of physics objects and anything that needs an engine
reference. Neither is in this slice (wreck meshes get sampled poses, independent debris is omitted, section 9).

Rejected: A for expansions only (they are few, about 30 per match) - rejected because their state is the
richest (construction look, pack-up, runtime attachments) and their Blueprints call `InitBuildingExpansion`
in BeginPlay, which on a replicated simulated proxy would need the same gates as a copy anyway. Rejected:
the keyframe movement stream for falling payloads - it is sized and scheduled for units; a payload falls for
a few seconds, so the kind's own state record every 0.1 s (21 B) with a 0.3 s glide on the client is cheaper
and needs no entry in the movement schedule.

## 2. How it works

Host (`Game/Net/State/RTSNetHostRuntimeActors.*`, owned by `URTSNetMatchBootstrap`, started in
`WatchMapSquadsOf` = the host's first PostLogin of a networked match; never in a standalone game):

1. World spawn hook -> one map lookup of the class in a per-class kind cache -> a class of no told kind
   returns there. Otherwise the actor is put in a pending list.
2. Once per frame (host world post-actor tick or `ARTSNetStateChannel::FeedRuntimeActors` -> `Update`, guarded by the frame counter so two
   channels do not run it twice): pending actors that have begun play are classified and read
   (`FRTSNetRuntimeActorKinds::ReadState`) into the ledger and get an id. Actors noted as changed
   (`FRTSNetRuntimeActorNotes`) are read again. Actors in a changing phase are read again on a timer the kind
   returned (0.1 to 1.0 s); a standing actor has no timer.
3. Destruction prunes pending entries immediately and removes tracked IDs. Object keys include serial numbers. A rotating sweep checks up to eight weak references a frame, including between client connections.
4. Not told: startup actors of the map, replicated actors, actors with the seeded-spawn tag (built on both
   sides from the seed, D17), what an expansion spawned for itself as an attachment, and HP actors while the
   old switch `-RTSNetPlainActors` is on.

Ledger (`RTSNetRuntimeActorLedger.*`): id -> kind, class number, newest state, version;
a path table (class, mesh, material paths and component names share it). Ids start at 1, count up and are
never given out twice in a match (`GetLastIdGivenOut`).

Per client a feed (`FRTSNetRuntimeActorFeed`, member of the state channel) subscribes to a queue of unique pending IDs and emits what the ledger holds NOW for each id: Spawned if the client never heard of it, State if the
version is newer, Removed if it is gone and the client knew it, nothing if it is gone and the client never knew
it. At most 64 changes a frame, and only while fewer than 48 world records are unsent.

Client (`RTSNetClientRuntimeActors.*`, member of `FRTSNetClientWorld`): path table with background loads
(`/Game/...` only; `/Script/RTS_Survival.` classes are found, nothing else is loaded), copy table by id.
Spawn uses `SpawnHostDrivenCopy` with the unit spawner's template override. Mark and prepare before construction, then finish, scale, settle and apply the first state. Recheck the component owner after construction.
Per frame only the "busy" copies are looked at (waiting for a class or asset, gliding, rising).

### Wire (world message format 4, protocol version 7)

World record kind 0x03 = varuint body length + body. Body kinds: Class=1 (path number + text), Spawned=2 (id,
kind, class number, state), State=3 (id, state), Removed=4 (id), MapActorOwner=5 (level + name + owner), PieceChanges=6 (ID and ascending byte pairs of index and state).
State: flags, 3 x int32 cm, yaw uint16, [pitch, roll], [scale 3 x uint16 thousandths], [owner], [status,
progress, level+1], [extra]. Model with known bytes: `Tools/Multiplayer/runtime_actor_records_model.py --check`.

| Record | Bytes |
|---|---|
| Mine spawned (body / in a message) | 21 / 23 |
| Expansion spawned, body | 23 |
| State of an expansion, body | 21 |
| Removed, in a message | 5 |
| Trench of 10 pieces, full state body | 182 |
| One changed trench or barrier piece, one-byte ID, body | 4 |
| 200 mines, class told once | 4693 = 6 messages |

Line feeds retain the last full layout per client. State-only piece changes use record 6. Changes to other
fields refresh the full baseline. The client merges pairs even during class loading. Component look flag 0x20
selects a one-based runtime slot instead of a path. Flag 0x40 selects actor space and adds three compressed
rotation axes. The client refuses and logs paths beyond 4096. Both peers must use world format 4.

## 3. The questions the brief asked

- **Late join:** each feed starts with current live IDs sorted by creation order, paths first. Active feeds coalesce each pending ID, including removals. The reliable RPC owns retransmission once a message is handed off.
- **Class loading order:** the feed tells a path before the first record that names it, once per client. The
  client starts the background load at once. A spawn whose class is not there waits; the newest state told
  meanwhile is the one it starts with. A completed load without a class counts as `spawns_given_up`. A
  Removed record for an unspawned copy just drops it (`removed_before_spawn`).
- **Removal:** destroy hook -> Removed record -> client `PrepareRemoval` (per kind: stop timers and effects)
  and `Destroy()`. No death code runs on a copy. The death LOOK (explosion, collapse) is the event stream's
  (D12), not this slice: a copy vanishes.
- **Spawn and destroy in the same frame:** the actor leaves the pending list in the destroy hook before it was
  ever read: no id, no bytes (`gone_before_read`). Destroyed after it was read but before the feed ran: the
  feed finds no entry and the client never heard of it: no bytes (`never_told`).
- **Level instances (A21):** runtime actors are addressed by id, so the level they sit in does not matter. Only
  the MapActorOwner record names a map actor by level + name; it is sent only when the level's name is the
  same on both sides, otherwise counted in `owners_not_told_for_level`.
- **Budget:** world records ride the existing reliable world message (one of at most 900 B per frame), which
  the movement waits for by the existing rule. 200 mines = 4693 B = 6 frames. The feed stops collecting while
  48 records are unsent, so a burst cannot build an unbounded queue in front of class and removal records.
- **Ids never reused:** a counter in the ledger; uint32; 4 billion spawns per match.

## 4. Per kind

"Today" = before this slice. Kinds are `ERTSNetRuntimeActorKind` (`RTSNetRuntimeActorRecords.h`).

| Kind | Host spawn site | Client today | State carried | Read again | Limits |
|---|---|---|---|---|---|
| 1 BuildingExpansion (`ABuildingExpansion`) | RTSAsyncSpawner.cpp:439 and :1164 (hidden at the spawner, placed later BuildingExpansionOwner.cpp:289-332), GA_BuildingParachuteDrop.cpp:254, field defense queue | Nothing | Place, owner, status (`EBuildingExpansionStatus`, bit 0x80 = field defense), progress 0-255, veterancy level, hidden while not Built/BeingBuild/BeingUnpacked/BeingPackedUp, moving while it hangs on a parachute. ReadExpansion writes no component looks | Note at every status change, new construction place and level-up (BuildingExpansion.cpp:1949, :1964, :2912); every 0.2 s while unfinished, 0.1 s while falling | Owner building not told, so nothing on the copy points at its building. Attachments the expansion spawns itself (turrets) are made by the copy's own code, not told. Construction look is `NetCopy_ShowUnfinished` (the class's own construction materials), not the exact animation phase |
| 2 StandaloneTurret (`AStandaloneTurret`) | SkirmishWallTurrets.cpp:277, wall platforms | Nothing | Place, owner | Never | Aim and fire are the event stream. Wall support and anchor not set on the copy |
| 3 DigInWall (`ADigInWall`) | DigInComponent.cpp:221 | Nothing | Place, owner, mesh + first material of its components | Notes at DigInWall.cpp:211 (mesh loaded) and :292 (built) | Only material slot 0 |
| 4 TeamWeaponDigInWall | TeamWeaponDigInComponent.cpp:215 | Nothing | Place, looks | Every 0.2 s until built | Copy does not tick |
| 5 FieldConstruction (`AFieldConstruction`, `AFieldMine`) | FieldConstructionAbilityComponent.cpp:430, RTSBarbedWireLine.cpp:853, AirDroppedMine.cpp:103 | Nothing | Place, owner, status bit 0 = concealed (read from the mine's mesh) | On note | Construction-material animation not shown: the copy stands finished at once. Concealment for player 2 is wrong until `FRTSPlayerStates::GetLocalPlayer` knows the local player (it returns 1) |
| 6 Pickup (`AItemsMaster` family) | ParachutedResourcePayload.cpp:296, Blueprints | Nothing | Place, scale, looks of its mesh components (a supply crate gets its mesh from `InitSupplyCrate` on the host, so it is told) | Never | Contents are not told (the host decides a pickup). `AWeaponPickup::OnStartOverlap` (WeaponPickup.cpp:50) has no gate of its own: it acts only for a squad whose pickup target is this item, which only a host order sets |
| 7 Scavengeable (`AScavengeableObject`, `ACPPResourceMaster`) | ScavObjectAsyncLoader.cpp:63, ConvoyCargo.cpp:354, ParachutedResourcePayload.cpp:243, RadixitePoolCrystalsComponent.cpp:175, Harvester.cpp:1753 | The client's OWN copy from its own loader (P3) | Place, scale, looks of its mesh components | Regrowth notes on each scale change | Amount left is the economy step's |
| 8 Remnant (vehicle wreck and anything `FRTS_Collapse` leaves) | FRTS_Collapse.cpp:444, noted at :459 | The vehicle vanished | Place, rotation, scale, looks | Every 0.25 s for 8 s (it may settle) | Physics off on the copy. Detached static mesh parts use actor-relative poses and a final landing note, including after 8 s |
| 9 AircraftWreck (`AAircraftWreckActor`) | AircraftDeathComponent.cpp:882 / :1077 | Unknown | Place; extra = path of the geometry collection; moving while it holds pieces | Every 0.1 s while falling | Pieces torn off in the air and scatter velocities not told: the copy breaks up with its own scatter where the host's landed |
| 10 FallingPayload | reserved, unused | | | | |
| 11 FieldTrench (`ARTSFieldTrench`) | FieldTrenchPlacementComponent.cpp:113-121 (preview becomes the actor), EnemyBaseTrenchComponent.cpp:808 | Only on the placing machine | Kit, pieces (type, state, place, rotation, length, rise time), at most 38 | Note at `StartConstruction` (RTSFieldTrench.cpp:303); 0.25 s while unbuilt, 1.0 s standing | Longer lines are cut at 38 pieces. Trench modifications not mirrored. Piece meshes load on the spot on the client. Only HOST-issued or AI trenches: a client's own order is not routed (P6) |
| 12 BarrierLine (`ARTSBarbedWireLine`, hedgehog line) | BarbedWirePlacementComponent.cpp:95-102 | Only on the placing machine | Ghost pieces; built pieces arrive as their own FieldConstruction records | Note at RTSBarbedWireLine.cpp:258; as trench | As trench |
| 13 Follower (`AAirDroppedMine`, `AParachutedResourcePayload`, `AGliderTankDelivery`) | AirDroppedMine spawn, GA_ResourceDrop.cpp:176, GA_GliderTankDrop.cpp:95 | Nothing | Place, rotation, looks (payload and parachute mesh components) | Every 0.1 s | Copy does not tick, and its fall is started only by `StartFall` / `StartDelivery`, which the host's ability calls and nothing calls on a copy (AirDroppedMine.cpp:41, ParachutedResourcePayload.cpp:57, GliderTankDelivery.cpp:133; all three start with tick disabled, and no BeginPlay of them starts a timer), so a copy never lands, places a mine or spawns a tank; it glides between words (0.3 s at most). Parachute jumper proxies (`AParachuteJumperProxy`) are NOT done: they carry a soldier, which is the roster's |
| Owner change of a map actor | `ASupplyPoint::SetOwningPlayer` SupplyPoint.cpp:452 | First owner for ever | MapActorOwner record; client calls `ASupplyPoint::ForceCaptureByPlayer` | On note | Level-instance supply points only when levels are named alike |
| Capture actor replaced | CaptureActor.cpp:205-224 (Blueprint) | Uncaptured actor for ever | The map actor's removal is told (`ACaptureActor` added to `GetIsClassWhoseMapRemovalIsTold`); the replacement appears if its class is of a told family | | Blueprint, unverified |

Vision bubbles stay host only. Projectiles, death looks, damage, health, firing: event stream, not here.

## 5. Client gates and what the copies do not run

New in this slice:

| Where | What it stops |
|---|---|
| `Game/Net/State/RTSNetHostWorld.cpp:40` `GetIsTakenAwayOnHostsWord` | Says whether an actor on a connected client is one the host takes away (replicated, copy, map actor whose removal is told) |
| `Collapse/FRTS_Collapse/FRTS_Collapse.cpp:319`, `:358`, `:391`, `:466-470` | P2: a client no longer destroys such an actor at the end of its own collapse; the host's word does |
| `Weapons/Turret/StandaloneTurret/StandaloneTurret.cpp:157` | P7: a client's turret (copy or map) does not start its target search in BeginPlay |
| `Scavenging/ScvangeObjectAsyncLoader/ScavObjectAsyncLoader.cpp:25` | P3: a client does not load and spawn its own scavengeable; the host's arrives as a copy |
| `Missions/PlayerAirDrop/PlayerResourceSafetyNetSubsystem.cpp:44` | A client starts no safety-net drop of its own |
| `Units/Aircraft/AircraftDeath/AircraftDeathComponent.cpp:856`, `:1065` | P5: a client spawns no aircraft wreck of its own |
| `Buildings/BuildingExpansion/BuildingExpansionNetCopy.cpp:81`, `:280`, `Buildings/FieldTrench/RTSFieldTrenchNetCopy.cpp:32`, `Buildings/BarbedWireLine/RTSBarbedWireLineNetCopy.cpp:30` | The `NetCopy_` functions do nothing on an actor that is no copy |
| Copy table: tick off for kinds 4 and 13, physics simulation off for kind 8 | The copy runs no fall, no settle of its own |

Connected clients skip pool crystal creation and regrowth, resource attachment rolls on copies, the skirmish
starting force, construction, defense lines, airdrop fields, perception, difficulty bonuses, escorts, loadouts
and strike decisions. Cargo passenger death, garrison damage and seat shuffle also stay on the host. The
scavenging loader destroys itself on clients. Copies skip local controller and resource manager lookups.

Relied on, from earlier slices (not re-audited line by line in this slice): `AHPActorObjectsMaster`
BeginPlay / `TriggerDestroyActor` gate (HPActorObjectsMaster.cpp:36), `AFieldMine` trigger gate (FieldMine.cpp:152),
`AResourcePickup` overlap gate (ResourcePickup.cpp:88), repair post (RepairPostComponent.cpp:39), destructible
destroy gates, the damage gates of gate family 3.

What runs on a copy that is bookkeeping, and why it is left:
- **Unit manager registration** of expansion and turret copies (through `URTSComponent`): KEPT. The client's
  selection, minimap and health bars read the unit manager; map-placed copies are registered the same way.
- **`InitBuildingExpansion` from the Blueprint's BeginPlay**: runs on a copy as it does on a map-placed copy
  on a client today. Energy supply, extra storage and tech unlocks are applied by the construction-finished
  path of the host, which a copy never runs (`NetCopy_ShowBuilt` only sets the look). NOT verified against
  every Blueprint.
- **Blueprint construction events** (`BP_On...`) are called by `NetCopy_ShowUnfinished/Built` so the copy
  looks as the Blueprint makes it; client switch `-RTSNetCopyNoBlueprintEvents` turns them off if one of them
  turns out to do gameplay.
- Cover registration, resource and mission bookkeeping: no call was added for copies; whether a class does
  them in an ungated BeginPlay was checked for the classes above by reading, not by a run. The smoke prints
  the gate checks of families 3 to 6 on every run; gate 5 now knows the copies (section 7).

## 6. P1 to P8 of the slice 4 note

| | Defect | Now |
|---|---|---|
| P1 | BuildingExpansion: replicate status, owner and placed transform or send them; gate `PostInitializeComponents` on the client; GA_BuildingParachuteDrop.cpp:254 | Status, progress, owner, place and level are SENT. The Blueprint supplies the meshes (kind 1), nothing is replicated, so `-RTSNetPlainActors` stays off and is not needed for expansions. `PostInitializeComponents` (BuildingExpansion.cpp:782-803) is NOT gated: it sets up abilities, the crane rig and the resource converter's ability list, as it does on a map-placed expansion on a client today; no timer or spawn was found in it by reading. GA_BuildingParachuteDrop: no edit; global abilities are gated at their entry (GlobalAbilitiesManager.cpp:1332) and the dropped expansion glides while it has a descent component |
| P2 | FRTS_Collapse.cpp:354/387 `Destroy` outside the client gate | Fixed (section 5) |
| P3 | ScavObjectAsyncLoader.cpp:19 ungated BeginPlay load | Fixed: gate at :25, host's object told as kind 7 |
| P4 | EmbeddedTurretMountComponent.cpp:176 class picked with `RandRange` per machine | Fixed for owners both sides can name: `FRTSNetSharedPick::TryGetSharedNumber` (:181) gives the same number on both (owner name or NetGUID mixed with the mount component name). NOT fixed for a mount on a runtime copy (no shared name yet): random on each side |
| P5 | AircraftDeathComponent.cpp:882/1077 wreck spawn ungated | Fixed: both spawn functions return on a connected client (AircraftDeathComponent.cpp:856, :1065); the host's wreck is told as kind 9 |
| P6 | Trench / wire: the issuing machine's preview becomes the real actor | NOT fixed. Host-issued and AI lines appear on the client. A line the CLIENT places stays on the client only and the host never builds it: needs order routing (the command step) |
| P7 | StandaloneTurret.cpp:138-158 target search on the client | Fixed (:157) |
| P8 | TeamWeaponController.cpp: the team weapon gun (A10) | NOT done: the gun is a unit that moves with its squad, not a standing runtime actor; A10 stands |


## 7. Smoke test

`Game/Net/Smoke/RTSNetSmokeRuntimeActorsDrive.*`, hooked in `RTSNetSmokeSubsystem.cpp` next to the other drives.
Every run: both sides log once a second an `RTACTORS` line (counters) and an `RTACTOR` line per actor (id,
kind, class, place, told fields and independently sampled actor owner, status, progress, shown rank, visibility, scale and visible mesh CRC).

`run_net_smoke.ps1 -DriveRuntimeActors` (host switch `-NetSmokeDriveRuntimeActors`): 10 s in, the host makes
through the game's own functions: an expansion via `StartFieldDefenseConstruction` driven with
`SyncFieldDefenseConstructionProgress` for 12 s then `FinishFieldDefenseConstruction`; a second one finished at
once; a player 2 standalone turret, a mine and a field construction via `FRTSUnitOwnerSpawning::SpawnUnitForPlayer`; a
trench via `PlanOnGround` + `StartConstruction`; a barrier line via `PlanAlongPath` + `SetPlannedPieces` +
`StartConstruction`; a supply crate via `ResourceDropSpawning::SpawnSupplyCratePickup`; a parachuted crate via
`AParachutedResourcePayload::StartFall` as `UGA_ResourceDrop` does (falls 6 s, lands, leaves a crate, destroys
itself); a vehicle of a class the map uses, which it kills 25 s in with a fatal hit so that its death leaves
what it leaves (a wreck, if the vehicle's Blueprint has one). 45 s in it destroys the turret, mine, field
construction, trench and crate. The crate and parachute meshes are borrowed from the map's first expansion. `-DrivePackUp` also calls `StartPackUpBuildingExpansion`.
Classes are taken from actors of the map or from loaded classes; what has no class is logged
`RTDRIVE step=skipped reason=...`, never silently.

NOT driven: a dig-in wall (needs a digging vehicle's ability), an aircraft wreck, a glider, an air-dropped mine,
an owner change. The existing `-DriveRemovals` destroys its vehicle without a death, so it leaves no wreck.

Checks (`Tools/Multiplayer/compare_net_smoke_runtime_actors.py`, `--self-test` runs without a match):
`state_rtactors_appear` (every driven object by host name and ID, including a player 2 turret, and a remnant named by the driven vehicle's wreck hook. Unexpected skips fail. Arrival within 5 s, same class, place within 5 cm once it stands; an actor on its way is not judged for place), `state_rtactors_state_follows`
(actor owner, status, progress, level, hidden, scale, visible meshes and line layout/state within 3 s), `state_rtactors_construction_seen` (one expansion copy
showed 3 progress steps), `state_rtactors_removed` (gone within 4 s), `state_rtactors_nothing_extra`,
`state_rtactors_client_clean` (no refused path or unreadable/refused record, no spawn given up), `state_rtactors_bytes`
(at most 600 B/s average and 8192 body bytes in a rolling second, leaving room for the initial class and layout burst). `state_client_longest_frame_ms` (250 ms) is the existing check and is required in every run.

`state_rtactors_no_copy_gameplay` requires gate 5 and zero `spawned_by_copy_code`. The smoke watches spawns
and destruction during copy construction, state application and removal. Only the copy, child actors and
the expansion's own registered attachments are exempt. The final census checks local carried and owned actors.
`RTCOPY` logs the offending classes. This does not measure resource, cover or mission effects without actor changes.

## 8. Tests

`Game/Net/State/Tests/RTSNetRuntimeActorRecordsTests.cpp`: RTS.Net.State.RuntimeActors.{Wire, WireRefusals,
Transform, ComponentLooks, LinePieces, Ledger, Feed, WorldMessage, IndexedLook, PieceChanges, CompactLedger, PathRefusal}.
`Tools/Multiplayer/runtime_actor_records_model.py --check` (12 cases same), `world_records_model.py --check`.

## 9. Known limits (all of them)

- The copy shows sampled wreck mesh poses. Separate debris and continuous physics are omitted. Aircraft pieces torn off in the air are not.
- A copy vanishes on removal; the death look is the event stream.
- Fog of war on a client is still player 1's; a concealed mine uses the same wrong local player.
- A client-placed trench, wire or field construction is not built by the host (P6).
- An expansion copy does not know its owner building.
- Lines longer than 38 pieces are cut; a state larger than 640 B of extra is refused by the writer.
- Turret copies do not aim or fire. Embedded turrets on runtime copies are picked per machine.
- Class loading: piece meshes of trenches and lines are loaded on the spot by the class's own code.
- The review changes have Python checks only. Blueprint behaviour and the combined smoke still need Unreal.

## 10. M1 combined smoke follow-up

- In `m1_all`, the last live feed had 6,507 body bytes over 94.364 s of host summaries (68.96 B/s).
  The ledger kept logging after disconnect (host.log lines 18628, 18769, 18792). Host summaries now mark
  `feed_present`. The comparator uses the last live feed, or the last nonempty counters in older logs.
  Missing bytes, copies without spawn records and removals without removal records fail the check.
- A bomb landed beside the spare Luchs just before it died (host.log lines 7212?7216). The removal drive now
  destroys its spare at 14 s and keeps map removals at 30 s. The separate Puma kill stays at 25 s.
- Squad 9 lost three soldiers and its last track ended beside a bomb crater (host.log lines 4437, 4657,
  4814, 4833). It had zero of 30 qualifying rows. The soldier position check now lists every failed clause.
  The evidence does not establish that the runtime drive caused the air attack.
- Python replay retained all 24 reference passes. Modeling spare removal at 14 s left seven prior client
  samples in each run. The new timing still needs a combined Unreal run.

## 11. Radixite pools (owner ruling, 2026-12-18)

This supersedes the pool entries above. Every machine constructs the full initial set one tick after BeginPlay.
The map already supplies all slot transforms and fixed timing. Initial crystals are full size. The pool uses
the PIE-normalized level package, actor name, slot and generation to seed the resource before construction.
The resource carries RTSPoolCrystal. Gate 5 counts it as pool_crystals. Other kind 7 resources still use copies.

**Integration dependency** The NoDecal Blueprint calls three scene manipulation helpers for weighted mesh,
rotation and scale. Tools/Multiplayer/pool_scene_rolls.patch contains the required change in the shared library.
Until integrated, initial appearances and amounts can diverge. The pool component alone cannot seed those calls.

The host alone checks blockers and schedules replacements. Reliable world format 5 adds kind 4. After the same
level and actor strings used for a removal, four base-128 integers give slot, generation, amount plus one
(0 destroyed, 1 standing empty), and zigzag start milliseconds. A generation-zero start is always zero.
The connection translates elapsed game time to its host time base, allowing negative starts for growth before
login. A new connection gets the last snapshot for each changed slot. A client waits for the pool and a clock
sample, skips old generations and evaluates growth immediately at the elapsed age. Amount changes use the
resource depletion delegate with the original full amount intact. No growth frames travel on the wire.

Run RTS.Net.State.Pools and the world and runtime record tests. The default RTS_ToCopySmall map has no direct
pool reference. Use Tools/Multiplayer/run_net_smoke.ps1 -Label pools -DrivePools -Seconds 30 to create the same
named Siedetopf above both playspaces. The host cuts then destroys slot zero and lets it return. Every run
requires state_pool_crystals. POOLS census and POOL slot lines are sampled every two host seconds, paired within
0.5 s, and checked for 1 cm position, 2% actor scale, matching look, amount and generation. Missing evidence
fails. A zero census on both sides without the drive establishes only that no pools were observed.

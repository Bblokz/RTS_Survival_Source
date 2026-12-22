# M3 | The guest plays

Design for UE 5.5, starting at protocol 12. Paths start at RTS_Survival/ unless marked Source/.
Line numbers refer to the current source. New class names, limits, estimates and test targets are proposals.
No run results are implied. A day means one experienced implementer's day, including tests and integration.

## Contract and sequence

Two machines. One listen host owns all game rules. One guest sends intent and presents host state.
Both humans share vision. They pay separately. Only the reserved guest may return, and only while paused.
S1 through S7 are sequential acceptance gates. S8 is a handoff. Use a small multiplayer test map throughout.
It needs two starts, an enemy fixture, a pool, destructibles, proxies, a spline, walkable ground and build sockets.
Use the same match mode, data, actors and transports as play. Supply fixture forces through a host start provider.
Keep the test map out of the shipping browser. A missing Coop_Berlin disables its Start with a content error.

Binding sources in Source/Docs/Multiplayer/ (all names end in _Multiplayer.md)

* HostModel_Design, EventStream_Design_M2 including its final ruling, and EventStream_Integration_M2 govern live play.
* SyncStart_Reconnect_M3 and Coop_Requirements set the flow. Coop_Design_Decisions picks 1–14 and the answers settle it.
* Coop_Investigation_Lobby, Coop_Investigation_EnemyAI and Coop_Investigation_Missions identify dependencies.
  Their earlier alternatives do not supersede the picks. DecisionLog_WhileOwnerAway records M1 limits and test history.

| Decision | Why | Rejected |
|---|---|---|
| Keep M1 movement, puppets and runtime copies. Keep M2 delivery and playout. | One authoritative timeline already exists. | A second replicated simulation or movement prediction for the guest |
| Show feedback immediately. Simulate zero orders locally. | A denied sale, queue replacement or ability cannot be undone reliably on a puppet. | Local payment, speculative paths or damage |
| Preserve both slots during takeover. Grant control separately. | Reconnect must restore the same economies and armies. | Converting P2 assets to P1 or adding a substitute AI |
| Restrict the new lifecycle to a marked multiplayer world. | A lobby also has a net driver. A menu can have a battle. | Testing only net mode, controller index or map name |
| Keep the host world in memory. | Only that world has authoritative timers, AI and outstanding work. | Saving a replica as the game or migrating the host |

### Shared implementation rules

The owner approved the new BlueprintCallable launcher **URTSCoopLauncher::OpenCoop** for the separate COOP button. This is the one additive Blueprint entry in S1 through S3. All existing Blueprint signatures and the skirmish menu path stay unchanged.

* Use internal C++ types. No new RTS_SURVIVAL_API exports. Preserve every existing Blueprint signature, property,
  enum value and default. No changes to solo maps, missions, mission Blueprints or the skirmish launcher.
  Give new menu widgets native bindings. Use a separate co-op controller asset if Blueprint setup is needed.
* Keep each new file below 700 lines. Split by responsibility. Existing oversized files such as CPPController.cpp
  get a minimal branch to a separate implementation. Do not copy their bodies or grow them into protocol handlers.
* Outside multiplayer each hook is absent or one cached pointer or bool test. No world lookup before that test.
  No new solo ticks, delegates, scans, allocations, serialization, asset loads, timers or log formatting.
  Use the existing bootstrap for entry. Create match services only for opted-in worlds. Clear them on teardown.
  For processes with several worlds use the fast negative flag then verify the exact world and travel generation.
* Use weak references for external actors and callbacks. Validate member pointers in one reporting helper.
  Hold owned UObjects through reflected strong references. Copy keys before callbacks. Re-resolve after mutation.
  Keep game objects on the game thread. Bound all array counts before allocation. Reject trailing bytes.
* After each gate run existing affected map tests, player states, player input, tech timer, placement and visibility suites.
  Compare Berlin and Marder/Stug solo counters with the recorded baseline on an idle machine.
  Require zero new multiplayer work counters, zero changed scripted outcomes and no repeatable frame cost increase.
  Repeat noisy timings in alternating builds. A repeatable regression blocks acceptance. Retain the owner mission
  and skirmish play check after changes to orders or economy. Never use a solo mission as the co-op test map.

### Transport and compatibility

The merged S4 through S7 implementation uses protocol **16** and world format **7**. The assigned IDs, fixture prerequisites and outstanding work are in [the integration report](M3_S4toS7_Integration_Multiplayer.md). This supersedes the individual proposed allocation numbers. The S1 through S3 checkpoint used protocol 15 and world format 6. The merged revision uses frozen setup schema 2 with host vehicle balance. Prepare carries the balance byte. Loaded starts the remote readiness deadline. Present confirms the guest crossed T with fresh host progress. The per-stage numbers below record the original sequence. See [the merged review decisions](M3_Review1_Fixes_Multiplayer.md).

R means reliable ordered RPC on one owning actor. U means unreliable, sequenced and replaceable.
W means the existing reliable world path. P means a replicated property with a revision, latest value wins.
P can skip revisions. Never use it to deliver an edge. No ordering is assumed between actors, P and RPCs.
Use an owner-only ARTSMatchLink per admitted connection for R and U control. S1 owns its small typed envelopes.
Keep the link separate from ARTSNetStateChannel so readiness can run before that actor's BeginPlay.
Run local host requests through the same handlers in memory. Lobby RPCs live on the lobby controller instead.

| Gate | Protocol / world format after merge | Added or changed |
|---|---|---|
| S1 | 13 / 6 | Control link, map key contract, ready, clock and start |
| S2 | 14 / 6 | Lobby schema 1, travel admission and frozen setup digest |
| S3 | 15 / 6 | Slot table, faction and palette contract |
| S4 | 16 / 6 | Intent, address binding, receipts and line extension in runtime bodies |
| S5 | 17 / 6 | Private baseline, changes, timers and UI notices |
| S6 | 18 / 6 | Vision source changes and private mine knowledge |
| S7 | 19 / 7 | Resume and snapshot framing, W MissionState kind 7 |
| S8 | No M3 change | Later payload semantics require a reviewed version |

Source of truth today is Game/Net/State/RTSNetMoveEntry.h:40 and RTSNetWorldRecords.h:7–23,83.
Advance versions at integration only. Update golden bytes, compatibility tests, search filters and engine network
compatibility together. Reject old peers at admission before decoding changed RPCs. Keep the existing mismatch
stop in RTSNetStateChannel.cpp:100–129,224 and RTSNetStateChannel_Events.cpp:30–46 as a second check.
Expose a named local error even when the engine refuses the handshake first. Never silently disable events.

* Every match envelope carries kind, schema, match nonce (128 bits), connection generation, barrier round,
  payload length and per-stream sequence (32 bits unless stated). A new connection gets a fresh generation.
  Reject stale rounds and unknown required kinds. Use canonical little-endian fields and explicit enum codes.
  Digest sorted, length-prefixed UTF-8 keys and quantized values with SHA-256. Keep M2's map checksum too.
  Hash neither padding nor local pointers. A digest checks equality. It grants no permissions.
* Cap new link chunks at 768 payload bytes. Include headers and RPC overhead in budget accounting.
  Share one per-connection budget across link and channel. Move its initialization earlier.
  Game/Net/State/RTSNetSendBudget.h:7–48 caps total at 90,000 B/s and movement at 60,000 B/s.
  Charge control, W, private state and events against total. Keep heartbeat service and M1 roster/world precedence.
  Reserve up to 4,000 B/s of available total for short controls and receipts. Lend unused capacity immediately.
  Schedule bulk below urgent work. Keep live assured events and state repair progressing. Coalesce superseded UI rows.
  Check connection readiness and reliable backlog before sending as in RTSNetStateChannel_World.cpp:73–103.
  Do not debit refused sends or grow an unbounded reliable queue. Measure engine replication separately.
* Keep the existing live A event retry, latest state, clock delay, roster repair and loss tests.
  In a live generation a late death plays in full. Removal waits for the look where the actor is known.
  There is no 400 ms discard. A fresh snapshot carries persistent results only.
* Keep three time values distinct. Real monotonic time drives budgets, connection timeouts and start T.
  Movement stamps use elapsed real time since T excluding frozen intervals. Retain the current dilation scaling
  in RTSNetStateChannel.cpp:325–334. Simulation time follows actual host game steps including dilation.
  Send U ClockAnchor(epoch, movement ms, simulation ms, rate, tick) with probes and on rate changes.
  Repeat at 2 Hz during play. Use simulation time for game timers. Resume carries both frozen stamps.

### Two-process acceptance

Source/Tools/Multiplayer/run_net_smoke.ps1:308–345,383–466 launches two processes and runs Python comparators.
Game/Net/Smoke/RTSNetSmokeSubsystem.cpp:173–241,354–458,495–569 owns stages, failures and the running clock.
Add a single -M3Case selector, a scenario registry in Game/Net/Smoke/M3/ and compare_net_smoke_m3.py.
Each stage supplies its own drive and comparator module. Keep existing flags and checks. Use -nullrhi on both sides.
Log RTS_NET_SMOKE M3 rows with run, case, side, round, generation, simulation tick, host ms, sequence, check,
expected and observed. Record actual game state independently at both ends. Never log admission secrets.
Require both final summaries, all expected samples exactly once, no unexpected errors, ensures or crashes.
A missing comparator, empty drive, wrong run or timeout fails. Expected refusal cases require the exact reason.
Run clean and with 5% packet loss unless a test specifies otherwise. Use a fixed test seed and 60 Hz target.
Judge time against monotonic clocks or matched simulation stamps as specified. Do not subtract raw machine clocks.
Run a combined positive path per build. Use separate negative launches when rejection ends a connection.
Retain existing scale, runtime, pools and fight gates. NullRHI proves data and callbacks, never shader pixels or sound.

## S1 | Synchronised start · 12–17 days

**Goal.** Both worlds are loaded and compatible before the first simulation step. Nobody joins a running game.

**Today.** Game/Net/State/RTSNetMatchBootstrap.cpp:57–85,172–217,252–261,312–319 watches network worlds,
registers a remote controller at PostLogin and starts a wall clock. It starts map tracking conditionally on events.
RTSNetStateChannel.cpp:78–98,261–345,559–570 starts work in BeginPlay and samples time during traffic.
Game/Net/Events/RTSNetMapIds.cpp:92–105,136–153,180–217,231–288 counts spawned spline children,
waits for BeginPlay and can reserve missing proxies after 30 seconds. Procedural/RTSActorProxy/RTSActorProxy.cpp:23–39
and Environment/Splines/RTSActorSplineSystem/RTSActorSpline.cpp:32–59 are materialization sites.
Player/StartGameControl/PlayerStartGameControl.cpp:55–82 is a local widget and pause flow.
The smoke script polls every two seconds for HOST_LISTENING. Its host already requires a running match.
The connection alone then starts the drive. This is the late start to remove.

| Decision | Why | Rejected |
|---|---|---|
| Hold gameplay BeginPlay and normal world advancement. Precompute identities. | Pausing after BeginPlay already allowed spawns. | Waiting inside the first channel tick |
| Use a real-time control pump and a separate simulation clock. | Loading and pause must allow network progress. | A game timer or movement heartbeat as the only clock |
| Require an acknowledged future start with a failure path. | One fast machine cannot prove the other is ready. | A fixed delay after login |

**Lifecycle.** Add Game/Net/Start/ARTSMatchGameMode, ARTSMatchGameState, ARTSMatchLink,
FRTSStartBarrier, FRTSMatchClock and FRTSMapInventory. Bootstrap owns one context per marked world.
S1 uses a test admission ticket and setup. S2 supplies the real reservation. Only one remote reservation exists.

1. Install the gate before actor initialization through map options and match mode InitGame.
   Hold the mode's normal StartPlay and GameState begin notification. Guard the client's replicated BeginPlay
   path too. Do not let a local StartGame widget release it. Defer RestartPlayer, AI possession, spawners,
   gameplay subsystem starts, timers, overlaps, async completions and physics until release.
   Use world pause for world time and physics plus the explicit start gate for work that ignores pause.
   Audit construction and PostInitializeComponents for early gameplay. Move such work behind the gate in
   multiplayer entry points. Require inert placed actors. No mission script runs during loading.
2. Keep net dispatch, level visibility and asset streaming alive. Use a game-instance real-time ticker
   scoped to this world. Create the link on remote login with owner set. Bring up its control path as soon
   as the owning connection and actor channel are usable, independent of BeginPlay or actor Tick.
   Verify this first with a ping while both BeginPlay counters are zero. If actor RPC routing needs play,
   use an owning controller control endpoint initialized at login for these same envelopes. Never release to ping.
3. Build the actual address table before play on both machines, including events-off tests.
   Refactor the existing key builder. Enumerate loaded startup actors by stable level instance path and actor key.
   Reserve proxy #0 and every included spline ordinal from the same pure placement plan used to spawn.
   Use map seed and authored data only. Do not spawn to count. Include level identity for repeated instances.
   Wait for required sublevels and plans. Reject ambiguous keys. Hash sorted keys and compare count and checksum.
   Freeze IDs. At release bind generated actors into reserved slots. Buffer dependent records until bound.
   Missing or extra bindings are faults. Never renumber or accept a timeout as a completed inventory.
4. Build a sorted class manifest from map actors, selected factions, trainers, abilities, enemy data and
   provider dependencies. Reuse ClassInUse discovery and async loading from RTSNetStateChannel_World.cpp:17–53
   and RTSNetClientWorld.cpp:287–328. Verify cooked class paths against local content. Hold strong load handles.
   Include data revisions and map package digest. Missing assets fail by name. Keep live class announcements
   for unexpected later spawns. No gameplay record, growth, damage, AI, movement or M2 event before release.
5. On release allow the normal BeginPlay chain exactly once per initial world. Start the seed schedule,
   enable simulation on the host and presentation on the guest. Admit input. Start M1/M2 at tick zero.
   Create and initialize the channel's capture state explicitly before gameplay callbacks. Guard against
   duplicate setup in BeginPlay. Tick-zero shots must survive. Keep pre-play traffic control only.

**Wire 13.** Host states are Reserved → Loading → Comparing → Armed → Committed → Running or Failed.
Guest states are Loading → Reported → Armed → Committed → Presenting or Failed. Host runs the same local tests.

| Message | Fields and rule |
|---|---|
| R Prepare and ManifestPart, host to guest | Map key, setup hash, seed, content revision, mode, manifest count, digest, part index/count, class keys. Cap at 4,096 classes and 1 MiB. |
| U Probe and Echo | Sample ID, guest send, host receive and host send in monotonic microseconds. Guest records receive. Probe at 10 Hz. |
| R Ready, each to host | Protocol, world format, map key and digest, setup hash, map ID count and checksum, manifest count/hash, loaded count, failed key, events enabled, clock epoch, sample count, RTT and uncertainty, local prerequisites mask |
| R Arm / Armed | Attempt, proposed host real instant T, simulation base tick, epoch and report digest. Echo T and digest while still ready. |
| R Commit / Seen | Attempt, T, epoch. Echo receipt immediately. Only this attempt can release. |
| R Abort | Attempt, field, expected, actual, safe display reason. Clear the gate only by teardown. |

Take 12 fresh samples. Estimate offset from the median midpoint offset of the four lowest RTTs.
Require those offsets to span at most 10 ms and half their maximum RTT plus span to be at most 50 ms.
Require newest sample age below 300 ms. Host uses its own clock with zero error. Bind the estimate to the
undelayed host clock, separate from Game/Net/Keyframes/RTSHostClockEstimate.h:65–76 render sampling.
Compare equality fields exactly. Check local predicates independently. Report the first failing field on both ends.
Allow 300 real seconds for initial load and 15 seconds for clock convergence after load. Abort on expiry.
Choose T at least max(2 seconds, 8 × measured RTT) ahead. Require Armed by T minus 1 second.
Retry a missed arm with a new attempt up to twice before commit. Require Seen by T minus 500 ms.
After commit, a lost connection or missed deadline freezes or aborts the round. Never roll T forward on one side.
No protocol guarantees simultaneous delivery across a partition. Host never advances without Seen.
Client cannot simulate and shows a wait cover if host progress is absent. Release on the first frame at or after T.
Simulation stamps exclude load and later pauses. Start a new movement epoch and discard pre-release samples from playout.

**Proof.** -M3Case Start emits HOST_LISTENING when admission is open, before match start.
Launch immediately on that signal. Keep the barrier mandatory in every existing gameplay drive too.
Use a run-scoped ticket. Keep endpoint discovery in the external runner. Replace both Running transitions with barrier release.
Start duration, drives, fight checkpoints and comparators at the same simulation origin. Hold guest readiness
for 12 seconds and host readiness for 5 in opposite runs. Sample pre-start every 100 ms. Require zero changes
in game time, physics pose, timer fires, spawned gameplay actors, AI decisions, pool generation and event count.
Require two reports, one commit, one release per side, no negative release error, clean skew ≤50 ms and loss
skew ≤100 ms in estimated host time. Require first keyframes and one tick-zero test event applied once.
Inject bad protocol, format, map count, checksum, missing class, unsettled clock and event mode independently.
Each yields its named failure and zero simulation ticks. Try a second admission while Running and require refusal.

**Unit tests.** Fake clocks with drift and asymmetric delay, stale echo, duplicate Ready, late arm, missing Seen,
teardown during async load, reordered inventory, duplicate instance names, empty proxy, spline order and events off.
**Solo and risk.** Only marked maps use these classes. The bootstrap exits on its existing fast path.
The largest risk is an engine or Blueprint startup callback running early. Instrument the first callback of each kind.
**Ownership.** S1 owns bootstrap, match mode, map IDs, clock, shared budget, link, smoke registry and runner.
Publish the message and scenario interfaces first. S2 backend and S3 pure role tests can proceed alongside it.

## S2 | Lobby service, LAN and co-op setup · 13–18 days

**Goal.** COOP opens a browser. Two people agree on one immutable setup and reach S1 together.

**Today.** MainMenu/RTSMainMenuGameMode.cpp:10–39 primes faction early and spawns controllers.
The lobby investigation identifies StartGameUI and ButtonSkirmish in the menu asset. Verify the graph in implementation.
Skirmish/SkirmishLauncher.cpp:25–71 creates a local menu then opens faction selection.
Skirmish/UI/W_SkirmishSetupMenu.cpp:120–179,891–980,1103–1108 builds native controls.
Skirmish/SkirmishSetupTypes.h:28–30,76–80 describes AI choices. RTS_Survival.Build.cs:93–95 only comments on OSS.
GameUI/GlassButtons/W_GlassIconButton.cpp:72–98 offers a tooltip.

| Decision | Why | Rejected |
|---|---|---|
| URTSLobbyService with IRTSSessionBackend over IOnlineSession | A later Steam adapter and driver configuration leave the callers unchanged. | Widget-owned session delegates or manual socket discovery |
| Own lobby map and non-seamless server travel with a reservation | Controllers can change class. The game instance survives. | Carrying UI objects through travel or two independent OpenLevel calls |
| One host revision and canonical setup | Prevent a last-moment change racing Ready. | Reading local saved faction settings after travel |

**Service.** Put the game-instance subsystem and plain result types in Game/Net/Lobby/.
Keep subsystem initialization empty in solo. Lazy-create the backend under Lobby/Online/ on COOP or smoke entry. Add private OSS dependencies,
enable OnlineSubsystemNull and configure the LAN provider and cook list for the multiplayer build.
Keep the default solo driver and rates. Backend methods are Create, Find, Join, Update, Start, End, Destroy,
Cancel and Reconnect. Resolve connect strings, local user identities, backend credentials and travel routing
inside that adapter. No addresses, ports or platform IDs in game code, widgets, setup, public errors or logs.
Expose only opaque result handles, sanitized display names, map label, seats, compatibility and latency.

* Service states are Idle → Searching → Results → Joining or Idle → Creating → Lobby → Locking → Travelling
  → InMatch → Leaving → Idle. Failed operations clear their delegate handles and return to the last safe screen.
  Use one operation generation and a 15 s timeout per backend operation. Ignore stale callbacks even on success.
  Clean up orphan sessions. Unbind on cancel, failure, travel failure and shutdown. Treat an already absent session
  as destroyed. Host exit removes the advertisement and returns the guest to the browser with a reason.
* Create a two-seat LAN session. Count the host. Open the small listen lobby and advertise only once it accepts.
  Publish mode, protocol, schema, build/content key, map label, open seats and lobby phase. Filter twice, on search
  and at admission. Use backend JoinSession then backend-owned travel. Disable joining in progress.
  Close seats before freezing. End and destroy on leaving. A paused return uses a private reservation in S7.
* Lobby/ARTSCoopLobbyGameMode validates PreLogin, PostLogin and Logout. GameState holds the public revision.
  PlayerState holds sanitized name and host-assigned seat. ARTSCoopLobbyPlayerController owns requests.
  No RTS gameplay controller, state channel, world ledger or mission manager in this map.
* Lobby/UI/UW_CoopBrowser provides Refresh, Host, Join, Cancel and Back, empty/error states and disabled busy actions.
  Add one COOP button beside SKIRMISH in StartGameUI. Bind through a new native menu widget or native menu handler.
  Leave the skirmish graph intact. UW_CoopLobby builds the glass layout in C++. Show both rows, ready state,
  map preview, shared fields, Leave and host Start. Put T_EnergyBlueprint_Icon beside the host name.
  Give the hover target this exact text.

> The host does most of the game simulation and should be the person with the most powerful PC.

**Rules and wire 14.** Lobby schema 1 uses a lobby nonce and revision instead of the match envelope.
Only the host changes shared fields. Each also chooses its own commander, card set and legal variants. Both may choose the same faction. Filter ERTSFaction by the playable
Berlin data set and exclude NotInitialised (FactionSystem/Factions/Factions.h:8–14).
Use ERTSGameDifficulty (Game/Difficulty/GameDifficulty.h:9–40) and ESkirmishPersonality
(Enemy/Skirmish/SkirmishPersonality.h:9–16). Offer NewToRTS, Normal, Hard, Brutal, Ironman and
Balanced, Aggressive, Defensive, Steamroller. Default to Normal, Balanced, Red, Blue and enemy Camo.
Palette IDs follow FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h:40–51.
Humans choose distinct real colours. AI may use Camo or any unused real colour. Reject collisions atomically.

| Message | Fields and effect |
|---|---|
| P LobbyView | Revision, phase, shared map ID, enemy colour, difficulty, personality, two rows of seat, present, host flag, name, faction, palette, loadout summary, ready. Replicate as one consistent view. |
| R EditSelf / EditShared | Expected revision and typed changed fields including self loadout keys. Infer seat from sender. Accept only legal changes. Increment revision and clear both ready bits on every material edit and seat change. |
| R SetReady / Start / Refused | Expected revision, desired ready or Start. Refusal returns current revision and reason. Ready toggles change the mask without changing the setup revision. Only host starts at two occupied, two ready. |
| R Freeze / AckSetup | Match nonce, revision, full FRTSCoopMatchSetup and hash. Ack echoes nonce, revision, hash and local content verdict. Count the host's local acknowledgement too. |
| R TravelGrant | Match nonce, seat, setup hash and opaque single-use admission handle for that seat, privately delivered. Require receipt before travel. |

FRTSCoopMatchSetup is a value. Include schema, protocol, world format, content ID, map ID, match nonce, seed,
event mode, enemy settings, ordered seats and their faction, palette, start ID and resolved loadout data keys.
No widget, backend handle or mutable profile reference. Resolve all choices against the host catalogue.
Both services store the same frozen bytes and hash in memory. Keep credentials separately.
Freeze rejects further edits. A negative acknowledgement, departure or 15 s timeout before travel unlocks,
invalidates grants, clears both ready bits and updates the listing. After both receipts, start the session,
server-travel once and consume each reservation once. On the destination verify the cached hash before actor
setup and again in S1. Recheck occupancy atomically. Reject unreserved direct travel.
A failed load before first release aborts to the lobby or browser. No one starts alone.

**Proof.** -M3Case Lobby launches the guest into the browser on a lobby-ready signal. Drive the real Null search,
join and menu view model in two processes, including refresh twice. Match exactly one run-tagged listing.
Drive 4 valid shared and 4 self edits. Before each set both ready. Require 8 resets to zero and convergence
within 2 s each. Reject guest shared edit, guest Start, duplicate colours, human Camo, stale edit and premature
Start with zero mutations. Accept enemy Camo. Require two equal hashes before and after one travel, two grants,
one S1 release and zero gameplay channels in the lobby. Repeat with a bad hash and require zero travel.
**Unit tests.** Fake backend with reversed callbacks, double cancel and timeout. Exhaust palette triples.
Permute field order, duplicate Ack, replay grant and disconnect during freeze. Compare tooltip and host row data.
**Solo and risk.** Only COOP activates the service. No background session search. Null discovery on one machine,
content cooking and the Blueprint menu anchor require verification. Test actual discovery without a direct fallback.
**Ownership.** S2 owns Lobby/, lobby map, menu integration, build dependencies and provider config.
Run backend and UI work against fake sessions during S1. Integrate travel after S1. S3 owns match-side consumption.

## S3 | Two human slots, one enemy and local colour · 9–13 days

**Goal.** Every system can distinguish owner, human role, relation, controller, collision side and local viewer.

**Today.** Game/Players/RTSPlayers.h:13–28,48–109 fixes human to 1, AI start to 2 and side A to 1.
RTSPlayers.cpp:60–85 and RTSPlayerRelationsSubsystem.cpp:7–26 reset static teams and forward Blueprint calls.
RTSPlayerStatesSubsystem.cpp:14–65,84–93 registers ACPPController pointers and falls back to the first.
RTSPlayerStates.cpp:29–44,71–96 resolves the viewer and controller managers. RTSLocalViewer.h:9–24 assumes
guest 2. Game/Net/State/RTSNetMatchBootstrap.cpp:201–217 and RTSNetStateChannel_Events.cpp:55–62
register the guest opportunistically. FactionSystem/TeamColor/FRTS_TeamColor.cpp:20–55,101–128 paints P1.

| Decision | Why | Rejected |
|---|---|---|
| A human is a configured human seat for the life of this match. | Disconnect and controller replacement must not turn P2 into AI. | Inferring role from a live pointer |
| Keep physical sides as defined. Use team masks for relations. | Channels also support hostile players on the same side. | Moving all humans onto side A |
| Resolve palette by current owner. | Captures and late material creation change the answer. | One game-instance colour or replicated floats |

Add Game/Players/FRTSMatchSlots to the existing slot subsystem. Populate from setup before owner-sensitive
initialization and after the normal relation reset. Host validates the table. Both sides use the same frozen data.

| Owner | Role | Team | Side | Initial driver |
|---|---|---|---|---|
| 0 | Neutral | None | Existing default | None |
| 1 | Human | A | A | Host |
| 2 | Human | A | B | Guest |
| 3 | Soviet AI | B | B | Host AI |
| 4 | Inactive | None | B | None |

* States are Empty → Configured → Bound → Active → Suspended or Delegated → Bound → Released.
  Keep human mask 0x03 and active mask 0x07 until teardown. Check exact valid slots before normalization.
  Reject unset 222 in network input. Resolve legacy enemy defaults to 3 in co-op spawn data before construction.
  Never let a fallback turn an enemy into P2. Register AI only in slot 3. No Berlin placement changes in M3.
* Add FRTSPlayers role overloads taking an immutable world mask for IsHumanPlayer, IsAIPlayer and IsValidAIPlayer.
  Give the existing context-free helpers a fast default path and a match mask for the active game world on
  a single-world process. Keep Blueprint signatures. Pass captured masks to workers. Do not query world state there.
  Static teams and context-free calls cannot distinguish concurrent game worlds. Enforce one active game world
  per multiplayer process, including travel teardown ordering. Use explicit world lookups on all new paths.
  Clear the old registration only if its generation still owns it. Verify returning to solo resets every default.
* Audit role consumers by meaning. Use human for tech, stat sets, economy and grid. Use exact owner plus
  control grant for selection and spending. Use AreHostile and friendly masks for targeting and collision filtering.
  Use local viewer for HUD, outlines, cursor, radio and notices. Keep first-controller helpers local only.
  Explicitly seed both human bits in host visibility. Its current second-slot registration skips known humans
  (Game/Players/Visibility/RTSHostVisibilitySubsystem.cpp:138–175). Do not clear the bit on logout.
* Match admission binds a connection to a slot before any controller cast. Remove registration from the event
  feature switch. Before S5 a test spectator has a link and seat only. No fallback to P1 managers.
  S5 attaches the local ACPPController and host-side remote controller when ready. Each machine has one viewer.
* Resolve paint at initial owner assignment, spawn override, puppet creation, capture, mesh swap and child attach.
  Apply the palette to child primitives at custom data indices 4–7. Clear stale colour for neutral or Camo.
  Refresh minimap and tactical icons too. Check Soviet hulls, infantry, weapons and buildings by material family.
  Record unsupported materials for co-op variants. Do not claim a visible paint mask from a CPU write.

**Wire 15.** R SlotTable before Ready contains revision, active mask, human mask, sorted owner/team/role/faction/
palette/start rows and recipient seat. R SlotsApplied echoes shared table hash and own seat. Block on mismatch.
Reuse existing actor ownership and runtime map-owner updates. Refresh on owner revision. Never send a profile colour.

**Proof.** -M3Case Slots uses 3 owners × 4 representative actor families, plus one neutral capture.
Compare all 16 ordered pairs for owners 0–3, both viewers, two hostile traces across side B and two allied
non-hits. Require 12 correct paint reads per process and zero wrong-owner icons. Transfer 3→2→1→0.
Require four matching reads including clear, then repeat with enemy Camo. Require P2 identity with events off.
**Unit tests.** All mask bits, unset owner, registration before controller, stale logout, fallback denial,
two consecutive worlds and a solo reset. Test palette conversion and missing child material.
**Solo and risk.** Preserve existing constants and solo paths behind one role override test. No world scans.
Residual literal player checks and context-free Blueprint calls are risks. Verify co-op classes before use.
**Ownership.** S3 owns Game/Players/ except grid implementation, colour helpers and spawn owner adapters.
S1 owns bootstrap edits through its registration callback. S6 owns grid internals. S4 codecs can run in parallel.

## S4 | Validated orders · 26–36 days

**Goal.** A guest can issue every gameplay order through one audited route. Its selection never leaves its machine.
Prove the route from intent construction to real host effects before wiring the full guest HUD.

**Today.** Player/PlayerCommandRouter/RTSPlayerCommand.h:15–199,206–366 defines 22 command types,
46 non-empty unit orders, flags, local references and results. RTSPlayerCommandRouter.cpp:175–204,677–891,
1092–1144 derives a player only if unset, accepts object references and logs RTS_PLAYER_COMMAND.
Interfaces/Commands.h:37–59,219–242 and Commands.cpp:596–717,1554,2082 own queue checks, refunds and stop.
Player/CPPController.cpp:260–292,569–573,2002,2725,5307,5616–5644,5724,5880,6917–7581,7791–7843,8290–8382
covers selection, orders, feedback and placement. Other submitters include these files.

| File | Boundary to adapt |
|---|---|
| Player/SquadMovePreview/SquadMovePreviewComponent.cpp:520 | Planned destinations |
| GameUI/TrainingUI/TrainingMenuManager.cpp:74–87,246–249 | Immediate trainer result and hold |
| TechTree/TechItem/TechItem.cpp:49 | Research request |
| Player/SellMode/SellModeComponent.cpp:279 | Sale |
| Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.cpp:118 | Preview actor becoming a trench |
| Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.cpp:99 | Wire or hedgehog line |
| Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.cpp:256 | Spawned modification result |

| Decision | Why | Rejected |
|---|---|---|
| Translate FRTSPlayerCommand to a typed intent before mutation. Rebuild it on the host. | Local references, costs, durations and preview actors are unsafe inputs. | Serializing the struct or replaying log text |
| Reliable ordered requests and explicit terminal receipts | Shift order and payments survive packet loss in sequence. | Unreliable repeated clicks or one RPC per soldier |
| Keep ICommands and the existing queue as the only executor. | Existing error, cancellation and refund rules must agree. | A parallel network queue that also simulates orders |

**Ownership of execution.** Game/Net/Orders/ holds FRTSOrderCodec, FRTSOrderInbox, FRTSOrderResolver,
FRTSPlacementValidator, FRTSOrderExecutor and FRTSOrderFeedback. Keep the existing synchronous Submit for solo.
At every player entry use one multiplayer branch before preview conversion, costs, destruction or local execution.
For multiplayer use SubmitIntent with a pending handle. Fail closed if a connected client reaches the old executor.
Extract a host-only execution entry from the router taking the verified owner and resolved command.
Retain existing log and switch semantics. Use this same path for host human orders without the network hop.
Leave host AI and scripted ICommands alone. Audit direct controller, widget, hotkey, ability decoder and Blueprint
writes by tracing all mutations. Cover each with an intent or identify it as pure presentation in a checked test list.

S4 must work before the full controller. Introduce the host's permanent P2 authority context now under
Game/Net/Players/RTSSeatAuthority. It lives in the match world, independently of the connection.
Use a nonreplicating authority actor with the real resource, tech, card and ability components and owner ID.
Supply explicit owner dependencies where managers cast their owner to ACPPController
(Player/PlayerTechManager/PlayerTechManager.cpp:168–176). Route FRTSPlayerStates manager getters to this
context for P2. Initialize the test faction catalogue and funds on the host. Keep P1 on its existing managers.
No second audio pool or replicated controller is needed for this drive. S5 binds the full controller to this state.
Do not create a second economy in S5. Retain the same context across S7.

**Wire 16.** Use R on the link in both directions. No selection, cursor stream, UObject, path, arbitrary class,
raw name, price, remaining time, ownership claim or trusted success flag crosses the wire.

| Message | Payload |
|---|---|
| Bind / Unbind | Address, incarnation, owner revision, capabilities revision, component key table as needed. Derive common bindings from existing spawn/roster data. |
| OrderPart | Monotone request ID, part index/count, total bytes, digest, typed payload. Single part for normal clicks. |
| Order | Type, unit kind, allowed flags, ability and subtype, ordered source addresses with incarnations, optional target and component key, type-specific fields below |
| Receipt | Request ID, host tick, Accepted / Partial / Rejected, reason, accepted count, ordered per-source ECommandQueueError or extended reason, result address or job ID, affected state revision |
| ReceiptQuery / Reply | Request ID, last processed high-water mark, cached receipt or Expired. Never execute again. |

Use Game/Net/Events/RTSNetAddress.h:22–56 kinds Pawn, Soldier, Runtime and Map. Pawn ID comes from the current
connection's GUID mapping (Game/Net/State/RTSNetHostUnits.cpp:143–155). Resolve squad and slot against roster
generation and member incarnation. Commands to soldiers normally name the squad as source. Never execute on puppets.
A subobject key is a catalogue slot on a resolved parent, such as a weapon mount, trainer or socket.
Assign a stable match key for otherwise unaddressed interactables through Bind. Require live, unique resolution.
Use inventory IDs even with effects off. Extract address resolution from the event-enabled guard in
RTSNetStateChannel_Events.cpp:74–96. Clear bindings on removal and reconnect. Never resolve a pending-kill reference.

| Family | What the guest can specify | What the host computes or checks |
|---|---|---|
| MoveUnits, MoveSquadsPlanned | Ordered group, destination, facing, drag path, formation, stance, attack-move and force-final-rotation flags | Formation planner and per-unit destinations. Validate soldier slots, footprint, reachable map and legal facing. Replan against current membership or reject stale membership. |
| UnitOrder with location | March, patrol, reverse, retreat, grapple, attack ground, rotate, grenade, aim, attached weapon, point and subtype | Legal ability, range rule, ammunition, cooldown, path and ground. Permit movement into fog where the game permits it. |
| UnitOrder with actor | Attack, repair, heal, harvest, scavenge, pickup, capture, enter cargo, crew gun, tow, return to drop-off | Type, visibility, hostility or ally permission, seat capacity, attachment and target lifetime |
| UnitOrder without target | Stop, dig in, reinforce, rockets/cancel, RTB, exit cargo, detach, shield, break/hold cover, grenade/aim cancel, turret, behaviour, modes, return cargo, weapon switch, crew repair, cancel heal, research, convert | Rebuild required tech list, validate transitions, active action, crew and order queue |
| Idle, hold, aggro, preference, conversion, shell | Setting enum, enable bit, mount and weapon slot | Map hold to the existing stance or cover command. Check owner, supported values, weapon and resource conversion. |
| Trainer add/remove last/hold/release, rally | Producer, option, optional target, point and rally action | Rebuild queue item, prerequisites, price, limits, target relation and refund from current queue |
| StartResearch, global ability, cards | Catalogue key, optional valid choice, point or line endpoints | Owner tech tree, deck, unlocks, cooldown, duration, actual spend and effect. Add typed card/ability-cancel intents for mutating paths outside the 22 types. |
| Field construction, nomadic build, field defence | Builder or trainer, kit, site and rotation | Requirement, range, reservation, static preview, training and construction |
| Expansion start, cancel placement/build, sell | Parent, socket, option, pose, job or existing object and piece | Packed status, actual paid amount, refund, destruction and ownership. An unsubmitted preview cancels locally. |
| Trench, barrier, modification | Kit, ordered anchors/turns, end, optional existing line, layout revision, piece and modification | Rebuild all pieces, verify connectivity, terrain, maximum extent, slope, overlaps, build radius, price per piece and socket occupancy |

Encode positions as signed centimetres, angles as a 16-bit turn. Reject overflow before conversion. Use local map
bounds and the same host placement rules as solo. Check finite values at entry. Recompute ground hits and costs.
A visibility check uses S3's host grid, never the guest cursor. S6 adds concealed-mine rules. Until then deny
concealed targets. Reject an unknown or hidden target with the same generic reason. Recheck at execution.
Use the normal approach-to-range semantics where the order itself moves the unit into range.

**Execution and limits.**

1. Guest states are Preview → Sent → Confirmed, Partial, Rejected or Cleared. Selection, control groups,
   hover, formation ghosts, marker and acknowledgement voice are local. Show a pending marker once at submission.
   Do not issue a success-only announcement until confirmed. Never relay an extra host voice to the issuer.
   Keep previews noninteractive, free of simulation collision, spending and world registration.
2. Host states are Receiving → Validated → Executing → Recorded. Require Running, current connection, grant,
   matching schema and next sequence. Cache the last 256 receipts per connection. Duplicate identical IDs return
   the same receipt. Reject reused IDs with different bytes. Older IDs never execute, even after eviction.
   Reject gaps and resync the inbox. Rotate generation before wrap. Hold at most 32 outstanding requests.
3. Enforce 20 orders/s with burst 40 and 32 KiB/s with burst 64 KiB per sender on real time.
   Charge parts before assembly. Allow one assembly, 64 KiB, 2 s expiry, 512 sources and 256 anchors per request.
   The byte limit includes framing. Pace large transfers and start assembly expiry on the first received part.
   Use bounded serialization before allocating RPC arrays. Reject duplicate sources, malformed parts and excess
   work before resolving objects. For larger legal selections split independent orders in stable cohorts.
   Plan a formation once across the group. If an atomic plan exceeds bounds, fail visibly before submission.
   Return RateLimited with retry time. Coalesce flood warnings. Close on repeated malformed traffic.
4. Drain in request order at the host's next simulation boundary. Tie simultaneous issuers by slot then sequence.
   Validate all permissions before changing anything. A foreign source rejects the whole request.
   For independent valid units retain per-unit queue errors and accept successful units once.
   Shift clears ResetQueue. Plain replacement sets it where supported. Never clear a queue on failed preflight.
   Preserve queue-full, patrol, inactive and cooldown rules. Revalidate delayed work when it reaches the front.
5. For purchases and placement, validate and reserve in one game-thread transaction. Use overflow-safe totals.
   Spawn using host owner override. Commit once on actual acceptance. Release reservations and unwind any
   partial spawn or debit exactly once on failure. Serialize conflicting requests. Recheck after async load.
   Keep cancellation tied to job ID. A returned pointer or void ability call alone cannot prove success.
   Capture the real acceptance callback before reporting it. Preserve normal timed construction payments.
6. Extend Game/Net/State/RTSNetLinePieces.h:43–47 and RTSNetRuntimeActorRecords.cpp:344–388.
   The 38-piece cap is per encoded part. For longer legal lines use W RuntimeActor body LinePart with actor ID,
   layout revision, total pieces, first index, count and the existing 16-byte pieces. Stage until complete.
   Split at 38 pieces or earlier for relative-coordinate range, with a part origin. Require complete layout before
   later piece changes. Discard old revisions. Never clip a paid line or create separate gameplay actors per part.
7. Emit RTS_PLAYER_COMMAND and RTS_PLAYER_COMMAND_UNIT once at authoritative execution. Add correlated M3 rows
   for request, receipt, rejection and effect. On rejection clear pending feedback, show the localized reason,
   retain selection and restore an editable ghost if legal. On partial failure mark only the refused units.
   On 2 s silence query the receipt. On expiry refresh affected state. Never retry a purchase as a new order.
   Ignore late UI callbacks after a generation change. Never apply a debit from a receipt.

**Proof.** -M3Case Orders drives the guest production intent builders over the real link. Use a table fixture
for all 22 types and all 46 non-empty unit kinds with at least one valid and one refused case each.
Compare each accepted effect with host queue contents, target, flags, balance and actual spawn counts.
Require one execution per accepted ID and zero guest gameplay calls. Exercise 64 units and 3 Shift moves
then a replacement and stop. Require exact order and a cleared queue. Test 1, 38 and 39 pieces plus a modification,
invalid slope and simultaneous claims on one socket. Require one winner, exact cost and zero lost pieces.
Inject 10 duplicates, stale roster, foreign source, hidden target, forged price bytes and a 60-order same-time burst
with full buckets. Require zero duplicate debits and at least 20 throttles for that burst in the host limiter fixture.
Bypass only the test sender's pending cap for this hostile-input case. Measure at fixed host time.
Measure feedback within one input frame and clean p95 receipt under 250 ms for 100 ordinary LAN orders at 5/s.
Re-run from actual controller input in S5. Require identical canonical host logs for equivalent P1 and P2 orders.

**Unit tests.** Round-trip every variant and allowed flag. Fail on missing enum coverage, truncated fields,
unknown keys, stale slots, NaN, overflow, wrap, malformed lengths and overlapping line parts. Fake clock for quota,
replay and expiry. Test rollback after each placement step, partial success and re-entrant destruction.
**Solo and risk.** The one branch leaves synchronous results and logs untouched. Main risks are pre-submit
mutations, Blueprint paths and synchronous callers expecting SpawnedActor. Require a caller-by-caller audit.
**Ownership.** S4 owns Orders/, authority context, router, command submit sites, placement and line codecs.
Keep CPPController edits in S4 through acceptance. S5 can build detached view models. S6 can build fog tests.

## S5 | Controller, private state and HUD · 20–28 days

### Known player-1 assumptions to convert

- [ ] Review 5. Resolve both delivery and cached resource managers by owner, including invalidation. `Resources/ResourceDropOff/ResourceDropOff.cpp:64–72,362–373,638–662`, `Resources/Harvester/Harvester.cpp:378–390,2308–2314`.
- [ ] Review 7. Use the registered research owner for existing units and field kits. `Player/PlayerTechManager/PlayerTechManager.h:101`, `PlayerTechManager.cpp:483–507`, `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp:1425–1432`.
- [ ] Review 18. Pass the issuing seat through trench preview and validation. `Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.cpp:171,196`, `Buildings/FieldTrench/RTSFieldTrench.cpp:764–766`.
- [ ] Review 19. Quote sales and storage effects against the asset owner. `Player/SellMode/RTSSellRules.cpp:82,100,126,156,290,554`.
- [ ] Review 22. Use viewer hostility for labels and the owner palette for colour. `GameUI/MouseHovering/UW_HoveringActor.cpp:125–128`, `GameUI/Healthbar/W_HealthBar.cpp:259`, `Healthbar_TargetTypeIconState/TargetTypeIconState.cpp:26`.

### Stage scope

**Goal.** The guest plays through its own ACPPController. Both HUDs, economies and ability managers remain independent.

**Today.** Player/CPPController.cpp:2796–2866 initializes input, camera, navigator, local start flow and UI.
Player/PlayerAudioController/PlayerAudioController.cpp:33–69,912–990,1256–1269 creates audio on BeginPlay.
The pool owner name at 987 is RTS_PooledSpatialAudioOwner. The second pool crash is recorded in DecisionLog.
Player/PlayerResourceManager/PlayerResourceManager.cpp:45–69,532–580 handles timers, cards and balances.
Player/PlayerTechManager/PlayerTechManager.cpp:110–141,179–231 pays and runs research.
GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp:125,499 handles holds and enqueue.
GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:37–94,154–172 initializes owner and spawn settings.
GameUI/MiniMap/W_MiniMap.cpp:190–271 binds textures and ticks.

| Decision | Why | Rejected |
|---|---|---|
| Separate authority state, remote input endpoint and local presentation. | On the host the guest controller is remote but authoritative. | Using HasAuthority as the UI test |
| Owner-only revisioned rows with host deadlines | The UI needs coherent prices and queues, including across pause. | Replicating components to every player or driving gameplay from widgets |
| Initialize pools only for a verified local game controller. | A remote controller has no listener. | Renaming the second pool and paying for both |

**Lifecycle.** Add Game/Net/Players/RTSControllerBinding, RTSOwnerPublisher, RTSOwnerMirror and
GameUI/Coop/RTSOwnerView. Controller phases are Constructed → SeatBound → LocalReady or RemoteReady
→ BaselineApplied → Interactive → Detached. Require S1 release and a complete baseline before interaction.
For the first start publish initialized starting values on release and block inputs until applied.
A guest may see a loading cover while its first rows resolve. Never show P1 as temporary data.

| Instance | Initialize | Suppress |
|---|---|---|
| Listen host local | Existing P1 managers, local UI, audio, input and camera | Local single-player start pause, duplicate net feedback |
| Listen host remote P2 | Connection, slot lookup, S4 executor binding, remote view reporting endpoint | Camera pawn, UI, cursor, local profile, second managers, local audio, autonomous input |
| Guest local P2 | Camera, selection, input, minimap, HUD, previews, audio and read-only owner mirror | AI, navigation simulation, payments, timers, training, research, ability execution and gameplay spawns |

* Gate component activation before PostInitializeComponents spawns helpers. Locality may be unknown during
  construction. Defer local setup until local player and seat are confirmed. Make it idempotent across possession.
  In UPlayerAudioController guard before NewObject and both pool initializers. Disable remote tick and local
  playback paths. Shut down only pools this component initialized. Unbind old delegates before replacement.
  Keep M2 guest radio routing on the host even when the remote has no audio device. Resolve playback locally.
* Verify inherited controller Blueprint initialization and default active components. Supply a co-op child or
  native setup binding where needed. Keep solo graphs and API intact. Replace smoke's spectator override for
  full-controller cases only after the pool fix. Maintain one camera report per viewer for host optimization.
* P2 authority managers come from S4. Route HQ, build radius, harvest delivery, repair, training, tech effects,
  card modifiers and ability spawns by economic owner. Preserve separate faction variants, starts and drop-offs.
  Track units and buildings by weak ID. HQ loss leaves existing control intact. No shared wallet.
  Initialize each from 100% of Berlin starting resources for its faction. The later arrival provider owns forces.
* The host resolves the frozen loadout once. Validate card and variant keys against faction data. Never load a
  guest save on the host. Replicate applied effects and choices. Private reads in existing widgets go through
  the owner view. For reads that require a manager, use a passive facade with the existing getters and change
  notifications. Applying mirror data must never invoke gameplay delegates or award a technology twice.
* Drive action availability, selection details, order queue, training and tech panels, placement affordability,
  HQ/storage warnings, global ability toolbar, cards and progress from this view. Show team icons with S3 palette.
  Use the local camera and P2 start for minimap bounds, click-to-move and rally. S6 supplies its visibility filter.
  Rebuild widgets from current rows on reopen. Purge old bindings on controller or seat switch.

**Wire 17.** R OwnerBegin(owner, baseline ID, base revision, simulation stamp, counts), OwnerRows,
OwnerEnd(hash) and Applied(revision, hash) on that owner's link only. R OwnerDelta(base, next, stamp,
changed rows and tombstones) and NeedOwnerBaseline(last applied). Use bounded chunks with transaction ID and
index/count. Apply atomically. Ignore repeats. Reject gaps and ask for a fresh baseline. Host reads P1 directly.
R Notice(id, category, localized key, parameters, optional address, expiry) for private non-state feedback.
Deduplicate against M2 notices by routing each semantic notice on one path only. Never replay old notices.

| Scope | Rows |
|---|---|
| Private economy | Resource key, exact amount, capacity, reserved, income and drain, energy supply/use, population and cap, HQ and drop-off IDs |
| Private producer and builder | Address, queue revision, stable job IDs, option, count, order, held, progress, paid, cancellation rights, rally action/target, expansion sockets, build zones |
| Private tech and loadout | Researched and pending keys, requirements, modifiers, variants, equipped and available cards, charges, choices and remaining uses |
| Private unit and global commands | Allowed abilities and subtypes, queued orders, current job, ammo, costs, unlocked, target mode, active, cooldown, cancel rights |
| Shared presentation | Unit identity, faction, palette, visible construction, health, level, stance, cargo presentation and modes through existing public state. No private queue or deck in public PlayerState. |

For every timed row include start simulation ms, duration, elapsed at change, rate, held flag, revision and end.
Interpolate display only. Clamp at the endpoint until the authoritative change. Send on start, rate change,
hold, resume, cancel and finish. Batch dirty rows once per host frame. Coalesce ordinary income at 10 Hz.
Publish spend and queue mutation together. A receipt can precede its rows. Hold pending indicators until the
referenced revision. Rebind unresolved actor rows by ID. Never key a queue by a transient array index.

**Proof.** -M3Case Owner uses the real joining controller on both ends and drives S4 via controller actions.
Verify two controllers on host, one local on each process, exactly one local pool setup per side, zero remote
pool spawns, remote UI or remote input bindings. Count setup requests before any NullRHI/audio-device early out.
Check fixed-name actor count ≤1 per world. Trigger 5 guest voice cues and require zero host playback for them.
Give unequal balances. Harvest twice, train 3 jobs, hold and cancel one, research once, use one card and one
global ability, then change rally from the minimap. Compare 20 settled owner snapshots exactly within 1 s each.
Require zero unexpected P1 deltas and zero P1 private rows on the guest. Sample timers 30 times, error ≤100 ms
against matched stamps. Require one completion each, zero guest simulations and 10 HUD reopenings without extra
listeners. Force one baseline gap and require a single repair. Confirm camera and selection stay independent.

**Unit tests.** Matrix of local, remote and unbound roles. Test double initialization, detach, timer hold,
tombstone before spawn, duplicate notice, owner isolation, exact ledger arithmetic and receipt/delta reordering.
**Solo and risk.** One multiplayer binding test preserves existing initialization. No mirror in solo.
Blueprint BeginPlay and widget getters can hide P1 reads. Verify actual rendered HUD and sound separately.
**Ownership.** S5 takes CPPController and GameUI after S4. Own audio, manager adapters and owner replication.
Parallelize detached mirror tests with S4 and binding work with S6 source tracking. S5 owns minimap widgets.

## S6 | Allied fog and private mine visibility · 11–16 days

### Known player-1 assumptions to convert

- [ ] Review 17. Select active vision by human role and allied viewer policy at all five sites. `MasterObjects/SelectableBase/SelectablePawnMaster.cpp:293`, `SelectableActorObjectsMaster.cpp:232`, `Units/SquadController.cpp:1760`, `Units/Squads/SquadUnit/SquadUnit.cpp:3998`, `Weapons/Turret/StandaloneTurret/StandaloneTurret.cpp:174`.

### Stage scope

**Goal.** P2 sees its own and allied vision at the positions drawn locally. The host alone decides legal targets.

**Today.** FOWSystem/FowComponent/FowComp.cpp:35–89,190–211,393–425 handles participation and falls back
to player 1 or first AI. FOWSystem/FowManager/FowManager.cpp:69–118,586,637–676,1003–1075,1308–1372 registers
sources, draws icons and reads back Niagara. Game/Players/Visibility/RTSHostVisibilitySubsystem.cpp:138–175,
245–265,327–344 publishes owner bits and combines allies at lookup.
RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.cpp:39–69
hides the mesh and changes collision. GlobalAbilitySystem/GlobalAbilities/AirMinefield/AirDroppedMine.cpp:121–123
conceals by a P1 constant. Game/Net/State/RTSNetClientSquads.cpp:250–263 hides roster members.

| Decision | Why | Rejected |
|---|---|---|
| Local fog from displayed allied sources. Keep co-op world delivery intact. | Host and guest cameras and playout times differ. | Streaming textures or copying the host hidden flag |
| Separate per-view concealment from host trigger collision. | Visibility must not disarm a mine. | Calling ConcealMine globally on each viewer change |

Add Game/Net/Vision/RTSVisionBindings and RTSMineKnowledge. Add a local filter beside AFowManager.
Source states are Unbound → Active ↔ Suppressed → Removed. Start hidden until identity and first valid sample.
Register each actual vision source once. Use explicit owner, radius, modifiers and source lifetime from host state.
Use drawn positions after M1 interpolation. Follow roster changes, crew, capture, garrison, cargo, temporary reveals,
aircraft, death and removal. Exclude hidden passengers, previews, retired bodies and M2 lingering death actors.
Drop stale Niagara replies by viewer generation and source revision. Rebuild on resume without a visible first frame.

* On both screens test the source bit against the viewer's friendly mask. P1 and P2 contribute. P3 never lights
  human fog. Keep unexplored history separate from current visibility. Save the team's explored cells on the host
  as a compact bitset for reconnect. Use the same grid origin, dimensions and reveal rules on both machines.
* Feed active sources to Niagara and passive enemies to local visibility. Use per-view primitive hiding and a
  common eligibility predicate for attachments, decals, icons, bars, hover, traces, selections and target cues.
  Preserve death holds and existing intentional sound rules. Never set replicated bHidden for local fog.
* Host grid continues to use authoritative positions. Require a valid picture and map bounds. For actor orders,
  check current friendly-mask visibility and mine knowledge at admission and execution. Missing picture fails
  closed. Preserve legal blind ground fire. A hidden target yields no identity or location hint.
* Each mine has owner, incarnation and a known-to mask on the host. Initialize with owner and allies.
  Host detection or scripted reveal adds only entitled viewer bits for the rule's lifetime. Ordinary sight alone
  never reveals a concealed enemy mine. Clear temporary reveals on expiry. Apply equally to placed and dropped
  mines. Keep gameplay trigger, mesh collision rules and damage on host. Filter cursor collision locally.
  Ignore knowledge from a previous incarnation. Remove on detonation. M2 still plays the trigger once.

**Wire 18.** R VisionChange(address, incarnation, revision, effective simulation ms, owner, enabled, radius,
modifier, optional stationary centre and expiry) for values missing from current state. R MineView(address,
incarnation, revision, known, expiry) privately to the viewer. Default unknown. Never send another viewer's mask.
Use the same apply path for host local. Movement carries centres of moving sources. Zero fog texture traffic.
Snapshot includes active sources, reveals, explored cells and private mine rows. This is co-op presentation,
with no promise of 1v1 secrecy against a modified client.

**Proof.** -M3Case Vision uses a CPU sink on the actual source list and icon filter under NullRHI.
Place 4 sample regions visible to P1 only, P2 only, both and neither. Sample 25 fixed points per region
at 10 settled checkpoints. Require all 1,000 decisions per viewer to match an independent circle/owner oracle
away from cell edges. Compare border cases to grid cell rules. Move P2, embark, disembark, capture and kill.
Require changes within two refresh periods after presentation catches up. Verify zero hidden icons or selections.
Test 4 mines, including one dropped. Reveal one to P2 only, expire it, then detonate. Require zero P1 leaks,
zero illegal actor orders accepted, one host trigger and one live M2 playback. Check explored cells across S7.
**Unit tests.** Allied mask, missing picture, owner change, duplicate source, negative map bounds, passenger,
stale readback, reveal expiry, mine ID reuse and independent knowledge. A rendered pass must still verify Niagara.
**Solo and risk.** No multiplayer source registry in solo. One cached view-filter test at affected entry points.
Risks include one-frame leaks, collision changes and a camera-dependent host query.
**Ownership.** S6 owns FOWSystem, grid implementation, mine code and Vision/. Expose one visibility predicate
to S4 and S5. S7 snapshot codecs can run against synthetic vision rows in parallel.

## S7 | Pause, restore and hand back · 21–30 days

**Goal.** A lost guest returns to the same frozen match. The host can continue with both armies after at most
180 real seconds. Later return requires a new pause opened by the host.

**Today.** Game/Net/State/RTSNetStateChannel.cpp:167–189,261–276 releases holds, drops the view and destroys
the disconnected channel. RTSNetMatchBootstrap.cpp:159–169 unregisters the guest. Lines 220–261,280–319 track runtime objects,
removals and wall time. Detach the connection there and preserve the seat.
RTSNetHostSquads.cpp:247–259 can resend roster. RTSNetHostRuntimeActors.cpp:163–175,246–270 enumerates and
drains tracked actors. RTSNetRuntimeActorLedger.cpp:46–82,213 records changes. RTSNetPoolSlots.cpp:7–47
converts growth time. Game/Net/Events/RTSNetObjectStates.cpp:67–77,153–191 queues persistent facets.
RTSNetStateSender.cpp:92–103 dirties presentation. Game/Net/State/RTSNetStateChannel_Events.cpp:458–491
resets a live stream. These are building blocks. None proves a complete, applied snapshot.
Game/Net/Smoke/RTSNetSmokeSubsystem.cpp:241–258 treats a network failure as a terminal test event.

| Decision | Why | Rejected |
|---|---|---|
| Freeze at the next safe simulation boundary and hold that world. | Outstanding orders, physics and scripts have a single consistent cut. | Running the host during reload |
| Keep persistent state independent of the channel. | The host can spend minutes playing without any channel. | Reusing stale serialized packets or a disconnected PlayerController |
| Require proof of the reserved seat, then full apply and S1 again. | A display name and a transport acknowledgement prove neither identity nor readiness. | Public late join or trusting a cached client world |

**State machine.** Add Game/Net/Resume/RTSReconnectCoordinator, RTSFreezeGuard, RTSSnapshotWriter,
RTSSnapshotReader and RTSControlGrant. Bootstrap owns them on the host. Lobby service retains guest return
material across world loss. The real-time pump serves control, reconnect, loading and snapshot traffic throughout.

1. Running → Freezing on Logout, connection failure or liveness expiry. Exchange U Life(round, counter,
   last received counter) at 2 Hz when normal packets do not already prove liveness. After 5 real seconds
   without peer progress declare loss. Treat an old connection as revoked. Deduplicate all failure signals.
   Start the 180 s deadline at host loss detection. The guest immediately blocks input on loss.
2. Finish the current simulation step once. Fence command intake. Record last committed request, tick and
   simulation ms. Discard unapplied intents. Finish or defer async callbacks at the boundary. Preserve already
   accepted jobs in host state. Freeze game time, physics, AI, projectiles, damage, path following, spawns,
   timers, growth, fog, research, queues, cinematics and time-based presentation. Gate wall-clock tickers,
   latent callbacks and worker completions. Queue safe continuations by weak key and generation for resumption.
   Never accumulate pause time as a huge next delta. Keep UI, network dispatch and asset loading responsive.
3. Waiting shows the host a frozen world, name, countdown, progress, End Wait and leave controls.
   The guest sees retry status and Back. Use an unpaused overlay. Disable game orders, normal pause toggles,
   mission time and ability shortcuts. Reject new players before spawning a controller.
4. Waiting → Authenticating → Loading → Applying → S1 Resume → Running. Use private backend reconnect,
   with retries after 1, 2, 4 then 8 seconds, capped at 8. No public vacancy. A failed attempt returns
   to Waiting with the original deadline. Disconnect while loading a fresh initial match uses S2 failure rules.
   If the listen host exits, end the session with a clear reason. No host migration.
5. The deadline covers loading, snapshot verification and the resume barrier. Reserve time for T.
   At expiry or End Wait revoke the pending connection, invalidate its round and grant P1 control of both slots.
   Host resumes immediately at the frozen tick. If a valid resume commit has already been acknowledged,
   finish the scheduled release within the deadline. Serialize this choice once on the game thread.
   Disable End Wait after that final decision. A new loss after release starts a new incident.
6. RunningDelegated keeps two wallets, bases, colours, populations, tech trees, decks and jobs.
   Offer the host a P1/P2 focus switch for HUD and production. Allow selection across both armies.
   Partition mixed orders by actual economic owner. Charge and refund each separately. Never let a guest
   claim delegated rights. Keep slot 2 human and allied. Stop tracking the departed camera.
   Host Open Return Window takes another frozen cut and opens a new 180 s wait. Reject returns while running.
   On successful handback revoke host rights to P2 before accepting guest input, clear invalid selections,
   reset focus to P1 and retain all orders issued during takeover.

**Identity.** At S2 freeze issue a private resume credential distinct from the travel grant. Match it to the
match nonce and P2 reservation. Use backend-authenticated identity where available. For Null use an opaque
random 256-bit secret and a fresh challenge with a keyed proof bound to match, attempt and nonce.
Keep it out of search, travel URLs, logs and UI. Hold in memory during play. Use protected storage for restart recovery under the recommended policy. Never use a player name as proof.
Authenticate through a restricted backend handshake before gameplay login. Rotate on successful handback.
Keep only one pending attempt. Rate-limit failed proofs to 3 per 10 s. Null on an untrusted LAN cannot promise
confidentiality for initial exchange. See the owner question on process loss.

**Persistence.** Keep map keys, seed, runtime ledger, pool generations, object facets, current ownership,
unit facts, vision and mission provider in the match context from S1 through final exit. Retain them even
when zero channels exist. Audit every capture hook that currently short-circuits on no recipients.
Use the match-active pointer for persistent writes. Skip one-shot serialization without a listener.
With no guest, send no live traffic. On reconnect regenerate connection-local GUIDs, soldier slots,
bindings and versions from stable host identities. Reset all sequence windows, queued looks, paths, render
delay, tombstone waits, references, receipts, pending UI and view reports from the previous connection.

**Wire 19 / world 7.** R ResumeHello(match, reservation, attempt, proof, protocol, setup hash) follows a
backend challenge. R PauseState(round, freeze tick, movement ms, simulation ms, remaining ms, phase, grant revision)
and R Rights(controlled mask, revision, effective tick) also drive local UI. Use the S1 manifest and inventory
check before sending gameplay data. Move the fresh guest into a paused replica world. Allow replica setup
and copy construction while gated. Do not start host gameplay or run a second host BeginPlay.
Run client-only initialization under S1 suppression before applying records. The resume release only unfreezes.

R SnapshotBegin has snapshot ID, round, both frozen stamps, stream epoch, setup hash, section counts, bytes and digests.
R SnapshotPart carries ID, section, index, count and canonical records. Reuse W bodies and existing roster codecs.
For streams sent via the existing channel, wrap blocks with the same snapshot identity. No cross-actor order
assumption. Gate normal incremental senders. Use bounded chunks and a window of 16 unacknowledged chunks.
R SectionApplied echoes ID, section, count and applied digest. R SnapshotEnd and SnapshotApplied cover the
whole manifest. Acknowledgement means resolved objects and applied rows. Never hash the receive buffer as proof.

| Apply order | Snapshot facts and dependencies |
|---|---|
| 1. Identity | Frozen slots, map IDs, loaded classes and class numbers. Build new pawn GUID bindings through engine replication. Pump replication while paused. Wait for actual actor resolution. |
| 2. World and roster | Removed map actors and squads, runtime spawns, ownership, attachments, complete line layouts, roster generations, soldiers, hidden seats and dead slots. Resolve parent links in a second pass. |
| 3. Persistent results | Destruction facets and versions, cover and wall state, wreck poses, pickups, pool index, generation, amount and elapsed growth. Apply removal without playing an old death or break. |
| 4. Units | Live health, level, experience, ammo, stance, mode, cargo, garrison, tow, deployed state, current fire and reload state. Force full presentation including unchanged idle units. |
| 5. Private and mission | S5 baseline including active queues, tech and cooldowns. S6 knowledge and exploration. W MissionState revision, provider schema and payload. Empty provider has explicit revision zero and zero rows. |
| 6. Poses | Reliable initial position, rotation, velocity and attachment for every moving or stationary unit and soldier, including aircraft attitude. Seed fresh timelines at freeze stamp. Resume with absolute first keyframes. |

Keep in-flight gameplay projectiles alive on the host. Supply current pose, remaining trajectory and effect ID
for ongoing visuals. No old launch, hit, explosion, voice or cinematic cue plays again.
Build the snapshot once per cut from stable values after pending ledger updates. Never store container element
pointers. Enumerate in bounded slices. Send within the shared cap. Count records and bytes before starting.
Bound staging at 8 MiB per attempt. Reject oversize explicitly. Show progress and time remaining.
Request one clean section replacement on missing bindings or hash mismatch. If still inconsistent discard the
replica and return to Waiting. A bad snapshot never unpauses the guest or mutates host data.
Have the paused pump call explicit apply methods for roster, world, facets and poses. Normal actor ticks may
never run while paused. Keep loading assets and mapping GUIDs until pending counts are zero.

Require SnapshotApplied and both S1 Ready reports with snapshot ID, digest, frozen tick and the new epoch.
Reprobe wall time. Use S1 Arm and Commit with the two frozen stamps as their respective bases. Rebase all time conversions,
including RTSNetMatchBootstrap.cpp:312–319 and RTSNetStateChannel.cpp:315–325,517–520.
Restart movement with no delta dependencies, reset acknowledgement history and force current M2 state.
Allow new one-shots only after release. Preserve live loss recovery and the full late-death rule thereafter.

**Proof.** -M3Case Resume keeps the host process alive. Distinguish an injected disconnect from an unexpected
failure in the runner. Retain the guest game instance through travel and retry. Extend the wall timeout by
each planned wait. Stop normal drive clocks while frozen. Never use a shortcut that sets the receiver to ready.

* Drop at simulation second 30 with 2 loaded squads, 2 vehicles, one active projectile, a 39-piece line,
  a destroyed wall, one wreck, a growing pool, pending training, research, a mine reveal and a mission test row.
  Hold for 20 real seconds. Sample host state at 10 Hz. Require 200 identical frozen samples, zero simulation
  ticks, unchanged timer remainders and zero accepted commands. Compare all six sections including nonempty
  test rows. Require zero unresolved IDs, exact quantized poses, zero historical looks and one new live shot.
  Resume at the same tick within S1 skew limits. Require each pending job to complete once at its remaining time
  within one simulation tick. Repeat with 5% loss and a second drop during snapshot. The deadline must not reset.
* Run a full 180 s timeout. Require takeover at 180 s ± one pump interval (target ≤100 ms late, never early).
  Repeat with End Wait at 10 s. Execute P2 training, spend, move, trench change and destruction without any guest.
  Require unchanged P1 wallet and successful P2 effects. Deny a running return, a wrong proof and a replay.
  Open a new pause, reconnect and compare every intervening change. Require zero residual P1 control over P2.
* Inject a missing part, a bad section digest, old-generation orders and an unresolved actor. Require zero
  releases before repair. Run 3 consecutive reconnects. Require one live link, one guest view and no extra
  audio pools or listeners. At 300 soldiers plus 60 vehicles measure snapshot size, transfer time and budget.
  Require completion within the original deadline on the clean default budget and no cap violations.

**Unit tests.** Fake monotonic clock across pause, exact deadline and same-frame End Wait races, job barriers,
proof rotation, stale disconnect, duplicate part, dependency cycles, snapshot hash, clock wrap, old movement ACK,
repeated host grants and absent mission provider. Verify no queued work runs twice.
**Solo and risk.** Only active match contexts retain ledgers or listen for loss. Solo pause is unchanged.
Main risks are GUID availability during pause, persistent hooks disabled without a channel, and async side effects.
Prove a paused pawn round trip before implementing the full snapshot.
**Ownership.** S7 owns Resume/, paused pump adapters and snapshot sections. Take shared channel integration
after S6. Develop pure writer and reader tests against the published S4–S6 schemas in parallel.

## S8 | Coop_Berlin hooks only · outside M3

### Known player-1 assumptions to convert

- [ ] Review 6. In the co-op layer, route trucks, cargo, bases and announcements by human owner and viewer. `SupplyPoints/SupplyPointSubsystem.cpp:165–168,245–249,335–338,368–373,430–432`.
- [ ] Review 16. In the co-op layer, define allied flag ownership and distinguish allied participation from hostile contention. `SupplyPoints/SupplyPoint.cpp:345–350,385–413`.

### Stage scope

Leave four host interfaces. Test them with fixtures in S7. No co-op mission or map implementation in M3.

* W MissionState kind 7 carries schema, revision, stage, objectives, timers, markers, cue IDs, cinematic phase
  and AI phase. The future host-only co-op manager supplies full and changed rows. Use separate COOP copies
  of all stages except SupplyPoint. Victory follows the objective chain. Losing either HQ is a defeat (owner 2026-12-22).
* Reserve R Vote(cinematic instance, completed one-second hold) and a shared vote mask, start stamp and skip
  stamp. Latch votes until the end. Show 1/2. At 2/2 skip together, including the whole opening. Play continues.
* Expose team capture and per-owner HQ, economy and dispatch lookup for one full truck each at an alternating bay
  (SupplyPoints/SupplyPointSubsystem.cpp:134–239). Leave arrival and data hooks for about 60% forces, always two
  harvesters each, and separate cost-based ×1.4 enemy compositions at every difficulty.
* Expose Undetected → AlarmRaised → ActiveWar, two HQ targets and idempotent survivor handoff to one P3 AI.
  Preserve discovery by either player and the eight-minute check, one patrol per HQ. Before alarm allow capped
  base building, training and defence only. Later coordinate scripted pressure and AI attacks. Leave numbers,
  Reichstag layout, map work and co-op assets to that milestone.

## Delivery plan

| Integration order | Days | Independent work while the preceding gate lands |
|---|---:|---|
| S1 | 12–17 | S2 backend fake and S3 mask tests |
| S2 | 13–18 | S3 slot values and palette tests |
| S3 | 9–13 | S4 intent codec and invalid packet tests |
| S4 | 26–36 | S5 owner mirror and S6 source tests |
| S5 | 20–28 | S6 fog implementation behind its interface |
| S6 | 11–16 | S7 snapshot codec and deadline tests |
| S7 | 21–30 | Combined regression fixture and comparator |
| Total | 112–158 | Person-days. No Berlin content work included. |

One implementer can own each gate. Use a single integration writer for shared bootstrap, channel, protocol
constants, launcher script, registry and comparator entry point. Stage owners supply separate handlers and tests.
Hand off CPPController and trainer call sites from S4 to S5. Hand off shared clock and ledger integration
from S1 to S7. Merge in order. Never let parallel branches assign their own protocol numbers.
Run the combined Lobby → Slots → Orders → Owner → Vision → Resume case after S7 with M1 and M2 checks enabled.
Keep the milestone review and independent adversarial review passes from DecisionLog A39.

## Questions for the owner

These choices affect shipping behavior. The fixture uses the recommended choices. Resolve these before finalizing setup validation and return storage.

1. **S2 and S5. Which commander, cards and variants may each player bring?**
   * **Recommended.** Both choose independently from the same co-op faction catalogue. Validate on the host.
   * Each chooses from personal profile unlocks. Define how the host accepts an unlock claim.
   * Use a host-selected campaign unlock set for both. Each still chooses and pays separately.
2. **S7. How should the original guest prove identity after restarting the game on LAN?**
   * **Recommended.** Keep the seat credential in protected local storage until match end or expiry.
     Require a fresh proof and rotate the credential on return. Test with a replacement guest process.
   * Keep it in memory only. A network drop can recover. A closed process loses automatic return.
   * Require host confirmation of a fresh pairing code during a return pause if the credential is lost.
     Keep normal automatic return for a valid credential.

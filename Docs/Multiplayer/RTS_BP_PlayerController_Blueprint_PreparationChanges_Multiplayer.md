# RTS_BP_PlayerController (Blueprint): changes needed to prepare for multiplayer

Read 2026-12-16 from `/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController` (parent `ACPPController`,
7.3 MB, interface `IF_MarqueeSelection`). Method: read-only headless dump of every graph through the UECP script
bridge (`Saved/MultiplayerBpDump`, scripts `dump_pc*.py`); the asset was not opened in an editor window and not
saved. The C++ side of the controller (orders, economy, "first controller" lookups) is in
`PlayerIdentity_Orders_Economy_Multiplayer.md` and is not repeated here.

## 1. What the Blueprint contains

| Part | Size | What it does |
|---|---|---|
| Event graph | 299 nodes | BeginPlay start-up chain, all input events, 4 events C++ calls into (rotation arrow x3, error message), debug keys, leftover recording nodes |
| Macro `ReferenceCast` | 28 nodes | Finds the camera pawn, game state, HUD; starts the camera controller and player audio |
| Macro `CreateWidgets` | 33 nodes | Creates the main HUD widget, spawns the async spawner, reads the player start, calls `InitPlayerController` |
| Macro `DecodeControlGroupAction` | 12 nodes | Control group key: use group, double tap moves camera |
| 21 voice line functions + `SetupPlayerAudio`, `GetAnnouncerVoiceLines`, `SetupCommanderVLS` | ~2,300 nodes | Fill the player audio controller with voice line sound references. Most of the 7.3 MB |
| `GetPlayerTechs` | 3 nodes | One map: technology -> technology effect class |
| `StartTracing`, `SetHudVisibility`, construction script | small | Outline on hover, HUD visibility, start-location widget class |
| 21 variables | | Object references and settings; **none replicated** |

Game modes that use this controller: `RTS_BP_GamemodeBase`, `BP_SurvivalGameMode`, `BP_ShortsGameMode`. All three use
pawn `RTS_BP_CameraPawn`, HUD `RTS_BP_MarqueeSelection`, game state `RTS_BP_GameState`, the engine's plain
`PlayerState`. No child Blueprints of the controller exist.

## 2. The key fact: three copies of this controller will exist

With a host and one joined player, `BeginPlay` runs on:

| Copy | Where | Has a screen (local player) | Has authority |
|---|---|---|---|
| A. Host's own controller | host | yes | yes |
| B. The joined player's controller | **host** | **no** | yes |
| C. The joined player's controller | client | yes | no |

Single player only ever has copy A. **Nothing in the Blueprint checks which copy it is.** Every finding below comes
from running the same start-up chain on B and C.

## 3. BeginPlay chain, step by step

Order (one Sequence node, 7 outputs), after `Parent: BeginPlay`:

| # | Step | Copy B (host, remote player) | Copy C (client) | Change needed |
|---|---|---|---|---|
| 0 | Get Enhanced Input local player subsystem -> if valid: add `IMC_RTSDefault` (10) and `RTS_IMC_ChordedActions` (15) -> **`ReferenceCast`** | Subsystem is null (no local player), so **`ReferenceCast` is skipped**: camera refs, game state refs and player audio are never set, and later steps run on empty references | Works, but see `ReferenceCast` below | Take `ReferenceCast` out of the "input subsystem valid" branch; gate the input part on "is local controller" |
| 1 | Spawn `RTS_BP_PreviewBuilding`, store both refs | Spawns a second preview building on the host that nobody uses. If that actor replicates, the client gets one too | Spawns its own local one (wanted) | Local controller only. Check that the preview actor does not replicate |
| 2 | `CreateWidgets` -> add HUD to viewport (z 1) -> `SetHudVisibility` -> `SetupGlobalAbilityManager` | Tries to create the main HUD for a player with no screen. Unreal refuses to create a widget owned by a non-local controller, so the widget ref is null and `InitPlayerController` gets a null UI. Worst case the HUD lands on the host's screen a second time | Creates its HUD (wanted) | Split: UI part local only; game-start part host only (section 4) |
| 3 | `Set Input Mode Game And UI`, lock mouse always | Engine call on a controller without a local player (error or no effect) | Fine | Local only |
| 4 | Console command `DisableAllScreenMessages` | Runs a second time on the host, harmless | Fine | Local only |
| 5 | `InitCommandTypeDecoder` with click and placement effect maps | Harmless, unused | Fine | Local only |
| 6 | Music manager -> `SetupMusicManagerForNewWorld(GameStart)` | **Restarts the host's music when the other player joins** (the music subsystem is per game, not per player) | Fine | Local only |

### `ReferenceCast` (called from step 0)

| Node | Problem in multiplayer | Change |
|---|---|---|
| `Get Player Pawn (index 0)` -> cast to camera pawn -> camera refs, `InitPlayerCameraController` | Index 0 is "the first player on this machine". On the host, copy B would get **the host's camera pawn**. On the client the pawn arrives over the network and can still be missing at BeginPlay | Use this controller's own pawn (`Get Controlled Pawn`), and run the camera setup when the pawn is known (possess on the host, pawn-arrived on the client), not at BeginPlay |
| `Get Game State` -> two casts, stored | On the client the game state can arrive after BeginPlay; refs stay empty | Fetch when needed, or wait for it |
| `Get HUD` -> cast to `CPPHUD` and `RTS_BP_MarqueeSelection`, `Set PlayerController` on the HUD | A HUD only exists for a controller with a screen. Null on copy B; on the client it can be created after BeginPlay | Local only, and after the HUD exists |
| `SetupPlayerAudio` + off-map artillery audio settings | Voice lines and announcer are for the person at the screen | Local only |

## 4. `CreateWidgets`: UI and game start are tied together

Inside one macro, in this order: create `MainGameUI_HUD` (owner = self) -> spawn `RTS_BP_RTSAsyncSpawner` ->
`InitRTSAsyncSpawner(self)` -> `Get All Actors Of Class RTS_PLayerStart`, take **index 0** -> read its location,
"do not load profile units" flag and minimap direction -> **destroy the player start** ->
`InitPlayerController(UI, spawner, spawn centre, GetPlayerTechs, hover widget, flag, direction)`.
If no player start is found it still calls `InitPlayerController` with the variable default
(`SpawnProfile` = -14893, -3709, 100).

`InitPlayerController` (C++, `CPPController.cpp:2618`) then starts the minimap, the tech manager, focuses the camera
and **loads the player's profile units at the spawn centre**.

Problems:

1. **Both players would start on the same spot.** The first controller takes player start 0 and destroys it. The
   second finds none and uses the default vector. There is no "start for player N".
2. **Units would be spawned by whoever runs BeginPlay.** Copy C (client) would spawn its army locally: units that
   exist only on the client. Copy B (host) is the one that must spawn the joined player's army, and it has no UI.
3. **Destroying the player start on a client** does nothing for the host and breaks nothing visible, but it shows
   the pattern: a client changing the world on its own.
4. **One async spawner per controller.** Three would exist. Spawning must happen on the host only.
5. **`GetPlayerTechs` is fine as data** (a class default map), but tech effects must be applied on the host for the
   owning player, not from a client's controller.

Change: split the macro in two.

- **Local part** (copies A and C): create HUD, add to viewport, hover widget, minimap init, camera focus on the
  start position.
- **Authority part** (copies A and B): pick the start for this player's number, spawn the async spawner once per
  game, load profile units for this player, start the tech manager.

This needs `InitPlayerController` in C++ to be split the same way; it mixes both today. It also needs player starts
that carry a player number (or the skirmish lobby's start picker, which already overrides the start through
`USkirmishMatchSubsystem::TryGetHumanStart`).

## 5. Input events

Input events only fire on the copy with a keyboard (A and C), so they are safe to leave in the Blueprint. Each is
one node that calls C++:

| Group | Events | Multiplayer note |
|---|---|---|
| Camera | MoveForward/Right, Zoom, pan, pan reset, rotate, speed modifier, control group camera jump | Local only by nature. No change |
| Selection and UI | marquee start/end, Escape, open menu, next action UI, HUD hide (H), Shift/Control held | Local only by nature. No change |
| Orders | `PrimaryClick`, `SecondaryClick(Start)`, `OnActionButtonShortCut(0..14)`, `OnNomadicExpansionShortCut`, `RotateLeft/Right`, `UseControlGroup` | The Blueprint only forwards. The work is in C++: these must go through the order router (see `PlayerIdentity_Orders_Economy_Multiplayer.md` section 3). No Blueprint change |
| Pause | `IA_PauseGame` -> `PauseGame(FlipFlop)` | A client must not pause the host's world on its own. Needs a rule (host only, or ask the host). C++ change; the Blueprint node can stay |

The two legacy input styles are mixed (old `InputAction`/`InputAxis` events and Enhanced Input). Both work for a
local controller; no multiplayer reason to change it.

## 6. Debug keys that change the world (live today)

| Key | Does | Multiplayer problem |
|---|---|---|
| U | Spawns `Ger_Refinery_Truck` under the cursor | Client-side spawn: exists only on the client. No owner given |
| J | Spawns `Ger_Vehicle_TigerII`, owning player 0 | Same |
| N | Spawns `Ger_Harvester_Panzer1`, owning player 0 | Same |
| I | Applies 50 fire damage to every `SelectablePawnMaster` in the world (also bound to a screenshot) | Client would damage its local copies only: instant mismatch with the host |
| 0, M | Screenshots | Harmless |

Debug key nodes do not exist in Shipping builds, but multiplayer testing runs in editor and Development builds.
Change: route U/J/N/I through a host-only cheat call, or disable them when the world is not standalone.

## 7. Dead nodes (no event feeds them)

Not a risk, but they hold references and confuse reading: Steam capture recording chain, `Trace.Start`/`Trace.Stop`,
three trailer recording chains, "destroy all Stukas", "destroy all Panzer II F", a second refinery truck spawn, a
third screenshot node. Six `Print String` nodes are live on real input or C++ events (`Secondary Start`, `Secondary Completed`,
`PAUSE`, `NOMADIC EXPANSIO!`, `Create Arrow!`, `Destroy Arrow!`) and print in non-Shipping builds. Suggest deleting
the dead chains in the same pass as the changes above, so the graph is small before it gets local/authority gates.

## 8. Class defaults and related classes

| Setting | Value | Note |
|---|---|---|
| Controller variables | 21, none replicated | Fine: all are local references or settings. Do not add replicated variables here; shared per-player state belongs on a player state object (economy note, section 2) |
| Controller "replicates" default | reads False | Normal: the engine switches replication on when it spawns the controller for a remote player (`SpawnPlayActor`). No change |
| `RTS_BP_CameraPawn` "auto possess player" | **Player 0** | Every camera pawn placed in a map is taken by the first player. With the game mode also spawning a default pawn per player this needs a look: which pawn does player 2 get |
| `RTS_BP_CameraPawn` replicates, replicates movement | True, True | The camera position of each player would be sent to the other. Useful for the optimizer keyed on both views (host needs the client's camera), wasteful toward the client. Decide: host needs client camera, client does not need host camera |
| Player state class | engine `PlayerState` | A per-player state class is needed for player number, faction and economy (already planned) |
| HUD class `RTS_BP_MarqueeSelection` | | Created per local player only. Anything that reaches the HUD through the controller must expect null on copy B |
| Component `PlayerStartGameControl` (added in the Blueprint) | | Start gate pauses the game (economy note, section 3). Host decides |
| Construction script: `SetWidgetLocationClass` on the start location manager | | Data only. Fine |

## 9. Changes, in order

All of these are no-ops in single player: copy A is local **and** has authority, so both halves run exactly as today.

1. **Add two gates at the top of BeginPlay**: "is local controller" and "has authority". Local: steps 0, 1, 3, 4, 5,
   6, the UI half of step 2, all of `ReferenceCast`. Authority: the game-start half of step 2.
2. **Move `ReferenceCast` out of the input-subsystem branch**; replace `Get Player Pawn (0)` with this controller's
   own pawn; run the camera part when the pawn is known.
3. **Split `CreateWidgets`** into a UI macro and a game-start macro; split C++ `InitPlayerController` to match.
4. **Player start per player number** instead of "index 0, then destroy".
5. **One async spawner per game on the host**, not one per controller.
6. **Debug keys U, J, N, I**: host-only or standalone-only.
7. **Pause**: host rule (C++).
8. **Delete the dead chains** (section 7).
9. **Camera pawn**: settle auto-possess and what replicates.

Preferred way to do 1-5: move the BeginPlay chain into C++ (`ACPPController::BeginPlay` already exists and runs
first) and leave the Blueprint with data (classes, effect maps, voice lines) and input forwarding. Gates in C++ are
testable and cannot be bypassed by a wire in the graph; a 7.3 MB Blueprint also cannot be merged if two people edit
it. The Blueprint would keep: the four C++-called events, input events, voice line functions, `GetPlayerTechs`.

## 10. How to verify single player is unharmed

- The single-player baseline (`SinglePlayerBaseline_Berlin_MarderStug_RegressionTests_Multiplayer.md`): same windows,
  same mission chain, standalone check stays green.
- The two take-over protection notes: the camera controller and HUD references set in `ReferenceCast` are what the
  take-over widgets and camera moves use. After change 2, check that the camera controller is initialised **before**
  the first mission stage runs (today: at controller BeginPlay; a later "pawn known" moment must not come after the
  mission manager's first camera move).
- Start order to keep: C++ BeginPlay (fog manager) -> `ReferenceCast` -> HUD created -> `InitPlayerController`
  (minimap needs fog; tech manager; profile units) -> `SetupGlobalAbilityManager`. `OnMainMenuUIReady` is broadcast
  inside `InitPlayerController`; listeners expect the HUD to exist.

## 11. Not checked

- What the HUD widget (`MainGameUI_HUD`), the marquee HUD and the camera pawn Blueprints do internally.
- The voice line functions were sampled, not read one by one (they only build sound maps).
- Whether `RTS_BP_PreviewBuilding` and `RTS_BP_RTSAsyncSpawner` replicate.
- Nothing here was run in a networked session; the per-copy behaviour in section 3 is from reading the graph and
  known engine rules, not from a test.

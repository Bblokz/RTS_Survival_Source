# Mission camera take-over helpers: keeping them safe through phase 1 (multiplayer research)

Status: research notes, 2026-12-16. No code changed. Paths are relative to `Source/RTS_Survival/`. Line numbers come
from the files and were spot-checked; a few long ranges were read only in part (marked "from"). Not verified:
- Blueprint graphs and classes, because the editor bridge was down. This covers the mission Blueprints that call
  these helpers, the Blueprint child of `ACPPController`, and the camera pawn Blueprint.
- Engine behaviour on a listen server (controller order, pawn replication). It is marked **inferred** where it was
  not read in engine source.
- No test was run.

Context: `HostModel_Design_Multiplayer.md` sections 9 and 12, `PlayerIdentity_Orders_Economy_Multiplayer.md`.
The take-over widgets (`GameUI/InfoTakeover`, `CameraTour`, `CinematicOverlay`, `HoldToConfirm`) have their own
note. Here they appear only as the calls the mission side makes into them.

### File key (every citation below uses one of these prefixes)

| Key | File |
| --- | --- |
| `MB.h`, `MB.cpp` | `Missions/MissionClasses/MissionBase/MissionBase.h/.cpp` |
| `Intro.cpp` | `Missions/MissionClasses/MissionBase/MissionLocationIntro.cpp` |
| `IntroS.h/.cpp` | `Missions/MissionClasses/MissionBase/MissionLocationIntroSession.h/.cpp` |
| `Tour.cpp` | `Missions/MissionClasses/MissionBase/MissionCameraTour.cpp` |
| `TourS.h/.cpp` | `Missions/MissionClasses/MissionBase/MissionCameraTourSession.h/.cpp` |
| `Cine.h/.cpp` | `Missions/MissionClasses/MissionBase/MissionCinematicTakeOverSession.h/.cpp` |
| `MM.h/.cpp` | `Missions/MissionManager/MissionManager.h/.cpp` |
| `CPP.h/.cpp` | `Player/CPPController.h/.cpp` |
| `PCC.h/.cpp` | `Player/Camera/CameraController/PlayerCameraController.h/.cpp` |
| `Statics.cpp` | `Utils/RTS_Statics/RTS_Statics.cpp` |
| `Soviet.cpp`, `Heavy.cpp` | `Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.cpp`, `.../SovietCounterattackHeavyWave.cpp` |
| `Runway.cpp` | `Enemy/AirSortie/EnemyRunwayTakeOffCinematic.cpp` |

## 0. Terms

- **"Camera view blockers"** has no C++ symbol. On the mission side the only "blocking" helpers are the three
  camera boundary helpers (`RegisterCameraBoundary`, `RemoveCameraBoundaryById`, `RemoveAllCameraBoundaries`).
  Their doc comment says "additional camera blocking boundary" (`MB.h:1506`). Grep for
  `viewblock|CameraBlock|camera block` finds only unrelated hits (construction preview "blocked", skirmish walls).
  A Blueprint-only blocker actor cannot be ruled out.
- **"Move player camera"** is `UMissionBase::MoveCamera(FMovePlayerCamera)` (`MB.h:1410-1411`). The struct is in
  `Types/MovePlayerCameraTypes.h:9-28`.
- **Take-over** is the shared cinematic take-over state on the controller (`CPP.cpp:1188-1215`). The location
  intro, the camera tour and Sequencer cinematics all use it.

## 1. What exists

All mission helpers are on `UMissionBase`. "yes" means `UFUNCTION(BlueprintCallable, NotBlueprintable)` (or
`BlueprintPure`). Which graphs call them is unverified.

| Helper | Declared / body | BP | What it touches |
| --- | --- | --- | --- |
| `MoveCamera(FMovePlayerCamera)` | `MB.h:1410-1411` / `MB.cpp:3312-3320` | yes (no Category) | `UPlayerCameraController::MoveCameraOverTime` |
| `RegisterCameraBoundary(params)` | `MB.h:1510-1511` / `MB.cpp:3322-3331` | yes | `RegisterAdditionalCameraBoundary` |
| `RemoveCameraBoundaryById(FName)` | `MB.h:1513-1514` / `MB.cpp:3333-3342` | yes | `RemoveAdditionalCameraBoundaryById` |
| `RemoveAllCameraBoundaries()` | `MB.h:1516-1517` / `MB.cpp:3344-3353` | yes | `RemoveAllAdditionalCameraBounds` |
| `ShowLocationIntro(...)` (11 pins) | `MB.h:1435-1450` / `Intro.cpp:17-63` | yes | New intro session: HUD off, drift/pan, widget |
| `GetIsLocationIntroPlaying()` | `MB.h:1452-1453` / `Intro.cpp:65-68` | pure | Session state |
| `BP_OnLocationIntroFinished(ID, bWasShown)` | `MB.h:1458-1459` | event | On finish or skip, never on cancel |
| `PlayCameraTour(Shots, Settings, ID)` | `MB.h:1472-1475` / `Tour.cpp:17-36` | yes | New tour session: HUD off, pose + zoom, reveal, widget |
| `GetIsCameraTourPlaying()`, `GetCameraTourShotIndex()` | `MB.h:1478-1483` | pure | Session state |
| `BP_OnCameraTourFinished`, `BP_OnCameraTourShotStarted` | `MB.h:1487-1493` | event | Native twins at `MB.h:1142-1146` |
| `RevealAreaForSeconds(Loc, R, s)` | `MB.h:1502-1503` / `Tour.cpp:52-72` | yes | Vision bubble for FOW index 1 |
| `OnCinematicTakeOverFromMission(bool)` | `MB.h:850-851` / `MB.cpp:1111-1165` | yes | Portrait, audio, mission widget, `ACPPController::OnCinematicTakeOver` |
| `OnCinematicTakeOverWithSkipping(Player, bSkip, out bOk)` | `MB.h:860-864` / `MB.cpp:1167-1195` | yes | New Sequencer session |
| `M_CinematicTakeOver{Voicelines,Vfx}Volume` | `MB.h:866-872` | BP read/write | Audio override values |
| `Show[Custom]{Vehicle,Squad}InfoTakeover` | `MB.h:807-843` / `MB.cpp:1067-1099` | yes | `UInfoTakeoverSubsystem` queue (pauses; other note) |

Called on the player side (verified in C++):

| Callee | Where | BP | Effect |
| --- | --- | --- | --- |
| `ACPPController::OnCinematicTakeOver(bool)` | `CPP.h:484-485`, `CPP.cpp:1188-1215` | yes | See 3.3 |
| `ACPPController::GetValidPlayerCameraController()` | `CPP.h:607-608`, `CPP.cpp:4393-4405` | pure | The camera component; re-finds it if null |
| `ACPPController::GetCanStartScreenTakeover()` | `CPP.h:421`, `CPP.cpp:8181-8187` | no | Not locked, no cinematic, no tech tree, no archive |
| `ACPPController::PauseGame`, `PauseAndLockGame` | `CPP.h:406-414`, `CPP.cpp:624-680, 716-747` | yes | `SetGamePaused`; lock also calls `SetIsCameraLocked` (`CPP.cpp:745`) |
| `UPlayerCameraController::MoveCameraOverTime` | `PCC.h:257-258`, `PCC.cpp:648-697` | yes | Queue + timer + per-tick lerp |
| `...::RegisterAdditionalCameraBoundary`, `Remove...ById`, `RemoveAll...` | `PCC.h:218-225`, `PCC.cpp:286-370` | yes | Cached plane constraints |
| `...::SetCameraMovementDisabled`, `SetIsCameraLocked` | `PCC.h:191-192`, `157-158` | yes | Two separate bools; either blocks input |
| `...::ApplyScriptedCameraPose[WithHeight]`, `ApplyScriptedCameraArmLength` | `PCC.h:270, 276, 301`; `PCC.cpp:710-761` | no | Used by the intro and tour sessions |
| `...::GetCameraPawnPose`, `GetScriptedCameraArmState`, `GetIsMovingOverTime` | `PCC.h:261, 298, 264` | no | Read by the sessions |
| `...::InitPlayerCameraController(pawn, arm)` | `PCC.h:203-204`, `PCC.cpp:265-279` | yes | **No C++ caller**: wired from Blueprint (unverified) |

Other code that takes the camera through the same paths:

| Where | What |
| --- | --- |
| `Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.cpp:139-146`; `.../DontLoseCommanderMission/DontLoseCommanderMission.cpp:145` | `MoveCamera` to the lost HQ or commander |
| `Soviet.cpp:2147-2240` | Arrival shot: session (2212), `SetViewTargetWithBlend` (2232), global time dilation (2225-2229) |
| `Soviet.cpp:2401-2450` (`Arrival_Clear`) | View target back to `PlayerController->GetPawn()` (2427); time dilation back (2440-2444) |
| `Heavy.cpp:492-568`, `HeavyWave_ClearCinematic` `Heavy.cpp:600-630` | Same pattern; restore to `GetPawn()` (624) |
| `Runway.cpp:160-260, 348-375` | Hosts a Sequencer session on any active mission, skirmish too; restore to `GetPawn()` (370) |
| `MM.cpp:2919-2983` | Defeat/victory: `PauseAndLockGame(true)` (2932, 2960), `OnCinematicTakeOver(true)` (2977) |
| `Missions/MissionDebrief/MissionDebriefStage.cpp:510-513, 740-744` | `SetViewTarget(this)` on the controller passed by the manager (`MM.cpp:3037`) |
| `Missions/MissionMarker/MissionMarker.cpp:58, 110` | `GetPlayerController(this, 0)` for viewport size |
| `Missions/Tests/MissionTestStartAtStage.cpp:293-301` | Test start puts the camera pawn on the HQ directly |

## 2. How the controller and camera are found

| Path | Where | Used by |
| --- | --- | --- |
| `FRTS_Statics::GetRTSController` = `Cast<ACPPController>(World->GetFirstPlayerController())` | `Statics.cpp:71-87` | Everything below |
| `FRTS_Statics::GetPlayerCameraController` = `GetRTSController(...)->GetValidPlayerCameraController()` | `Statics.cpp:538-553` | `MB.cpp:3482-3489`; `IntroS.cpp:46`; `TourS.cpp:87`; `FOWSystem/FowManager/FowManager.cpp:508-510` |
| `FRTS_Statics::GetPlayerCameraPawn` = `GetPlayerPawn(ctx, 0)` cast to `ACameraPawn` | `Statics.cpp:224-237` | `Missions/Tests/MissionTestStartAtStage.cpp:295` |
| `ACPPController::CameraRef` (BP-set, `EditDefaultsOnly BlueprintReadWrite`) | `CPP.h:615-616` | `FocusCameraOnActor/Location` (`CPP.cpp:8140-8169`) |
| `UPlayerCameraController::M_PlayerCamera` (set by BP via `InitPlayerCameraController`) | `PCC.cpp:265-279` | All camera moves |
| `PlayerController->GetPawn()` | `Soviet.cpp:2427`, `Heavy.cpp:624`, `Runway.cpp:370` | View-target restore after Sequencer shots |
| `UGameplayStatics::GetPlayerController(ctx, 0)` | `Missions/MissionMarker/MissionMarker.cpp:58, 110` | Viewport size |
| Camera component is a default subobject of `ACPPController` | `CPP.cpp:287`; re-found at `CPP.cpp:2715, 4399` | — |

Cached pointers:

| Cache | Where | Refreshed? |
| --- | --- | --- |
| `UMissionBase::M_PlayerCameraController` (weak) | `MB.h:1682-1683` | Yes: each helper calls `SetCameraControllerReference()` first (`MB.cpp:3314, 3324, 3335, 3346`; also 2838) |
| `UMissionBase::OnCinematicTakeOverFromMission` controller | `MB.cpp:1127` | Looked up again on every call |
| `AMissionManager::M_PlayerController` (weak) | `MM.h:635`; set once in `MM.cpp:1827-1836` | No |
| Intro and tour session `M_PlayerController`, `M_CameraController` (weak) | `IntroS.cpp:45-46`, `TourS.cpp:86-87` | No, fixed at session start |
| Sequencer session `M_PlayerController` (weak) | `Cine.cpp:41-48` | No |

The sessions lock through `OnCinematicTakeOverFromMission` (fresh lookup). On their "mission gone" path they unlock
through their cached controller (`IntroS.cpp:251-258`, `TourS.cpp:707-714`). If the two lookups ever disagree, one
controller stays locked.

"Player 1" constants on this path: `RevealAreaForSeconds` lights fog only for `PlayerFowIndex = 1`
(`Tour.cpp:11-15, 70`). The tour reveals its shots through it (`TourS.cpp:462-495`). No mission camera helper checks
an owner index. `Missions/` has no `GetNetMode`, `HasAuthority`, `NM_` or `IsLocalController` call (grep, tests
excluded). `Missions/MissionClasses/MissionBase/*.cpp` has no direct call to `PauseGame`, `PauseAndLockGame`,
`SetGameUIVisibility` or time dilation (grep).

## 3. State saved, restored, and what goes wrong

### 3.1 MoveCamera
- `TimeCameraInputDisabled` **gates no input**. It only lengthens the move to
  `max(TimeToMove, TimeCameraInputDisabled)` (`PCC.cpp:657-661, 684`). The "block" is `TickComponent` placing the
  pawn every frame while a move runs (`PCC.cpp:832-838`). Edge scroll and keys are overwritten. Zoom
  (`PCC.cpp:231-263`) and pan reset (`PCC.cpp:636-646`) stay free.
- A second call while a move runs is **queued**, not replaced (`PCC.cpp:663-666`). The next move starts where the
  last one landed (`PCC.cpp:763-778`).
- Time base: game time (`PCC.cpp:682`) and a world timer (`PCC.cpp:691-694`). Inferred from engine semantics: it
  stops while paused and scales with time dilation. The component ticks when paused (`PCC.cpp:217`).
- A target outside the camera bounds is **refused without an error** each frame (`PCC.cpp:1511-1522`). The pawn
  stays at the last allowed point until the timer ends.
- Nothing is saved or restored. The queue lives on the camera component. No mission clears it; only the
  component's `EndPlay` does (`PCC.cpp:804-814`). A mission that completes or fails mid-move leaves it running.
- The intro and tour wait while `GetIsMovingOverTime()` is true (`IntroS.cpp:138-142`, `TourS.cpp:290-294`).

### 3.2 Camera boundaries ("view blockers")
- Registration turns the actor's bounds or chosen sides into plane constraints **once** (`PCC.cpp:286-341`).
  Later moves of the actor are not followed. Registering an existing ID replaces it (`PCC.cpp:320-330`).
- They are checked together with the FOW map square in `GetCanMoveCameraToLocation` (`PCC.cpp:1202-1211`). The
  square comes from `SetPlayableAreaBounds` (`PCC.cpp:281-284, 1288-1308`), fed by
  `FOWSystem/FowManager/FowManager.cpp:506-510`.
- Boundaries belong to the camera component, **not to the mission**. No mission end path removes them
  (`MB.cpp:90-135` complete, `146-171` failed, `672-708` clean-up). A boundary stays until a Blueprint removes it
  or the level ends. Assumed intended (stage-to-stage boundaries); not confirmed.
- Scripted shots obey the boundaries too (`PCC.cpp:710-728`). A tour shot, or the tour's return to the player's
  view, can be refused at a boundary.

### 3.3 The shared take-over state
`ACPPController::OnCinematicTakeOver(bStart)` (`CPP.cpp:1188-1215`) does six things in one call:
1. Sets unit optimisation for **all units** to `!bStart` (`CPP.cpp:1201`;
   `Game/GameState/GameUnitManager/GameUnitManager.cpp:565`).
2. On start: closes the escape menu and full-map view and updates hover state (`CPP.cpp:1202-1207`).
3. `bM_IsCinematicTakeOverActive = bStart` (`CPP.cpp:1208`). This blocks pause (`CPP.cpp:8199-8206`) and new
   take-overs (`CPP.cpp:8181-8187`).
4. Hides or shows the main HUD (`CPP.cpp:1209`).
5. `SetCameraMovementDisabled(bStart)` (`CPP.cpp:1211`).
6. Camera shake and regular voice lines off or on (`CPP.cpp:1212-1213`).

`UMissionBase::OnCinematicTakeOverFromMission` adds:
- A showing location intro gives way (`MB.cpp:1116-1120`).
- On start: stops the portrait and applies the audio override (`MB.cpp:1134-1146`).
- On end: restores the audio (`MB.cpp:1148-1153`).
- Then hides or shows the mission widget (`MB.cpp:1155`) and calls the controller (`MB.cpp:1158`).

Weaknesses that exist today in single-player:
- **Not counted.** Every flag is a plain bool. Any `false` call hands everything back, even while another owner
  holds the screen. Non-test C++ writers of `SetCameraMovementDisabled`, `SetIsCameraLocked` and
  `OnCinematicTakeOver` (11 call lines, excluding `MissionBase/` and the definitions):
  - `CPP.cpp:745, 1211, 1818`
  - `Player/StartGameControl/PlayerStartGameControl.cpp:83, 94`
  - `StartLocation/PlayerStartLocationMngr/PlayerStartLocationManager.cpp:149, 179`
  - `SurvivalMode/Director/SurvivalModeDirector.cpp:359, 361, 480`
  - `MM.cpp:2977`

  About ten test subsystems also call `SetCameraMovementDisabled`. The sessions avoid overlap by waiting on
  `GetCanStartScreenTakeover` and the start screen (`IntroS.cpp:120-146`, `TourS.cpp:272-302`).
- **Audio failure skips the hand-back.** If `RestoreCinematicAudioVolumes` fails, the function returns before the
  widget and controller calls (`MB.cpp:1148-1153`). HUD and camera stay locked. Audio goes through developer
  settings and the world (`MB.cpp:1260-1292`, and from 1294), not the controller. Low phase-1 risk.
- `OnCinematicTakeOverFromMission` and `OnCinematicTakeOver` are BlueprintCallable. A Blueprint that calls them
  directly owns the restore. Whether any mission graph does is unverified.

### 3.4 Sessions (intro, tour, Sequencer)

| Session | Saved at take | Restored at end | Clock |
| --- | --- | --- | --- |
| Location intro | Pawn location + rotation (`IntroS.cpp:167-175`) | Rotation only, on cancel, only if the pan turns back (`IntroS.cpp:215-232`). The drift stays | Real time (`IntroS.cpp:161, 267-275`) |
| Camera tour | Pawn location, rotation, arm length, reference height (`TourS.cpp:540-564`) | Full pose + zoom on any end (`TourS.cpp:681-732`) | Real time (`TourS.cpp:311, 734-742`) |
| Sequencer | Nothing on the camera. Input mode UI-only for the skip widget (`Cine.cpp:215-226`) | Regular input mode (`Cine.cpp:228-236`; `Utils/RTSInputModeDefaults.cpp:9-26`). The view target is **the caller's job** | Sequence player |

- Intro and tour are `FTickableGameObject`s without a tick-when-paused override. They freeze while paused but read a
  real-time clock. Inferred: a pause in the middle would make them jump. Pause is blocked during a take-over
  (`CPP.cpp:8199-8206`), so this mainly matters while they wait for the screen.
- They wait up to 45 s for the screen, then end with `bWasShown = false` (`IntroS.cpp:19, 90-104`;
  `TourS.cpp:130-144`).
- Session dependencies on Blueprint-set class defaults of the controller: `M_HoldToSkipWidgetClass`
  (`Cine.cpp:50-53, 143`; `TourS.cpp:497-511`) and `M_CinematicOverlayWidgetClass` (`Cine.cpp:177-178`). If missing,
  a skippable Sequencer session refuses to start. A tour then just has no skip prompt.
- **Called twice:** a second intro or tour on the same mission is refused and reports `false` next frame
  (`Intro.cpp:29-35`, `Tour.cpp:20-26`). A second Sequencer session on the same mission is refused with no event
  (`MB.cpp:1173-1177`). Two different missions can each queue one; the screen gate serialises them.

**Stage ends mid-run:**

| Path | Intro | Tour | Sequencer session | MoveCamera / boundaries |
| --- | --- | --- | --- | --- |
| `OnMissionComplete` (`MB.cpp:90-135`) | keeps running | keeps running | keeps running | untouched |
| `OnMissionFailed` (`MB.cpp:146-171`) | cancelled (151) | cancelled (152) | **not cancelled** by the base; the Soviet mission cancels its own (`Soviet.cpp:205-221`) | untouched |
| `OnCleanUpMission` (`MB.cpp:672-708`), from manager `EndPlay` (`MM.cpp:1369-1401`) | cancelled | cancelled | cancelled (`MB.cpp:676`) | untouched |
| `BeginDestroy` (`MB.cpp:710-731`) | cancelled | cancelled | cancelled (`MB.cpp:714`) | untouched |

- Cancel fires no Blueprint event (`Intro.cpp:97-98`, `Tour.cpp:104-105`).
- **When the restore never runs:** the controller and camera are weak pointers fixed at session start. If either is
  gone or replaced, the restore is skipped with no error (the `(false)` validator paths). HUD hidden, camera lock,
  optimisation off and the voice-line mute then stay on. If the mission is already unreachable, the session calls
  `M_PlayerController->OnCinematicTakeOver(false)` itself (`IntroS.cpp:251-258`, `TourS.cpp:707-714`).

**GC and lifetime:**
- The mission holds each session in a strong `UPROPERTY` (`MB.h:1730-1749`).
- Sessions hold the mission weakly (`IntroS.h:78-79`, `TourS.h:81-82`, `Cine.h:122-129`).
- Completed missions leave `M_ActiveMissions` (`MM.cpp:2085-2099`; `MM.h:599-600` is a `UPROPERTY`). They are kept
  in `M_EndedMissionsWithPendingCallbacks` (`MM.h:675-676`) only for scheduler callbacks (`MM.cpp:600-626`). A
  running tour or intro does **not** keep them.
- Inferred: designer missions stay reachable through the instanced `Missions` array and the `NextMission` chain
  (`MM.h:388-389`, `MB.h:416-418`). A runtime `NewObject` mission (as in the map test,
  `Missions/Tests/MissionMapTestLibrary.cpp:173`) could be collected mid-tour. `BeginDestroy` then cuts the tour.
- The "next frame" reports capture the mission weakly (`Intro.cpp:110-118`, `Tour.cpp:128-137`).

**Sequencer shots in C++:**
- They switch the view target to their own camera. They restore it to `PlayerController->GetPawn()` only if the
  view target is still theirs (`Soviet.cpp:2422-2429`, `Heavy.cpp:619-626`, `Runway.cpp:365-372`).
- Time dilation is saved and restored only in the Soviet arrival (`Soviet.cpp:2225-2229, 2440-2444`).

## 4. Assumptions that break with a second controller, on a client, or with replication

| Assumption | Evidence | Breaks when |
| --- | --- | --- |
| First player controller = local human | `Statics.cpp:77` | On a listen server the list also holds the client's controller. Inferred: the host's own comes first, but nothing asserts it |
| Player index 0 = local human | `Missions/MissionMarker/MissionMarker.cpp:58, 110`; `Statics.cpp:226` | Same; also if a phase 1 test adds a second controller |
| Possessed pawn = RTS camera pawn = `CameraRef` = `M_PlayerCamera` | `GetPawn()` restores (section 2); `CameraRef` and `InitPlayerCameraController` set in Blueprint | Possession changes, or camera pawns are spawned per player and not possessed. The screen then stays on the cinematic camera |
| Camera component lives on `ACPPController` for the whole level | `CPP.cpp:287`; boundaries and queue stored on it (`PCC.h:344, 528`) | The component moves or is recreated: boundaries and queue are lost |
| Mission code runs once, on the machine that shows the screen | No net checks in `Missions/` | Missions also run on a client: double spawns, camera moves for the wrong viewer |
| Camera pawn is local | `Player/Camera/CameraPawn.h:26-27` sets no replication; engine `APawn` sets `bReplicates = true` and replicated movement (`Engine/Source/Runtime/Engine/Private/Pawn.cpp:84, 87`) | Client connected: server-side moves of a client's camera pawn would replicate and fight the client (inferred). No net driver in single-player, so no effect |
| Pause and time dilation are local | `CPP.cpp:667, 680`; `Soviet.cpp:2228, 2442` | Both are world-wide; multiplayer needs a host rule (HostModel section 8 item 5) |
| Fog reveal for player 1 = what the local viewer sees | `Tour.cpp:14, 70` | FOW indexing becomes viewer- or owner-based and 1 is no longer the local human |

## 5. What phase 1 can break

| Risk | Where | Why | How to keep it safe |
| --- | --- | --- | --- |
| `GetRTSController` changes meaning ("player 1", owner-based, per-player state) | `Statics.cpp:71-87, 538-553` | Every helper and session finds the camera through it. Null: helpers `ReportError` and return false; intro and tour report `bWasShown = false`. **Valid but wrong** controller: nothing is logged, the wrong HUD and camera are taken | Keep it = the local viewer's controller. Add owner-based accessors beside it; never repoint it |
| Camera component moved off `ACPPController` or recreated | `CPP.cpp:287, 2715, 4393-4405`; `PCC.h:344, 528` | Boundaries and move queue live on it; sessions cache it weakly | Camera is local UI state. Keep it on the local controller, not in the per-player state |
| Possession / pawn lookup changed | `Soviet.cpp:2427`, `Heavy.cpp:624`, `Runway.cpp:370`, `Statics.cpp:224-237` | Sequencer restore uses `GetPawn()`. A wrong pawn leaves the screen on a dead camera | Keep the camera pawn possessed by the local controller; `CameraRef`, `GetPawn()`, `GetPlayerPawn(0)` same actor |
| Optimiser rework ("list of views") | `CPP.cpp:1201`; `GameUnitManager.cpp:565` | Take-overs turn optimisation off for all units and back on. A per-view optimiser that ignores this hides or freezes units in cinematics; one that leaves it off costs frames | Keep `SetAllUnitOptimizationEnabled` as an override over any view list |
| Pause or take-over moved onto the command router | `CPP.cpp:624-747, 8181-8187`; `MM.cpp:2932, 2960` | Sessions and info take-overs check `GetCanStartScreenTakeover` and the lock in the same frame. A queued pause breaks that order | Camera, take-over and take-over pause stay direct, synchronous calls |
| New writer of the take-over bools | `PCC.h:157-158, 191-192, 338, 517`; `CPP.cpp:1208` | Not counted: one `false` unlocks a running intro, tour or cinematic | No new writers in phase 1. If needed, first make the flag a counter, as its own step |
| Blueprint-facing signature change | Rule 2 list | Mission graphs, the controller BP and the camera pawn BP call these | No signature changes; old names forward (HostModel section 12 rule 4) |
| Manager caches the controller once | `MM.cpp:1827-1836`, `MM.h:635` | A controller spawned or replaced later leaves defeat, victory and end screen on a stale pointer | Local controller exists before `AMissionManager::BeginPlay` and lives the whole level |
| Lock and unlock resolve different controllers | `MB.cpp:1127` vs `IntroS.cpp:45`, `TourS.cpp:86`, `Cine.cpp:41` | Fresh lookup on lock, cached lookup on the destroyed-mission unlock | Same as row 1: one local controller, never replaced |
| Authority / net gates in shared code | `ACPPController`, `UPlayerCameraController`, `Statics.cpp` | A "server only" or "client only" gate can close in `NM_Standalone` | Every new gate passes in standalone and on a listen host; none in `Missions/` |
| FOW index 1 redefined | `Tour.cpp:14, 70` | Tours and `RevealAreaForSeconds` light the wrong player's fog | Keep FOW index 1 = local human in single-player, or change these lines in the same step |
| Controller class defaults lost | `Cine.cpp:50-53, 143, 177-178`; `TourS.cpp:497-511` | A new or re-parented controller Blueprint without the skip and overlay classes | Keep the BP child of `ACPPController` and its class defaults |

## 6. Rules for phase 1 work

1. **Local accessors keep their meaning.** In every single-player game these return the local human's objects, as
   today: `FRTS_Statics::GetRTSController`, `GetPlayerCameraController`, `GetPlayerCameraPawn`,
   `GetPlayerPortraitManager`, `ACPPController::GetValidPlayerCameraController`. Per-owner lookups get new names.
   Check: no body change in `Statics.cpp:71-87, 224-237, 538-553` without the section 7 runs.
2. **Blueprint-facing signatures stay identical** (name, pins, defaults, `meta`, category):
   - `UMissionBase`:
     - `MoveCamera`, `ShowLocationIntro`, `GetIsLocationIntroPlaying`, `PlayCameraTour`
     - `GetIsCameraTourPlaying`, `GetCameraTourShotIndex`, `RevealAreaForSeconds`
     - `RegisterCameraBoundary`, `RemoveCameraBoundaryById`, `RemoveAllCameraBoundaries`
     - `OnCinematicTakeOverFromMission`, `OnCinematicTakeOverWithSkipping`
     - `Show[Custom]{Vehicle,Squad}InfoTakeover`
     - events `BP_OnLocationIntroFinished`, `BP_OnCameraTourFinished`, `BP_OnCameraTourShotStarted`
     - properties `M_CinematicTakeOver{Voicelines,Vfx}Volume`
   - `ACPPController`:
     - `OnCinematicTakeOver`, `GetValidPlayerCameraController`, `PauseGame`, `PauseAndLockGame`
     - `SetGameUIVisibility`, `GetIsGameOnPause`
     - `CameraRef` and `SpringarmRef`
   - `UPlayerCameraController`:
     - `SetIsCameraLocked`, `IsCameraLocked`, `SetCameraMovementDisabled`, `MoveCameraOverTime`
     - `Register/Remove/RemoveAll...CameraBound*`, `InitPlayerCameraController`
     - `ZoomIn/Out`, `PanReset`, `EdgeScroll`, `ForwardRightMovement`
   - Structs: `FMovePlayerCamera`, `FCameraBoundaryRegistrationParams`, `FMissionCameraTourShot/Settings`,
     `FLocationIntro*`.
   - Session: `UMissionCinematicTakeOverSession::OnCompleted[WithResult]`, `GetHasCompleted`.
3. **Camera and take-over stay local.** None of these goes through the command router or is replicated in phase 1:
   camera moves, boundaries, take-over state, HUD visibility, voice-line mute, view target, take-over pause and
   lock.
4. **One camera, one controller.** The camera component stays a default subobject of the local `ACPPController`.
   The camera pawn stays possessed by it. Both exist before `AMissionManager::BeginPlay` and are never replaced
   during play.
5. **Pause stays synchronous in single-player.** After `PauseAndLockGame(true)` returns, `GetIsGameOnPause()` and
   `GetCanStartScreenTakeover()` already show it. If the router gets a pause command, the single-player path still
   calls these directly.
6. **`OnCinematicTakeOver` keeps all six effects** (section 3.3), including forcing optimisation off for all
   units. The phase 1 optimiser must respect it.
7. **No new writers of the take-over bools.** Check with this command; the baseline on 2026-12-16 is **11** lines:
   `grep -rn "SetCameraMovementDisabled(\|SetIsCameraLocked(\|OnCinematicTakeOver(" --include=*.cpp . | grep -v
   "Test" | grep -v "Missions/MissionClasses/MissionBase" | grep -v "ACPPController::OnCinematic\|void
   ACPPController::SetCameraMovementDisabled" | wc -l` (run from `Source/RTS_Survival`).
8. **No net or authority checks in `Missions/`.** Any new gate in shared code passes in `NM_Standalone`.
9. **FOW index 1 = local human** in single-player for `RevealAreaForSeconds` and tour reveals.
10. **Missions are not refactored** (HostModel section 12 rule 3). If a phase 1 change forces an edit in
    `Missions/`, a shared accessor changed meaning. Stop and re-check rule 1.

## 7. Regression checklist

Run after each phase 1 step that touches the controller, the statics, the pawn, the optimiser or pause. None of
these was run for this note.

| Check | How | Covers | Does not cover |
| --- | --- | --- | --- |
| Location intro | `Tools/LocationIntro/location_intro_test.py`, throwaway DebugGame editor, `RTS_ToCopySmall` (command in its docstring, lines 2-5). Variants: `LOCATION_INTRO_FADE=1`; `LOCATION_INTRO_CHAIN=1` (instant + 2.5 s `MoveCamera`, then mission completed); `LOCATION_INTRO_BUSY=1` (`PauseAndLockGame` first). Output `Saved/LocationIntro/location_intro_result.json` | Start, wait, drift, turn-back, hand-back (`GetCanStartScreenTakeover`), `MoveCamera` chaining, intro surviving mission complete | Tour, Sequencer, boundaries, cancel on fail, HUD and optimiser flags |
| Counterattack presentation | `Tools/IntroMission/counterattack/counterattack_presentation_test.py`, throwaway editor, `Ger_IntroMission`; `PRESENT_MODE=cut/chain/skipprep`, `PRESENT_SKIP=1` | Camera tour, then the Sequencer arrival shot. Asserts `cinematic_waits_for_tour`, `view_back_on_pawn`, `game_slowed_during_cinematic`, `game_speed_restored`, `skip_prompt_gone` (lines 473-542) | Boundaries, `MoveCamera`, cancel on fail, HUD and optimiser flags |
| Tour voice line | `Tools/IntroMission/tour_voice_line_headless_test.py`, throwaway editor, `Ger_IntroMission` | Tour portrait copy, voice line through the tour, hand-back of portraits | Camera pose restore |
| Berlin Zoo tour skip | `Tools/BerlinMap/mission/pie_zoo_skip_chain.py`, own UECP editor with `Ger_Berlin` (bridge was down) | Real intro then tour chain; hold-to-skip; chain continues after `BP_OnCameraTourFinished` | Pass/fail (log lines only); pose and zoom restore |
| Oder-Warthe arrival tour | `Tools/OderWartheMap/mission/pie_arrival_check.py`, `MODE` natural/skip, own UECP editor | Tour with title card, natural and skipped | Same as above |
| Runway take-off shot | Automation `RTS.Enemy.RunwaySortie.TakeOffCinematic` (`Enemy/AirSortie/Tests/EnemyRunwayTakeOffCinematicTests.cpp:3, 131-195`) | Shot geometry and defaults with Berlin data (per its header) | Session start and the view-target restore (not read in detail) |
| Mission chain audit | `Tools/MissionChainAudit/run_mission_chain_audit.ps1` (5 maps, `-RTSMissionChainAudit`) | Chains advance. Error-level lines are listed in `summary.md` (collected in `Utils/RTSMapTests/MissionChainAudit/MissionChainAuditSubsystem.cpp`; `ReportError` logs at Error, `Utils/FunctionLibary.cpp:174`) | Errors do **not** fail the run: the ps1 fails only on `RTS_MCA RESULT FAIL` (lines 47-52), whose reasons are AI and owner checks (cpp:395-425). Grep `summary.md` by hand for `Camera`, `takeover`, `Cinematic`. No pose check |
| Camera terrain follow | `-game -CameraTerrainFollowValidate` (`Player/Camera/Tests/CameraTerrainFollowTestSubsystem.cpp:23, 84`); `RTS_CAMERA_FOLLOW_TEST PASS/FAIL` | Camera component found through the statics, pawn moves, a locked-camera stage | Missions, take-over |
| Mission debrief | `-MissionDebriefValidate`, plus `-MissionDebriefDefeat` (`Missions/MissionDebrief/Tests/MissionDebriefValidateSubsystem.cpp:26-27`) | Calls `TriggerVictory` / `TriggerDefeat` (same file 142, 146): pause-lock, `OnCinematicTakeOver(true)`, debrief view target on the manager's cached controller | Sessions. What it asserts was not read |
| Global abilities runner | `RTS_SurvivalShippingGlobalAbilityTests` (`GlobalAbilitySystem/Tests/AllGlobalAbilities/AllGlobalAbilitiesTestRunner.cpp:107-112, 800`) | Reads the pause lock and cinematic state; waits on them | Not a take-over test |
| Owner play-test | One mission with an intro and a tour (Berlin opening) | Everything visible | — |

In each run, check positively, not only for missing errors. A wrong but valid controller logs nothing:
- HUD is back after each take-over.
- Edge scroll and keys work again.
- Zoom is back after a tour.
- Units are unoptimised during and optimised after.
- Voice lines are back.
- Pause works after.
- The camera pose changed during the intro or tour, on the local controller's pawn.
- No `ReportError` names the camera, controller, take-over or a session.

Gaps (no test found):
1. `MoveCamera` on its own (queueing, a target refused at a boundary). Only the intro chain variant touches it.
2. `RegisterCameraBoundary` / `RemoveCameraBoundaryById` / `RemoveAllCameraBoundaries`: no test.
3. Sequencer view-target restore for `Heavy.cpp` and `Runway.cpp` (only the Soviet arrival restore is asserted).
4. Mission failed or cleaned up while an intro, tour or Sequencer session holds the screen.
5. A second controller in the world (the phase 1 "scripted second human" test, HostModel section 9) combined with
   an intro or tour. This is the most direct check of rule 1.
6. An automated assert on `bM_IsCinematicTakeOverActive`, the two camera lock flags and the optimiser state after
   a take-over ends.

Proposal only (does not exist): a small headless validate subsystem for gaps 1, 2 and 4-6. It would use a throwaway
mission on `RTS_ToCopySmall`, as `MapTest_StartLocationIntro` does
(`Missions/Tests/MissionMapTestLibrary.cpp:151-187`).

## 8. For multiplayer later

Missions are single-player only by decision. What must be guaranteed:
1. **Mission code never runs with a client connected.**
   - A mission map must never open as a listen server or accept a join.
   - `AMissionManager` and mission objects must not exist on a client.
   - Nothing enforces this today; `Missions/` has no net checks.
   - A cheap guard (owner decision; not implemented): `AMissionManager::BeginPlay` reports an error and stays idle
     when `GetNetMode() != NM_Standalone`.
2. Some shared code that missions use can also run in a multiplayer skirmish: `Runway.cpp`, info take-overs,
   `OnCinematicTakeOver` and pause. There it needs a host rule: no global pause or time dilation from one player,
   and take-overs local to one viewer.
3. The RTS camera pawn replicates by engine default (`Pawn.cpp:84, 87`). In multiplayer it should be local-only or
   owner-driven. Decide in phase 2.

Open questions:
1. Do mission Blueprints call `OnCinematicTakeOver` / `OnCinematicTakeOverFromMission` directly, or set the view
   target themselves? Needs a Blueprint search when the bridge is back.
2. Is it intended that camera boundaries and a running `MoveCamera` stay in place across stage ends? Believed yes;
   not confirmed.
3. Should base `OnMissionFailed` also cancel the Sequencer session, as it does the intro and tour? Today only the
   Soviet mission does this, for its own shots.
4. Where are `InitPlayerCameraController` called and `CameraRef` set (controller or camera pawn Blueprint)? This
   decides whether a phase 1 change to pawn spawning keeps the camera wired.

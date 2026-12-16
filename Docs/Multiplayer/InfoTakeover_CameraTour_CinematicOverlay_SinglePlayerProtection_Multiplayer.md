# Info takeovers, camera tours, cinematic overlay, hold-to-skip: protecting single-player in phase 1

Status: research notes, 2026-12-16. No code changed and no test was run. Paths are relative to
`Source/RTS_Survival/` unless marked "engine" (engine paths are relative to
`D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Source/Runtime/`). The editor bridge was down, so no
Blueprint was opened: the main HUD, the camera pawn wiring, the `UPlayerStartGameControl` component, the styled
`WBP_*Takeover` widgets and any Blueprint that calls `OvertakeUI` / `PauseGame` directly are **not verified**.
Mission-side session classes (`Missions/MissionClasses/MissionBase/*Session.cpp`) are covered by another note; they
appear here only as callers. Context: `HostModel_Design_Multiplayer.md` section 12 and the phased path,
`PlayerIdentity_Orders_Economy_Multiplayer.md`.

**Main point.** Section 12 rule 3 freezes `Missions/`, but these take-overs live in `GameUI/` and lean on
`Utils/RTS_Statics`, `ACPPController`'s pause API and `UPlayerCameraController`. None of those are frozen. Phase 1
can break mission take-overs without touching a single mission file.

File key (short names used below; all under `Source/RTS_Survival/`):
| Short name | Path |
| --- | --- |
| `InfoTakeoverSubsystem.cpp`, `W_InfoTakeover.cpp`, `AsyncShowInfoTakeover.*`, `PauseSafeProtoRichTextBlock.cpp` | `GameUI/InfoTakeover/` |
| `*ValidateSubsystem.*`, `*ClipCapture*` (info takeover tests) | `GameUI/InfoTakeover/Tests/` |
| `W_TutorialOvertake.*` | `GameUI/TutorialOvertakeWidget/` |
| `W_MissionCameraTour.*`, `MissionCameraTourTypes.h` | `GameUI/CameraTour/` |
| `W_CinematicOverlay.*`, `CinematicSubtitleTimeline.*` | `GameUI/CinematicOverlay/` |
| `W_HoldToSkip.*` | `GameUI/HoldToConfirm/` |
| `W_LocationIntro.cpp` | `GameUI/LocationIntro/` |
| `MainGameUI.cpp` | `GameUI/` |
| `CPPController.*` | `Player/` |
| `PlayerCameraController.*` | `Player/Camera/CameraController/` |
| `PlayerEscapeMenuHelper.cpp` | `Player/PlayerEscapeMenuManager/` |
| `RTS_Statics.cpp` | `Utils/RTS_Statics/` |
| `RTSInputModeDefaults.cpp` | `Utils/` |
| `MapSmokeTestSubsystem.cpp` | `Utils/RTSMapTests/` |
| `MissionBase.cpp`, `MissionCameraTour.cpp`, `MissionCameraTourSession.cpp`, `MissionCinematicTakeOverSession.cpp`, `MissionLocationIntroSession.cpp` | `Missions/MissionClasses/MissionBase/` |
| `MissionManager.cpp` | `Missions/MissionManager/` |
| `SecureBaseMission.cpp` | `Missions/MissionClasses/SecureBaseMission/` |
| `SovietCounterattackMission.cpp`, `SovietCounterattackHeavyWave.cpp` | `Missions/MissionClasses/SovietCounterattackMission/` |
| `GlobalAbilityVisionBubble.cpp` | `GlobalAbilitySystem/GlobalAbilities/ReconFlight/` |
| `IntroCinematicSubsystem.cpp` | `Cinematics/IntroCinematic/` |

---

## 1. What exists

### 1.1 Info takeovers (`GameUI/InfoTakeover/`)
| Piece | Facts (verified) |
| --- | --- |
| `UInfoTakeoverSubsystem` | `UWorldSubsystem`, created for every game world (`InfoTakeoverSubsystem.cpp:71-75`). One takeover at a time, FIFO queue (`:305-345`). |
| Callers | Async BP nodes `UAsyncShow*Takeover` (`AsyncShowInfoTakeover.cpp:10-31, 93-268`); `UMissionBase` vehicle/squad takeovers (`Missions/MissionClasses/MissionBase/MissionBase.cpp:1070-1108`); `SecureBaseMission.cpp:860-869`; `SovietCounterattackMission.cpp:1516-1529`. Readers of its state: `Enemy/AirSortie/EnemyRunwayTakeOffCinematic.cpp:160-174`, `SovietCounterattackHeavyWave.cpp:459-461`. |
| Gate | `GetCanOpenTakeoverNow` (`:373-388`): needs `FRTS_Statics::GetRTSController`, `GetMainGameUI`, no start-game screen (`FindComponentByClass<UPlayerStartGameControl>` on the controller) and `ACPPController::GetCanStartScreenTakeover`. |
| Retry | Real-time `FTSTicker` every 0.25 s while the gate is closed (`:39, 1206-1224`). **No timeout.** |
| Widget creation | `CreateWidget<...>(GetRTSController(this), class from UInfoTakeoverSettings)`; C++ class as fallback (`:458-474`, same shape to `:862`). A null widget means "Skipped": archived, request finished, next opened (`:335-341`). |
| Open | `UW_InfoTakeover::OpenTakeover`: `AddToViewport(900)`, `OvertakeUI(this)`, keyboard focus (`W_InfoTakeover.cpp:49, 463-479`). |
| Close | `UW_InfoTakeover::OnClickedContinue`, guarded by `bM_IsClosing` (`W_InfoTakeover.cpp:836-848`) -> base `UW_TutorialOvertake::OnClickedContinue` -> broadcast `OnTakeoverClosed` -> `HandleTakeoverClosed` archives, broadcasts `Closed`, opens the next (`InfoTakeoverSubsystem.cpp:871-884`). |
| End of world | `Deinitialize` stops the ticker and reports every request as `Cancelled`; the async node then does **not** fire On Closed (`InfoTakeoverSubsystem.cpp:77-95`, `AsyncShowInfoTakeover.cpp:47-50`). |
| Audio | Typing sounds via `UGameplayStatics::SpawnSound2D` (UI sound, plays while paused) (`W_InfoTakeover.cpp:617-640`). |
| Pause-safe text | `UPauseSafeProtoRichTextBlock` prints letters from the widget's real delta time and clears Proto's world timer, so typing runs while paused (`PauseSafeProtoRichTextBlock.cpp:50-74, 86-94`). |

### 1.2 The base that does the real work: `UW_TutorialOvertake` (`GameUI/TutorialOvertakeWidget/`)
`OvertakeUI` (`W_TutorialOvertake.cpp:13-30`):
1. `M_MainGameUI = FRTS_Statics::GetMainGameUI`, `M_PlayerController = FRTS_Statics::GetRTSController`.
2. `M_MainGameUI->SetMainMenuVisiblity(false)` (hides HUD).
3. `SetInputMode_UIOnlyEx(controller, this)`.
4. `controller->PauseAndLockGame(true)`.

`OnClickedContinue` (`:32-55`), in this order: `PauseAndLockGame(false)`; `SetMainMenuVisiblity(true)`;
`RemoveFromParent()`; `SetInputMode_GameAndUIEx(controller, nullptr, LockAlways, false, false)`.
Both are `BlueprintCallable` (`W_TutorialOvertake.h:21-28`); Blueprint users not checked.

### 1.3 Pause lock on the controller (`Player/CPPController.*`)
| Function | Facts (verified) |
| --- | --- |
| `PauseAndLockGame(bLock)` (`CPPController.cpp:716-747`) | Plain bool, not a counter. Double lock or double unlock: error and return (`:718-729`). Lock: `PauseGame(ForcePause)` then lock. Unlock: unlock then `PauseGame(ForceUnpause)`. Also sets `UPlayerCameraController::SetIsCameraLocked(bLock)` (`:743-746`). |
| `PauseGame` (`:624-684`) | Pause attempts refused during a cinematic take-over (`:626-631`); every call refused while locked (`:632`). So `PauseAndLockGame(true)` during a cinematic sets the lock without pausing (today the gate prevents that for info takeovers, but not for the mission end, see below). Sets `bM_IsGamePaused` and calls `UGameplayStatics::SetGamePaused` **without checking the result** (`:665-667, 678-680`). Plays the announcer "paused"/"resumed" line (`:666, 679`). Sets `World->bIsCameraMoveableWhenPaused` (`:664, 677`). |
| `GetCanStartScreenTakeover` (`:8181-8187`) | Not locked, no cinematic (`bM_IsCinematicTakeOverActive`), not in tech tree, not in archive. Shared gate for info takeovers, camera tours (`MissionCameraTourSession.cpp:278`), the runway cinematic and the DF clip test. |
| Other lock users | Difficulty picker `MainGameUI.cpp:1716`; mission defeat / victory `MissionManager.cpp:2932, 2960`, whose end screen also calls `OnCinematicTakeOver(true)` (`:2968-2978`); escape menu `PlayerEscapeMenuHelper.cpp:506, 520`. All share the same bool. |

### 1.4 Cinematic take-over state on the controller
`ACPPController::OnCinematicTakeOver(bStart)` (`CPPController.cpp:1188-1215`): needs HUD, camera controller and
`UGameUnitManager`; **toggles unit optimisation for all units** (`:1200-1201`); on start closes escape menu and full
map; sets `bM_IsCinematicTakeOverActive`; `SetMainMenuVisiblity(!bStart)`; `SetCameraMovementDisabled(bStart)`;
camera shake off; regular voice lines suppressed. Called through `UMissionBase::OnCinematicTakeOverFromMission`
(`MissionBase.cpp:1111-1165`), which also stops the portrait, applies/restores cinematic audio volumes and hides
the mission widget manager. Called directly by `MissionManager.cpp:2977` and by the tour/intro sessions when their
mission is gone (`MissionCameraTourSession.cpp:712`, `MissionLocationIntroSession.cpp:256`).

Every read of `bM_IsCinematicTakeOverActive` in `CPPController.cpp` (full grep, verified): `:1208` (set), `:1314`
(secondary-click *command preview* context, used at `:1342`), `:1537` (tactical map hotkey), `:6056` (action
cursor), `:8184` (screen take-over gate), `:8201` (pause blocked), `:9328` (hover info), `:9762` (sell mode). Esc
goes to the active cinematic session first (`:9133-9137`). The click handlers do not read it directly; I read
`SecondaryClickStart`/`SecondaryClick` (`:2866-2925`) and `PrimaryClick` (`:3025-3050`) only, not the functions they
call. Whether the Enhanced Input mapping context is removed during a cinematic is a Blueprint/asset question, not
verified. So it is unclear whether a player can select or order units during a camera tour (the tour keeps the
game input mode, `MissionCameraTourSession.cpp:508`).

### 1.5 Camera tour (`GameUI/CameraTour/`)
- `UW_MissionCameraTour` is only the overlay: cinema bars, caption, optional HUD-portrait copy. No clock; the
  session drives it (`W_MissionCameraTour.h:18-22`). `ShowTour(APlayerController*)` creates it for the given PC
  and adds it at z-order 6 (`W_MissionCameraTour.cpp:26, 60-81`). `CloseTour` hides the portrait copy and removes
  itself (`:139-146`). The widget has no controller lookups of its own.
- `MissionCameraTourTypes.h`: shot poses (focus, yaw, pitch, arm length), `RevealRadius` (`:60-63`),
  `ReturnSeconds` (`:125-127`), `bAllowSkipping` (`:134-137`), `StartSound` (`:129-132`).
- Driven by `UMissionCameraTourSession` (mission side). Interface only: start in `StartSession`
  (`MissionCameraTourSession.cpp:62-95`, gets PC and camera controller via `FRTS_Statics` at `:86-87`); waits for
  `GetCanStartScreenTakeover`, the start screen and any `MoveCamera` move, max 45 s, then gives up
  (`:24, 130-144, 272-322`); runs on real time (`:311, 734-741`); ends in `CompleteSession`, guarded by
  `bM_HasCompleted` (`:681-721`).
- Fog: each shot's reveal spawns an `AGlobalAbilityVisionBubble` for **hard-coded player 1**
  (`MissionCameraTour.cpp:14, 52-72`); `StartVision` uses `Fow_Active` only when `OwningPlayer == 1`
  (`GlobalAbilityVisionBubble.cpp:16-23`). This is world state, not a local effect (inferred: it may also feed
  fog-driven targeting).
- C++ callers of `UMissionBase::PlayCameraTour`: `SecureBaseMission.cpp:523`, `SovietCounterattackMission.cpp:1926`.
  Asset-name grep (not a graph read) finds `PlayCameraTour` in Berlin, Frozen Lake, Intro, Oder-Warthe and Ore
  Mountains mission Blueprints under `Content/RTS_Survival/Blueprints/Missions/GerCampaign/`.
- Opening title uses `UW_LocationIntro::ShowIntro`, also z-order 6 (`GameUI/LocationIntro/W_LocationIntro.cpp:26,
  112-129`; called from `MissionCameraTourSession.cpp:360`).

### 1.6 Cinematic overlay (`GameUI/CinematicOverlay/`)
- `UW_CinematicOverlay::ShowForSequence(PC, SequencePlayer, Class)` z-order 5; `ShowForVoiceLine(PC, AudioComp,
  Class)` z-order 7 (`W_CinematicOverlay.cpp:29-31, 66-133`). Closes itself on sequence `OnFinished`/`OnStop` or
  when the voice line ends or its component dies (`:221-222, 270-306, 413-427`). `CloseOverlay` is idempotent
  (unbinds, then `RemoveFromParent`).
- Subtitle time comes from the sequence player (`:324`) or the audio component's playback percent (`:260-268`).
- Transcripts from `UCinematicTranscriptSubsystem`, a `UGameInstanceSubsystem`
  (`GameUI/Portrait/PortraitSubtitle/CinematicTranscriptSubsystem.h:19`).
- Callers: `MissionCinematicTakeOverSession.cpp:177-178`, `MissionCameraTourSession.cpp:426-428`,
  `Cinematics/IntroCinematic/IntroCinematicSubsystem.cpp:277` (which uses `GetWorld()->GetFirstPlayerController()`
  directly, `:250, 270`). Overlay class comes from `ACPPController::M_CinematicOverlayWidgetClass`
  (`CPPController.h:1175-1176`, set in the controller Blueprint).

### 1.7 Hold to skip (`GameUI/HoldToConfirm/`)
- `UW_HoldToSkip`: registers a **Slate input preprocessor** in `NativeConstruct`, removes it in `NativeDestruct`
  (`W_HoldToSkip.cpp:70-112`). The preprocessor eats Space down/up whenever its widget is in the viewport, with no
  check of user index or window (`:19-67`). Progress uses the widget's tick delta (`:114-136, 228-239`).
- Created by the sessions from `ACPPController::M_HoldToSkipWidgetClass` (`CPPController.h:1171-1172`):
  tour at z-order 8, no input mode change (`MissionCameraTourSession.cpp:36, 497-511`); cinematic at z-order 0 with
  `SetInputMode_UIOnlyEx` (`MissionCinematicTakeOverSession.cpp:17, 136-155, 215-226`), restored by
  `RTSInputModeDefaults::ApplyRegularGameInputMode` (`:228-236`; `Utils/RTSInputModeDefaults.cpp:9-27`).
- A cinematic with skipping refuses to start if the controller has no skip class
  (`MissionCinematicTakeOverSession.cpp:50-53`).
- Asset-name grep (not a graph read): `OnCinematicTakeOverWithSkipping` appears in ClearRoadMission1, MarderStug,
  Trains and two TutorialMap mission Blueprints; `ShowCameraControlsTakeover` in `IntroMission/Mission_Intro_MoveTo`.

### 1.8 Screen blockers
No separate "camera view blocker" / input-blocking widget exists in C++ (grep for blocker, letterbox, fade,
black screen). The only letterbox is the tour's own bars. Input is "blocked" only by `SetInputMode_UIOnly`
(info takeovers, skippable cinematics), the pause, and the controller flags in 1.4.

### 1.9 Z-order map (verified)
| Z | Widget |
| --- | --- |
| 0 | cinematic skip prompt |
| 5 | cinematic overlay (sequence) |
| 6 | camera tour overlay; location intro / tour opening title |
| 7 | cinematic overlay (voice line) |
| 8 | tour skip prompt |
| 500 / 1000 | archive / tech tree (`MainGameUI.cpp:1480, 1496`) |
| 900 | info takeover |
| ? | main HUD: created and added in Blueprint, passed to `ACPPController::InitPlayerController` (`CPPController.h:1142-1143`, `CPPController.cpp:2618-2628`); not verified |

---

## 2. Accessors these systems depend on

| Accessor | Implementation (verified) | Used by |
| --- | --- | --- |
| `FRTS_Statics::GetRTSController` | `Cast<ACPPController>(World->GetFirstPlayerController())` (`Utils/RTS_Statics/RTS_Statics.cpp:71-88`) | Info takeover gate and every widget creation; `W_TutorialOvertake`; tour, cinematic, intro sessions; `UMissionBase::OnCinematicTakeOverFromMission` |
| `FRTS_Statics::GetMainGameUI` | `GetRTSController()->GetMainMenuUI()` (`RTS_Statics.cpp:119-130`) | Gate, archive, `W_TutorialOvertake` |
| `FRTS_Statics::GetPlayerCameraController` | `GetRTSController()->GetValidPlayerCameraController()` (`RTS_Statics.cpp:538-553`) | Tour session pose cache/restore |
| `UPlayerStartGameControl` | `FindComponentByClass` on the controller (`InfoTakeoverSubsystem.cpp:381`, `MissionCameraTourSession.cpp:284`); the controller also finds it by class (`CPPController.cpp:2743`) and no `CreateDefaultSubobject` for it exists in C++, so it is added in Blueprint (inferred) | Start-screen guard |
| `UGameplayStatics::SetGamePaused` (engine `Engine/Private/GameplayStatics.cpp:569-574`) | Uses `GameInstance->GetFirstLocalPlayerController()`, not the world's first PC | `ACPPController::PauseGame` |
| `APlayerController::SetPause` (engine `Engine/Private/PlayerController.cpp:1979-1999`) | Does nothing when `NM_Client`; needs an auth game mode | same |
| `AGameModeBase::AllowPausing` (engine `Engine/Private/GameModeBase.cpp:322-325`) | `bPauseable || NM_Standalone`; project value of `bPauseable` not checked | same |
| `CreateWidget` (engine `UMG/Private/UserWidget.cpp:2422-2444`) | Returns null for a non-local PC or a PC without a player | Every widget here |
| `UWorld::GetFirstPlayerController` (engine `Engine/Private/World.cpp:5721-5729`) | First entry of the controller list, local or not | `GetRTSController` |

Lifetimes: `UInfoTakeoverSubsystem` per world; `UCinematicTranscriptSubsystem` per game instance; async nodes
registered with the game instance (`AsyncShowInfoTakeover.h:39-50`); tour session is a tickable object that does
not tick while paused (comment `MissionCameraTourSession.cpp:282-283`; `IsTickableWhenPaused` not overridden,
inferred). Time: info retry and typing on real time; tour on `GetRealTimeSeconds`; overlay on sequence time.
None of these systems call `SetGlobalTimeDilation` (grep).

---

## 3. State saved and restored

| State | Info takeover | Camera tour | Cinematic take-over |
| --- | --- | --- | --- |
| Pause | Forced on, then forced off (`W_TutorialOvertake.cpp:29, 42`). Previous pause **not saved**: a takeover opened over a player pause (possible, the retry ticker runs on real time and the gate does not check `bM_IsGamePaused`) unpauses on close (inferred from code). | Not paused; `PauseGame` refused while active | Same as tour |
| HUD | Hidden, then set visible (hard-coded) | Hidden/shown via `OnCinematicTakeOver` | Same |
| Input mode | UIOnly, then hard-coded GameAndUI (duplicate of `RTSInputModeDefaults`, does not set cursor/click flags) | Unchanged | Skippable: UIOnly, then `ApplyRegularGameInputMode` |
| Camera | `SetIsCameraLocked` on/off | Pose + arm length cached (`MissionCameraTourSession.cpp:540-561`), restored only if the tour held the screen (`:695-698, 723-732`). Movement disabled flag via `OnCinematicTakeOver` | Movement disabled flag |
| Selection | Not touched | Not touched | Not touched |
| Fog | Not touched | Vision bubbles for player 1, live until `RevealSeconds` after the tour (`:462-493`); not removed on skip or cancel (inferred) | Not touched |
| Unit optimisation | Not touched | Off during, on after (`CPPController.cpp:1200-1201`) | Same |
| Audio | Typing sounds faded on close | Cinematic volumes via mission; announcer pause line not played | Same |
| Time dilation | Not touched | Not touched | Not touched |

**Restore skipped.** Paths that strand state (verified in code, effects inferred):
- `UW_TutorialOvertake::OnClickedContinue`, controller lookup fails (`W_TutorialOvertake.cpp:34-41`): nothing is
  undone. Game stays paused and locked, HUD hidden, widget up, input UIOnly. The lock sits on the stored controller,
  so nothing that could find it can release it either. This needs the weak pointer stored at open to go stale and
  `GetRTSController` to return null at close, which is exactly the phase 1 failure mode.
- Same function, HUD lookup fails (`:43-49`): `PauseAndLockGame(false)` at `:42` has already run, so the game is
  unpaused and unlocked, but the HUD stays hidden, the widget stays up and input stays UIOnly.
- In both cases `UW_InfoTakeover::OnClickedContinue` still broadcasts closed (`W_InfoTakeover.cpp:846-847`), so the
  mission continues.
- If the lock stays on, `GetCanStartScreenTakeover` is false forever: later info takeovers retry forever without an
  error, tours give up after 45 s, Esc/pause do nothing (`CPPController.cpp:632`).
- Tour ended because its mission is gone: calls `OnCinematicTakeOver(false)` directly, so the mission's cinematic
  audio volumes and the mission widget manager visibility are **not** restored (`MissionCameraTourSession.cpp:707-714`
  vs `MissionBase.cpp:1141-1155`).

**Restore run twice.** Info takeover close is guarded (`W_InfoTakeover.cpp:838`); tour and cinematic
`CompleteSession` are guarded (`MissionCameraTourSession.cpp:683`, `MissionCinematicTakeOverSession.cpp:240`). A
second `PauseAndLockGame(false)` reports an error and does nothing. `OnCinematicTakeOver(false)` twice is harmless.

**Overlap (existing, inferred).** HUD visibility, `bM_IsCinematicTakeOverActive` and the lock are single bools.
`UMissionCinematicTakeOverSession::StartSession` does not check `GetCanStartScreenTakeover`
(`MissionCinematicTakeOverSession.cpp:20-83`); `UMissionBase` only refuses a second cinematic in the same mission
(`MissionBase.cpp:1174-1178`). A cinematic started during a tour, or a tour and a location intro, could each release
the other's state at its end. Flagged for the mission-side note.

---

## 4. What phase 1 can break

| Risk | Where | Why | How to keep it safe |
| --- | --- | --- | --- |
| `GetRTSController` changed to "player 1's controller", an owner-index lookup, `GetPlayerController(0)` or a per-player state | `RTS_Statics.cpp:71-88`; used at `InfoTakeoverSubsystem.cpp:375, 460...849`, `W_TutorialOvertake.cpp:21, 36`, `MissionBase.cpp:1127` | Every take-over resolves controller, HUD and camera through it | Keep its contract: the local human's `ACPPController`. If a new "local player" helper is added, make `GetRTSController` call it, and keep it returning the same object in single-player |
| Gate returns false forever after a lookup change | `InfoTakeoverSubsystem.cpp:373-388, 1206-1224` | No timeout; every queued takeover waits, waited async nodes never fire, the mission stalls silently. Knock-on: the runway cinematic treats any queued takeover as "screen busy" (`Enemy/AirSortie/EnemyRunwayTakeOffCinematic.cpp:171`) | Phase 1 change review: any null from `GetRTSController`/`GetMainGameUI` is a hard failure; add a timeout/error log (see checklist gap) |
| `UPlayerStartGameControl` moved off the controller | `InfoTakeoverSubsystem.cpp:381-386`, `MissionCameraTourSession.cpp:284-289`, `MissionLocationIntroSession.cpp:132` | `FindComponentByClass` returns null and the guard silently passes; a takeover then opens over the start screen and its close unpauses under it (comment `InfoTakeoverSubsystem.cpp:380`) | Leave the component on `ACPPController`, or add a single accessor and change all three callers together |
| Pause / lock / cinematic flags moved to game state or made host-controlled | `CPPController.cpp:624-747, 8181-8208`; `CPPController.h:161-171, 2484` | One gate (`GetCanStartScreenTakeover`) coordinates info takeovers, tours, intros, escape menu, difficulty picker, mission end, runway cinematic | Do not move pause in phase 1. If moved later, keep `PauseAndLockGame`, `PauseGame`, `GetCanStartScreenTakeover`, `GetIsGameLocked` on the controller as forwarders with identical single-player behaviour |
| Pause routed through the command router | `PauseGame` (listed as a router input in `PlayerIdentity_...md` section 3) | Takeovers call `PauseAndLockGame` synchronously and expect the world paused at once; validators assert `IsGamePaused` right after open (`InfoTakeoverValidateSubsystem.cpp:375-377`) | In single-player the router must execute pause synchronously in the same frame; take-over pause/lock stays a direct call, never a queued command |
| Optimizer rework drops the cinematic override | `CPPController.cpp:1199-1201` | Tours show units outside the player view; with optimisation on they would be frozen or teleported in shot | "List of views" design must keep `SetAllUnitOptimizationEnabled(false)` (or an equal "everything visible" view) during take-overs |
| Camera pawn / camera controller found differently | `RTS_Statics.cpp:538-553`; `PlayerCameraController.cpp:699-732`; `InitPlayerCameraController` has no C++ caller (Blueprint) | Tour pose cache fails: tour waits 45 s then skips (`MissionCameraTourSession.cpp:295-298`) | Keep camera controller as a component of the local controller; keep `GetCameraPawnPose`, `ApplyScriptedCameraPoseWithHeight`, `ApplyScriptedCameraArmLength` signatures |
| HUD ownership moves | `GetMainMenuUI` (`CPPController.h:685`), `InitPlayerController` (BP) | `GetMainGameUI` null: gate closed forever; archive entries lost (`InfoTakeoverSubsystem.cpp:903-906`) | HUD stays owned by the local controller |
| Controller Blueprint replaced or re-parented | `M_HoldToSkipWidgetClass`, `M_CinematicOverlayWidgetClass` (`CPPController.h:1171-1176`) | Defaults live on the BP; lost classes mean skippable cinematics refuse to start (`MissionCinematicTakeOverSession.cpp:50-53`) and overlays fall back to the C++ look | Do not create a new controller class in phase 1; if needed, copy the BP defaults and check them in the checklist |
| "Player 1" literal split into local/human/owner | `MissionCameraTour.cpp:14, 70`; `AGlobalAbilityVisionBubble::StartVision` `== 1` | Tour reveals for owner 1; if the local player is ever not owner 1 the reveal shows nothing | Rule 3 keeps missions on player 1; leave as is in phase 1. List it for phase 3 |
| Direct `GetFirstPlayerController` outside `FRTS_Statics` | `IntroCinematicSubsystem.cpp:250, 270`; `InfoTakeoverValidateSubsystem.cpp:148` | A refactor of `GetRTSController` alone will not reach these | Change both in the same commit, or leave both as they are |
| Input-mode code duplicated | `W_TutorialOvertake.cpp:53-54` vs `RTSInputModeDefaults.cpp:17-26` | If phase 1 changes the regular input mode (e.g. new cursor/click flags for a router), info takeovers restore the old one | Point `W_TutorialOvertake` at `RTSInputModeDefaults` in the same change that edits either |
| Orders during a tour | Full grep of `bM_IsCinematicTakeOverActive` shows no direct gate on the click handlers (section 1.4) | A router that newly gates or newly allows orders changes tour behaviour | Record today's behaviour first (owner play-test); the router must not add or remove take-over gating in phase 1 |
| `SetGamePaused` result ignored | `CPPController.cpp:665-667, 678-680` | Harmless in standalone; becomes a desync once pause can fail | No change in phase 1; noted for phase 2 |

---

## 5. Assumptions that break with more than one controller or on a client (inferred unless cited)

| Situation | What happens |
| --- | --- |
| Second PC in the world (listen host) | `GetFirstPlayerController` is the first registered PC. The host PC is normally created at map load before any client, so it is first; not guaranteed (seamless travel, PIE). If a remote PC comes first, the HUD lookup goes through it; its `M_MainGameUI` is null (the HUD is created on the owning machine), so the gate closes and **every** queued takeover waits forever, nothing is shown or skipped. If the HUD were somehow valid, `CreateWidget` on the remote PC would return null (engine `UserWidget.cpp:2424-2430`) and each takeover would be "Skipped". |
| Local PC not index 0 | Same as above. `SetGamePaused` itself still finds the right PC (`GetFirstLocalPlayerController`), so pause and the lookups can disagree. |
| Code runs on a client | `SetPause` is a no-op (engine `PlayerController.cpp:1982`), but `bM_IsGamePaused` and the lock are set locally (`CPPController.cpp:665, 736`): the client shows a modal, believes it is paused, the world runs. Mission nodes only run on the host, so a client would normally never queue a takeover (inferred). |
| Host pauses | Pausing a listen server pauses the world for everyone (engine game mode pause); a takeover on the host freezes the client's game too, and the client has no UI explaining it. |
| Two local windows in one process (PIE) | The hold-to-skip preprocessor is process-wide: Space in any window fills every visible prompt (`W_HoldToSkip.cpp:58-66, 91-99`). `FTSTicker` is process-wide too but per subsystem instance, so harmless. |
| Fog reveal | Vision bubbles are world actors for owner 1, so with two humans the reveal is a gameplay effect for one side. |

---

## 6. Rules for phase 1 work

1. `FRTS_Statics::GetRTSController(WorldContext)` keeps returning the **local** human's `ACPPController` in every
   single-player game. Same for `GetMainGameUI` and `GetPlayerCameraController`. New "local player" helpers wrap
   these; they do not replace their callers in `GameUI/InfoTakeover`, `GameUI/TutorialOvertakeWidget`,
   `GameUI/CameraTour`, `GameUI/CinematicOverlay`, `GameUI/HoldToConfirm` or `Missions/`.
2. Never switch these systems to `GetPlayerController(0)`, owner index, `IsHumanPlayer`, or the per-player state
   object. Take-overs are about the local screen, not about a player's economy.
3. `ACPPController` keeps, with unchanged signatures and behaviour: `PauseGame`, `PauseAndLockGame`,
   `GetCanStartScreenTakeover`, `GetIsGameLocked`, `GetIsGameOnPause`, `OnCinematicTakeOver`,
   `SetActive/ClearActiveMissionCinematicTakeOverSession`, `GetMainMenuUI`, `GetIsValidHoldToSkipWidgetClass`,
   `M_HoldToSkipWidgetClass`, `M_CinematicOverlayWidgetClass`, the `UPlayerStartGameControl` component.
4. Pause, lock and the cinematic flag stay local, synchronous and owned by the controller in phase 1. They are not
   replicated, not routed through the command router, and not moved to game state or `APlayerState`.
5. Widgets, input mode, HUD visibility, camera pose, skip prompts, subtitles and typing sounds are local only. They
   are never replicated and never decided by the host.
6. The optimizer rework keeps "all units unoptimised while `bM_IsCinematicTakeOverActive`".
7. The command router does not add, remove or reorder any check against `bM_IsCinematicTakeOverActive`,
   `bM_IsGameLocked` or input mode in phase 1.
8. Any edit to `RTSInputModeDefaults` also updates `W_TutorialOvertake::OnClickedContinue` (or makes it call the
   helper).
9. A phase 1 change that touches `RTS_Statics.cpp`, `CPPController.cpp` (pause, cinematic, HUD, camera
   controller, start control) or `PlayerCameraController.*` runs the checklist below before merge.

---

## 7. Regression checklist

Run after each phase 1 step that touches the files in rule 9. Owner rule: batch fixes, one headless run per suite.
- **Per step:** `-InfoTakeoverValidate` (queue, never-show, lock deferral, archive) plus one node-based validator,
  e.g. `-CameraControlsTakeoverValidate` (async node, start-screen wait, multi-page). All field-manual validators go
  through the same gate and `OvertakeUI`, so the full set is only needed for changes inside `GameUI/InfoTakeover`.
- **Recipe:** `Saved/InfoTakeover/Style/validate_all.ps1` (DebugGame editor exe, map
  `/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall`, `-game -unattended -RenderOffscreen -windowed -ResX -ResY
  -<Flag> -abslog=...`; grep the log for `TAKEOVER done|FAIL|failures`). It lives under `Saved/`, so it is not
  durable; copy it under `Source/Tools/` before relying on it.
  `Source/Tools/InfoTakeover/Style/run_page_lamp_check.sh` also exists; not read.
- **Mission chain:** `Source/Tools/MissionChainAudit/run_mission_chain_audit.ps1` (`-RTSMapSmokeTest
  -RTSMissionChainAudit` on Ger_FirstMission, Ger_MarderStugMission, Ger_Trains, RTS_GameStartTutorial,
  UT_EnemyAI). Needs a DebugGame or Development editor build with map tests (`RTS_WITH_MAP_TESTS`).
- A run with no result line is a retry, not a fail (known startup GC crash on headless runs).

| # | Check | Covered by | Gap |
| --- | --- | --- | --- |
| 1 | Takeover opens, pauses, types, closes on UNDERSTOOD, unpauses, On Closed fires once | `-InfoTakeoverValidate`, `-CameraControlsTakeoverValidate`, `-CoverTakeoverValidate`, `-SpacedArmourTakeoverValidate`, `-NomadicConversionTakeoverValidate`, `-BxpPackUpTakeoverValidate`, `-VulturesAtTakeoverValidate`, `-RattleFeedTakeoverValidate`, `-WespeBarrageTakeoverValidate`, `-DigInTakeoverValidate`, `-CapturableBunkersTakeoverValidate`, `-RepairTakeoverValidate`, `-WallBreachTakeoverValidate`, `-AdrenalineShotTakeoverValidate`, `-OreTakeoversValidate` (headers in `GameUI/InfoTakeover/Tests/`) | Validators close by calling `OnClickedContinue` directly (`InfoTakeoverValidateSubsystem.cpp:451-455, 543, 597`), not by input |
| 2 | Takeover waits while locked and opens after unlock | `-InfoTakeoverValidate` deferral phase (`:555-603`) | None |
| 3 | Takeover waits behind the start-game screen | Per-kind validators ("before the start button") | Does not prove the guard still works if the component moves |
| 4 | After close: HUD visible, input mode GameAndUI, camera unlocked, `GetIsGameLocked()==false` | Screenshots of the HUD only (manual look) | **No assertion anywhere** (grep for `GetIsGameLocked`, `IsVisible`, `InputMode`, `GetIsLockedOrDisabled` in the validators: none). Add to `-InfoTakeoverValidate` |
| 5 | Controller/HUD lookup returns the local PC | All validators find the PC with raw `GetFirstPlayerController` (`InfoTakeoverValidateSubsystem.cpp:148`) | They would not notice if `GetRTSController` diverged; add an equality check |
| 6 | Gate stuck closed is reported | Map smoke test reports a pause stuck for 90 s (`Utils/RTSMapTests/MapSmokeTestSubsystem.cpp:653-701`) | Smoke test also auto-presses every overtake and force-unpauses (`:621-651`), so it hides restore bugs; nothing reports an info takeover that never opens |
| 7 | Camera tour: takes screen, HUD hidden, poses applied, pose and zoom restored, HUD back, skip works | None directly. `DirectionFindingClipCapture` holds Space on any skip prompt to get past the arrival tour (`Missions/DirectionFinding/Tests/DirectionFindingClipCapture.cpp:151-170`) | **No tour test.** Needs: pose before == pose after (location, yaw, pitch, arm), `bM_IsCinematicTakeOverActive` false after, unit optimisation back on, HUD visible |
| 8 | Cinematic take-over with skip: UIOnly during, regular input after, overlay removed | `AllGlobalAbilitiesTestRunner` only reads the flags to avoid unpausing (`GlobalAbilitySystem/Tests/AllGlobalAbilities/AllGlobalAbilitiesTestRunner.cpp:112, 845-850`) | **No test** |
| 9 | Cinematic overlay subtitles follow sequence / voice line and close at the end | None | **No test** |
| 10 | Hold to skip: Space fills, release resets, prompt removed | Indirect (#7) | **No test** of release / focus loss |
| 11 | Mission chains still progress through take-overs | `run_mission_chain_audit.ps1` | Smoke test auto-continues overtakes, so a broken close path still passes |
| 12 | Owner play-test | Owner | One mission with a field manual, a camera tour with skip and a skippable cinematic. Candidates from asset-name grep (not a graph read): Intro mission (`Mission_Intro_MoveTo` camera controls, `Mission_Intro_ClearSovietRig` tour), ClearRoadMission1 / MarderStug / Trains (skippable cinematics), Berlin / Oder-Warthe arrival (tours). Watch: HUD back, mouse cursor back, camera free, P pauses, Esc works, orders work after |

Cheapest new coverage, in order: (a) assertions for #4 and #5 in `-InfoTakeoverValidate`; (b) a tour validator
on a unit test map that runs a two-shot tour with skip; (c) an info-takeover gate timeout that logs an error.

---

## 8. For multiplayer later (open questions, not decisions)

1. **Field manuals and unit intel.** Local only on the PC that triggered them? Missions are single-player (rule 3);
   no C++ code reachable from skirmish queues them today (C++ callers are mission classes; the runway cinematic
   only reads the queue). The async nodes are Blueprint-callable, so a skirmish Blueprint could; not checked. Should
   a two-human mode show them at all?
2. **Pause.** Today a takeover pauses the world. With two humans: no pause (modal over a running game), host-only
   pause, or a "both must close" pause? The client cannot pause (engine `SetPause` on `NM_Client`).
3. **Camera tours and cinematics.** Shown to both players at once (host-driven start, each client runs its own
   widget and camera locally), or host only? If both, does skip need both players, either, or only the host?
4. **Fog reveal of a tour.** Reveal for the local viewer only, for the team, or not at all?
5. **Unit optimisation override.** Host-wide while any player watches a cinematic, or per view in the new optimizer?
6. **Hold to skip.** The preprocessor is process-wide; fine for separate PCs, wrong for split-screen / PIE
   multi-window testing. Accept, or scope by user index?
7. **Archive entries.** Per local profile (today), or shared?

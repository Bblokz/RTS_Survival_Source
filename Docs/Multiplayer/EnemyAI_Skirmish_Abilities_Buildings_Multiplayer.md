# AEnemyController, USkirmishMatchSubsystem, global abilities, buildings, training, scale (multiplayer research)

Status: research notes, 2026-12-15. No code changed. Paths relative to `Source/RTS_Survival/`.
Overview: `Architecture_HostVsLockstep_Multiplayer.md`.

## 1. Which game modes are in play
- **Skirmish** has its own path: the lobby fills `FSkirmishMatchSetup` (`Skirmish/SkirmishSetupTypes.h:142-174`);
  `USkirmishMatchSubsystem::ApplySetup` sets teams, moves the human's start and spawns `ASkirmishEnemyController`s
  (`SkirmishMatchSubsystem.cpp:102-316`).
- Skirmish does **not** use wave spawners, placement actors or scripted triggers.
- Skirmish **does** reuse: the full `AEnemyController` component stack (`EnemyController.cpp:108-121`),
  `EnemyPlacement::TryGetGameDifficulty`, and `AMissionManager` for the end screen
  (`SkirmishOutcomeSubsystem.cpp:542`) and to gate unit-ability AI (`EnemyUnitAbilityAIComponent.cpp:154`).
- Mission/campaign only: `Missions/`, `WorldCampaign/`, `ScriptedTriggers/`, survival waves.

So "mission logic need not be deterministic" holds, with one note: the small `AMissionManager` uses inside skirmish
must work on the host (and the end screen on every client).

The existing four-player work is one human plus three AI, not human vs human (FourPlayerRefactorPlan.md:3).

## 2. Enemy AI
- Strategic queries run on the `FGetAsyncTarget` thread and return via `AsyncTask` on a wall-clock-dependent frame.
- `EnemyNavigationAIComponent`'s async is only a deferred game-thread task (`EnemyNavigationAIComponent.cpp:731-779`).
- Randomness: "seeded" streams use `CampaignGenerationSettings.GenerationSeed` (`EnemyController.cpp:1292-1318`),
  which skirmish never sets; ~44 unseeded `FMath` calls in 26 files; one wall-clock seed
  (`StrategicAIHelpers.cpp:701`).
- Strategic AI reads all hostile units regardless of fog (`AsyncUnitDetailedState.h:12-36`); weapon targeting is
  fog-masked.

Under the host model the AI runs on the host only, untouched. Things that break with more than one human:
- AI finds "the player" via the first controller (`EnemyAttackRoute.cpp:212`, `SkirmishPerceptionComponent.cpp:394`):
  on the host that is always the host's player. It needs "all hostile human players".
- Skirmish components already check `HasAuthority()` (8 sites, e.g. `SkirmishEnemyController.cpp:467`): good, they
  will skip on clients.

Under lockstep every AI decision, roll and iteration order must match on all PCs: 245 `TActorIterator` /
`GetAllActorsOfClass` sites (95 in AI, buildings and abilities) and 15 weak-pointer-keyed maps in `Enemy/`.

## 3. Scale numbers
- **No population cap was found** for the player in C++ (it could still live in Blueprint or data tables). AI cap `MaxAliveBuildingTrainedUnits` defaults to 0 = none
  (`EnemyAIBehaviour.h:99`). Survival's alive-load cap is 50-90 by difficulty, tank = 1, soldier = 0.25
  (`SurvivalWaveSettings.cpp:62-68`).
- Squads: 5-6 soldiers (docs); each soldier is an `ACharacter` plus its own AI controller: two actors.
- Small arms: traces drawn by a 1024-entry Niagara pool, no actors (`DeveloperSettings.h:2157`).
- Shells: pooled `AProjectile` actors, 64 growing to 512 (`SmallArmsProjectileManager.cpp:22-24`).
- Expansion slots per building: 1, 6, 6 or 1 depending on type (`CPPGameState.cpp:9967-10435`).
- Rough four-player worst case: ~900 soldiers (1,800 actors) + ~120 vehicles. This assumes ~40 squads and ~30
  vehicles per player; an assumption, not a coded limit or a measurement.

This is the number that decides whether naive replication fits a home upload; see the overview, section 4.

## 4. Buildings, training, research, abilities
| System | Driven by | Note |
| --- | --- | --- |
| Nomadic deploy | Montage end reported by Blueprint (`NomadicVehicle.cpp:798`), then VAT deploy on a 30 Hz component tick (`NomadicDeployAnimationComponent.cpp:14,94,256`) | **Animation gates gameplay.** Host must own completion; clients just play the animation. |
| Expansion construction | 1 s looping timer (`BuildingExpansion.cpp:230-232`), finish via deploy animation (2663, 2741) | Same |
| Training | Queue timer (`TrainerComponent.cpp:1335`), spawns through the player controller's `ARTSAsyncSpawner` (1320) | Spawner must not hang off one player's controller |
| Research | Timer inside a `UUserWidget` (`TechItem.cpp:174`) | Must move into game state |
| Cards | Local save (`FRTS_Profile.cpp:290`) | Sent to the host at match start |
| Barrage | Unseeded impact points, timing, bearing (`GA_Barrage.cpp:132,360,422,441`) | Host rolls; clients get the impacts |
| Aircraft spawn edge | Unseeded (`GlobalAbilitiesManager.cpp:139`) | Host rolls |
| Incendiary / minefield scatter | Constant seeds (`GA_IncendiaryAirStrike.cpp:11`) | Already reproducible |
| Parachute sway, nuke debris | Unseeded | Cosmetic |

Spawning: units, weapons and expansions appear after async asset loads (`RTSAsyncSpawner.cpp:365,776,834,1048`,
`SquadController.cpp:4689`, `SquadUnit.cpp:3929`; 49 files). Fine on the host. On clients, a replicated unit may
arrive before its assets are loaded: clients need preloading or a "not ready yet" visual.

## 5. Match setup: what a lobby must send
Map; per slot occupant, team, start position, AI faction, personality, build focus; `RandomSeed`; AI seed;
difficulty; vehicle balance; per human: faction, commander, unit variants, team colour, card deck (today from the
game instance and local profile, `RTSGameInstance.h:58-145`, `FRTS_Profile.cpp:207-241`).
Today's flow is local `OpenLevel` (`SkirmishLauncher.cpp:66-70`). Procedural map content needs the host's seed.

## 6. Test beds that exist
- `Source/RTS_NetSpike` + `Tools/NetSpike/run_net_spike.ps1`: the only two-process host/client harness (headless,
  loopback, one tank, one move order). Its saved logs are gone; rerun before relying on it.
- Headless single-process suites with PASS/FAIL logs (FourPlayerSkirmish, skirmish AI, shipping runners,
  MissionChainAudit).
- No replay or recording. `FDamageMapTestHooks` per-hit `hits.csv` could serve as a diff source between two runs.

## Three-bucket verdict

| Bucket | Contents |
| --- | --- |
| Must agree (host decides) | Lobby setup and seeds, AI decisions, gameplay rolls, construction/training/research completion, spawns |
| Derived locally | Deploy and construction animations from "started at time T", training UI progress |
| Local / cosmetic | Parachute sway, nuke debris, construction sounds, tracers |

## Open questions
1. Is co-op (humans vs AI) wanted? It is the cheapest first multiplayer mode and the recommended first milestone
   (overview, decision D2): AI already works, allies can share one fog view, no human-vs-human collision question.
2. Should AI players be allowed in human-vs-human matches in the first version?

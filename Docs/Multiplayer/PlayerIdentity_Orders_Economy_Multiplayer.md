# ACPPController, FRTSPlayers, ICommands, UPlayerResourceManager, UPlayerTechManager (multiplayer research)

Status: research notes, 2026-12-15. No code changed. Paths relative to `Source/RTS_Survival/`.
Counts are grep-based and approximate; tests excluded.
Overview: `Architecture_HostVsLockstep_Multiplayer.md`.

This is the largest piece of work and it is the same under lockstep and host-authoritative.

## 1. "Player 1" means three things at once
`Game/Players/RTSPlayers.h:15`: "The one human player; every other player is AI". `IsHumanPlayer` is `== 1` (57).
Player 1 is at once (a) the local viewer, (b) a human, (c) owner index 1. Multiplayer needs these split:

- **Local viewer**: the player this PC shows UI, fog, voice lines and selection for.
- **Human player**: any player driven by a person; has resources, tech, cards, global abilities.
- **Owner index**: 1-4.

Call sites to classify:

| Pattern | Hits |
| --- | --- |
| `IsHumanPlayer(` | ~59 |
| `RTSPlayers::HumanPlayer` | ~67 |
| literal `== 1` / `!= 1` on owner | ~35 |
| `GetFirstPlayerController` | ~29 |
| `FRTS_Statics::GetRTSController` (first controller, `RTS_Statics.cpp:71-81`) | ~84 |
| `GetPlayerResourceManager(` | ~56 |
| `GetPlayerTechManager(` | ~14 |
| Files touched overall | ~175 |

By kind: UI (`W_HealthBar.cpp:259`, `UW_HoveringActor.cpp:125`, `RTSMinimapIconHelpers.cpp:35`), voice lines
(`RTS_VoiceLineHelpers.cpp:227`), fog, selection (`CPPController.cpp:3985-4083`), unit data tables split
player-vs-enemy (`CPPGameState.cpp:197,783`), global abilities (`GlobalAbilitiesManager.cpp:494`), pickups
hardcoded to player 1 (`ResourcePickup.cpp:100`).

Skirmish setup rejects anything without exactly one human on player 1 (`Skirmish/SkirmishSetupTypes.cpp:68-70,132`).
Collision channels are "human side vs AI side" with owner mask bits (FourPlayerRefactorPlan.md section 3); two
humans on opposite sides need that looked at again.

## 2. Economy lives on the one controller
- `UPlayerResourceManager`, `UPlayerTechManager` and the global ability manager are members of `ACPPController`
  (`Player/CPPController.h:2170,2179,2203`).
- `ICommands::GetPlayerTechManagerForOwner` ignores the owner and returns the first controller's manager
  (`Interfaces/Commands.cpp:4280-4289`); ability costs likewise (1508-1517).
- `TrainerComponent` binds to the first controller's resources (`TrainerComponent.cpp:1180`); so does the harvester
  (`Harvester.cpp:401`). Drop-offs credit only a human-owned drop-off (`ResourceDropOff.cpp:62-72,637-643`).
- AI uses a separate economy (`FEnemyResources` / `WaveSupply`, `EnemyController.h:463-474`).
- Unit stat and upgrade tables are split player-vs-enemy, not per player.

**A second human's resources or tech cannot exist today.** Needed: a per-player state object (resources, tech,
abilities, upgrade tables) indexed by owner, found through the owner and not through "the first controller".
In Unreal terms this is what `APlayerState` is for; it also replicates to its owner.

## 3. Orders
`ICommands` (`Interfaces/Commands.h:770-1203`, ~50 virtuals) is a real per-unit choke point, used by player, AI and
the net spike. But the controller decodes clicks locally and fans out per unit
(`CPPController.cpp:4939` `ExecuteCommandsForEachUnitSelected`), and these inputs bypass `ICommands`:

| Input | Where it goes today |
| --- | --- |
| Train / hold / cancel | UI calls `TrainerComponent::AddToQueue` (`TrainingMenuManager.cpp:3351`) |
| Research | The widget `UTechItem` pays and runs its own timer (`TechItem.cpp:147,174,208`) |
| Global abilities | UI to `UGlobalAbility::OnClickedAbilityButton` (`GlobalAbilitiesManager.cpp:410-416`) |
| Expansion placement / cancel, field constructions | `CPPController.h:699-988` |
| Sell | `SellModeComponent.cpp:260` |
| Rally point | `RallyPoint.cpp:143` |
| Direct action buttons, minimap move | `CPPController.h:1808-1876`, 597 |
| Pause | `CPPController.cpp:624-680` |
| Cards / commander picks | Pre-game, from the local profile (`PlayerProfileLoader.cpp:448`) |

Needed: one **player command layer**. Every input becomes a small data struct (command type, issuing player, unit
ids, location or target id, queue flag) that goes to one router. In single-player the router executes at once; in
multiplayer the client sends it to the host, the host checks ownership and executes. Research timers must move out
of the widget into game state.

This also needs **stable ids** for units, buildings and map props that mean the same on every PC (Unreal's
replicated actor references cover spawned and map-placed actors; instanced props need an index).

## 4. Local viewer feeding the simulation
- Optimizer and unseen-unit teleport: see `VehiclePhysics_InfantryMovement_Navigation_Multiplayer.md`.
- `OnUnitDies_GetIsSeen` (`TankMaster.cpp:1763-1770`) gates crew ragdolls and escape by fog and FOV; believed
  cosmetic, **unverified** (crew escape also spawns real squads).

## 5. Pause, speed, saves
- Pause: `SetGamePaused` from the controller, the start gate (`PlayerStartGameControl.cpp:82`), difficulty picker and
  info takeovers. Multiplayer needs a rule (host-only pause, or none).
- No variable game speed. Global time dilation is used by the nuke hit-stop (`RadixiteNuke.cpp:766`) and one mission
  cinematic.
- No mid-match save.

## Three-bucket verdict

| Bucket | Contents |
| --- | --- |
| Must agree | Per-player resources, tech, upgrades, ability cooldowns, training queues, every accepted command, pause state |
| Derived locally | Selection, control groups, command previews, placement ghosts, UI state |
| Local / cosmetic | Camera, voice lines, announcer, cursor, healthbar colours, hotkeys, settings |

## Suggested order (all testable in single-player first)
1. Per-player state object; remove "first controller" lookups for resources and tech.
2. Split local viewer / human / owner index in `FRTSPlayers`.
3. Command layer with a router; move training, research, abilities, sell, rally and expansion placement onto it.
4. Only then networking: the router's "send to host" branch.

## Open questions
1. Are selection and control groups ever read by gameplay code? Believed local only; not verified.
2. Cards and commander picks come from the local save: the host must receive and trust (or validate) them.

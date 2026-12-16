# AFowManager, UFowComp, RTSIsVisibleTarget (multiplayer research)

Status: research notes, 2026-12-15. No code changed. Paths relative to `Source/RTS_Survival/`.
Whether the Niagara emitters are GPU is set in assets, not C++; the C++ is consistent with GPU sim plus readback.
Overview: `Architecture_HostVsLockstep_Multiplayer.md`.

## What it does today
- One `AFowManager`. Each tick it sends active units' XY and vision radius to a Niagara system that draws
  `ActiveRT` / `PassiveRT` (`FOWSystem/FowManager/FowManager.cpp:1003-1028`).
- Visibility returns asynchronously through the Niagara particle-export callback `ReceiveParticleData` (117-128),
  with pending flags (1274-1334).
- The readback calls `UFowComp::OnFowVisibilityUpdated`, which calls `SetActorHiddenInGame` and adds the tag
  `IsHiddenByFog` (`FowComponent/FowComp.cpp:126-152`).
- A second pass, `UpdateEnemyVision` (`FowManager.cpp:1106-1161`), tags player-1 units `IsInEnemyVision`
  (`FowComp.cpp:104-114`). AI weapons use that tag. All AI players share one view and always see each other.
- Behaviour is chosen by `owner == 1` (`SelectablePawnMaster.cpp:286`, `SelectableActorObjectsMaster.cpp:225`,
  `GlobalAbilityVisionBubble.cpp:18`, `FowComp.cpp:200`).
- Minimap icons follow the same callback (`FowComp.cpp:103,125`).

## Fog is not only a picture: it decides who can be shot
`RTSIsVisibleTarget` (`Utils/FunctionLibary.cpp:417-434`) returns `not IsHidden()` for a human viewer.
`RTSGetVisibleToMask` (450-466) feeds the target-search snapshot (`GameUnitManager.cpp:520`,
`GetAsyncTarget.cpp:155,265`). Callers: `HullWeaponComponent.cpp:1079`, `InfantryWeaponMaster.cpp:438`,
`CPPTurretsMaster.cpp:1473`, `StandaloneTurret.cpp:917`, `WeaponTargetingData.cpp:198`,
`AircraftCommandsData.cpp:43`, `EnemyArtilleryBattery.cpp:696`, `RTSTargetAcquisition.cpp:190`,
`GA_SpiesInfiltration.cpp:41`.

So the wish "fog stays local" holds for the picture, not for the query.

## Three-bucket verdict

| Bucket | Contents |
| --- | --- |
| Must agree | "Which players can see unit X" (a per-player visible-to mask), because it gates auto-targeting and some abilities |
| Derived locally | Hiding/showing enemy actors and minimap icons for the local player; explored-area memory |
| Purely cosmetic / local | Fog render targets, post-process, edge softness, update rate of the picture |

## Problems for a second human
1. **One fog, one bit.** A second human would be treated as AI: shared AI view, always visible to other AI.
2. **`bHidden` replicates.** It is a replicated engine property, so the host's fog-hide would be pushed onto every
   client. Hiding must move to a non-replicated, local path (for example visibility on the root component, or the
   existing tag plus local hide).
3. **The host cannot read another player's GPU.** Under the host model the host must itself know what each human sees.

## Options for the gameplay visibility query (host model)
A. **CPU grid per player on the host** (recommended): a coarse grid (for example 128 x 128 or 256 x 256) stamped from
   each player's units every 0.2-0.5 s. Cheap, renderer-free, works headless, and gives the "send only what this
   player sees" filter that the bandwidth plan needs. The local GPU fog picture stays as it is.
B. Extra GPU passes on the host, one per player, generalising the existing `UpdateEnemyVision` second pass. Least new
   code, but keeps the async readback and needs a renderer on the host (it has one).
C. Distance checks per target against the viewer's units, no grid. Simple, cost grows with unit count squared.

Under lockstep only A is possible, and it must be fixed-point and tick-synchronous.

## What stays exactly as it is
The Niagara render targets, the fog post-process and the minimap on each PC, fed by that PC's own units. Two PCs
never need to agree on those pixels.

## Open questions
1. Does line of sight (walls, buildings) block vision today, or is it radius only? Decides grid stamping cost.
   Not checked.
2. Shared vision between allies in team games: the mask design supports it; UI rules are a design call.
3. Small mismatch between the local picture and the host grid (a unit visible in fog art but not targetable for a
   moment) is expected; acceptable if the grid is not too coarse.

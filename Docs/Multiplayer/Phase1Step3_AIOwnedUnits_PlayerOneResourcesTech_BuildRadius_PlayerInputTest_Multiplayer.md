# Phase 1 step 3: AI-owned units no longer use player 1's resources, technologies or build zone; simulated-player input test

Date: 2026-12-16. Owner decision: these were single-player bugs and are fixed, not preserved.

## Rule at every fixed site
- Owner with player state: same code as before, with that owner's manager.
- Owner without player state (AI 2-4, neutral 0, unset 222): costs are free and the action goes ahead, gains go to nobody,
  technology requirements do not limit it, no UI feedback, no error report.
- Actor with no RTS component: still counts as player 1.

## Cases that reached player 1
| Case | Code | Reachable by AI today | Was | Now |
| --- | --- | --- | --- | --- |
| Unit ability costs | `UCommandData::EnsureIsValidPlayerResourceManager`, `PayForAbilityCosts`, `RefundCommand` (Commands.cpp) | Yes: enemy field constructions (`EnemyFieldConstructionComponent`, `StochasticDecisionTree`) | Player 1 paid, AI order refused when player 1 was short (with player 1's message), refunds to player 1 | Owner pays; AI free and silent. Paying player kept in `M_PayingPlayer` |
| Squad reinforcement | `SquadReinforcementComponent.cpp` | Only by mission order at an AI-owned point | Player 1 paid / got the error / heard the announcer | AI free and silent |
| Scavenge reward | `ScavengableObject.cpp` (`M_ScavengingPlayer`) | Only by map or mission data | Player 1 got reward, sound, widget | Nothing for AI |
| Dropship cargo | `VTOLDropshipAircraft.cpp` (`M_ReceivingPlayer`) | Only if an AI owns a Communications Center truck | Player 1 got the cargo and popups | Nothing for AI; payload actors still spawn |
| Research ability component | `ResearchTechnologyAbilityComp.cpp` | If an AI unit carries it | Registered with player 1's tech manager | AI units do not register; re-registers on owner change |
| Build radius | `NomadicVehicle.cpp` (`M_BuildRadiusManagerRegisteredWith`) | Yes if the AI truck Blueprint has a `UBuildRadiusComp` | Enemy radius enabled player 1's placement and was drawn in the zone | Truck registers only with its owner's manager; follows owner changes |

## Hardened, not reachable by AI today
Research orders and `GetAreTechnologyRequirementsMet` (Commands.cpp), `TechRequirement.cpp`, trainer resource manager
cache (`TrainerComponent.cpp`), wire and trench piece payment, and `FMoveUnitsFromConstruction` (now
`MoveOverlappingUnitsOfPlayerAway...` with the construction's owner; the `ForPlayer1` functions forward to it).

## Known leftovers
- A unit changing from AI to player 1 with unpaid queued orders gets a refund if they are cancelled.
- A unit changing from player 1 to AI stays in player 1's research component list (no unregister exists).
- An AI trainer queue filled through `UTrainerComponent` would stall with an error (nothing does that today).
- `OwningPlayer` written directly from Blueprint bypasses the owner-change hook.
- Per-faction lookups (`BeginPlay_SetActiveTechAbilityForFaction`, `FRTS_FactionFlags`) still read the machine's faction.

## Simulated-player input test
`Player/Tests/PlayerInput/` , switch `-PlayerInputValidate`, map RTS_ToCopySmall, needs `-RenderOffscreen` (check name
`player_input` in `run_sp_mission_checks.ps1`). Drives the controller's click UFUNCTIONs with the cursor placed through
the scene viewport, the hotkey functions, and the UI widgets' click handlers. 12 cases, 40 checks: click select, move,
attack, shift queue, stop, arm/cancel ability, control group, multi-unit move, train + hold + cancel, rally point,
research from the tech tree, sell. Asserts only on unit, trainer, technology, resource and selection state, so it must
pass unchanged after the command router. Not simulated: real-mouse drag select, cursor placement of buildings, hover.

## Tests (build 2026-12-16 with all fixes)
All ten mission checks pass (player_input 40/0, player_states 57/0, tech_research 28/0, trains_air 38/0, forge PASS,
takeover 10/0, camera and debrief checks 0 failures). Pinned Berlin: smoke PASS, audit PASS, 17 missions seen, player 1
reinforcements 23, 5, 4, 1, 5; game thread median 12.86 and 12.99 ms against 12.59 for the one pinned reference run.
Pinned Marder (new empty spot, first reference): 9.91 and 9.97 ms.

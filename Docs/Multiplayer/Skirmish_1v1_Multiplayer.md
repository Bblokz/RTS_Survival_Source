# 1v1 over LAN: what has to change

Study of 2026-12-30 by two Astra agents (network side and gameplay side) that read the code and then reviewed each other.
Paths are below `Source/RTS_Survival`.

**Tested the same day:** two games on one PC played a 1v1 on Domruine by script, without drawing. Both bases stood at their own
start, the players were hostile, and the end gave VICTORY on one side and DEFEAT on the other. Shooting at each other and
playing by hand, on two PCs, are still untested.

## Answer

A duel starts and ends on a map with two starts, without AI players. No weapon was found that only works one
way. What is missing are rules for the end of a match, rewards for some kills, and secrecy of what happens in the fog.

Works in the code: hostile teams, separate starts, wallets, research, variants and commanders, the same faction on both
sides, supply points that the rival can contest, and a result per player.

## To change

| # | Problem | What the player sees | Where | Size |
|---|---|---|---|---|
| 1 | Both lose their last production in the same check | Both read DEFEAT | `Skirmish/SkirmishOutcomeSubsystem.cpp` (290-307), `WorldBuilder/Coop/WorldBuilderNetSkirmish.cpp` (120-142) | S |
| 2 | No surrender; when the host leaves, nobody wins | The guest reads "host left" | `WorldBuilder/Coop/WorldBuilderCoopDirector.cpp` (`LeaveMatch`, `CheckGuestLeft`) | M |
| 3 | Fights in the fog are heard and seen: shots, launches, impacts, deaths | The rival gives away its place | `Game/Net/Events/RTSNetHostEvents.cpp` (181-195), `RTSNetWeaponPlayers.cpp` (29-46) | M |
| 4 | Trenches of the rival show without being seen | The same | `Game/Net/State/RTSNetRuntimeActorKinds.cpp` (751-755) | S |
| 5 | Promotion sound and effect play for both people | The rival's promotions are announced | `ExperienceComponent.cpp` (279-318) | S |
| 6 | No experience for kills by splash, mines, bombs, crushing and crewed guns; flame counts only its last victim | Veterans come unevenly | `Utils/AOE/FRTS_AOE.cpp` (44-64), `BombComponent.cpp` (237-239), `TeamWeaponController.cpp` (3289-3307) | M |
| 7 | Both arrive with the Berlin opening and 600/200/100 | The opening is made for co-op | `Game/Coop/Players/Arrival/CoopArrivalDirector.cpp` (90-133) | M |
| 8 | A start without crystals in reach is allowed | Its harvesters wait | `WorldBuilder/Coop/WorldBuilderCoopArrival.cpp` (`FillResources`) | M |
| 9 | The end plays no voice or music | A silent end screen | `WorldBuilder/UI/W_WorldBuilderCoopHud.cpp` (234-243) | S |
| 10 | Either player can pause, and also end the pause of the other | Annoying against a rival | `Game/Net/Start/RTSPlayerPause.cpp` (189-196) | S |

A guest who loses the connection can come back within 180 seconds; the match stands still meanwhile, and after that the
guest has lost.

**Accepted for LAN:** a changed game on the guest's PC can read hidden units, and the host PC knows everything.

## Order

1. Play one duel on a small map with two starts, no AI, both the same faction. Then swap the seats.
2. Fix 1, 3, 4 and 5: they decide whether a duel is fair at all.
3. Surrender and what counts when somebody leaves (2, 10).
4. Kill rewards (6), then openings and crystal checks (7, 8).
5. End sound (9).

Tests to add: both eliminated together, rival trenches and shots in the fog, a kill by each weapon family on both sides,
the guest leaving and the host leaving.

## Decisions for the owner

1. Who is out: whoever has no production left (now), or whoever loses the headquarters?
2. Both out at once: draw, or a tie-break?
3. How long may a guest take to come back, and does the guest win when the host leaves?
4. Keep the Berlin opening, or a smaller one for duels?
5. Every custom map, or only maps marked as fair?

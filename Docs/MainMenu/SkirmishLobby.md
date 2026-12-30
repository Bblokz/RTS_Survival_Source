# Skirmish lobby

The **SKIRMISH** button of the start menu opens a lobby on the same steel screen as the co-op lobby. Map, difficulty and
vehicle balance are on the left, one card per player on the right. The own card holds the army: faction, commander, team
colour and unit variants, all from the [player profile](PlayerProfile.md). **START** goes straight to the skirmish map.
There, `USkirmishMatchSubsystem` puts every player on its start position before any actor begins play.

**OPEN TO LAN** turns the lobby into one that another player on the network can join; see below.

Code: `Source/RTS_Survival/Skirmish/`.

| File | What it does |
| --- | --- |
| `SkirmishSetupTypes.h` | Lobby rows (`FSkirmishSlotSetup`), the whole setup (`FSkirmishMatchSetup`), `Resolve` (rows to game players), match label ("1v1", "2v2") and display names |
| `SkirmishMapDefinition.h` | `USkirmishMapDefinition`: one map (level, name, description, preview picture, start positions). `USkirmishMapCatalog`: the list the lobby shows |
| `SkirmishLauncher.h` | `USkirmishLauncher::OpenSkirmishSetup` (Blueprint: the button) and `LaunchSkirmish` (stores the setup, army, difficulty and balance and opens the map) |
| `SkirmishMatchSubsystem.h` | World subsystem that applies the setup on the map |
| `UI/W_SkirmishLobby.h` | The lobby screen, built in code on `UW_ArmyScreen` like the co-op lobby |
| `SkirmishLobbyRules.h` | What a choice changes in the rows: starts swap, a map change keeps the players that fit |
| `SkirmishLanSetup.h` | Turns the rows into the setup of the lobby for two |

## Add a map

1. Build the map like `SK_Domruine`: a player start and, for playing without the lobby, one placed
   `ASkirmishEnemyController` (or a Blueprint child) per AI.
2. In the map's data folder (the folder named like the map), create a **Skirmish Map Definition** data asset:
   - **Map**: the level.
   - **Display Name** and **Description**: shown in the lobby.
   - **Preview Image**: a top-down picture, north up. Render it with
     `Source/Tools/SkirmishMaps/skirmish_preview_capture.py` (see the file header).
   - **Preview World Min / Max**: the world X/Y the picture covers. Min is the south-west corner, max the north-east
     corner. The capture script covers plus and minus `SKIRMISH_PREVIEW_HALF` around the world origin.
   - **Start Positions**: one per player the map takes, with a name, the HQ location (Z is traced to the ground) and
     the yaw of the AI base. **Mini Map Direction** turns the minimap for a human who starts there; None keeps the
     map's setting.
   - **AI Controller Class**: optional. When it is empty, the AI uses the class of a controller placed on the map,
     or `ASkirmishEnemyController` when the map has none. A placed controller of the chosen class is the spawn
     template: what is set on it in the level (decision tree, training, mission settings) carries over to every AI.
3. Add the definition to `Maps` in `/Game/RTS_Survival/Skirmish/DA_SkirmishMaps`.
4. For LAN, add the level at the **end** of `Levels` in `Game/Net/Lobby/RTSCoopCustomMap.cpp`. The test
   `RTS.Skirmish.Lan.ShippedMaps` fails until that is done.

The number of start positions sets how many players the map takes, capped at `RTSPlayers::MaxPlayers` (4). The lobby
shows one card per start position. A map with two positions is a duel and shows no teams. From three
positions on, players pick teams A to D. A map with three positions gives 1v1v1 or 1v2. A map with four gives
1v1v1v1, 2v2, 1v3 and so on. Nothing else needs to change for more players.

## What the lobby sets

| Setting | Values | Notes |
| --- | --- | --- |
| Map | the catalogue, then the player's own maps | |
| Difficulty, vehicles | as in the campaign | Start with what was chosen last. |
| Own army | faction, commander, colour, variants | Saved to the player profile. A Shield rail base is one of the factions; it has no commander or variants. |
| AI player | Closed, an army, Random | Random is rolled when the match starts, from the setup's seed. |
| Personality, build focus (AI) | `ESkirmishPersonality`, `ESkirmishBuildFocus` | See `Docs/EnemyAI/SkirmishAI.md`. |
| Team | -, A to D | "-" fights everyone. Players on one team are allies (`FRTSPlayers::SetPlayerTeam`). |
| Start | Random, or a position | A marker on the picture moves the player there; whoever had it takes the old place. The own marker again sets Random. |

START stays disabled with a reason in the footer when the setup cannot start: no AI player, or everybody on one team. The
lobby opens again with the last choices.

## Open to LAN

`URTSLobbyService::HostSkirmish` opens the lobby for two (`UW_CoopLobby`) with the choices made so far
(`SkirmishLanSetup::TryMake`). Others find it in the LAN game list of the CO-OP button. Leaving it, or ending the match, leads
back to the skirmish lobby.

- The guest gets a free start on the host's team. On a full map it takes the place of the last AI player, so a map with two
  starts becomes a 1v1. The host can change teams, starts and AI players afterwards.
- **Not over LAN yet:** a Shield rail base for a person, the build focus of an AI player (it plays Normal), and missions made
  in the world builder. The button is then disabled and its tooltip says why, except for the build focus.
- The three maps of the game are known to the lobby by their level and a digest of their start positions
  (`WorldBuilder/Coop/WorldBuilderShippedMaps.h`). Both PCs need the same version of the game.
- The match runs like one on a custom map (`UWorldBuilderCoopDirector`), but the level stays as it is: only the AI controller
  that is placed in it is removed (`UWorldBuilderPlaySubsystem::JoinShippedLevel`). AI players then use
  `ASkirmishEnemyController` with its defaults, not the settings of the placed controller.
- Both people arrive with the convoy of the co-op missions, not with the start of a solo skirmish.

What a match between two people still lacks is in [1v1 over LAN](../Multiplayer/Skirmish_1v1_Multiplayer.md).

## On the map

`URTSGameInstance` keeps the setup while the map loads. The setup also stays active when the player restarts the same map. It is dropped when any other level loads, such as the main menu.

When the world begins play, `USkirmishMatchSubsystem` runs `Resolve` again with the stored seed, so a restart gives
the same layout. Then it:

1. Sets the teams. The human is always player 1, and the AI players are 2, 3 and 4 in row order. A row without a
   team gets a team of its own (100 + player).
2. Moves every `APlayerStart` to the human's start position. `ACPPController::InitPlayerController` replaces the
   spawn center and the minimap direction that the Blueprint passes with the human's start position
   (`USkirmishMatchSubsystem::TryGetHumanStart`), so the HQ and the camera start there.
3. Removes the AI controllers placed on the map, before they register, and spawns one controller per AI player at
   its position with `ConfigureSkirmishPlayer`.
4. Starts `USkirmishOutcomeSubsystem`, which decides who wins (see below).

Without an active setup for the loaded level (PIE, tests, a map opened directly) the subsystem does nothing, and the
placed controllers play as authored.

Log lines: `RTS_SKIRMISH_MENU` (launcher) and `RTS_SKIRMISH_MATCH` (subsystem: teams, human start, each AI with
start, team, faction, personality, focus, class).

## Win and loss

`USkirmishOutcomeSubsystem` checks every player of the match once per game second (owner picks, 2026-12-10).
[Outcome subsystem](../../RTS_Survival/Skirmish/SkirmishOutcomeSubsystem.h)

- **Knocked out:** a player is out once it has owned no production for 3 seconds. Production means any nomadic
  vehicle (German HQ, factories and the other base buildings, packed or deployed), a Soviet production building (assembly
  yard, barracks, factory, platform factory, refinery, research center, construction crane, air control tower, air
  drop field, an outpost) or a Soviet ZIL expansion truck. Pits, bunkers, walls and units do not keep a player in.
  Expansion slots that are not placed yet do not count.
- **Start of the match:** a player is only judged once it has owned production. The Soviet AI starts with nothing
  built and the human HQ spawns after the profile loads. A player that never owns production is judged after 240 seconds.
- **A knocked-out AI:** its controller is destroyed at once, because the Soviet planner builds from points without
  needing a building. After 10 seconds everything the player still owns is destroyed by kill damage, two pieces every
  quarter second, nearest to its last production first. The normal deaths play (explosions, wrecks, crew). The chain
  rescans every 2 seconds, so units that arrive late (trainer spawns, air drops) go too.
- **The end:** when the human is knocked out, the match is a defeat, even while an AI ally still stands. When only the
  human's team is left, it is a victory. On the final enemy knockout its leftovers go at once, with no 10 second warning.
  The camera pans to the last production that fell, and the dying building's own loss line plays. On defeat, the
  announcer also plays `DefeatLostHQ` when the human's last production was its HQ, but only once that line has a
  recording in `RTS_BP_PlayerController`'s announcer data. It has none yet (2026-12-10), and the campaign's
  `UDontLoseHQMission` asks for it too. There is no victory announcer line; the victory music plays with the end screen. The
  mission manager's end screen follows 6 seconds after a victory (*All enemies defeated*,
  `AMissionManager::TriggerVictoryWithReason`) or 5 seconds after a defeat (*All production lost*,
  `ERTSDefeatType::SkirmishEliminated`). During a skirmish the end screen (`UW_MissionEnd`) reads VICTORY or DEFEAT
  and offers RESTART (the map again, same setup) and MAIN MENU for both outcomes, instead of CONTINUE or QUIT.
- **Several at once:** every player knocked out in the same check gets its own chain; on a victory the camera goes to a
  fallen enemy.

The outcome subsystem only runs once the match subsystem starts it, or a test calls `StartWatching`. PIE, a map opened
directly and the other skirmish test suites are never ended by it. Log lines are `RTS_SKIRMISH_OUTCOME`: watch, armed,
knockout, removed controller, self_destruct, self_destruct_done, end, end_screen.

## Tools

All in `Source/Tools/`; each file header has the command line.

| Script | What it does |
| --- | --- |
| `SkirmishMaps/skirmish_preview_capture.py` | Renders a map's top-down preview picture in a throwaway GPU editor |
| `SkirmishMaps/skirmish_lobby_assets.py` | Imports the Domruine preview, creates `DA_SK_Domruine_Skirmish` and the catalog (`SKIRMISH_LOBBY_DRY=1`: report only) |
| `SkirmishLobby/add_skirmish_button.py` | Adds the SKIRMISH button under SURVIVAL in `StartGameUI` and wires On Clicked to `OpenSkirmishSetup` (`SKIRMISH_BUTTON_SAVE=1` to save) |
| `SkirmishLobby/run_lobby_test.sh` | Plays `skirmish_lobby_game_test.py` in a game of its own: open to LAN and back, four players with teams, the 1v1 on Domruine (`SKLOBBY PASS/FAIL` lines, screenshots) |
| `WorldBuilder/wb_coop_test.sh` | Two games on this PC play a whole LAN match; `WB_MAP=Domruine` plays a map of the game |
| `SkirmishLobby/skirmish_glass_assets.py` | No longer used by the lobby. Builds the earlier holo-glass look in `/Game/RTS_Survival/Skirmish/UI`: `M_UISkinSliceGlass` (the Frontstahl slice shader with a glass plate), the `MI_SkGlass_*` copies of the Frontstahl slices, `M_UI_HoloMap` and `M_UI_HoloPing`. Idempotent; run with `-run=pythonscript` |

`add_skirmish_button.py` needs an editor built with the skirmish classes, and the file must not be open in another
editor (the save fails). It compiles with the engine's compile, not UECP's `compile_blueprint`: that one
"auto-merges" nodes it thinks are duplicates, and merged the menu's two separate `SetPreGameLaunchRequest` calls
(double exec links, compile errors). A Development editor started before the skirmish code was built does not know
`OpenSkirmishSetup`: saving `StartGameUI` from such an editor would break the new node.

## Tests

Unit tests: `RTS.Skirmish.Lobby` (rules of the rows) and `RTS.Skirmish.Lan` (the setup for two, the maps of the game).

`run_lobby_test.sh` presses the lobby's own buttons. It broadcasts the presses, so it proves the wiring, not what the mouse can
reach. The header of the Python file lists the widget names.

`run_skirmish_ai.ps1 -Suite Outcome` runs the win/loss scenario (`-SkirmishOutcome`, `USkirmishOutcomeTestSubsystem`) on
RTS_ToCopySmall. It spawns a deployed human HQ, a Soviet AI and a Strike Division AI, and checks the following: nobody is knocked out
while they build up; killing the Soviet production knocks it out, removes its controller, self-destructs its leftovers
and nothing is rebuilt; killing the Strike Division production gives exactly one victory, with the end screen on
screen. `-Suite OutcomeDefeat` makes
the Soviet AI the human's ally and kills the human HQ: exactly one defeat while the ally stands. Lines are
`RTS_SKIRMISH_OUTCOME_TEST` with a RESULT PASS/FAIL line.

## Look

The lobby is a `UW_CoopScreen`, so panels, dropdowns, cards and buttons are those of the co-op lobby. The parts are in
`GameUI/SteelSkin/RTSSteelSkin.h`; the art and its importer are in `UISkins/13_Frontstahl_Gunmetal/CoopLobby`. Panel sizes come
from `RTSSteel::PanelSize` (whole rivet gaps and rope turns), or the rails show a seam.

# Skirmish lobby

The **SKIRMISH** button of the start menu opens a lobby. In it the player picks a map, the start positions, the
opponents and how each opponent plays, and teams. **CONTINUE** goes through the normal faction, unit variant and
difficulty screens, then loads the skirmish map. There, `USkirmishMatchSubsystem` puts every player on its start
position before any actor begins play.

**EDIT PROFILE** opens the [player profile](PlayerProfile.md). The faction, unit variant and commander screens after
this lobby start from it and save to it.

Code: `Source/RTS_Survival/Skirmish/`.

| File | What it does |
| --- | --- |
| `SkirmishSetupTypes.h` | Lobby rows (`FSkirmishSlotSetup`), the whole setup (`FSkirmishMatchSetup`), `Resolve` (rows to game players), match label ("1v1", "2v2") and display names |
| `SkirmishMapDefinition.h` | `USkirmishMapDefinition`: one map (level, name, description, preview picture, start positions). `USkirmishMapCatalog`: the list the lobby shows |
| `SkirmishLauncher.h` | `USkirmishLauncher::OpenSkirmishSetup` (Blueprint: the button) and `LaunchSkirmish` (stores the setup and opens faction selection) |
| `SkirmishMatchSubsystem.h` | World subsystem that applies the setup on the map |
| `UI/W_SkirmishSetupMenu.h` | The lobby widget, built in code, styled by `DA_SurvivalUiStyle` |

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

The number of start positions sets how many players the map takes, capped at `RTSPlayers::MaxPlayers` (4). The lobby
shows one table line per start position. A map with two positions is a duel: its team cell is fixed to "-". From three
positions on, players pick teams A to D. A map with three positions gives 1v1v1 or 1v2. A map with four gives
1v1v1v1, 2v2, 1v3 and so on. Nothing else needs to change for more players.

## What the lobby sets

The player table has one line per start position, with column captions on top (PLAYER, SIDE, PERSONALITY, BUILD
FOCUS, TEAM, START) and a Frontstahl dropdown per setting (the escape menu's settings combo slices). Settings that
cannot change show "-" or "You". The SIDE, PERSONALITY and BUILD FOCUS dropdowns have a description box beside the
list, which follows the hovered option; the table itself shows no descriptions. A click outside an open dropdown, or
Escape, closes it without changing anything. Clicking a line elsewhere than on a field selects that player for the
map markers.

| Setting | Values | Notes |
| --- | --- | --- |
| Player | You, AI, Closed | Exactly one row is you. Closed leaves the position empty. |
| Team | -, A to D | "-" fights everyone. Players on one team are allies (`FRTSPlayers::SetPlayerTeam`). |
| Start | Random, or a position | Clicking a marker on the preview puts the selected row there. A row that held that position takes the old position of the selected row. Clicking the row's own marker sets it back to Random. |
| Side (AI) | Soviets, Strike Division, Random | Random is rolled when the match starts, from the setup's seed. |
| Personality (AI) | Balanced, Aggressive, Defensive, Steamroller | `ESkirmishPersonality`; see `Docs/EnemyAI/SkirmishAI.md` |
| Build focus (AI) | Normal, Infantry & cars, Tank lover, Heavy tanks, Turtle | `ESkirmishBuildFocus` |

CONTINUE stays disabled with a reason in the footer when the setup cannot start. This happens when there is no AI,
when everyone is on one team, or when two rows picked the same position. The lobby opens again with the last setup
it launched.

## On the map

`URTSGameInstance` keeps the setup while the game travels through faction selection. The setup also stays active
when the player restarts the same map. It is dropped when any other level loads, such as the main menu.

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
| `SkirmishLobby/skirmish_lobby_game_test.py` | `-game` test at 1280x720: opens the lobby, opens the personality dropdown (checks the description box on hover), picks Aggressive, closes a side dropdown by clicking outside it, moves the human with a start marker, CONTINUE, then logs where both bases start on Domruine (`SKLOBBY` lines with PASS/FAIL, `shot showui` screenshots) |
| `SkirmishLobby/skirmish_lobby_four_test.py` | The same with an in-memory four-player definition: team dropdowns, Strike Division, an open build focus dropdown at the right edge, 2v2 (`SKFOUR` lines) |
| `SkirmishLobby/skirmish_glass_assets.py` | No longer used by the lobby. Builds the earlier holo-glass look in `/Game/RTS_Survival/Skirmish/UI`: `M_UISkinSliceGlass` (the Frontstahl slice shader with a glass plate), the `MI_SkGlass_*` copies of the Frontstahl slices, `M_UI_HoloMap` and `M_UI_HoloPing`. Idempotent; run with `-run=pythonscript` |

`add_skirmish_button.py` needs an editor built with the skirmish classes, and the file must not be open in another
editor (the save fails). It compiles with the engine's compile, not UECP's `compile_blueprint`: that one
"auto-merges" nodes it thinks are duplicates, and merged the menu's two separate `SetPreGameLaunchRequest` calls
(double exec links, compile errors). A Development editor started before the skirmish code was built does not know
`OpenSkirmishSetup`: saving `StartGameUI` from such an editor would break the new node.

## Tests

There is no command-line switch for the skirmish flow. The two `-game` drivers above press the lobby's own buttons:
`skirmish_lobby_game_test.py` (the 1v1 on Domruine, human moved north) and `skirmish_lobby_four_test.py` (an
in-memory four-start definition: teams, CONTINUE disabled with everyone on one team, Strike Division, 2v2 launch).
Dropdown widgets are named for the drivers: fields `SkDd_<Kind>_S<slot>_N`, options `SkOpt_<Kind>_S<slot>_N`, rows
`SkRow_S<slot>_N`, the click catcher `SkDdCatcher_N` (the newest N is on screen). The drivers broadcast clicks and
hovers, so they prove the wiring, not real mouse hit-testing. Both open the map straight from faction selection: the faction screens' buttons cannot be reached from Python, and
that part is the pre-game flow Survival also uses.

`run_skirmish_ai.ps1 -Suite Outcome` runs the win/loss scenario (`-SkirmishOutcome`, `USkirmishOutcomeTestSubsystem`) on
RTS_ToCopySmall. It spawns a deployed human HQ, a Soviet AI and a Strike Division AI, and checks the following: nobody is knocked out
while they build up; killing the Soviet production knocks it out, removes its controller, self-destructs its leftovers
and nothing is rebuilt; killing the Strike Division production gives exactly one victory, with the end screen on
screen. `-Suite OutcomeDefeat` makes
the Soviet AI the human's ally and kills the human HQ: exactly one defeat while the ally stands. Lines are
`RTS_SKIRMISH_OUTCOME_TEST` with a RESULT PASS/FAIL line.

## Look (riveted steel, 2026-12-20)

The lobby wears the same steel as the co-op screens: title plate, three riveted panels with caption bands, the screwed
map frame, steel dropdowns and keys, amber accents. Each player row carries the player's colour as an enamel stripe
under glass, in the colour of the player's map marker; a closed slot leaves the stripe bare steel. The selected map and
the selected player have the amber rim. The map is a plain picture.

- The parts are in `GameUI/SteelSkin/RTSSteelSkin.h` (`FRTSSteelSkin` loads the materials, `FRTSSteelParts` builds the
  widgets), shared with `Game/Net/Lobby/UI/W_CoopScreen`. The art and its importer are in
  `UISkins/13_Frontstahl_Gunmetal/CoopLobby`.
- Panel sizes come from `RTSSteel::PanelSize` (whole rivet gaps and rope turns), or the rails show a seam. The map frame
  and the title plate are fixed pictures.
- The three panels fill 1848 of the 1920 units, so a wider table column has to take its room from another column.
- Missing skin assets fall back to plain rounded boxes.
- The earlier holo-glass look (`MI_SkGlass_*`, `M_UISkinSliceGlass`, `M_UI_HoloMap`, `M_UI_HoloPing`, made by
  `skirmish_glass_assets.py`) is no longer used by any code.


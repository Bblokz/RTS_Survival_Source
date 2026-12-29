# Coop_Paris: how the match works in code

Design: `Docs/Campaign/ParisCoopMission.md`. This page says where things are and which rules the code relies on.

## Why Paris does not use Berlin's context

`FCoopMatchContext` carries Berlin's story: its journal, its enemy policy, its bindings and its map definition. Paris has none
of these. It runs on `FRTSCustomCoopMatch`, the light co-op match that the maps of the world builder use. So Berlin's code is
unchanged, and a fault in Paris cannot reach it. Paris reuses Berlin's parts that stand alone: the arrival
(`FCoopArrivalDirector`), the film clock and presenter, the cue catalogue and the stage class.

## Who does what (`Game/Coop/Paris`)

| Part | Job |
|---|---|
| `Match/CoopParisDirector` | World subsystem on both PCs. Sleeps unless the lobby chose Paris. Owns everything below |
| `Match/CoopParisHost` | Host only: looks at the world, asks the rules, carries out the orders |
| `Rules/CoopParisRules` | The design as plain code without a world: hold, nests, stages, end. Change a rule here and in its tests |
| `Match/CoopParisStatus` | The replicated actor. A snapshot (`FCoopParisSnapshot`), the running film, the last spoken lines, and the growth bytes |
| `Match/CoopParisMap` | Reads the tagged actors of the map |
| `Growth/CoopParisGrowthLink` | Brings the Purple Death to the guest: live rows, and a full state for a guest who joins or missed something |
| `Enemy/` | The Soviet player: garrisons, capture groups, counterattacks, the retreat |
| `Gifts/`, `Metro/`, `Films/`, `Hud/`, `Speech/` | What their names say |
| `Stages/CoopParisMissionManager` | Flat `Missions[]` with one Blueprint per stage; texts and Blueprint events only |
| `Data/CoopParisData` | Every number, per difficulty level, in `DA_CoopParis` |

The guest decides nothing. It draws the snapshot, so a guest who comes back needs no special case except the growth state.

## Map tags

The match reads actors by tag; heights are taken from the ground below them. A missing tag stops the match with a message on
both screens. Only the metro and the bridges are optional.

| Tag | Meaning |
|---|---|
| `Coop.Start.1`, `Coop.Start.2` | Headquarters of host and guest; the yaw is the way their columns drive |
| `Coop.Paris.SovietHQ`, `Coop.Paris.Retreat` | Soviet base, and where the Soviets leave the map |
| `Coop.Paris.Crown.Tower` / `.Arc` / `.Invalides` | The crown itself: a `BP_CoopParis_Crown` (`ASupplyPoint`) |
| `Coop.Paris.Nest.<crown>` | Catacomb entrance |
| `Coop.Paris.Artery.<crown>` | Where the artery can be shot |
| `Coop.Paris.ArteryPoint.<crown>.1`, `.2`, ... | Points between nest and heart, counted from the nest |
| `Coop.Paris.Heart` | Mother nest |
| `Coop.Paris.Bridge.Light`, `Coop.Paris.Bridge.Heavy.1`, ... | Middle of the bridges; only for the spoken warning about the Concorde |

The metro station is found by its class, `AParisMetroStation`. The player starts are `PlayerStart` actors with
`PlayerStartTag` 1 and 2, because players log in before any of this runs.

`Tools/ParisMap/mission/make_placement.py` writes all of them from the layout JSON.

## Things that are easy to break

- **The growth is player 4 on team 3** (`FRTSCoopShared::Sides`), so both the players and the Soviets fight it. It has no base,
  no controller and no lobby row. Because of it `IsStandardCoop()` is false in Paris.
- **Crowns** use `ASupplyPoint` with `bEnemyCanCapture` on and `bRunsSupplies` off. Swallowed crowns call `SetIsCapturePaused`.
- **Nest order:** a nest bursts for the rules first and opens in the world 1.5 s into its film, when the seal breaks.
- **The mother nest can be hurt only after its film** (phase `MotherNest`): units keep shooting while the players cannot give orders.
- **An artery or nest that cannot open counts as dead**, otherwise nobody could win.
- **New classes that the host spawns** must be listed in `CoopParisInventory::ListClasses`, or the guest cannot make them.
- **Lobby:** `ERTSCoopMap::Paris`. A new map value changes the content key, so old and new versions do not see each other.
- Objective plate descriptions know no rich text styles (`DT_AnimatedRichText`): a `<Text_...>` tag prints as text. Titles do.
- The escape menu hides both restart buttons in Paris, and Exit goes through `UCoopParisDirector::LeaveMatch`, so the guest is told.
- **Soviet strength** is written for Normal in `DA_CoopParis` (`Soviets`); each level only scales it (`SovietStrength` for units,
  `SovietPauses` for waits). Garrisons, metro guards, raids and the rest of each counterattack are called in, not trained: the base alone
  spares two units at a time. Nobody comes any more once the Soviet headquarters is lost.
- **Raids** (`Enemy/CoopParisRaids`) leave for both player bases with equal strength; the skirmish waves are off (`GetSendsWaves`),
  because they all go to the nearest base and turn round when they meet an army.
- **Ambience and battle music**: `Game/Coop/Players/Sound/CoopSoundscape`, the same code for Berlin and Paris. The HUD of each PC starts
  it with its first picture and stops it at the result.
- **Camera limit** north and south: `Camera` in `DA_CoopParis`. The camera refuses every move while it is outside its limit, so
  `KeepCameraInside` brings it back after a jump (minimap click). Films are left alone.
- **Health of nests and mother nest**, spines, swallowing: `DA_ParisNestTuning`, see [ParisNestTuning.md](ParisNestTuning.md).
- An attack order on a target its side cannot see leaves the unit waiting where it stands. Move there first.
- The Soviet plan is observed once a second (`ObserveEnemyMs`); its counters mean seconds.

## Tools (`Tools/ParisMap/mission`)

| Command | What |
|---|---|
| `mission_cmd.sh content -run=pythonscript -script=.../build_content.py` | Data, cue and film assets, stage Blueprints, manager, crown, lobby picture |
| `test_map.sh` | `UT_CoopParis`: a copy of the map with the mission in it |
| `run_case.sh Win` / `Loss` / `Return` / `Quit` `[test\|real]` | A checked match in two games. The host pushes the match on by code; both sides check what they see |
| `run_case.sh Long` / `Nest` / `Artery` / `Swallow` `[test\|real]` | Two scripted commanders play with orders only (`Tests/CoopParisBots`). `Long`: a whole match, up to 50 minutes. `Nest`: crowns and first nest by code, then the units must shoot the nest down. `Artery`: the finale with all nests alive, the units cut the arteries and kill the mother nest. `Swallow`: the first nest covers a crown, then the units win it back. Log lines `RTS_PARIS_LONG`, `RTS_PARIS_UNITS`, `RTS_PARIS_DAMAGE` and the totals `RTS_PARIS_SUM` |
| `look_case.sh Paris` / `Berlin` | Drawn match on either map. Both windows picture the own base, ground never seen and ground seen earlier, and log what the fog holds there (`RTS_COOP_LOOK`). Pictures in `Saved/Paris/mission/look` |

Unit tests: `RTS.Coop.Paris`.

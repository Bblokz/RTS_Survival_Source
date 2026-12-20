# Player profile for skirmish and co-op

The player profile holds what a player brings into every new lobby: faction, commander, team colour, starting infantry
(co-op only) and one variant per unit. A lobby starts filled in with it.

| Opened from | Button |
| --- | --- |
| LAN game list | EDIT PROFILE beside the player name |
| Co-op lobby | EDIT PROFILE on the own player card; off once the match is starting |
| Skirmish lobby | EDIT PROFILE in the footer |
| Any Blueprint menu | `Open Player Profile` (`URTSCoopLauncher`) |

## Rules

- A unit has one chosen variant, whichever commander is picked. The menu shows the units of the chosen faction that
  have more than one version; choices for other factions are kept.
- Every press is saved at once. Picking a faction, commander, colour or infantry in the co-op lobby changes the profile
  too, and so do the faction, variant and commander screens after the skirmish lobby. Survival and the campaign keep
  their own choices in `PlayerProfile.sav`.
- Two co-op players can have the same saved colour. The seat then keeps the colour it has, and so it does for Camo,
  which co-op does not offer. The profile keeps what was chosen.
- A variant, commander or faction that no longer exists falls back to the standard one when the file is read.

## Where it is saved

`Saved/SaveGames/LobbyProfile.sav`, with a copy in `LobbyProfileBackup.sav` that is read when the first file is missing
or broken. The first time, the variants and team colour of `PlayerProfile.sav` are taken over.
`URTSLobbyProfileSave::Version` marks the format.

`-RTSLobbyProfile=<name>` (not in Shipping) uses `LobbyProfile_<name>.sav` instead and takes nothing over. Tests use it
so that they never touch the player's own file. Unattended network tests have no profile unless they pass it.

## How a co-op match gets it

1. `URTSLobbyService::SendProfile` puts the profile in the own seat on entering a lobby and after every change. It tries
   again when the other player changed the lobby in between.
2. The host checks every entry against `DA_UnitVariants` (`RTSLobbyContent.cpp`). The changed units are part of the match
   setup both PCs compare byte by byte (`FRTSCoopChoices::Variants`, sorted, the standard version left out).
3. `FRTSOwnerLoadout` turns them into classes per player, which `ARTSAsyncSpawner::GetTrainingOptionClassForPlayer` uses
   for everything trained or delivered for that player.

Only vehicles and squads can have a variant in co-op: building expansions have one class for all players.

## Code

| File | What it does |
| --- | --- |
| `Game/UserSettings/LobbyProfile/RTSLobbyProfile.h` | The saved data, reading, writing, taking over |
| `GameUI/LobbyProfile/W_LobbyProfile.h` | The menu |
| `GameUI/LobbyProfile/W_ArmyScreen.h` | Lists and unit pictures the menu shares with the co-op lobby |
| `GameUI/LobbyProfile/RTSVariantCatalogue.h` | Names and pictures of the versions |

Test: `Source/Tools/Multiplayer/coop/lobby/run_profile_test.sh`. For a match, `play_coop_berlin.ps1 -GuestProfile <name>`
plays with the variants of a saved test profile and logs `RTS_VARIANT_PROOF` lines on both sides.

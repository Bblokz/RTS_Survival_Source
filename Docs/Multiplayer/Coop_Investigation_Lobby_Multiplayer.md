# CO-OP Berlin — Menu, lobby, sessions and player setup

**Investigation only.** No edits, Unreal execution, builds or Git writes. References are relative to `Source/RTS_Survival/` unless otherwise indicated. **[BP]** identifies Blueprint-owned behaviour whose graph could not be inspected.

**Main finding:** The existing skirmish lobby provides an excellent visual starting point. Its match setup assumes exactly one human, however, and its player numbering conflicts with multiplayer. Co-op needs its own setup and launch path, sharing the existing widgets, settings and multiplayer infrastructure where appropriate.

## 1. Start menu and existing skirmish lobby

| Existing implementation | How it works |
|---|---|
| **[BP] StartGameUI** — `/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGameUI` | Main menu Widget Blueprint. Binary strings confirm `ButtonSkirmish`, `ButtonSurvival`, `ButtonNewGame`, `ButtonLoadGame`, `LoadBerlin`, `ButtonQuit` and `OpenSkirmishSetup`. |
| **ARTSMainMenuGameMode** — `MainMenu/RTSMainMenuGameMode.h:12–32` | C++ parent of `BP_GM_StartGame`. Provides menu-world gameplay context, including the faction used by background battles. |
| **SKIRMISH button** — `Source/Tools/SkirmishLobby/add_skirmish_button.py:1–2,20,146` | Existing authoring script documents how the button was added underneath SURVIVAL and wired to `USkirmishLauncher::OpenSkirmishSetup`. Reusable pattern for COOP. |
| **USkirmishLauncher** — `Skirmish/SkirmishLauncher.cpp:18–44,74–89` | Loads `DA_SkirmishMaps`, filters invalid maps, creates `UW_SkirmishSetupMenu` and adds it to the viewport. |
| **UW_SkirmishSetupMenu** — `Skirmish/UI/W_SkirmishSetupMenu.cpp:891–980,1103–1108,1346–1348,1534` | C++-built UMG lobby with glass styling, map preview, selectable starts, player rows, dropdowns and CONTINUE. Changes a local setup structure. |
| **USkirmishMapDefinition / Catalog** — `Skirmish/SkirmishMapDefinition.h:21–60,77–86` | Map asset contains the level, preview, start positions and optional AI controller class. Number of starts determines slot count, capped at four. Teams become available above two starts. |
| **FSkirmishSlotSetup / MatchSetup** — `Skirmish/SkirmishSetupTypes.h:67–92,142–167` | Stores occupant, AI faction, personality, build focus, team, start position, selected map and random seed. No network identity, ready state, selectable paint or per-slot difficulty. |
| **FSkirmishMatchSetup::Resolve** — `Skirmish/SkirmishSetupTypes.cpp:61–78,117–164` | Requires exactly one human and an opponent. Assigns human P1, AI P2–P4, resolves random choices and rejects a match where everyone is allied. |

Existing map definition assets include `DA_SK_Domruine_Skirmish`, `DA_SK_Greenhouse_Skirmish` and `DA_SK_Wrack_Skirmish`.

**Missing:** COOP button, browser, connected lobby, co-op configuration and `Maps/COOP/Coop_Berlin`. The latter was absent from the content search.

**Recommendation:** Add one COOP button to StartGameUI [BP], opening a new C++ launcher and Frontstahl browser. Keep the existing skirmish launcher and single-player mission Blueprints unchanged.

## 2. How a skirmish actually starts

| Stage | Implementation |
|---|---|
| CONTINUE | `Skirmish/SkirmishLauncher.cpp:47–71` validates the setup, stores it in `URTSGameInstance`, creates a `FactionAndDifficulty` launch request and opens `RTS_FactionSelection`. |
| Persistent setup | `Game/RTSGameInstance/RTSGameInstance.cpp:370–391` retains the setup through faction selection and the selected match. Leaving those levels deactivates it. |
| Faction and variants | `FactionSystem/FactionSelection/FactionPlayerController.cpp:555–577,644–652,951–986` handles variant selection, difficulty and destination loading through `OpenLevelBySoftObjectPtr`. |
| Match initialization | `Skirmish/SkirmishMatchSubsystem.cpp:78–132,284` resolves players, assigns teams, moves the human start, configures AI controllers and starts monitoring the outcome. |
| Human start | `Player/CPPController.cpp:2743–2757,10175–10191` substitutes the skirmish spawn centre and minimap direction before loading the player profile. |
| Human starting army | `Player/StartGameProfileManager/PlayerProfileLoader.cpp:164–202,276–282,325` gives an HQ truck, Pz III J Commander for Strike Division or Pz IV F1 Commander otherwise, German scavenger squad and Pz I harvester. |
| Soviet AI starting army | `Enemy/Skirmish/SkirmishEnemyController.cpp:496–545` gives difficulty-dependent harvesters, T-34/76, T-70 and Mosin squads. Authority-only, guarded against duplicate spawning and excluded for Strike Division. |

**Conflict:** The current launch flow uses local level travel and one local game instance. Each network machine has its own game instance. Running CONTINUE independently would risk disconnecting the players and producing different setups.

**Berlin-specific conflict:** Automatically enabling normal skirmish initialization could introduce an unwanted starting army, base-building AI or elimination victory rules into the mission. Reuse the individual systems selectively.

## 3. Player numbering and the four-player refactor

| Existing code | Consequence |
|---|---|
| `Game/Players/RTSPlayers.h:15–32,45–71` | Four valid player slots. Legacy human constant is P1, first AI is P2. `IsHumanPlayer()` still recognizes only P1. |
| `Game/Players/RTSPlayers.cpp:12,55–81,119` | Team assignments already support alliances and rebuilding hostile relationships. They reset for a new world. |
| `Game/Players/RTSPlayerStatesSubsystem.cpp:14–60` | Registered controllers allow additional human slots. Registration also informs the visibility grid that another player is human. |
| `Game/Players/RTSLocalViewer.h:10–23` | Multiplayer already identifies the guest as P2 and resolves the local viewer independently of the original human constant. |

**Recommended assignment**

| Slot | Occupant | Alliance | Economy |
|---|---|---|---|
| P1 | Host | A | Own |
| P2 | Guest | A | Own |
| P3 | Berlin enemy AI | B | Enemy |
| P4 | Unused | — | — |

The owner already decided separate human economies, harvesters, technology, cards and abilities in `Source/Docs/Multiplayer/HostModel_Design_Multiplayer.md:11–14`.

**Critical conflict:** Audit Berlin's enemy-owner assignments [BP] and C++ assumptions about P2 being the enemy. Co-op must consistently assign enemy spawns, patrols, buildings and aircraft to P3. Audit legacy human checks, AI masks and collision-side assumptions as well.

## 4. Team colours

| Existing code | Behaviour |
|---|---|
| `FactionSystem/FactionSelection/W_FactionSelectionMenu.cpp:87–130` | Creates `UW_FactionTeamColorPicker`, restores the saved selection, saves changes to the profile/game instance and refreshes world vehicles. |
| `FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h:40–51` | Defines nine choices — **Camo, Red, Blue, Green, Yellow, Orange, Purple, Teal, White**. Camo uses transparent colour. |
| `Game/RTSGameInstance/RTSGameInstance.h:76–78,212` | Stores one `FLinearColor` for the local player's paint. |
| `FactionSystem/TeamColor/FRTS_TeamColor.cpp:17–53,91–128` | Checks ownership against P1. Writes RGBA into Custom Primitive Data starting at index 4, including child actors. Other owners receive transparent colour on refresh. |
| `Weapons/Turret/CPPTurretsMaster.cpp:248–256` | `SetOwningPlayer` refreshes turret colour from the new owner. Runtime ownership changes also pass through `RTSComponents/RTSComponent.cpp:385–404`. |
| `Skirmish/SkirmishSetupTypes.cpp:324–330` | Lobby row colours are independently fixed to blue, red, yellow and green by row index. They do not select vehicle paint. |

Existing material functions include `MF_TeamColor_CamoSwap`, `MF_TeamColor_GreyGlaze` and `MF_TeamColor_MaskGlaze`. See `FactionSystem/TeamColor/FRTS_TeamColor.h:11–15,49`.

**Can the enemy colour be chosen today? No.** Neither the AI slot setup nor the existing vehicle-colour lookup supports it.

**Required:** Replicate a palette ID per owner, resolve P1/P2/P3 consistently on both machines, refresh spawned and captured units, and preserve the original single-player fallback. Verify Soviet ground vehicles, infantry, buildings, minimap and tactical icons individually. Existing shader coverage does not establish universal support.

## 5. Difficulty and enemy personality

| Setting | Existing implementation |
|---|---|
| Difficulty | `Game/Difficulty/GameDifficulty.h:9–40` defines `ERTSGameDifficulty` — NewToRTS, Normal, Hard, Brutal, Ironman. `FRTSGameDifficulty` also carries percentage and initialization state. |
| Difficulty selection | `FactionSystem/FactionSelection/FactionPlayerController.cpp:644–652` stores the selected game difficulty after leaving the setup lobby. It is a match-wide choice. |
| Difficulty bonuses | `Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusComponent.cpp:21–39,76–127` loads `DA_SkirmishDifficultyBonuses`, obtains game difficulty and applies bonuses. Code defaults are available if the asset fails to load. |
| Bonus contents | `Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusSettings.h:15–87` controls economic bonuses, extra starting resources/units, training and attack pacing. |
| Personality | `Enemy/Skirmish/SkirmishPersonality.h:9–16` defines **Balanced, Aggressive, Defensive, Steamroller**. Selected directly in the skirmish row dropdown. |
| Build focus | Same header `:18–26` defines Normal, InfantryAndArmoredCars, TankLover, HeavyTankRoller and Turtle. |
| Enemy faction | `Skirmish/SkirmishSetupTypes.h:28–39` offers Soviet, SovietForge, StrikeDivision and Random. |
| Personality variations | `Enemy/Skirmish/SkirmishEnemyController.cpp:66–67,230–263` loads `DA_SkirmishAIPersonalities`, picks an option and builds its strategic tree unless preserving an authored tree. |
| Weighted selection | `Enemy/Skirmish/SkirmishPersonalitySettings.cpp:7–18,41–75` supports a forced option or weighted random selection within the personality. |

Both AI assets exist under `/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/`.

**Conflict:** Difficulty bonuses and the requested +40% co-op waves are separate balancing mechanisms. Applying both without an explicit rule may increase difficulty beyond the intended target. Personality initialization also occurs around BeginPlay, while Berlin requires strategic takeover after the alarm.

## 6. Existing multiplayer and session support

| Existing implementation | What it provides |
|---|---|
| `Game/Net/RTSNetRole.h:38,81–83` | Distinguishes connected clients and networked worlds using the actual net driver. |
| `Game/Net/State/RTSNetMatchBootstrap.h:31` and `.cpp:40–83` | Game-instance subsystem hooks login, logout, network-driver creation and world initialization. Sets up network loading and event-state infrastructure. |
| Same `.cpp:159–217` | Registers the remote controller as guest P2, unregisters it on logout, creates an owned state channel and initializes its host clock. |
| `Source/Tools/Multiplayer/run_net_smoke.ps1:247,263,334` | Starts a host using `${Map}?listen` and a requested port. Launches a separate client using `127.0.0.1:$Port`. This is direct command-line joining. |
| `RTS_Survival.Build.cs:93–95` | OnlineSubsystem dependency and Steam plugin instructions are comments. |
| `Config/*.ini`, `RTS_Survival.uproject`, project C++ and plugins | No explicit OnlineSubsystem session implementation, Steam multiplayer configuration or custom game net-driver configuration found. `DefaultGame.ini:364` concerns Steam capture settings. |

**Missing:** Advertised sessions, LAN discovery, browser results, create/join/leave lifecycle, lobby replication, ready checks and user-facing connection errors.

**Important:** The bootstrap currently recognizes networked worlds broadly. A networked lobby must be explicitly excluded from match simulation, match channel creation and map-object initialization.

## 7. Recommended LAN architecture with a Steam upgrade path

**Use UE5.5 OnlineSubsystemNull with `IOnlineSession` first.** Its LAN implementation already uses beacon discovery.

Verified against installed UE5.5 engine sources under `Engine/Plugins/Online/`:

- `OnlineSubsystem/Source/Public/OnlineSessionSettings.h:236,587` — `bIsLANMatch` and `bIsLanQuery`.
- `OnlineSubsystem/Source/Public/Interfaces/OnlineSessionInterface.h:360,527,616,793` — create, search, join and connection resolution.
- `OnlineSubsystemNull/Source/Private/OnlineSessionInterfaceNull.cpp:291–342,530–559` — LAN advertisement and discovery.

| Approach | Assessment |
|---|---|
| OnlineSubsystemNull | Recommended. Existing LAN discovery, session lifecycle and asynchronous delegates. Natural migration to Steam. |
| Custom UDP discovery | Viable fallback for special discovery requirements. Requires custom broadcasts, expiry, version filtering, socket management and connection resolution. |
| Unreal online beacons | Useful for separate pre-match communication or reservations. Additional infrastructure for a two-person lobby. |

### Proposed service boundary

`URTSLobbyService : UGameInstanceSubsystem` owns an interchangeable `IRTSLobbyBackend`. The default implementation obtains `IOnlineSession` through `IOnlineSubsystem`.

| Public service operation | Responsibility |
|---|---|
| `HostLobby(Settings)` | Create advertised two-human session and open the listen lobby. |
| `RefreshLobbies()` | Find sessions, filter compatibility and return display records with opaque join handles. |
| `JoinLobby(Handle)` | Join asynchronously, resolve the connection string and perform client travel. |
| `UpdateLobby(Settings)` | Update advertised metadata when permitted. |
| `StartMatch()` | Lock admission and initiate authoritative match travel. |
| `LeaveLobby()` / `Reconnect()` | Clean up session state or recover the reserved guest connection. |

Recommended advertised keys — `RTS_MODE`, `RTS_MAP`, `RTS_PROTOCOL`, `RTS_BUILD`, `RTS_LOBBY_NAME`, `RTS_PHASE`, `RTS_DIFFICULTY`. Use native session occupancy and capacity fields. Keep authoritative player choices in replicated lobby state.

For LAN, set `bIsLANMatch=true`, `bShouldAdvertise=true`, `NumPublicConnections=2` and search with `bIsLanQuery=true`. Handle delegate failures and stale results.

**Steam later:** Switch the provider, plugin configuration, authentication and session flags inside the backend. Steam Sockets additionally requires the appropriate net driver (`Engine/Plugins/Runtime/Steam/SteamSockets/SteamSockets.uplugin:6`). See [Epic's UE5.5 Steam integration documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/online-subsystem-steam-interface-in-unreal-engine?application_version=5.5).

**Do not expose IP addresses, fixed ports, broadcast assumptions, Steam IDs or raw session search results to widgets or gameplay code.** The backend resolves transport-specific details.

## 8. Replicated lobby and synchronized match start

Recommend a lightweight dedicated lobby map with these new classes:

| Proposed class | Owns |
|---|---|
| `ARTSCoopLobbyGameMode` | Server-only admission, two-player limit, host identification, validation, colour conflicts and start permission. |
| `ARTSCoopLobbyGameState` | Replicated map, enemy colour, difficulty, personality, match seed, lobby phase and configuration revision. |
| `ARTSCoopLobbyPlayerState` | Replicated display name, stable slot, chosen colour, ready status, host marker and any allowed loadout choices. |
| `ARTSCoopLobbyPlayerController` | Owned server RPCs requesting changes. The host validates every change. |
| `UW_CoopLobby` | Displays replicated state and submits requests. Clears readiness after material setup changes. |

**Start flow**

1. Host creates the lobby. Guest joins and both select their settings.
2. Both ready. Host validates and freezes an `FRTSCoopMatchSetup` containing resolved owners, starts, alliances, colours, AI settings and seed.
3. Deliver and acknowledge the same configuration on both machines before travel. Retain it across travel in each game instance.
4. Host uses `ServerTravel` to `Coop_Berlin`. Preserve or restore slot identities and exclude new entrants.
5. Apply the M3 loading barrier. Compare protocol, world format, map-object checksum/count, loaded classes, clock synchronization and event settings.
6. Host schedules a common start instant. Only then enable intro playback, timers, AI, spawning and seeded simulation.

`Source/Docs/Multiplayer/SyncStart_Reconnect_M3_Multiplayer.md:3–25` explicitly marks this as decided and unbuilt. No corresponding complete barrier was found in `Game/Net`.

Lobby readiness and map-loading readiness are separate checks. Disconnects must pause the running match and support snapshot restoration followed by synchronized resumption.

## 9. Host indicator and Frontstahl UI

- `GameUI/GlassButtons/W_GlassIconButton.cpp:12–28,72–98` — `UW_GlassIconButton` already supports normal, hovered and pressed textures plus `SetToolTipText`.
- `Source/Docs/MainMenu/SkirmishLobby.md:131` — existing Frontstahl-derived `M_UISkinSliceGlass`, `MI_SkGlass_*`, `M_UI_HoloMap` and `M_UI_HoloPing`.
- Existing energy icon — `/Game/RTS_Survival/Textures/Resources/T_EnergyBlueprint_Icon`. A corresponding `T_EnergyBlueprint_Icon_Brush` asset also exists.

**Recommendation:** Show a small energy icon and **HOST** beside the host's name. Reuse the glass hover treatment without implying a clickable action.

Suggested tooltip — “This player hosts the match and simulates both armies and the enemy AI. A faster host PC can improve performance for both players.”

## 10. OPEN QUESTIONS for the owner

| Decision | Concrete options | Recommendation |
|---|---|---|
| **Who controls shared enemy settings?** | Host only / either player edits / both submit preferences and vote / guest proposes and host approves | **Host edits**, guest sees changes, both must ready again. |
| **Human faction selection?** | Fixed Berlin faction / independent German factions / same faction chosen by host / full skirmish selection | **Fixed Berlin-compatible faction initially**, preserving mission assumptions. |
| **Starting armies?** | Two copies of Berlin's start / split the original force / two skirmish starting armies / separately authored co-op starts | **Two authored co-op starts** with independent economies and equivalent initial strength. |
| **Colour restrictions?** | Allow duplicates / unique human colours only / all three unique / fixed enemy red | **All three unique**, with Camo excluded initially for readability. |
| **Enemy personality scope?** | Personality only / personality and build focus / full skirmish AI settings / random personality | **Personality only**, fixed Berlin-compatible enemy faction. |
| **How does +40% interact with difficulty?** | Wave budget ×1.4 only / unit counts ×1.4 / increased frequency / multiply waves and AI economy | **Separate co-op wave assets with ×1.4 budget**, preserving selected difficulty bonuses independently. |
| **Lobby discovery and access?** | Public LAN / password-protected LAN / invite code / direct connection fallback | **Public LAN browser** with compatibility filtering for the first release. |
| **Who starts the match?** | Automatic when both ready / host presses Start after both ready / synchronized countdown with cancellation | **Host Start after both ready**, followed by the mandatory loading barrier. |
| **Reconnect timeout?** | 60 seconds / 180 seconds / 300 seconds / indefinite until host decides | **180 seconds**, with the host able to end the wait early. |
| **If the guest cannot return?** | End match / leave guest units idle / transfer control to host / AI takeover | **Transfer control to host** if feasible, otherwise offer an explicit match exit. |
| **Reconnect identity?** | Same display name / temporary reconnect token / host approval / platform identity | **Temporary reconnect token for LAN**, platform identity when Steam is available. |

**Implementation priority:** Resolve the P2/P3 ownership conflict first, then implement the session service, replicated lobby, synchronized start and per-owner colour lookup. Berlin-specific mission integration can then consume a stable co-op configuration without changing single-player mission Blueprints.
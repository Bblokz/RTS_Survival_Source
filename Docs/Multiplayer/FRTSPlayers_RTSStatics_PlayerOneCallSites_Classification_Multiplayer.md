# FRTSPlayers, FRTS_Statics, ACPPController: every "player 1" call site, classified (multiplayer groundwork)

Status: research note, 2026-12-16. No code changed by this note. Paths relative to `Source/RTS_Survival/`.
Context: `HostModel_Design_Multiplayer.md` sections 2 and 12, `PlayerIdentity_Orders_Economy_Multiplayer.md`.

## 1. Method and limits

- **Grep-based, read in context; Blueprints not covered.** All `.h` / `.cpp` under `Source/RTS_Survival` were swept
  with the patterns of section 2. Comment lines were dropped. Each hit outside tests was classified by reading the
  code around it.
- How deep each class was read. OWNER, UNSURE, AI-TARGET and most HUMAN / TABLE rows: the function was read.
  LOCAL rows in UI, audio and camera folders, MISSION rows and DEF rows were sorted by file-level rules; of those
  only the files that also pay, refund or research were opened. Rows whose purpose says "inferred" were not read.
- A second pass added one-hop callers of slot-1 helpers that carry no literal on the line (last row of the totals
  table). Not swept: direct reads of the `M_TPlayer…` / `M_TEnemy…` maps inside `CPPGameState.cpp` (591 lines; the
  owner-taking accessors in front of them are in TABLE), and mission-only constants such as `PlayerTeamId`.
- A site is one source line. A line that matches several patterns counts once.
- A member that caches the first controller or one of its managers has **one** hit (where it is filled) but many
  uses. The row says what the cached pointer is used for.
- Not found by this sweep: a controller or manager that is **handed in** by the controller itself (for example
  `UGlobalAbilitiesManager::InitGlobalAbilitiesManager` gets the resource and tech manager as arguments and pays
  with them, `GlobalAbilitiesManager.cpp` `TryPayForAbility`). Those objects already belong to one controller; they
  move with the controller's managers.
- Blueprint graphs call the Blueprint wrappers listed under DEF and LOCAL (`URTSBlueprintFunctionLibrary`,
  `URTSPlayerRelationsLibrary`). Their callers are not in this note.

### 1.1 Classes

| Class | The site really asks |
| --- | --- |
| LOCAL | Is this the player this PC shows? UI, HUD, selection, voice lines, announcer, healthbar colour, fog picture, cursor, camera, cosmetic choices |
| HUMAN | Is this slot driven by a person (resources, tech, abilities, power grid, cards)? Also the reverse: is it driven by an AI controller |
| OWNER | Give me the X of this unit's owner (resources, tech, abilities, HQ, faction). Today it gets the first controller's X |
| SIDE | Collision / physics / nav-area side A or B (handled by another agent; marked only) |
| TABLE | Player data table or enemy data table |
| AI-TARGET | AI code that means "the enemy human" |
| MISSION | Inside `Missions/`, `WorldCampaign/`, `ScriptedTriggers/`, `SurvivalMode/`: stays "player 1" (design rule 3) |
| UNSURE | Needs a decision; section 3.5.1 says which |
| SERVICE (added) | World service or world-mode check reached through the first controller; not a player question |
| NONE (added) | Matched a pattern, asks no "player 1" question |
| DEF (added) | Definition or declaration of a helper, wrapper or named constant |

### 1.2 The "player's X" getters on `FRTS_Statics`

All of these go through `GetRTSController` (the first player controller) unless noted.

| Getter | Returns | Class of its callers |
| --- | --- | --- |
| `GetRTSController` | first `ACPPController` | LOCAL, OWNER, AI-TARGET (mixed; see tables) |
| `GetMainGameUI`, `GetTrainingMenuManager` | HUD of the first controller | LOCAL |
| `GetPlayerCameraController`, `GetPlayerCameraPawn` (`GetPlayerPawn(…, 0)`) | camera | LOCAL |
| `GetPlayerAudioController`, `GetPlayerPortraitManager` | audio, portraits | LOCAL |
| `GetPlayerControlGroupManager` (`GetPlayerController(…, 0)`) | control groups | LOCAL |
| `IsShiftPressed`, `IsControlPressed` | modifier keys of the first controller | LOCAL (one caller, `TrainingMenuManager`) |
| `GetPlayerResourceManager` | resources of the first controller | OWNER, some LOCAL (HUD, cheats) |
| `GetPlayerTechManager` | tech of the first controller | OWNER, some LOCAL (HUD) |
| `GetPlayerUnitVariantManager` | unit variants of the first controller | LOCAL (training menu, cheats) |
| `GetPlayerBuildRadiusManager` | build radii | OWNER (`NomadicVehicle`) |
| `GetPlayerHq` | HQ known to the first controller | OWNER (`SupplyPointSubsystem`), LOCAL (cheat), MISSION |
| `GetPlayerStartLocationManager` | start location manager | UNSURE |
| `GetPlayerFaction` | the one faction in the game instance (per machine, not per player) | OWNER, HUMAN, LOCAL |
| `GetAsyncSpawner`, `GetRTSNavigator` | world services held by the first controller | SERVICE |
| `GetIsInPreGameHangar` | type of the first controller | SERVICE |
| `BP_GetPlayerBxpData`, `BP_GetEnemyBxpData`, `Get…DataOfPlayer(1, …)` | data tables | TABLE |
| `GetEnemyController…` | AI controllers by slot | not a player-1 getter; `EnemyControllerSubsystem` assumes AI on slots 2..4 (HUMAN) |

### 1.3 State of the tree during the sweep

- `Game/Players/RTSPlayerStates.h/.cpp` already exists (uncommitted): `FRTSPlayerStates::GetLocalPlayer`,
  `IsLocalPlayer`, `HasPlayerState`, `GetControllerOfPlayer`, `GetResourceManagerOfPlayer`,
  `GetTechManagerOfPlayer`. It had **no callers** when the sweep ran. It is the natural target for the OWNER and
  LOCAL rewires. It has no getter yet for the global abilities manager, the HQ, the build radius manager or the
  faction of a player.
- `FRTSPlayers::IsCollisionSideA/B` already exist and the SIDE agent was converting call sites while this sweep
  ran. Lines in `Utils/CollisionSetup/`, `TankMaster.cpp`, `RTSFieldTrench.cpp`, `ReinforcementPoint.cpp` and
  `RTSNavCollision.cpp` moved between passes.
- Files with uncommitted work of other sessions that hold many sites: `Game/GameState/CPPGameState.cpp`,
  `Units/SquadController.*`, `Enemy/EnemyController/*`, `Enemy/Skirmish/*`, `GlobalAbilitySystem/*`,
  `Buildings/BuildingExpansion/BuildingExpansion.*`, `RTSComponents/ExperienceComponent/*`,
  `Player/PlayerTechManager/*`, `TechTree/TechItem/*`.

## 2. Totals (pattern x class)

Each matching line is counted once, under the first pattern in this list that it matches.

| Pattern | LOCAL | HUMAN | OWNER | SIDE | TABLE | AI-TARGET | MISSION | UNSURE | SERVICE | NONE | DEF | Game total | Tests | Tools |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `IsHumanPlayer(` | 23 | 14 | 2 | 1 | 3 |  |  |  |  |  | 5 | 48 | 7 | 0 |
| `IsAIPlayer(` |  | 1 |  |  |  |  |  |  |  |  | 4 | 5 | 1 | 0 |
| `IsHostileToHuman(` | 3 |  |  |  |  | 1 |  |  |  |  | 1 | 5 | 1 | 0 |
| `HumanPlayerBit` / `AIPlayersMask` | 4 |  |  | 4 |  | 1 |  |  |  |  | 5 | 14 | 1 | 0 |
| `RTSPlayers::HumanPlayer` | 4 | 11 | 2 | 2 | 1 | 13 | 1 | 3 |  | 21 | 4 | 62 | 111 | 0 |
| `RTSPlayers::FirstAIPlayer` | 4 | 6 |  | 5 |  |  | 3 |  |  | 23 | 2 | 43 | 27 | 0 |
| literal `== 1`, `!= 1`, `(1, ...)`, `== 2` | 24 | 4 | 2 |  | 24 |  | 10 |  |  | 10 | 13 | 87 | 44 | 1 |
| named constant (`PlayerOwner = 1`, `PlayerTechOwnerIndex`, ...) and its uses | 30 | 20 | 10 | 4 | 2 | 2 | 43 |  |  | 2 | 23 | 136 | 298 | 1 |
| wrapper (`GetIsOwnedByHumanPlayer`, `IsOwnedByPlayer`, `IsPlayerAbilityManager`, ...) | 25 | 19 | 3 |  |  |  | 3 |  |  | 1 | 18 | 69 | 2 | 0 |
| `GetFirstPlayerController` | 20 |  | 1 |  |  |  | 3 |  |  |  | 4 | 28 | 128 | 1 |
| `GetPlayerController(…, 0)`, `GetPlayerPawn`, `GetPlayerCameraManager`, controller iterator | 23 |  | 2 |  |  |  | 14 | 1 | 1 |  | 2 | 43 | 9 | 1 |
| `FRTS_Statics::GetRTSController` | 36 |  | 6 |  |  | 3 | 22 |  |  |  | 2 | 69 | 266 | 0 |
| `FRTS_Statics::GetMainGameUI` | 6 |  |  |  |  |  | 3 |  |  |  | 1 | 10 | 7 | 0 |
| `GetPlayerResourceManager(` | 13 | 1 | 28 |  |  |  | 15 |  |  | 1 | 5 | 63 | 64 | 0 |
| `GetPlayerTechManager(` / `…ForOwner(` | 1 | 1 | 13 |  |  |  |  |  |  |  | 7 | 22 | 14 | 0 |
| `FRTS_Statics::GetAsyncSpawner` / `GetRTSNavigator` |  |  |  |  |  |  | 20 |  | 26 |  | 2 | 48 | 54 | 0 |
| `GetGlobalAbilitiesManager(` / `GetPlayerGlobalAbilitiesManager(` |  |  | 6 |  |  | 1 | 16 |  |  | 3 | 4 | 30 | 32 | 1 |
| other `FRTS_Statics` player getters (see 1.2) | 24 | 20 | 8 |  | 4 |  | 14 | 1 | 12 |  | 16 | 99 | 15 | 0 |
| `GameInstance->GetPlayerFaction()` |  | 5 |  |  |  |  | 5 |  |  |  | 1 | 11 | 4 | 0 |
| callers of slot-1 helpers (`GetPlayerHQ`, `GetHasPlayer…OfType`, `Get(Player/Enemy)BxpData`, `FindPlayerHQLocation`, `MoveOverlappingUnitsForPlayer1…`, `IsEnemyAbilityManager`, `bIsHuman`, …) | 4 | 31 | 12 |  | 7 | 6 | 8 |  |  |  | 37 | 105 | 10 | 0 |
| **Total** | **244** | **133** | **95** | **16** | **41** | **27** | **180** | **5** | **39** | **61** | **156** | **997** | **1095** | **5** |

`GetFirstLocalPlayerController` and a `GetPlayerProfile`-style getter on `FRTS_Statics` do not exist (0 hits).

### 2.1 Tests and tools (not classified per line)

Test code is every file under a `Tests/`, `Test/`, `UnitTests/`, `RTSMapTests/` or `MapTests/` folder, or named `*Test*.h/.cpp`. It assumes "player 1 is the human on the first controller" throughout (spawns for owner 1, reads the first controller, pays from its resources). Tests follow the code they test; none needs its own step.

| Top folder | Test hits |
| --- | ---: |
| Units | 185 |
| GlobalAbilitySystem | 143 |
| Enemy | 131 |
| Buildings | 109 |
| Utils | 101 |
| TechTree | 66 |
| GameUI | 63 |
| Missions | 44 |
| Player | 41 |
| Navigation | 35 |
| UnitTests | 32 |
| Resources | 31 |
| Weapons | 27 |
| Environment | 24 |
| RTSComponents | 18 |
| SupplyPoints | 14 |
| SurvivalMode | 12 |
| WorldCampaign | 7 |
| CardSystem | 3 |
| Interfaces | 3 |
| FactionSystem | 2 |
| Subsystems | 2 |
| Game | 1 |
| TrailerCapture | 1 |

Tools (`Shorts/`, `Showcase/`, `TrailerCapture/`): 5 hits, single-player capture tooling, leave as is.

## 3. Sites per class

Line numbers are from the sweep on 2026-12-16. Several files were being edited by other sessions during the sweep (see 1.3), so find a site by its function name when a line has moved.

### 3.1 OWNER (95)

The site means "the X of this unit's owner" and gets the first controller's X (or slot 1's units) today. "Gate today" says whether the code in front already skips owners other than slot 1; a bold **no** means AI-owned instances run the lookup today. Section 4 says which owner value each site has at hand.

**Buildings/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Buildings/BarbedWireLine/RTSBarbedWireLine.cpp:769` | `GetIsSpotTakenAndClearOwnUnits` | `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayF…` | moves slot 1 units off a build site, whoever builds | no |
| `Buildings/BarbedWireLine/RTSBarbedWireLine.cpp:790` | `TryPayForPiece` | `UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlay…` | piece is paid / refunded / checked on first controller resources | no; AI passes an empty cost |
| `Buildings/BarbedWireLine/RTSBarbedWireLine.cpp:810` | `ShowInsufficientResourcesText` | `const UPlayerResourceManager* ResourceManager = FRTS_Statics::G…` | piece is paid / refunded / checked on first controller resources | yes: `IsHumanPlayer` |
| `Buildings/BarbedWireLine/RTSBarbedWireLine.cpp:864` | `FinishPiece` | `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayF…` | moves slot 1 units off a build site, whoever builds | no |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1680` | `ApplyGlobalAbilityCooldownBonus` | `UGlobalAbilitiesManager* GlobalAbilitiesManager = GetPlayerGlob…` | cooldown bonus goes to first controller abilities | yes: `IsHumanPlayer` |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1700` | `RemoveGlobalAbilityCooldownBonus` | `UGlobalAbilitiesManager* GlobalAbilitiesManager = GetPlayerGlob…` | cooldown bonus goes to first controller abilities | no |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1807` | `GetPlayerGlobalAbilitiesManager` | `UGlobalAbilitiesManager* ABuildingExpansion::GetPlayerGlobalAbi…` | cooldown bonus goes to first controller abilities | no |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1809` | `GetPlayerGlobalAbilitiesManager` | `const ACPPController* RTSController = FRTS_Statics::GetRTSContr…` | cooldown bonus goes to first controller abilities | no |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1810` | `GetPlayerGlobalAbilitiesManager` | `return IsValid(RTSController) ? RTSController->GetGlobalAbiliti…` | cooldown bonus goes to first controller abilities | no |
| `Buildings/EnergyComponent/EnergyComp.cpp:54` | `SyncHumanGridRegistration` | `UPlayerResourceManager* PlayerResourceManager = FRTS_Statics::G…` | energy supply registers with first controller resources | yes: `GetIsOwnedByHumanPlayer` |
| `Buildings/EnergyComponent/EnergyComp.cpp:72` | `RemoveFromHumanGrid` | `UPlayerResourceManager* PlayerResourceManager = FRTS_Statics::G…` | energy supply registers with first controller resources | **no owner gate**: `bM_IsOnHumanGrid`; runs after the owner already changed to AI, and from EndPlay (corrected in step 2) |
| `Buildings/EnergyComponent/EnergyComp.cpp:162` | `UpdateEnergySupplied` | `UPlayerResourceManager* PlayerResourceManager = FRTS_Statics::G…` | energy supply registers with first controller resources | **no owner gate**: `bM_IsOnHumanGrid`, which can be stale against the owner (corrected in step 2) |
| `Buildings/EnergyComponent/EnergyComp.cpp:249` | `BeginPlay_CheckInitialLowEnergyState` | `UPlayerResourceManager* PlayerResourceManager = FRTS_Statics::G…` | energy supply registers with first controller resources | yes: `GetIsOwnedByHumanPlayer` |
| `Buildings/FieldTrench/RTSFieldTrench.cpp:1391` | `TryPayForPiece` | `UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlay…` | piece is paid / refunded / checked on first controller resources | no; AI passes an empty cost |
| `Buildings/FieldTrench/RTSFieldTrench.cpp:1411` | `ShowInsufficientResourcesText` | `const UPlayerResourceManager* ResourceManager = FRTS_Statics::G…` | piece is paid / refunded / checked on first controller resources | yes: `IsHumanPlayer` |
| `Buildings/FieldTrench/RTSFieldTrench.cpp:1438` | `RefundPiece` | `UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlay…` | piece is paid / refunded / checked on first controller resources | no; AI passes an empty cost |

**Enemy/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp:809` | `GetDamageCauser` | `return FRTS_Statics::GetRTSController(this);` | damage causer fallback = first controller | **no**: fallback when the enemy controller of `FiringPlayer` (2) is invalid (corrected in step 2) |

**Environment/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.cpp:32` | `UApartmentGarrisonRTSComponent` | `OwningPlayer = ApartmentGarrisonSelectable::PlayerOwner;` | garrison proxy always owned by slot 1 | constructor default |

**FactionSystem/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `FactionSystem/FactionFlags/FRTS_FactionFlags.cpp:19` | `SetupFactionFlagsForActorPrimitives` | `ERTSFaction Faction = FRTS_Statics::GetPlayerFaction(ActorToSet…` | flag atlas index from the one machine faction | no |

**Game/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Game/GameState/GameResourceManager/GameResourceManager.cpp:279` | `GetIsValidPlayerResourceManager` | `M_PlayerResourceManager = FRTS_Statics::GetPlayerResourceManage…` | drop-off storage registers with the first controller resources | no; one pointer for the world |

**GameUI/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp:748` | `StartFieldDefenseConstruction` | `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayF…` | moves slot 1 units off a build site, whoever builds | **no**; AI buildings carry trainers too |
| `GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp:1180` | `BeginPlay_InitPlayerResourceManager` | `M_PlayerResourceManager = FRTS_Statics::GetPlayerResourceManage…` | trainer pays from first controller resources | **no**; AI buildings carry trainers too |

**GlobalAbilitySystem/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/RadixiteNuke.cpp:908` | `GetDamageCauser` | `return FRTS_Statics::GetRTSController(this);` | damage causer = first controller | yes: `IsHumanPlayer` |
| `GlobalAbilitySystem/GlobalAbilities/Sonnengewehr/SonnengewehrBeam.cpp:665` | `GetDamageCauser` | `return FRTS_Statics::GetRTSController(this);` | damage causer = first controller | yes: `IsHumanPlayer` |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1230` | `CheckDoesPlayerHaveUnit` | `return IsValid(M_GameUnitManager.Get()->FindUnitForPlayer(UnitI…` | unit requirement checked against slot 1 units | yes: AI managers branch off before (`IsEnemyAbilityManager`) |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1238` | `CheckDoesPlayerHaveSquad` | `return M_GameUnitManager.Get()->GetHasPlayerSquadOfType(SquadSu…` | unit requirement checked against slot 1 units | yes: AI managers branch off before (`IsEnemyAbilityManager`) |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1244` | `CheckDoesPlayerHaveTank` | `return M_GameUnitManager.Get()->GetHasPlayerTankOfType(TankSubt…` | unit requirement checked against slot 1 units | yes: AI managers branch off before (`IsEnemyAbilityManager`) |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1250` | `CheckDoesPlayerHaveNomadic` | `return M_GameUnitManager.Get()->GetHasPlayerNomadicOfType(Nomad…` | unit requirement checked against slot 1 units | yes: AI managers branch off before (`IsEnemyAbilityManager`) |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1256` | `CheckDoesPlayerHaveBuildingExpansion` | `return M_GameUnitManager.Get()->GetHasPlayerBxpOfType(BuildingE…` | unit requirement checked against slot 1 units | yes: AI managers branch off before (`IsEnemyAbilityManager`) |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1262` | `CheckDoesPlayerHaveAircraft` | `return M_GameUnitManager.Get()->GetHasPlayerAircraftOfType(Airc…` | unit requirement checked against slot 1 units | yes: AI managers branch off before (`IsEnemyAbilityManager`) |

**Interfaces/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Interfaces/Commands.cpp:533` | `EnsureIsValidPlayerResourceManager` | `if (UPlayerResourceManager* PlayerResourceManager = FRTS_Static…` | unit pays ability costs from first controller resources | **no**; runs for AI units |
| `Interfaces/Commands.cpp:1812` | `InitAbilityArray` | `UnitCommandData->SetPlayerResourceManger(FRTS_Statics::GetPlaye…` | unit pays ability costs from first controller resources | **no**; runs for AI units |
| `Interfaces/Commands.cpp:2217` | `ResearchTechnology` | `UPlayerTechManager* PlayerTechManager = GetPlayerTechManagerFor…` | tech lookup for the unit owner returns first controller tech | **no**; runs for AI units |
| `Interfaces/Commands.cpp:3565` | `ExecuteResearchTechnologyCommand` | `UPlayerTechManager* PlayerTechManager = GetPlayerTechManagerFor…` | tech lookup for the unit owner returns first controller tech | **no**; runs for AI units |
| `Interfaces/Commands.cpp:4271` | `GetAreTechnologyRequirementsMet` | `UPlayerTechManager* PlayerTechManager = GetPlayerTechManagerFor…` | tech lookup for the unit owner returns first controller tech | **no**; runs for AI units |
| `Interfaces/Commands.cpp:4288` | `GetPlayerTechManagerForOwner` | `return FRTS_Statics::GetPlayerTechManager(OwnerActor);` | tech lookup for the unit owner returns first controller tech | **no**; runs for AI units |

**Missions/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Missions/MissionManager/MissionManager.cpp:473` | `ExecuteGlobalAbility` | `if (OwningPlayer == 1 && IsValid(PlayerController))` | abilities manager picked by owner == 1: first controller, else AI controller | is the branch itself (`OwningPlayer == 1`) |
| `Missions/MissionManager/MissionManager.cpp:475` | `ExecuteGlobalAbility` | `AbilitiesManager = PlayerController->GetGlobalAbilitiesManager(…` | abilities manager picked by owner == 1: first controller, else AI controller | is the branch itself (`OwningPlayer == 1`) |
| `Missions/MissionManager/MissionManager.cpp:479` | `ExecuteGlobalAbility` | `AbilitiesManager = EnemyController->GetGlobalAbilitiesManager();` | abilities manager picked by owner == 1: first controller, else AI controller | is the branch itself (`OwningPlayer == 1`) |

**PickupItems/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `PickupItems/Items/ResourcePickup/ResourcePickup.cpp:70` | `BeginPlay_CachePlayerResourceManager` | `M_PlayerResourceManager = FRTS_Statics::GetPlayerResourceManage…` | pickup credits first controller resources | **no** |

**Player/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Player/ConstructionPreview/CPPConstructionPreview.cpp:1011` | `CreateFieldDefenseStaticPreview` | `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayF…` | moves slot 1 units off a build site, whoever builds | n/a: on the controller |
| `Player/ConstructionPreview/CPPConstructionPreview.cpp:1198` | `CreateStaticMeshActor` | `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayF…` | moves slot 1 units off a build site, whoever builds | n/a: on the controller |
| `Player/ConstructionPreview/CPPConstructionPreview.cpp:1206` | `CreateStaticMeshActor` | `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayF…` | moves slot 1 units off a build site, whoever builds | n/a: on the controller |
| `Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.cpp:92` | `OnPrimaryClick` | `M_PreviewLine->StartConstruction(BarbedWirePlacementPrivate::Pl…` | new line is built for the issuing player | n/a: on the controller |
| `Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.cpp:111` | `OnPrimaryClick` | `M_PreviewTrench->StartConstruction({}, PlayerOwnedTeam, M_CostP…` | new line is built for the issuing player | n/a: on the controller |
| `Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.cpp:47` | `MoveOverlappingUnitsForPlayer1AwayFromConstruction` | `if (not IsOwnedByPlayer1MoveUnit(EachActor) \|\| EachActor == Nom…` | move the builder own units off the build site | is the filter itself |
| `Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.cpp:79` | `MoveOverlappingUnitsForPlayer1AwayFromConstruction` | `if (not IsOwnedByPlayer1MoveUnit(EachActor))` | move the builder own units off the build site | is the filter itself |
| `Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.cpp:101` | `MoveOverlappingUnitsForPlayer1AwayFromBounds` | `if (not IsValid(EachActor) \|\| not IsOwnedByPlayer1MoveUnit(Each…` | move the builder own units off the build site | is the filter itself |
| `Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.cpp:195` | `IsOwnedByPlayer1MoveUnit` | `return RTS->GetOwningPlayer() == 1;` | move the builder own units off the build site | is the filter itself |
| `Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.cpp:61` | `OnPrimaryClick` | `const UPlayerResourceManager* ResourceManager = PlayerControlle…` | placement pays directly from its controller resources | n/a: on the controller |
| `Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.cpp:170` | `FindTarget` | `Target.Refusal = Trench->GetModificationRefusalAtSlot(PieceInde…` | modification is checked and built for the issuing player | n/a: on the controller |
| `Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.cpp:195` | `EnsurePreview` | `M_Preview->InitTrenchModification(M_Type, RTSPlayers::HumanPlay…` | modification is checked and built for the issuing player | n/a: on the controller |
| `Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.cpp:237` | `SetAndPayForPosition` | `? PlayerController->GetPlayerResourceManager()` | placement pays directly from its controller resources | n/a: on the controller |
| `Player/PlayerResourceManager/PlayerResourceManager.cpp:914` | `GetIsValidPlayerController` | `M_PlayerController = FRTS_Statics::GetRTSController(this);` | manager looks up first controller instead of its owner | n/a: on the controller |
| `Player/PlayerTechManager/PlayerTechManager.cpp:473` | `ApplyTechnologyToCurrentUnits` | `GameUnitManager->ApplyTechToTanksOfPlayer(TechEffect, TankSubty…` | tech effect applied to units of slot 1 | n/a: on the controller |
| `Player/PlayerTechManager/PlayerTechManager.cpp:479` | `ApplyTechnologyToCurrentUnits` | `GameUnitManager->ApplyTechToNomadicsOfPlayer(TechEffect, Nomadi…` | tech effect applied to units of slot 1 | n/a: on the controller |
| `Player/PlayerTechManager/PlayerTechManager.cpp:485` | `ApplyTechnologyToCurrentUnits` | `GameUnitManager->ApplyTechToSquadsOfPlayer(TechEffect, SquadSub…` | tech effect applied to units of slot 1 | n/a: on the controller |
| `Player/PlayerTechManager/PlayerTechManager.cpp:491` | `ApplyTechnologyToCurrentUnits` | `GameUnitManager->ApplyTechToBuildingExpansionsOfPlayer(TechEffe…` | tech effect applied to units of slot 1 | n/a: on the controller |
| `Player/PlayerTechManager/PlayerTechManager.cpp:497` | `ApplyTechnologyToCurrentUnits` | `GameUnitManager->ApplyTechToAircraftOfPlayer(TechEffect, Aircra…` | tech effect applied to units of slot 1 | n/a: on the controller |
| `Player/SellMode/RTSSellRules.cpp:126` | `ComputeStorageOverflow` | `const UPlayerResourceManager* ResourceManager = FRTS_Statics::G…` | refund / storage check on the seller resources | is the gate itself |
| `Player/SellMode/RTSSellRules.cpp:407` | `QuoteTrenchPiece` | `if (not FRTSPlayers::IsHumanPlayer(Trench.GetOwningPlayer()))` | may sell only what the selling player owns | is the gate itself |
| `Player/SellMode/RTSSellRules.cpp:554` | `MakeQuote` | `\|\| not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerO…` | may sell only what the selling player owns | is the gate itself |
| `Player/SellMode/RTSSellRules.cpp:591` | `ExecuteSale` | `if (UPlayerResourceManager* const ResourceManager = FRTS_Static…` | refund / storage check on the seller resources | is the gate itself |
| `Player/SellMode/RTSSellRules.cpp:629` | `ExecuteSale` | `if (UPlayerResourceManager* const ResourceManager = FRTS_Static…` | refund / storage check on the seller resources | is the gate itself |

**Requirement/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Requirement/TechRequirement/TechRequirement.cpp:37` | `CheckIsRequirementMet` | `if (const UPlayerTechManager* PlayerTechManager = FRTS_Statics:…` | tech requirement of a trainer reads first controller tech | **no** |
| `Requirement/UnitRequirement/UnitRequirement.cpp:29` | `CheckIsRequirementMet` | `return RTSFunctionLibrary::RTSIsValid(GameUnitManager->FindUnit…` | unit requirement of a trainer checks slot 1 units | **no** |

**Resources/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Resources/Harvester/Harvester.cpp:383` | `SetupPlayerResourceManagerReference` | `APlayerController* PlayerController = UGameplayStatics::GetPlay…` | harvester binds to first controller resources | yes: `GetIsOwnedByHumanPlayer` |
| `Resources/Harvester/Harvester.cpp:401` | `SetupPlayerResourceManagerReference` | `M_PlayerResourceManager = CPPController->GetPlayerResourceManag…` | harvester binds to first controller resources | yes: `GetIsOwnedByHumanPlayer` |
| `Resources/ResourceDropOff/ResourceDropOff.cpp:364` | `BeginPlay` | `Cast<ACPPController>(UGameplayStatics::GetPlayerController(this…` | drop-off binds to first controller resources | yes: `GetIsOwnedByHumanPlayer` |
| `Resources/ResourceDropOff/ResourceDropOff.cpp:367` | `BeginPlay` | `M_PlayerResourceManager = NewPlayerController->GetPlayerResourc…` | drop-off binds to first controller resources | yes: `GetIsOwnedByHumanPlayer` |
| `Resources/ResourceDropOff/ResourceDropOff.cpp:654` | `GetHumanPlayerResourceManager` | `M_PlayerResourceManager = FRTS_Statics::GetPlayerResourceManage…` | drop-off binds to first controller resources | yes: `GetIsOwnedByHumanPlayer` |

**RTSComponents/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `RTSComponents/RTSComponent.cpp:555` | `OnTankInitializedLookingForUpgrades` | `if (UPlayerTechManager* PlayerTechManager = FRTS_Statics::GetPl…` | new unit applies first controller researched tech | yes: `!= PlayerTechOwnerIndex` |
| `RTSComponents/RTSComponent.cpp:568` | `OnNomadicInitializedLookingForUpgrades` | `if (UPlayerTechManager* PlayerTechManager = FRTS_Statics::GetPl…` | new unit applies first controller researched tech | yes: `!= PlayerTechOwnerIndex` |
| `RTSComponents/RTSComponent.cpp:581` | `OnSquadInitializedLookingForUpgrades` | `if (UPlayerTechManager* PlayerTechManager = FRTS_Statics::GetPl…` | new unit applies first controller researched tech | yes: `!= PlayerTechOwnerIndex` |
| `RTSComponents/RTSComponent.cpp:594` | `OnBuildingExpansionInitializedLookingForUpgrades` | `if (UPlayerTechManager* PlayerTechManager = FRTS_Statics::GetPl…` | new unit applies first controller researched tech | yes: `!= PlayerTechOwnerIndex` |
| `RTSComponents/RTSComponent.cpp:607` | `OnAircraftInitializedLookingForUpgrades` | `if (UPlayerTechManager* PlayerTechManager = FRTS_Statics::GetPl…` | new unit applies first controller researched tech | yes: `!= PlayerTechOwnerIndex` |
| `RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.cpp:60` | `BeginPlay` | `M_DamageCauserController = FRTS_Statics::GetRTSController(this);` | damage causer = first controller | yes: `IsHumanPlayer` |
| `RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.cpp:75` | `RefreshOwnerReferences` | `M_PlayerTechManager = FRTS_Statics::GetPlayerTechManager(this);` | research ability binds to first controller tech | **no** |
| `RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.cpp:80` | `BeginPlay_SetActiveTechAbilityForFaction` | `ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFaction(this…` | research set chosen by the one machine faction | **no** |
| `RTSComponents/ResourceConverter/ResourceConverterComponent.cpp:894` | `Init_SetupResourceAndPoolManagers` | `M_PlayerResourceManager = FRTS_Statics::GetPlayerResourceManage…` | converter binds to first controller resources | yes: `PlayerId != 1` |

**Scavenging/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Scavenging/ScavengeObject/ScavengableObject.cpp:487` | `RandomRewardPlayer` | `UPlayerResourceManager* PlayerResourceManager = PlayerControlle…` | scavenge reward goes to first controller resources | **no** |
| `Scavenging/ScavengeObject/ScavengableObject.cpp:694` | `GetIsValidPlayerController` | `M_PlayerController = Cast<ACPPController>(World->GetFirstPlayer…` | scavenge reward goes to first controller resources | **no** |

**SupplyPoints/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `SupplyPoints/SupplyPoint.cpp:489` | `GetMiniMapIconOfHolder` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | holder icon / flag from the one machine faction | yes: `== PlayerOwner` |
| `SupplyPoints/SupplyPoint.cpp:526` | `ApplyFlagFaction` | `FRTS_Statics::GetPlayerFaction(this))` | holder icon / flag from the one machine faction | yes: `== PlayerOwner` |
| `SupplyPoints/SupplyPointSubsystem.cpp:242` | `LoadSupplyTruckClass` | `Settings->SupplyTruckClassPerFaction.Find(FRTS_Statics::GetPlay…` | truck class from the one machine faction | yes: `== PlayerOwner` (here or in the caller) |
| `SupplyPoints/SupplyPointSubsystem.cpp:338` | `GetPlayerBaseTransform` | `ANomadicVehicle* PlayerHq = FRTS_Statics::GetPlayerHq(this);` | truck base = first controller HQ | yes: `== PlayerOwner` (here or in the caller) |
| `SupplyPoints/SupplyPointSubsystem.cpp:366` | `DeliverCargo` | `UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlay…` | truck cargo credited to first controller resources | yes: `== PlayerOwner` (here or in the caller) |

**TechTree/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `TechTree/TechItem/TechItem.cpp:78` | `GetIsValidPlayerResourceManager` | `if (UPlayerResourceManager* NewResourceManager = FRTS_Statics::…` | tech widget pays and starts research on first controller managers | n/a: local widget |
| `TechTree/TechItem/TechItem.cpp:94` | `GetIsValidPlayerTechManager` | `if (UPlayerTechManager* NewTechManager = FRTS_Statics::GetPlaye…` | tech widget pays and starts research on first controller managers | n/a: local widget |

**Units/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Units/Aircraft/VTOLDropship/VTOLDropshipAircraft.cpp:362` | `DeliverResources` | `UPlayerResourceManager* PlayerResourceManager = FRTS_Statics::G…` | dropship cargo credited to first controller resources | **no** |
| `Units/Squads/Reinforcement/SquadReinforcementComponent.cpp:456` | `TryGetResourceManager` | `OutManager = FRTS_Statics::GetPlayerResourceManager(this);` | reinforcement paid from first controller resources | **no** |
| `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp:492` | `BeginPlay` | `if (UPlayerBuildRadiusManager* PlayerBuildRadiusManager = FRTS_…` | build radius registers with first controller manager | **no**; runs for AI trucks |
| `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp:528` | `BeginDestroy` | `if (UPlayerBuildRadiusManager* PlayerBuildRadiusManager = FRTS_…` | build radius registers with first controller manager | **no**; runs for AI trucks |
| `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp:745` | `StartBuildingConstruction` | `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1AwayF…` | moves slot 1 units off a build site, whoever builds | **no**; runs for AI trucks |

**Weapons/**

| file:line | function | expression | used for | gate today |
| --- | --- | --- | --- | --- |
| `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp:1437` | `GetShouldShowFieldKitMesh` | `const UPlayerTechManager* PlayerTechManager = FRTS_Statics::Get…` | field kit mesh reads first controller tech | yes: `!= PlayerTechOwnerIndex` |

### 3.2 HUMAN (133)

The site asks "is this slot driven by a person" (has resources, tech, abilities, a power grid), or the reverse "is this slot driven by an AI controller". Many of these are the gate in front of an OWNER lookup.

**Buildings/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1572` | `InitFieldDefenseTrainer` | `\|\| not IsValid(RTSComponent) \|\| not FRTSPlayers::IsHumanPlayer(…` | field defence trainer only for a human owner |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1636` | `ApplyFieldDefenseDiscount` | `if (not GetIsValidRTSComponent() \|\| not FRTSPlayers::IsHumanPla…` | discount registered in one global "player" multiplier |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1676` | `ApplyGlobalAbilityCooldownBonus` | `if (not GetIsValidRTSComponent() \|\| not FRTSPlayers::IsHumanPla…` | cooldown bonus only for a human owner |
| `Buildings/EnergyComponent/EnergyComp.cpp:37` | `GetIsOwnedByHumanPlayer` | `return OwningPlayer == INDEX_NONE \|\| FRTSPlayers::IsHumanPlayer…` | only a human owner has a power grid |
| `Buildings/EnergyComponent/EnergyComp.cpp:44` | `SyncHumanGridRegistration` | `const bool bShouldBeOnHumanGrid = bM_IsEnabled && GetIsOwnedByH…` | only a human owner has a power grid |
| `Buildings/EnergyComponent/EnergyComp.cpp:82` | `OnOwnerOwningPlayerChanged` | `if (GetIsOwnedByHumanPlayer() \|\| not bM_IsLowEnergy)` | only a human owner has a power grid |
| `Buildings/EnergyComponent/EnergyComp.cpp:245` | `BeginPlay_CheckInitialLowEnergyState` | `if (not GetIsOwnedByHumanPlayer())` | only a human owner has a power grid |
| `Buildings/FieldTrench/RTSFieldTrench.cpp:304` | `OfferEndCapsAsAnchors` | `if (not FRTSPlayers::IsHumanPlayer(M_OwningPlayer) \|\| IsValid(M…` | anchors and piece sale exist only for player 1 trenches |
| `Buildings/FieldTrench/RTSFieldTrench.cpp:456` | `PlanPieceSale` | `if (not M_Pieces.IsValidIndex(PieceIndex) \|\| not FRTSPlayers::I…` | anchors and piece sale exist only for player 1 trenches |
| `Buildings/FieldTrench/Modifications/RTSTrenchModification.cpp:660` | `RequestOperatorForPiece` | `if (not FRTSPlayers::IsHumanPlayer(M_OwningPlayer))` | AI-owned position calls idle infantry itself |

**Enemy/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Enemy/Skirmish/SkirmishEnemyController.cpp:429` | `ConfigureSkirmishPlayer` | `if (HasActorBegunPlay() \|\| Player < RTSPlayers::FirstAIPlayer \|…` | AI controller only accepts slots 2..4 |
| `Enemy/StrategicAI/Component/EnemyStrategicAIComponent.cpp:209` | `RegisterDroppedUnitWithBlackboardWhenReady` | `if (not IsValid(RTSComponent) \|\| FRTSPlayers::IsHumanPlayer(RTS…` | dropped unit of slot 1 is not handed to the AI |

**Environment/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Environment/BuriedVehicle/BuriedVehicleSite.cpp:245` | `GetRecoveringPlayerOrHuman` | `return RTSPlayers::HumanPlayer;` | error fallback: recovered vehicle goes to slot 1 |
| `Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.cpp:253` | `OnSoldierCoverSocketChanged` | `if (not IsValid(SoldierRTSComponent) \|\| SoldierRTSComponent->Ge…` | only slot 1 soldiers make the building selectable |
| `Environment/OreHeapStation/OreHeapStation.cpp:170` | `OnStationCaptured` | `if (FRTSPlayers::IsHumanPlayer(Player))` | drop-off and vision only for a human holder |

**Game/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Game/GameState/CPPGameState.cpp:848` | `SetupNomadicTrainingOptionsForFaction` | `const ERTSFaction PlayerFaction = GameInstance->GetPlayerFactio…` | training options built for the one player faction |
| `Game/GameState/GameResourceManager/GameResourceManager.cpp:72` | `RegisterResourceDropOff` | `if (OwningPlayer == HumanPlayer)` | only player 1 drop-offs add storage |
| `Game/GameState/GameResourceManager/GameResourceManager.cpp:84` | `RegisterResourceDropOff` | `if (RegisteredOwner == HumanPlayer && OwningPlayer == HumanPlay…` | only player 1 drop-offs add storage |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:220` | `GetHasAnyAIPlayerUnitOfType` | `for (int32 Player = RTSPlayers::FirstAIPlayer; Player <= RTSPla…` | "any AI has unit": assumes AI = slots 2..4 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:1558` | `GetHasPlayerTankOfType` | `return GetHasTankOfTypeForPlayer(RTSPlayers::HumanPlayer, TankS…` | "the player has unit X" query fixed to slot 1 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:1563` | `GetHasPlayerSquadOfType` | `return GetHasSquadOfTypeForPlayer(RTSPlayers::HumanPlayer, Squa…` | "the player has unit X" query fixed to slot 1 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:1568` | `GetHasPlayerNomadicOfType` | `return GetHasNomadicOfTypeForPlayer(RTSPlayers::HumanPlayer, No…` | "the player has unit X" query fixed to slot 1 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:1573` | `GetHasPlayerBxpOfType` | `return GetHasBxpOfTypeForPlayer(RTSPlayers::HumanPlayer, BxpSub…` | "the player has unit X" query fixed to slot 1 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:1578` | `GetHasPlayerAircraftOfType` | `return GetHasAircraftOfTypeForPlayer(RTSPlayers::HumanPlayer, A…` | "the player has unit X" query fixed to slot 1 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:1831` | `GetPlayerCommandVehicle` | `for (ATankMaster* EachTank : GetUnitsOfPlayer(RTSPlayers::Human…` | "the player has unit X" query fixed to slot 1 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp:1864` | `GetPlayerHQ` | `for (ATankMaster* EachPlayerTank : GetUnitsOfPlayer(RTSPlayers:…` | "the player has unit X" query fixed to slot 1 |

**GlobalAbilitySystem/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `GlobalAbilitySystem/GlobalAbilities/GlobalAbility.cpp:85` | `TryStartClickedExecution` | `if (IsOwnedByPlayer() && not M_GlobalAbilitiesManager.Get()->Tr…` | only a human pays ability costs |
| `GlobalAbilitySystem/GlobalAbilities/GlobalAbility.cpp:96` | `BroadcastPlayerAbilityAimed` | `if (not IsOwnedByPlayer() \|\| not M_GlobalAbilitiesManager.IsVal…` | aim event that skirmish AI perception listens to |
| `GlobalAbilitySystem/GlobalAbilities/GlobalAbility.cpp:347` | `IsBlockedByCosts` | `if (not IsOwnedByPlayer())` | only a human pays ability costs |
| `GlobalAbilitySystem/GlobalAbilities/Paratroopers/GA_Paratroopers.cpp:1060` | `ReleaseSquad` | `if (GetOwningPlayer() == ParatroopersConstants::PlayerOwner)` | squad of an AI owner goes to its AI controller |
| `GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/RadixiteNuke.cpp:906` | `GetDamageCauser` | `if (FRTSPlayers::IsHumanPlayer(M_OwningPlayer))` | human owner: damage causer is the player controller |
| `GlobalAbilitySystem/GlobalAbilities/Sonnengewehr/SonnengewehrBeam.cpp:663` | `GetDamageCauser` | `if (FRTSPlayers::IsHumanPlayer(M_OwningPlayer))` | human owner: damage causer is the player controller |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:173` | `GetAreResourceCostsDisabled` | `return IsPlayerAbilityManager() && M_PlayerMissionSettings.bDis…` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:178` | `GetIsAbilityTierHiddenForPlayer` | `if (not IsPlayerAbilityManager() \|\| not IsValid(AbilityTemplate…` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:194` | `QueryRequirementForAbility` | `if (IsPlayerAbilityManager())` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:210` | `QueryTierAllowedForAbility` | `if (IsEnemyAbilityManager())` | AI manager branch: no costs, own requirement and cooldown path |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:231` | `QueryUnitRequirementForAbility` | `if (IsEnemyAbilityManager())` | AI manager branch: no costs, own requirement and cooldown path |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:266` | `QueryTechnologyRequirementForAbility` | `if (IsEnemyAbilityManager())` | AI manager branch: no costs, own requirement and cooldown path |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:291` | `QueryCostsForAbility` | `if (IsEnemyAbilityManager())` | AI manager branch: no costs, own requirement and cooldown path |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:389` | `GetMissingResourcesForAbility` | `if (not IsValid(Ability) \|\| not IsPlayerAbilityManager() \|\| Get…` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:749` | `StartCooldownTimer` | `if (not IsEnemyAbilityManager())` | AI manager branch: no costs, own requirement and cooldown path |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:927` | `GrantMissionGlobalAbility` | `if (not IsPlayerAbilityManager() \|\| Grant.Ability == EGlobalAbi…` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1074` | `OnAbilityFinishedExecuting` | `if (IsPlayerAbilityManager())` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1081` | `OnAbilityFinishedExecuting` | `if (IsPlayerAbilityManager())` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1312` | `GetAvailableEnemyGlobalAbilities` | `if (not IsEnemyAbilityManager())` | AI manager branch: no costs, own requirement and cooldown path |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1335` | `TryExecuteAbilityAtLocation` | `if (IsPlayerAbilityManager() && not TryPayForAbility(Ability))` | costs, mission grants, charges, tier lock for a human |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1342` | `TryExecuteAbilityAtLocation` | `if (IsEnemyAbilityManager())` | AI manager branch: no costs, own requirement and cooldown path |

**Missions/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Missions/DirectionFinding/DirectionFindingManager.cpp:217` | `GetIsStationHeldByPlayer` | `return Stations[StationIndex]->GetOwningPlayer() == RTSPlayers:…` | station counts as held when slot 1 owns it |
| `Missions/DirectionFinding/DirectionFindingManager.cpp:518` | `ApplyStationOwner` | `const bool bHeld = Stations[StationIndex]->GetOwningPlayer() ==…` | station counts as held when slot 1 owns it |
| `Missions/MissionManager/MissionManager.cpp:517` | `StartCommandVehicleWarningSystem` | `ATankMaster* CommandVehicle = GameUnitManager->GetPlayerCommand…` | defeat / warning checks on slot 1 units (HQ, command vehicle, lost all units) |
| `Missions/MissionManager/MissionManager.cpp:1639` | `GetHasPlayerUnitsForLostAllUnitsCheck` | `return GameUnitManager->GetHasPlayerSquadOfType(LostAllUnitsChe…` | defeat / warning checks on slot 1 units (HQ, command vehicle, lost all units) |
| `Missions/MissionManager/MissionManager.cpp:1641` | `GetHasPlayerUnitsForLostAllUnitsCheck` | `return GameUnitManager->GetHasPlayerTankOfType(LostAllUnitsChec…` | defeat / warning checks on slot 1 units (HQ, command vehicle, lost all units) |
| `Missions/MissionManager/MissionManager.cpp:1643` | `GetHasPlayerUnitsForLostAllUnitsCheck` | `return GameUnitManager->GetHasPlayerNomadicOfType(LostAllUnitsC…` | defeat / warning checks on slot 1 units (HQ, command vehicle, lost all units) |
| `Missions/MissionManager/MissionManager.cpp:1685` | `TryGetLostAllUnitsLocationByType` | `LocationActor = GameUnitManager->GetPlayerCommandVehicle();` | defeat / warning checks on slot 1 units (HQ, command vehicle, lost all units) |
| `Missions/MissionManager/MissionManager.cpp:1688` | `TryGetLostAllUnitsLocationByType` | `LocationActor = GameUnitManager->GetPlayerHQ();` | defeat / warning checks on slot 1 units (HQ, command vehicle, lost all units) |
| `Missions/MissionManager/MissionManager.cpp:2050` | `SetFactionAndCampaignGenerationSettingsWithGameInstance` | `if (GameInstance->GetPlayerFaction() == ERTSFaction::NotInitial…` | the one player faction of this machine |
| `Missions/MissionManager/MissionManager.cpp:2059` | `SetFactionAndCampaignGenerationSettingsWithGameInstance` | `M_PlayerFaction = GameInstance->GetPlayerFaction();` | the one player faction of this machine |

**PickupItems/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `PickupItems/Items/ResourcePickup/ResourcePickup.cpp:107` | `OnTriggerBeginOverlap` | `if (RTSComponent->GetOwningPlayer() != 1)` | only slot 1 units can pick up |

**Player/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Player/SellMode/RTSSellRules.cpp:82` | `AddDropOffRemoval` | `if (not DropOff.GetIsOwnedByHumanPlayer())` | storage change counts only human drop-offs |
| `Player/SellMode/RTSSellRules.cpp:100` | `AddExpansionStorageRemoval` | `if (not IsValid(DropOff) \|\| not DropOff->GetIsOwnedByHumanPlaye…` | storage change counts only human drop-offs |
| `Player/StartGameProfileManager/PlayerProfileLoader.cpp:176` | `GetSkirmishStartingUnits` | `&& GameInstance->GetPlayerFaction() == ERTSFaction::GerStrikeDi…` | profile (faction, tech, resource cards) applied to the one player |
| `Player/StartGameProfileManager/PlayerProfileLoader.cpp:436` | `ApplyTechnologies` | `UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechMa…` | profile (faction, tech, resource cards) applied to the one player |
| `Player/StartGameProfileManager/PlayerProfileLoader.cpp:471` | `ApplyResourceCards` | `UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlay…` | profile (faction, tech, resource cards) applied to the one player |

**Resources/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Resources/Harvester/Harvester.cpp:379` | `SetupPlayerResourceManagerReference` | `if (not GetIsOwnedByHumanPlayer())` | only a human harvester binds to player resources |
| `Resources/Harvester/Harvester.cpp:2276` | `GetOwningPlayer` | `return HarvesterAutonomousPrivate::HumanPlayer;` | harvester without RTS component counts as slot 1 |
| `Resources/Harvester/Harvester.cpp:2287` | `GetIsOwnedByHumanPlayer` | `\|\| OwnerRTSComponent->GetOwningPlayer() == HarvesterAutonomousP…` | harvester without RTS component counts as slot 1 |
| `Resources/ResourceDropOff/ResourceDropOff.cpp:369` | `BeginPlay` | `if (GetIsOwnedByHumanPlayer())` | only a human drop-off credits player resources |
| `Resources/ResourceDropOff/ResourceDropOff.cpp:648` | `GetHumanPlayerResourceManager` | `if (not GetIsOwnedByHumanPlayer())` | only a human drop-off credits player resources |

**RTSComponents/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `RTSComponents/RTSComponent.cpp:462` | `UpdateTacticalAIForOwner` | `const bool bOwnerNeedsTacticalAI = not FRTSPlayers::IsHumanPlay…` | tactical AI for every owner that is not slot 1 |
| `RTSComponents/RTSComponent.cpp:483` | `DetermineCreateTacticalAI` | `if (FRTSPlayers::IsHumanPlayer(OwningPlayer))` | tactical AI for every owner that is not slot 1 |
| `RTSComponents/RTSComponent.cpp:550` | `OnTankInitializedLookingForUpgrades` | `if (OwningPlayer != UPlayerTechManager::PlayerTechOwnerIndex \|\|…` | only slot 1 units look for researched upgrades |
| `RTSComponents/RTSComponent.cpp:563` | `OnNomadicInitializedLookingForUpgrades` | `if (OwningPlayer != UPlayerTechManager::PlayerTechOwnerIndex \|\|…` | only slot 1 units look for researched upgrades |
| `RTSComponents/RTSComponent.cpp:576` | `OnSquadInitializedLookingForUpgrades` | `if (bSkipTechnologyUpgrades \|\| OwningPlayer != UPlayerTechManag…` | only slot 1 units look for researched upgrades |
| `RTSComponents/RTSComponent.cpp:589` | `OnBuildingExpansionInitializedLookingForUpgrades` | `if (OwningPlayer != UPlayerTechManager::PlayerTechOwnerIndex \|\|…` | only slot 1 units look for researched upgrades |
| `RTSComponents/RTSComponent.cpp:602` | `OnAircraftInitializedLookingForUpgrades` | `if (OwningPlayer != UPlayerTechManager::PlayerTechOwnerIndex \|\|…` | only slot 1 units look for researched upgrades |
| `RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.cpp:58` | `BeginPlay` | `if (FRTSPlayers::IsHumanPlayer(OwningPlayer))` | human mine: damage causer is the player controller |
| `RTSComponents/ResourceConverter/ResourceConverterComponent.cpp:72` | `InitResourceConverter` | `if (PlayerId != 1)` | converter only runs for slot 1 |
| `RTSComponents/ResourceConverter/ResourceConverterComponent.cpp:607` | `OnResourceTick` | `if (PlayerId != 1)` | converter only runs for slot 1 |

**Scavenging/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Scavenging/AutoScavengeTrigger/AutoScavengeTriggerComponent.cpp:100` | `OnTriggerBeginOverlap` | `if (not IsValid(RTSComponent) \|\| RTSComponent->GetOwningPlayer(…` | only slot 1 scavengers auto-scavenge |

**Skirmish/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Skirmish/SkirmishMapDefinition.cpp:37` | `MakeDefaultSetup` | `Slot.Occupant = Index == 0 ? ESkirmishSlotOccupant::Human : ESk…` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishMatchSubsystem.cpp:197` | `MoveHumanStart` | `return Player.bIsHuman;` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishMatchSubsystem.cpp:260` | `ReplaceAIControllers` | `if (Player.bIsHuman)` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishOutcomeSubsystem.cpp:142` | `StartWatchingResolvedPlayers` | `Setup.bIsHuman = Player.bIsHuman;` | defeat / victory rules for the one human slot |
| `Skirmish/SkirmishOutcomeSubsystem.cpp:154` | `StartWatching` | `if (not Players.ContainsByPredicate([](const FSkirmishOutcomePl…` | defeat / victory rules for the one human slot |
| `Skirmish/SkirmishOutcomeSubsystem.cpp:164` | `StartWatching` | `Setup.Player, Setup.Team, Setup.bIsHuman ? 1 : 0);` | defeat / victory rules for the one human slot |
| `Skirmish/SkirmishOutcomeSubsystem.cpp:328` | `KnockOut` | `Watched.Setup.Player, Watched.Setup.Team, Watched.Setup.bIsHuma…` | defeat / victory rules for the one human slot |
| `Skirmish/SkirmishOutcomeSubsystem.cpp:331` | `KnockOut` | `if (not Watched.Setup.bIsHuman)` | defeat / victory rules for the one human slot |
| `Skirmish/SkirmishOutcomeSubsystem.cpp:360` | `EvaluateMatchEnd` | `return Watched.Setup.bIsHuman;` | defeat / victory rules for the one human slot |
| `Skirmish/SkirmishSetupTypes.cpp:52` | `GetHumanSlotIndex` | `return Slot.Occupant == ESkirmishSlotOccupant::Human;` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishSetupTypes.cpp:65` | `Resolve` | `Humans += Slot.Occupant == ESkirmishSlotOccupant::Human ? 1 : 0;` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishSetupTypes.cpp:118` | `Resolve` | `int32 NextAIPlayer = RTSPlayers::FirstAIPlayer;` | the human gets slot 1, AI slots count up from 2 |
| `Skirmish/SkirmishSetupTypes.cpp:121` | `Resolve` | `const ESkirmishSlotOccupant Wanted = Pass == 0 ? ESkirmishSlotO…` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishSetupTypes.cpp:131` | `Resolve` | `Player.bIsHuman = Pass == 0;` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishSetupTypes.cpp:132` | `Resolve` | `Player.Player = Player.bIsHuman ? RTSPlayers::HumanPlayer : Nex…` | the human gets slot 1, AI slots count up from 2 |
| `Skirmish/SkirmishSetupTypes.cpp:135` | `Resolve` | `if (not Player.bIsHuman)` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishSetupTypes.cpp:187` | `GetMatchLabel` | `Side->bHasHuman \|= Player.bIsHuman;` | skirmish setup: exactly one human slot |
| `Skirmish/SkirmishSetupTypes.cpp:317` | `GetOccupantName` | `case ESkirmishSlotOccupant::Human: return LOCTEXT("OccupantHuma…` | skirmish setup: exactly one human slot |

**SupplyPoints/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `SupplyPoints/SupplyPoint.cpp:236` | `UpdateCapture` | `and SinglePlayerPresent != SupplyPointConstants::PlayerOwner;` | capture rules treat slot 1 as "the player" |
| `SupplyPoints/SupplyPoint.cpp:255` | `UpdateCapture` | `const bool bIsPlayerFlagUp = M_CaptureState.ProgressPlayer == S…` | capture rules treat slot 1 as "the player" |
| `SupplyPoints/SupplyPoint.cpp:257` | `UpdateCapture` | `const bool bIsPlayerCapturing = not bIsStalled and SinglePlayer…` | capture rules treat slot 1 as "the player" |
| `SupplyPoints/SupplyPointSubsystem.cpp:163` | `OnSupplyPointOwnerChanged` | `if (NewOwner != SupplyPointConstants::PlayerOwner and not GetSu…` | slot 1 uses HQ, faction truck and player resources |
| `SupplyPoints/SupplyPointSubsystem.cpp:239` | `LoadSupplyTruckClass` | `if (OwningPlayer == SupplyPointConstants::PlayerOwner)` | slot 1 uses HQ, faction truck and player resources |
| `SupplyPoints/SupplyPointSubsystem.cpp:328` | `GetSupplyBaseTransform` | `if (OwningPlayer == SupplyPointConstants::PlayerOwner)` | slot 1 uses HQ, faction truck and player resources |
| `SupplyPoints/SupplyPointSubsystem.cpp:361` | `DeliverCargo` | `if (OwningPlayer != SupplyPointConstants::PlayerOwner)` | slot 1 uses HQ, faction truck and player resources |

**Units/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Units/Aircraft/AircraftMaster/AAircraftMaster.cpp:3937` | `AircraftDrop_GetEnemyStrategicAIComponent` | `if (M_AircraftDropRequest.OwningPlayer == 1)` | dropped units of an AI owner go to its AI controller |
| `Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.cpp:1958` | `FinishRun` | `if (FRTSPlayers::IsAIPlayer(Run.Request.OwningPlayer))` | escaped crew of an AI owner goes to its AI controller |

**Utils/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Utils/RTSBlueprintFunctionLibrary.cpp:192` | `GetPlayerFactionFromGameInst` | `return GameInstance->GetPlayerFaction();` | Blueprint wrapper: the one player faction of this machine |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1566` | `GetPlayerGerCommandVehicle` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1581` | `GetPlayerSpecialArmoredCar` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1596` | `GetPlayerGerArmored_Transport_251_Or_250` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1611` | `GetPlayerArmoredCarTankDestroyer_251_75mm_250_37mm` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1627` | `GetPlayerLightMediumTank_PZIII_J_Or_PZIV_F1` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1642` | `GetPlayerTankDestroyerOrRail_PzjagerL_Or_PZ38Rail` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1657` | `GetGerPlayerMediumTank_IIIM_Or_PZIV_Rail` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1672` | `GetGerPlayerMediumTank_38Rockets_PZIVRockets` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1693` | `GetPlayerGerPanzerIIIAAOrRail38T` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1713` | `GetPlayerGerJaguarOrPanzerIVG` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1728` | `GetPlayerGerMediumTankDestroyer_StugIII_OrMarder` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1743` | `GetPlayerPuma_Or_Flakvierling` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1758` | `GetPlayerPanzerII_F_Or_PanzerII_Luchs` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1773` | `GetPlayerHetzer_Or_JagdpanzerIV` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1788` | `GetPlayerSdkfz234_75mm_Or_PanzerI_Bison_150mm` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1803` | `GetPlayerWespe_Or_Brummbar` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1818` | `GetPlayerFlak88_Or_PanzerIV_Rail` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1833` | `GetPlayerLightTankDestroyer_PZjager_PzJagerLaser` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1848` | `GetPlayerHeavyTank_Tiger_Panther` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:1863` | `GetPlayerAdvancedHeavyTank_TigerII_PantherII` | `const ERTSFaction PlayerFaction = FRTS_Statics::GetPlayerFactio…` | unit picker by the one player faction (use inferred from names) |
| `Utils/RTSBlueprintFunctionLibrary.cpp:2023` | `GetPlayerCommandVehicle` | `return UnitManager->GetPlayerCommandVehicle();` | Blueprint wrapper of a slot 1 unit query |
| `Utils/RTSBlueprintFunctionLibrary.cpp:2033` | `GetPlayerHQ` | `return UnitManager->GetPlayerHQ();` | Blueprint wrapper of a slot 1 unit query |
| `Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.cpp:26` | `GetEnemyController` | `if (AEnemyController* FirstAIPlayerController = GetEnemyControl…` | AI controllers assumed on slots 2..4 |
| `Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.cpp:31` | `GetEnemyController` | `for (int32 Player = RTSPlayers::FirstAIPlayer + 1; Player <= RT…` | AI controllers assumed on slots 2..4 |
| `Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.cpp:53` | `GetAllEnemyControllers` | `for (int32 Player = RTSPlayers::FirstAIPlayer; Player <= RTSPla…` | AI controllers assumed on slots 2..4 |

**Weapons/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp:1433` | `GetShouldShowFieldKitMesh` | `if (M_OwningSquadUnit->GetOwningPlayer() != UPlayerTechManager:…` | field kit mesh only for slot 1 soldiers |

### 3.3 TABLE (41)

The site picks the player data table or the enemy data table (stats, costs, upgrades, faction look).

**Buildings/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1210` | `GetBxpData` | `const bool bOwnedByPlayer = FRTSPlayers::IsHumanPlayer(RTSCompo…` | player vs enemy BXP data table |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1212` | `GetBxpData` | `? RTSGameState->GetPlayerBxpData(BxpSubType, BxpRequesting)` | player vs enemy BXP data table |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1213` | `GetBxpData` | `: RTSGameState->GetEnemyBxpData(BxpSubType, BxpRequesting);` | player vs enemy BXP data table |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1648` | `ApplyFieldDefenseDiscount` | `GameState->RegisterPlayerFieldDefenseCostMlt(this, M_FieldDefen…` | one global "player" field defence price multiplier |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:2466` | `PostInit_SetupAbilities` | `if (FRTSPlayers::IsHumanPlayer(RTSComp->GetOwningPlayer()))` | player vs enemy BXP data table |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:2468` | `PostInit_SetupAbilities` | `const FBxpData BxpData = FRTS_Statics::BP_GetPlayerBxpData(MyBx…` | player vs enemy BXP data table |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:2474` | `PostInit_SetupAbilities` | `const FBxpData BxpData = FRTS_Statics::BP_GetEnemyBxpData(MyBxp…` | player vs enemy BXP data table |

**FactionSystem/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `FactionSystem/FactionFlags/FRTS_FactionFlags.cpp:70` | `GetPrimitiveDataFlagIndexForFaction` | `if (OwningPlayer != 1)` | owner != 1 always gets the Soviet flag |

**Game/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Game/GameState/CPPGameState.cpp:154` | `GetWeaponDataOfPlayer` | `if (PlayerOwningWeapon == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:177` | `UpgradeWeaponDataForPlayer` | `if (PlayerOwningWeapon == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:197` | `GetTankDataOfPlayer` | `if (PlayerOwningTank == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:222` | `GetStandaloneTurretDataOfPlayer` | `PlayerOwningTurret == PlayerOwnerIndex` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:239` | `UpgradeTankDataForPlayer` | `if (PlayerOwningTank == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:259` | `GetNomadicDataOfPlayer` | `if (PlayerOwningNomadic == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:280` | `GetSquadDataOfPlayer` | `if (PlayerOwningSquad == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:301` | `GetDigInDataOfPlayer` | `if (PlayerOwningDigIn == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:323` | `GetAttachedRocketDataOfPlayer` | `if (PlayerOwningRocket == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:352` | `GetPlayerBxpData` | `ApplyFieldDefenseCostMlt(DiscountedData, GetPlayerFieldDefenseC…` | one global "player" field defence price multiplier |
| `Game/GameState/CPPGameState.cpp:442` | `GetAircraftDataOfPlayer` | `if (PlayerOwningAircraft == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:485` | `UpgradeSquadDataForPlayer` | `if (PlayerOwningSquad == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:505` | `UpgradeNomadicDataForPlayer` | `if (PlayerOwningNomadic == 1)` | player vs enemy data table by owner == 1 |
| `Game/GameState/CPPGameState.cpp:783` | `ApplyTankDataHealthToLiveVehicles` | `const TMap<ETankSubtype, FTankData>& TankDataMap = RTSComponent…` | player vs enemy data table by owner == 1 |
| `Game/GameState/UnitDataHelpers/UnitDataHelpers.cpp:222` | `GetUnitResistanceData` | `Data = GS->GetTankDataOfPlayer(1, RTSComp->GetSubtypeAsTankSubt…` | resistance data always from the player table |
| `Game/GameState/UnitDataHelpers/UnitDataHelpers.cpp:232` | `GetUnitResistanceData` | `auto NomadicData = GS->GetNomadicDataOfPlayer(1, RTSComp->GetSu…` | resistance data always from the player table |
| `Game/GameState/UnitDataHelpers/UnitDataHelpers.cpp:240` | `GetUnitResistanceData` | `Data = GS->GetPlayerBxpData(RTSComp->GetSubtypeAsBxpSubtype(), …` | player vs enemy BXP data table |
| `Game/GameState/UnitDataHelpers/UnitDataHelpers.cpp:244` | `GetUnitResistanceData` | `Data = GS->GetAircraftDataOfPlayer(RTSComp->GetSubtypeAsAircraf…` | resistance data always from the player table |

**Player/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Player/PlayerResourceManager/PlayerResourceManager.cpp:1053` | `IsResourceTypeToBeStoredInHQ` | `const auto HQData = GameState->GetNomadicDataOfPlayer(1, ENomad…` | HQ storage types read from the player table |
| `Player/SellMode/RTSSellRules.cpp:156` | `ComputeStorageOverflow` | `const FBxpData BxpData = FRTS_Statics::BP_GetPlayerBxpData(Expa…` | refund value read from the player table |
| `Player/SellMode/RTSSellRules.cpp:290` | `CollectBuildingPrice` | `RTSPlayers::HumanPlayer, RTSComponent->GetSubtypeAsNomadicSubty…` | refund value read from the player table |
| `Player/StartGameProfileManager/PlayerProfileLoader.cpp:428` | `UpdateNomadicUnit` | `FNomadicData NomadicData = GameState->GetNomadicDataOfPlayer(1,…` | profile cards upgrade the player table |
| `Player/StartGameProfileManager/PlayerProfileLoader.cpp:431` | `UpdateNomadicUnit` | `GameState->UpgradeNomadicDataForPlayer(1, NomadicType, NomadicD…` | profile cards upgrade the player table |

**RTSComponents/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.cpp:381` | `GetAddedAggroRangeForOwningPlayer` | `if (FRTSPlayers::IsHumanPlayer(GetOwningPlayer()))` | added aggro range: player value vs enemy value |

**Units/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Units/Tanks/TankMaster.cpp:1801` | `OnUnitDies_ThrowCrewBodies` | `Request.Side = RTSComponent->GetOwningPlayer() == 1 ? ERTSCrewS…` | crew bodies German for slot 1, Soviet for others |

**Utils/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Utils/RTSBlueprintFunctionLibrary.cpp:474` | `BP_GetPlayerBxpData` | `return GameState->GetPlayerBxpData(BxpType, nullptr);` | player vs enemy BXP data table |
| `Utils/RTSBlueprintFunctionLibrary.cpp:571` | `GetDestroyedTeamWeaponRewardAndScavTime` | `const TMap<ERTSResourceType, int32>& SquadCosts = GameState->Ge…` | wreck reward read from the player cost table |
| `Utils/RTSBlueprintFunctionLibrary.cpp:623` | `GetDestroyedNomadicRewardAndScavTime` | `const TMap<ERTSResourceType, int32>& NomadicCosts = GameState->…` | wreck reward read from the player cost table |
| `Utils/RTS_Statics/RTS_Statics.cpp:636` | `GetResourceCostsOfTrainingOption` | `return FRTS_Statics::BP_GetSquadDataOfPlayer(1, SquadType, Worl…` | training cost always read from the player table |
| `Utils/RTS_Statics/RTS_Statics.cpp:647` | `GetResourceCostsOfTrainingOption` | `return FRTS_Statics::BP_GetTankDataOfPlayer(1, TankType, WorldC…` | training cost always read from the player table |
| `Utils/RTS_Statics/RTS_Statics.cpp:653` | `GetResourceCostsOfTrainingOption` | `return FRTS_Statics::BP_GetNomadicDataOfPlayer(1, NomadicType, …` | training cost always read from the player table |
| `Utils/RTS_Statics/RTS_Statics.cpp:659` | `GetResourceCostsOfTrainingOption` | `return FRTS_Statics::BP_GetPlayerBxpData(BxpType, WorldContextO…` | training cost always read from the player table |
| `Utils/RTS_Statics/RTS_Statics.cpp:664` | `GetResourceCostsOfTrainingOption` | `return FRTS_Statics::BP_GetAircraftDataOfPlayer(1, AircraftType…` | training cost always read from the player table |

### 3.4 AI-TARGET (27)

AI code that means "the enemy human": its HQ, its units, its ability aims.

**Enemy/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Enemy/AirSortie/EnemyRunwaySortieBase.cpp:511` | `FindPlayerHQ` | `const ACPPController* PlayerController = FRTS_Statics::GetRTSCo…` | sortie target: slot 1 HQ or a random slot 1 unit |
| `Enemy/AirSortie/EnemyRunwaySortieBase.cpp:512` | `FindPlayerHQ` | `ANomadicVehicle* HQ = IsValid(PlayerController) ? PlayerControl…` | AI target: slot 1 HQ |
| `Enemy/AirSortie/EnemyRunwaySortieBase.cpp:524` | `FindRandomPlayerUnit` | `for (ASquadUnit* SquadUnit : UnitManager->GetSquadUnitsOfPlayer…` | sortie target: slot 1 HQ or a random slot 1 unit |
| `Enemy/AirSortie/EnemyRunwaySortieBase.cpp:531` | `FindRandomPlayerUnit` | `for (ATankMaster* Tank : UnitManager->GetPlayerTanks(RTSPlayers…` | sortie target: slot 1 HQ or a random slot 1 unit |
| `Enemy/BattalionMuster/EnemyBattalionMuster.cpp:541` | `LaunchBattalion` | `if (not IsValid(World) \|\| not GetIsValidEnemyController() \|\| no…` | AI target: slot 1 HQ |
| `Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.cpp:212` | `FindPlayerHQLocation` | `const ACPPController* PlayerController = FRTS_Statics::GetRTSCo…` | attack route ends at first controller HQ / slot 1 HQ |
| `Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.cpp:213` | `FindPlayerHQLocation` | `ANomadicVehicle* HQ = IsValid(PlayerController) ? PlayerControl…` | AI target: slot 1 HQ |
| `Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.cpp:233` | `FindPlayerHQLocation` | `if (RTSComponent->GetOwningPlayer() == EnemyAttackRoutePrivate:…` | attack route ends at first controller HQ / slot 1 HQ |
| `Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.cpp:462` | `AppendRouteToPlayerHQ` | `if (not FEnemyAttackRoute::FindPlayerHQLocation(this, HQLocatio…` | AI target: slot 1 HQ |
| `Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp:483` | `TryPickTarget` | `const ANomadicVehicle* PlayerHq = GameUnitManager->GetPlayerHQ(…` | AI target: slot 1 HQ |
| `Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp:533` | `TryGetDebugFallbackTarget` | `const ANomadicVehicle* PlayerHq = IsValid(GameUnitManager) ? Ga…` | AI target: slot 1 HQ |
| `Enemy/ItemSites/EnemyConvoyBattleTracker.cpp:94` | `GetLivingTrucks` | `if (FRTSPlayers::IsActorHostileToPlayer(Truck, RTSPlayers::Huma…` | "still an enemy of the player" test against slot 1 |
| `Enemy/ItemSites/EnemyDivisionArmySpawner.cpp:322` | `GetIsLivingArmyUnit` | `&& FRTSPlayers::IsActorHostileToPlayer(Unit, RTSPlayers::HumanP…` | "still an enemy of the player" test against slot 1 |
| `Enemy/Skirmish/SkirmishConstructionComponent.cpp:295` | `SurveyWorld` | `if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) &&…` | skirmish AI: threat direction = slot 1 HQ |
| `Enemy/Skirmish/SkirmishDefenseLineComponent.cpp:733` | `GetThreatPoints` | `if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) &&…` | skirmish AI: threat direction = slot 1 HQ |
| `Enemy/Skirmish/SkirmishDefenseLineComponent.cpp:1193` | `GetAttackOrigins` | `if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) &&…` | skirmish AI: threat direction = slot 1 HQ |
| `Enemy/Skirmish/SkirmishScoutingComponent.cpp:1401` | `RunTest` | `const uint8 FirstHostile = FRTSPlayers::GetPlayerBit(RTSPlayers…` | self-test assumes the human is the first hostile |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp:395` | `TryBindHumanAbilities` | `const ACPPController* const Human = FRTS_Statics::GetRTSControl…` | skirmish AI listens to first controller ability aims |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp:396` | `TryBindHumanAbilities` | `UGlobalAbilitiesManager* const Manager = IsValid(Human) ? Human…` | skirmish AI listens to first controller ability aims |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp:431` | `OnHumanAbilityAimed` | `\|\| not FRTSPlayers::IsPlayerInMask(RTSPlayers::HumanPlayer, FRT…` | skirmish AI listens to first controller ability aims |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp:445` | `OnHumanAbilityAimed` | `ReportBarrage(RTSPlayers::HumanPlayer, Nearest, M_Tuning.Barrag…` | skirmish AI listens to first controller ability aims |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp:449` | `OnHumanAbilityAimed` | `M_StrikeMarkers.Add({RTSPlayers::HumanPlayer, Nearest, GetNow()…` | skirmish AI listens to first controller ability aims |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp:450` | `OnHumanAbilityAimed` | `ReportAirAttack(RTSPlayers::HumanPlayer, Nearest, M_Tuning.AirS…` | skirmish AI listens to first controller ability aims |
| `Enemy/Skirmish/Walls/SkirmishWallComponent.cpp:1128` | `GetEnemyDirection` | `if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) &&…` | skirmish AI: threat direction = slot 1 HQ |
| `Enemy/StrategicAI/Requests/StrategicAIRequests.h:1350` |  | `uint8 HostileMask = RTSPlayers::HumanPlayerBit;` | default hostile mask of an AI request = slot 1 |
| `Enemy/SupplyPointResponse/EnemySupplyPointResponse.cpp:121` | `OnSupplyPointOwnerChanged` | `\|\| ChangedSupplyPoint->GetOwningPlayer() != SupplyPointConstant…` | AI reacts when slot 1 takes a supply point |

**Missions/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Missions/MissionManager/MissionManager.cpp:2405` | `GetEnemyActorsForQueryType` | `if (not IsValid(EnemyController) \|\| not FRTSPlayers::IsHostileT…` | AI controller counts only when hostile to slot 1 |

### 3.5 UNSURE (5)

See 3.5.1 for what would decide each one.

**Buildings/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:681` | `SetupCollisionHitByEnemy` | `const int32 OwningPlayer = FRTSPlayers::IsValidPlayer(OwnerOfAc…` | ownerless expansion falls back to player 1 side |

**RTSComponents/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.cpp:254` | `GetMineOwningPlayer` | `return RTSPlayers::HumanPlayer;` | mine without RTS component acts as slot 1 |

**StartLocation/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `StartLocation/PlayerStartLocation/PlayerStartLocation.cpp:35` | `RegisterWithPlayerStartLocationManager` | `if(UPlayerStartLocationManager* PlayerStartLocationManager = FR…` | start location registers with first controller manager |
| `StartLocation/PlayerStartLocationMngr/PlayerStartLocationManager.cpp:113` | `EnsureValidPlayerController` | `M_PlayerController = Cast<ACPPController>(UGameplayStatics::Get…` | start location registers with first controller manager |

**Weapons/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Weapons/WeaponData/WeaponData.cpp:58` | `ResolveWeaponStateOwner` | `return FRTSPlayers::IsNeutralOwner(ResolvedOwner) ? RTSPlayers:…` | neutral weapon holder fires as slot 1 |

#### 3.5.1 What would decide each UNSURE site

| Site | Question to answer |
| --- | --- |
| `BuildingExpansion.cpp` `SetupCollisionHitByEnemy` | An expansion with no valid owner is set up as player 1's. Is that a collision-side default (then it is SIDE and should say "side A"), or should an ownerless expansion be hit by nobody? |
| `FieldMine.cpp` `GetMineOwningPlayer` | A mine without an RTS component acts as player 1's mine. Can that case still happen? If not, report and return the neutral owner; if yes, it is a hostility default like the SIDE fallbacks. |
| `WeaponData.cpp` `ResolveWeaponStateOwner` | A weapon on a neutral holder fires as player 1. Which player should a neutral weapon fire for when there are two humans: nobody, side A, or the capturing player? |
| `PlayerStartLocation.cpp` / `PlayerStartLocationManager.cpp` | Start locations register with the first controller's manager. Decide whether choosing a start location stays a local pre-game step (LOCAL) or becomes per-player state the host must know (HUMAN). |

### 3.6 SIDE (16 left)

Collision, physics and nav-area side A / side B. Another agent is converting these to `FRTSPlayers::IsCollisionSideA/B`; most `IsHumanPlayer` calls in `Utils/CollisionSetup/` were already converted when this sweep ran, so they no longer match. These are the sites that still matched. Marked only.

**Environment/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.cpp:302` | `GetIsBreachingTank` | `if (not IsValid(TankRTS) \|\| TankRTS->GetOwningPlayer() != RTSWa…` | only slot 1 tanks breach; wall nav area by owner |
| `Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.cpp:311` | `GetIsBreachingTank` | `return WallOwner != RTSWallSides::HumanPlayerIndex;` | only slot 1 tanks breach; wall nav area by owner |
| `Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.cpp:1747` | `GetWallNavArea` | `const bool bIsPlayerWall = TryGetWallOwningPlayer(WallOwner) &&…` | only slot 1 tanks breach; wall nav area by owner |
| `Environment/DestructableEnvActor/WallGate/WallGateNavigation.cpp:135` | `GetClosedGateAreaOfPlayer` | `case RTSPlayers::HumanPlayer:` | closed-gate nav area per player slot |
| `Environment/DestructableEnvActor/WallGate/WallGateNavigation.cpp:137` | `GetClosedGateAreaOfPlayer` | `case RTSPlayers::FirstAIPlayer:` | closed-gate nav area per player slot |
| `Environment/DestructableEnvActor/WallGate/WallGateNavigation.cpp:162` | `InitializeFilter` | `const bool bIsHumanPlayer = OwningPlayer == WallGateNavigationC…` | only slot 1 tanks path through breachable walls |

**Game/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Game/Players/RTSPlayers.h:167` |  | `\|\| (IsNeutralOwner(TargetOwner) && IsHumanPlayer(AttackingPlaye…` | only side A weapons reach neutral things |

**RTSComponents/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `RTSComponents/ArmorComponent/Armor.cpp:53` | `BeginPlay` | `FRTS_CollisionSetup::SetupArmorMeshCollision(this, RTSPlayers::…` | armor mesh collision set up as first AI slot |

**Units/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Units/Tanks/TankMaster.cpp:912` | `SetupCollisionForMeshAttachedToTracks` | `int32 OwningPlayer = RTSPlayers::FirstAIPlayer;` | collision setup by side |
| `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp:587` | `SetupMountCollision` | `int32 OwningPlayer = RTSPlayers::FirstAIPlayer;` | collision setup by side (unset owner default) |

**Utils/**

| file:line | function | expression | used for |
| --- | --- | --- | --- |
| `Utils/CollisionSetup/RTSPlayerCollision.cpp:274` | `GetOwningPlayerOfHit` | `return RTSPlayers::HumanPlayer;` | collision channel / response by side |
| `Utils/CollisionSetup/RTSPlayerCollision.cpp:276` | `GetOwningPlayerOfHit` | `return ObjectChannel == COLLISION_OBJ_ENEMY ? RTSPlayers::First…` | collision channel / response by side |
| `Utils/CollisionSetup/RTSPlayerCollision.cpp:303` | `GetOverlapLogicForHostilesOf` | `const bool bHumanIsHostile = (ActiveHostileMask & RTSPlayers::H…` | collision channel / response by side |
| `Utils/CollisionSetup/RTSPlayerCollision.cpp:304` | `GetOverlapLogicForHostilesOf` | `const bool bAnAIIsHostile = (ActiveHostileMask & RTSPlayers::AI…` | collision channel / response by side |
| `Utils/CollisionSetup/RTSPlayerCollision.cpp:316` | `GetOverlapLogicForAlliesOf` | `const bool bHumanIsFriendly = (ActiveFriendlyMask & RTSPlayers:…` | collision channel / response by side |
| `Utils/CollisionSetup/RTSPlayerCollision.cpp:317` | `GetOverlapLogicForAlliesOf` | `const bool bAnAIIsFriendly = (ActiveFriendlyMask & RTSPlayers::…` | collision channel / response by side |

### 3.7 LOCAL (244)

The player this PC shows. Grouped per file. `FRTS_Statics::GetRTSController`, `GetMainGameUI`, `GetPlayerCameraController` and `GetPlayerCameraPawn` keep their meaning, so most of these need no change at all; the ones that test `owner == 1` become `FRTSPlayerStates::IsLocalPlayer`. Sites marked "fog" or "targeting visibility" are in section 5.

**Audio/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Audio/BulletFlyBy/BulletFlyByAudioSubsystem.cpp` | 2 | 53, 302 | listener / voice line player of the local view |
| `Audio/FarLaunch/FarLaunchAudioSubsystem.cpp` | 1 | 184 | listener / voice line player of the local view |
| `Audio/Mix/RTSAudioMixSubsystem.cpp` | 2 | 70, 176 | listener / voice line player of the local view |
| `Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.cpp` | 2 | 227, 231 | death radio line only for own units; listener / voice line player of the local view |
| `Audio/SpacialVoiceLinePlayer/SpatialVoiceLinePlayer.cpp` | 2 | 46, 66 | spatial voice lines only for own units; listener / voice line player of the local view |

**Buildings/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Buildings/BarbedWireLine/RTSBarbedWireLine.cpp` | 1 | 806 | shortfall text only for the player who ordered it |
| `Buildings/BuildingExpansion/BuildingExpOwnerComp/BuildingExpansionOwnerComp.cpp` | 1 | 64 | expansion owner updates the main game UI |
| `Buildings/FieldTrench/RTSFieldTrench.cpp` | 1 | 1407 | shortfall text only for the player who ordered it |
| `Buildings/FieldTrench/Modifications/RTSTrenchModification.cpp` | 1 | 448 | fog vision only for the fog viewer |

**Cinematics/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Cinematics/IntroCinematic/IntroCinematicSubsystem.cpp` | 2 | 250, 270 | cinematic HUD and sequence player |

**Enemy/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Enemy/AirSortie/EnemyRunwaySortieBase.cpp` | 1 | 624 | take-off cinematic and voice lines for the viewer |
| `Enemy/AirSortie/EnemyRunwayTakeOffCinematic.cpp` | 3 | 162, 210, 367 | take-off cinematic and voice lines for the viewer |
| `Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.cpp` | 1 | 729 | voice line with portrait for the viewer |
| `Enemy/DugInContactWarning/DugInContactWarningSubsystem.cpp` | 4 | 80, 97, 116, 181 | contact warning only when slot 1 is shot at / hostile; contact warning voice line with portrait |
| `Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp` | 2 | 540, 822 | debug fallback target under the local camera; voice line with portrait for the viewer |
| `Enemy/SupplyPointResponse/EnemySupplyPointResponse.cpp` | 1 | 488 | voice line with portrait for the viewer |

**Environment/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Environment/AmbientFx/LandscapeAmbientFxSubsystem.cpp` | 1 | 439 | camera of the local view |
| `Environment/DestructableEnvActor/WpoTree/WpoTreeDebugger.cpp` | 1 | 32 | camera of the local view |
| `Environment/LookoutTower/LookoutTowerCaptureActor.cpp` | 2 | 157, 347 | fog reveal only when slot 1 holds the tower; convoy warning only when slot 1 holds the tower |

**FactionSystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `FactionSystem/TeamColor/FRTS_TeamColor.cpp` | 7 | 22, 41, 51, 67, 75, 84, 128 | team colour only on slot 1 units |

**FOWSystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `FOWSystem/FowComponent/FowComp.cpp` | 1 | 200 | fog behaviour switches on owner change to / from slot 1 |
| `FOWSystem/FowManager/FowManager.cpp` | 1 | 508 | map extent handed to the local camera |

**Game/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Game/GameState/CPPGameState.cpp` | 1 | 11412 | hand loaded game settings to the controller |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp` | 12 | 625, 669, 685, 698, 704, 711, 719, 738, 749, 757, 766, 860 | health bar visibility setting / debug text for own units; enemy health bar setting: loops slots 2..4 as "not mine" |

**GameUI/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `GameUI/MainGameUI.cpp` | 2 | 1207, 1261 | HUD / widget of the local player |
| `GameUI/ActionUI/ItemActionUI/W_ItemActionUI.cpp` | 1 | 249 | HUD / widget of the local player |
| `GameUI/ActionUI/ItemActionUI/Description/W_ActionUIDescription.cpp` | 1 | 189 | HUD / widget of the local player |
| `GameUI/BottomCenterUI/BottomCenterUIPanel/W_BottomCenterUI.cpp` | 1 | 478 | HUD / widget of the local player |
| `GameUI/Healthbar/W_HealthBar.cpp` | 1 | 259 | HUD / widget of the local player |
| `GameUI/Healthbar/Healthbar_TargetTypeIconState/TargetTypeIconState.cpp` | 1 | 26 | HUD / widget of the local player |
| `GameUI/IdleUnits/W_IdleUnitButton.cpp` | 3 | 216, 235, 245 | HUD / widget of the local player |
| `GameUI/InfoTakeover/InfoTakeoverSubsystem.cpp` | 20 | 375, 376, 460, 478, 503, 526, 551, 576, 600, 625, 650, 675, 700, 725, 750, 774, 799, 824, 849, 903 | HUD / widget of the local player |
| `GameUI/InfoTakeover/W_WespeBarrageTakeover.cpp` | 1 | 44 | HUD / widget of the local player |
| `GameUI/MiniMap/RTSMinimapIconHelpers.cpp` | 1 | 35 | HUD / widget of the local player |
| `GameUI/MiniMap/W_MiniMap.cpp` | 3 | 749, 779, 859 | HUD / widget of the local player |
| `GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.cpp` | 1 | 20 | HUD / widget of the local player |
| `GameUI/MouseHovering/UW_HoveringActor.cpp` | 1 | 125 | HUD / widget of the local player |
| `GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.cpp` | 1 | 18 | HUD / widget of the local player |
| `GameUI/TrainingUI/TrainingMenuManager.cpp` | 4 | 3235, 3534, 3602, 3887 | HUD / widget of the local player |
| `GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp` | 1 | 1187 | cached controller: placement stop, voice line, spawner |
| `GameUI/TrainingUI/TrainingLayout/TrainingLayoutSubsystem.cpp` | 1 | 100 | HUD / widget of the local player |
| `GameUI/TutorialOvertakeWidget/W_TutorialOvertake.cpp` | 4 | 20, 21, 36, 45 | HUD / widget of the local player |

**GlobalAbilitySystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `GlobalAbilitySystem/EnemyAirWarnings/EnemyAirWarningSubsystem.cpp` | 1 | 67 | warning voice line with portrait |
| `GlobalAbilitySystem/GlobalAbilities/GlobalAbility.cpp` | 2 | 124, 133 | aim UI and 2D sound for the caster |
| `GlobalAbilitySystem/GlobalAbilities/AirMinefield/AirDroppedMine.cpp` | 1 | 104 | mines of other owners are concealed from the viewer |
| `GlobalAbilitySystem/GlobalAbilities/Barrage/GA_Barrage.cpp` | 1 | 339 | off-map launch sound |
| `GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/RadixiteNuke.cpp` | 2 | 339, 715 | camera decides arc direction / blast in view |
| `GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.cpp` | 1 | 19 | fog: active vision for slot 1 |
| `GlobalAbilitySystem/GlobalAbilities/SpiesInfiltration/GA_SpiesInfiltration.cpp` | 3 | 31, 33, 72 | spies: what counts as hidden depends on the fog viewer |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp` | 8 | 48, 320, 357, 642, 653, 663, 687, 858 | ability panel and hover text |

**MainMenu/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `MainMenu/MenuBattles/RTSMenuBattleCamera.cpp` | 1 | 333 | menu backdrop camera / controller |
| `MainMenu/MenuBattles/RTSMenuBattleDirector.cpp` | 1 | 276 | menu backdrop camera / controller |

**MasterObjects/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `MasterObjects/SelectableBase/SelectableActorObjectsMaster.cpp` | 2 | 65, 225 | cached controller for selection and UI; fog: active vision for slot 1, passive for others |
| `MasterObjects/SelectableBase/SelectablePawnMaster.cpp` | 2 | 95, 286 | cached controller for selection and UI; fog: active vision for slot 1, passive for others |

**Missions/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Missions/DirectionFinding/DirectionFindingManager.cpp` | 1 | 602 | voice line with portrait for the viewer |
| `Missions/MissionManager/MissionManager.cpp` | 3 | 470, 1576, 1829 | mission widget, portrait lines, cached first controller |

**Music/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Music/DynamicMusic/RTSDynamicMusicSubsystem.cpp` | 1 | 101 | combat music reacts to own units in combat |

**Navigation/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Navigation/CoverFinder/CoverFinderExplain.cpp` | 1 | 134 | debug command uses the local camera |
| `Navigation/CoverFinder/CoverFinderWorldSubsystem.cpp` | 1 | 4987 | debug command uses the local camera |

**Player/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Player/CPPController.cpp` | 7 | 3985, 4001, 4010, 4032, 4083, 4114, 4145 | selection: only own units are selectable |
| `Player/Camera/CameraPawn.cpp` | 2 | 37, 83 | camera pawn finds its controller and UI |
| `Player/CommandTypeDecoder/PlayerCommandTypeDecoder.cpp` | 8 | 378, 421, 509, 616, 624, 632, 643, 651 | click decoding: own vs other unit |
| `Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.cpp` | 2 | 270, 342 | snap / anchor preview for own lines |
| `Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.cpp` | 2 | 475, 503 | snap / anchor preview for own lines |
| `Player/FViewportScreenshotTask/FViewportScreenshotTask.cpp` | 1 | 61 | screenshot of the local view |
| `Player/RTSCheatManager/RTSCheatManager.cpp` | 14 | 23, 57, 76, 86, 96, 106, 116, 126, 147, 163, 181, 198, 367, 386 | developer cheat on the local player state |

**Resources/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Resources/Harvester/Harvester.cpp` | 3 | 1882, 2189, 2218 | floating harvest text only for own harvesters |
| `Resources/ResourceDropOff/ResourceDropOff.cpp` | 4 | 425, 591, 605, 616 | storage visuals and floating text for own drop-offs |

**RTSComponents/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `RTSComponents/AbilityComponents/AimAbilityComponent/FlareAimAbility/FlareProjectile.cpp` | 1 | 385 | fog: active vision for slot 1 |
| `RTSComponents/AbilityComponents/DigInComponent/DigInProgress/DigInProgressBarActor/DiginProgressBar.cpp` | 1 | 124 | camera / listener of the local view |
| `RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.cpp` | 1 | 649 | fuse warning colour: own vs enemy |
| `RTSComponents/AbilityComponents/GrenadeComponent/BreachCharge/BreachChargeComponent.cpp` | 1 | 185 | camera / listener of the local view |
| `RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.cpp` | 1 | 231 | research-complete announcer (no owner check) |
| `RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelAudioSubsystem.cpp` | 1 | 38 | camera / listener of the local view |
| `RTSComponents/CargoMechanic/Cargo/Cargo.cpp` | 1 | 289 | click decoding: is the cargo occupant an enemy of the viewer |
| `RTSComponents/ExperienceComponent/ExperienceComponent.cpp` | 4 | 238, 257, 272, 275 | veterancy FX only for slot 1 units |
| `RTSComponents/GeometryDamageComponent/GeometryDamageComponent.cpp` | 1 | 849 | camera distance gates physics field dispatch |
| `RTSComponents/RTSOptimizer/RTSOptimizer.cpp` | 1 | 412 | optimizer reads the local camera |
| `RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.cpp` | 1 | 189 | targeting visibility: slot 1 reads the local fog hidden flag |

**Skirmish/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Skirmish/SkirmishLauncher.cpp` | 1 | 34 | lobby opens on the local controller |
| `Skirmish/SkirmishOutcomeSubsystem.cpp` | 2 | 512, 525 | defeat announcer and camera pan |
| `Skirmish/UI/W_SkirmishSetupMenu.cpp` | 4 | 933, 1473, 1482, 1580 | lobby: the human slot is "You" |

**Subsystems/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.cpp` | 1 | 469 | camera shake on the local view |
| `Subsystems/SettingsMenuSubsystem/RTSSettingsMenuSubsystem.cpp` | 3 | 919, 948, 978 | settings applied to every local controller (iterator) |

**SupplyPoints/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `SupplyPoints/SupplyPoint.cpp` | 6 | 264, 291, 476, 523, 537, 727 | flag look, minimap icon, timers for slot 1 holder |
| `SupplyPoints/SupplyPointSubsystem.cpp` | 2 | 423, 436 | supply announcement for slot 1 |
| `SupplyPoints/SupplyTruckComponent.cpp` | 1 | 87 | minimap icon only for slot 1 trucks |

**TechTree/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `TechTree/TechTreeBaseWidget/TechTree.cpp` | 2 | 182, 211 | tech tree widget of the local player |
| `TechTree/WOpenTechTree/W_OpenTechTree.cpp` | 1 | 34 | tech tree widget of the local player |

**Units/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Units/SquadController.cpp` | 4 | 913, 1766, 4664, 4676 | lost-squad announcer for own squads; fog: active vision for slot 1, passive for others; cached controller for selection UI and voice lines |
| `Units/Aircraft/GliderDelivery/GliderTankDelivery.cpp` | 1 | 363 | fog: active vision for slot 1 delivery |
| `Units/Squads/Reinforcement/SquadReinforcementComponent.cpp` | 3 | 117, 437, 468 | announcer / error text / training menu refresh |
| `Units/Squads/SquadUnit/SquadUnit.cpp` | 2 | 3073, 3977 | hostile marker shown to the viewer; fog: active vision for slot 1, passive for others |
| `Units/Squads/SquadUnit/SquadUnitVehicleCrush.cpp` | 1 | 171 | scream attenuation: own vs enemy soldier |
| `Units/Tanks/TankMaster.cpp` | 1 | 1822 | death announcer for own vehicles |
| `Units/Tanks/TankMasterCrewRepair.cpp` | 1 | 392 | repair progress bar only for own crews |
| `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp` | 1 | 1629 | conversion announcer for own trucks |

**Utils/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Utils/FunctionLibary.cpp` | 4 | 428, 443, 459, 463 | targeting visibility: slot 1 reads the local fog hidden flag |
| `Utils/RTSBlueprintFunctionLibrary.cpp` | 3 | 182, 1047, 1052 | Blueprint wrapper of a local-viewer getter |
| `Utils/PerfProbe/PerfProbeSubsystem.cpp` | 1 | 299 | camera of the local view |

**Weapons/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Weapons/BulletStream/BulletStreamComponent.cpp` | 1 | 148 | camera of the local view |
| `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp` | 3 | 459, 460, 608 | debug text; cached controller |
| `Weapons/Projectile/Projectile.cpp` | 1 | 3040 | shot hit / bounced voice line only for slot 1 shooters |
| `Weapons/Turret/CPPTurretsMaster.cpp` | 2 | 440, 1914 | cached controller; debug text |
| `Weapons/Turret/StandaloneTurret/StandaloneTurret.cpp` | 2 | 184, 383 | fog: active vision for slot 1, passive for others; remove dead turret from selection |

### 3.8 MISSION (180)

Stays "player 1" by design rule 3. Count per file. Counts are lower bounds: mission code also uses its own constants (`PlayerTeamId`, `LocalPlayer` and the like) that the sweep does not match. `MissionManager.cpp`, `FuelDeliveryDepotComponent.cpp` and `DirectionFindingManager.cpp` are not in this table: non-mission code reaches them, so their sites are classified per line in the other classes. The last column marks files that non-mission code includes, or that are world subsystems without `ShouldCreateSubsystem` (they exist in skirmish worlds too); see section 5.8.

| file | sites | reachable outside missions |
| --- | ---: | --- |
| `Missions/ArrivalForce/MissionArrivalForceSubsystem.cpp` | 12 | world subsystem in every world |
| `Missions/Berlin/Alarm/Mission_BerlinStayUndetected.cpp` | 10 |  |
| `Missions/Berlin/ForgeStation/Mission_BerlinForgeStation.cpp` | 1 |  |
| `Missions/Berlin/Reichstag/BerlinReichstagTrainingSubsystem.cpp` | 1 | world subsystem in every world |
| `Missions/LumberMill/LumberMillMission.cpp` | 2 | world subsystem in every world |
| `Missions/MissionClasses/DontLoseCommanderMission/DontLoseCommanderMission.cpp` | 1 |  |
| `Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.cpp` | 1 |  |
| `Missions/MissionClasses/MissionBase/AsyncSpawnMissionVehicle.cpp` | 1 |  |
| `Missions/MissionClasses/MissionBase/MissionAirDelivery.cpp` | 1 |  |
| `Missions/MissionClasses/MissionBase/MissionBase.cpp` | 14 | included by Enemy/AirSortie |
| `Missions/MissionClasses/MissionBase/MissionBaseBuilding.cpp` | 4 |  |
| `Missions/MissionClasses/MissionBase/MissionCameraTour.cpp` | 1 |  |
| `Missions/MissionClasses/MissionBase/MissionCameraTourSession.cpp` | 2 |  |
| `Missions/MissionClasses/MissionBase/MissionCinematicTakeOverSession.cpp` | 1 | included by Enemy/AirSortie, Player/CPPController |
| `Missions/MissionClasses/MissionBase/MissionLocationIntroSession.cpp` | 2 |  |
| `Missions/MissionClasses/MissionBase/MissionPlayerParadrop.cpp` | 1 |  |
| `Missions/MissionClasses/MissionBase/MissionUnitOrders.cpp` | 5 |  |
| `Missions/MissionClasses/SecureBaseMission/SecureBaseMission.cpp` | 7 |  |
| `Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackHeavyWave.cpp` | 4 |  |
| `Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackLastWaveTank.cpp` | 1 |  |
| `Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.cpp` | 9 |  |
| `Missions/MissionMarker/MissionMarker.cpp` | 2 |  |
| `Missions/NomadicAirDelivery/NomadicAirDeliverySubsystem.cpp` | 8 | world subsystem, has ShouldCreateSubsystem |
| `Missions/NomadicAirDelivery/NomadicAirDeliverySubsystem.h` | 1 |  |
| `Missions/NomadicAirDelivery/NomadicAirDeliveryTypes.h` | 1 |  |
| `Missions/OderWarthe/DecoyRadioTruck.cpp` | 2 |  |
| `Missions/OderWarthe/WerkWaveDirector.cpp` | 1 |  |
| `Missions/PlayerAirDrop/BuildingFreeDropSpots.cpp` | 1 |  |
| `Missions/PlayerAirDrop/PlayerAirDropSubsystem.cpp` | 6 | world subsystem in every world |
| `Missions/PlayerAirDrop/PlayerAirDropSubsystem.h` | 1 |  |
| `Missions/PlayerAirDrop/PlayerResourceSafetyNetSubsystem.cpp` | 6 | world subsystem in every world |
| `Missions/PlayerAirDrop/PlayerSquadSafetyNetSubsystem.cpp` | 1 | world subsystem in every world |
| `Missions/TrainingRestriction/MissionTrainingRestrictionSubsystem.cpp` | 1 | world subsystem in every world |
| `ScriptedTriggers/ScriptedTriggerActor.cpp` | 1 |  |
| `SurvivalMode/Core/SurvivalModeLauncher.cpp` | 1 |  |
| `SurvivalMode/Deployment/SurvivalDeploymentComponent.cpp` | 8 |  |
| `SurvivalMode/Director/SurvivalModeDirector.cpp` | 7 | included by Player/CPPController |
| `SurvivalMode/Events/SurvivalEventSubsystem.cpp` | 3 | world subsystem in every world |
| `SurvivalMode/PointsOfInterest/SurvivalPOIComposer.cpp` | 3 |  |
| `SurvivalMode/PointsOfInterest/SurvivalPOIPreview.cpp` | 4 |  |
| `SurvivalMode/PointsOfInterest/SurvivalPOISeating.cpp` | 1 |  |
| `SurvivalMode/SovietBases/SurvivalSovietBaseComponent.cpp` | 3 |  |
| `SurvivalMode/SovietBases/SurvivalSovietBasePreview.cpp` | 6 |  |
| `SurvivalMode/StartLocations/SurvivalStartLocation.cpp` | 1 |  |
| `SurvivalMode/UI/W_SurvivalArmySelection.cpp` | 5 |  |
| `SurvivalMode/Waves/SurvivalWaveDirectorAirlift.cpp` | 4 |  |
| `SurvivalMode/Waves/SurvivalWaveDirectorComponent.cpp` | 1 |  |
| `WorldCampaign/BatteryFire/WorldBatteryFireRules.cpp` | 1 |  |
| `WorldCampaign/WorldDivisions/WorldDivisionManager.cpp` | 2 |  |
| `WorldCampaign/WorldDivisions/WorldDivisionOwners.h` | 2 |  |
| `WorldCampaign/WorldMapUI/Header/W_TurnCounter.cpp` | 3 |  |
| `WorldCampaign/WorldMapUI/Header/W_TurnCounter.h` | 1 |  |
| `WorldCampaign/WorldMapUI/MapObjects/W_EnemyMapItem/W_EnemyOrMissionMapItem.cpp` | 1 |  |
| `WorldCampaign/WorldMapUI/MapTags/W_WorldMapTags.cpp` | 1 |  |
| `WorldCampaign/WorldPlayer/Controller/WorldPlayerController.cpp` | 4 |  |
| `WorldCampaign/WorldPlayer/Controller/WorldPlayerController.h` | 1 |  |
| `WorldCampaign/WorldStatics/FRTS_WorldStatics.cpp` | 3 |  |
| `WorldCampaign/WorldStatics/FRTS_WorldStatics.h` | 1 |  |

### 3.9 SERVICE (39) - added class

Not a player question. A world service (async spawner, navigator) or a world-mode check (pre-game hangar) that is reached through the first controller. On a host with two controllers the first controller is still the host's own, so these keep working; they only need the service to live somewhere that also exists on a machine without a `ACPPController` (a dedicated host is not planned, so low priority).

**Audio/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Audio/SpacialVoiceLinePlayer/SpatialVoiceLinePlayer.cpp` | 1 | 74 | pre-game hangar check (type of first controller) |

**Buildings/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Buildings/EnergyComponent/EnergyComp.cpp` | 1 | 94 | pre-game hangar check (type of first controller) |

**Enemy/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Enemy/BattalionMuster/EnemyBattalionMuster.cpp` | 1 | 278 | world spawner / navigator reached through first controller |
| `Enemy/Convoy/ConvoySpawning.cpp` | 1 | 30 | world spawner / navigator reached through first controller |
| `Enemy/EnemyController/EnemyController.cpp` | 1 | 511 | world spawner / navigator reached through first controller |
| `Enemy/EnemyWaves/EnemyWaveController.cpp` | 1 | 1402 | world spawner / navigator reached through first controller |
| `Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp` | 1 | 368 | pre-game hangar check (type of first controller) |
| `Enemy/ItemSites/EnemyDivisionArmySpawner.cpp` | 1 | 62 | world spawner / navigator reached through first controller |
| `Enemy/Skirmish/SkirmishEnemyController.cpp` | 1 | 538 | world spawner / navigator reached through first controller |
| `Enemy/Skirmish/StrikeDivisionSkirmishComponent.cpp` | 3 | 602, 826, 862 | world spawner / navigator reached through first controller |
| `Enemy/Skirmish/HarvesterEscort/SkirmishHarvesterEscortComponent.cpp` | 1 | 213 | world spawner / navigator reached through first controller |
| `Enemy/SovietRefinery/SovietRefineryComponent.cpp` | 1 | 497 | world spawner / navigator reached through first controller |
| `Enemy/StrategicAI/Component/EnemyStrategicAIComponent.cpp` | 2 | 756, 1499 | world spawner / navigator reached through first controller |
| `Enemy/Strongpoint/EnemyStrongpoint.cpp` | 1 | 279 | world spawner / navigator reached through first controller |
| `Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.cpp` | 1 | 210 | world spawner / navigator reached through first controller |
| `Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/SquadDisplay/EnemyTrainingSquadDisplayComponent.cpp` | 1 | 260 | world spawner / navigator reached through first controller |

**GlobalAbilitySystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `GlobalAbilitySystem/GlobalAbilities/AircraftDrop/GA_AircraftDrop.cpp` | 1 | 233 | world spawner / navigator reached through first controller |
| `GlobalAbilitySystem/GlobalAbilities/Paratroopers/GA_Paratroopers.cpp` | 1 | 368 | world spawner / navigator reached through first controller |

**Interfaces/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Interfaces/Commands.cpp` | 1 | 544 | pre-game hangar check (type of first controller) |

**MasterObjects/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `MasterObjects/SelectableBase/SelectableActorObjectsMaster.cpp` | 1 | 72 | pre-game hangar check (type of first controller) |
| `MasterObjects/SelectableBase/SelectablePawnMaster.cpp` | 1 | 102 | pre-game hangar check (type of first controller) |

**Missions/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Missions/MissionManager/MissionManager.cpp` | 4 | 979, 1010, 1049, 2602 | world spawner reached through first controller |
| `Missions/MissionProps/FuelDelivery/FuelDeliveryDepotComponent.cpp` | 1 | 412 | world spawner reached through first controller |

**Player/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Player/RTSCheatManager/RTSCheatManager.cpp` | 1 | 346 | world spawner / navigator reached through first controller |

**Resources/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Resources/Harvester/Harvester.cpp` | 1 | 390 | pre-game hangar check (type of first controller) |

**RTSComponents/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `RTSComponents/RTSOptimizer/RTSOptimizer.cpp` | 1 | 413 | pre-game hangar check (type of first controller) |

**Scavenging/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Scavenging/ScavengeObject/ScavengableObject.cpp` | 1 | 701 | pre-game hangar check (type of first controller) |

**Units/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Units/SquadController.cpp` | 1 | 4655 | pre-game hangar check (type of first controller) |
| `Units/Aircraft/AircraftMaster/AAircraftMaster.cpp` | 1 | 3727 | world spawner / navigator reached through first controller |
| `Units/Aircraft/GliderDelivery/GliderTankDelivery.cpp` | 1 | 419 | world spawner / navigator reached through first controller |
| `Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.cpp` | 1 | 2544 | navigator registration through first controller |

**Weapons/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp` | 1 | 609 | pre-game hangar check (type of first controller) |
| `Weapons/Turret/CPPTurretsMaster.cpp` | 1 | 444 | pre-game hangar check (type of first controller) |

### 3.10 NONE (61) - added class

Matched a pattern but asks no "player 1" question: loops over all players, the default AI slot for an unset owner, the AI's own managers, hangar previews, and a few non-player literals.

**Buildings/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Buildings/BuildingExpansion/RepairPostComponent.cpp` | 1 | 163 | loop over all players |

**Enemy/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Enemy/AirDrop/EnemyAirDrop.cpp` | 1 | 264 | AI uses its own abilities manager |
| `Enemy/AirSortie/EnemyRunwaySortieBase.cpp` | 1 | 561 | AI uses its own abilities manager |
| `Enemy/AirSupply/SovietAirSupplyPad.cpp` | 1 | 591 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/AirSupply/SovietAirSupplyPadTypes.h` | 1 | 51 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/ArtilleryBattery/EnemyArtilleryBattery.cpp` | 1 | 654 | loop over all players |
| `Enemy/Convoy/ConvoyCombat.cpp` | 1 | 28 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/Convoy/ConvoyTypes.h` | 1 | 429 | default convoy owner = slot 2 |
| `Enemy/Convoy/ConvoyRouteActor/EnemyConvoyRouteBehaviours.cpp` | 1 | 388 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/EnemyController/EnemyController.cpp` | 3 | 184, 1127, 1129 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/EnemyController/EnemyController.h` | 1 | 556 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.cpp` | 1 | 160 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.cpp` | 1 | 89 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/Fallback/EnemyFallbackSubsystem.h` | 1 | 26 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp` | 1 | 45 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/MissionPlacement/EnemyPlacementActor.cpp` | 2 | 228, 234 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/MissionPlacement/EnemyPlacementActor.h` | 1 | 45 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/Skirmish/SkirmishBaseDefenseComponent.cpp` | 1 | 184 | loop over all players |
| `Enemy/Skirmish/SkirmishScoutingComponent.cpp` | 1 | 1167 | loop over all players |
| `Enemy/Skirmish/Abilities/SkirmishAbilityLoadoutComponent.cpp` | 1 | 446 | loop over all players |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp` | 1 | 555 | loop over all players |
| `Enemy/Skirmish/Walls/SkirmishWallComponent.cpp` | 1 | 289 | not a player check (slot count) |
| `Enemy/Skirmish/Walls/SkirmishWallLayout.cpp` | 2 | 474, 509 | not a player check (slot count) |
| `Enemy/StrategicAI/Component/EnemyStrategicAIComponent.cpp` | 1 | 2004 | default AI slot / AI own manager; not a player-1 question |
| `Enemy/StrategicAI/Requests/StrategicAIRequests.h` | 2 | 1347, 1353 | default AI slot / AI own manager; not a player-1 question |

**Environment/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Environment/Birds/CrowRoost.cpp` | 1 | 591 | loop over all players |
| `Environment/DestructableEnvActor/WallGate/WallGate.cpp` | 3 | 89, 391, 432 | default gate owner = first AI slot; loop over all players |
| `Environment/DestructableEnvActor/WallGate/WallGate.h` | 1 | 179 | default gate owner = first AI slot |
| `Environment/DestructableEnvActor/WallGate/WallGateNavigation.cpp` | 1 | 171 | loop over all players |
| `Environment/DestructableEnvActor/WreckHoleDamage/WreckHoleDamageComponent.cpp` | 1 | 294 | not a player check (axis index) |
| `Environment/WallActor/WallActor.cpp` | 1 | 105 | neutral attacker counts as first AI slot |

**FactionSystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `FactionSystem/FactionSelection/AbilityPreview/AbilityPreviewTargets.h` | 1 | 127 | pre-game hangar preview owner |

**Game/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp` | 5 | 162, 456, 535, 988, 1001 | loop over all players |
| `Game/GameState/GameUnitManager/GetTargetUnitThread/GetAsyncTarget.cpp` | 1 | 274 | loop over all players |
| `Game/Players/RTSPlayers.cpp` | 3 | 72, 114, 117 | loop over all players |

**GlobalAbilitySystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `GlobalAbilitySystem/GlobalAbilities/FireStrikes/IncendiaryCanister.cpp` | 1 | 104 | ownerless canister burns for the first AI slot |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp` | 3 | 100, 499, 1381 | pre-game hangar preview owner; AI manager checks its own slot |

**Player/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Player/PlayerTechManager/PlayerTechManager.cpp` | 1 | 169 | already uses its own controller |

**RTSComponents/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.cpp` | 1 | 64 | unset owner uses first AI controller |

**Skirmish/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Skirmish/SkirmishLauncher.cpp` | 1 | 84 | not a player check (map size) |
| `Skirmish/SkirmishMapDefinition.h` | 1 | 60 | not a player check (map size) |

**Subsystems/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Subsystems/FireSubsystem/RTSFireManager/RTSFireManager.cpp` | 1 | 553 | ownerless fire burns for the first AI slot |

**Units/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Units/Tanks/VehicleCrush/RTSVehicleCrushSubsystem.cpp` | 2 | 70, 87 | loop over all players |

**Utils/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Utils/PerfProbe/PerfProbeSubsystem.cpp` | 1 | 647 | not a player check (LOD index) |
| `Utils/UnitSpawning/RTSUnitOwnerSpawning.cpp` | 1 | 147 | first AI slot needs no owner override |

### 3.11 DEF (156) - added class

Definitions, declarations and bodies of the helpers themselves (`FRTSPlayers`, `FRTSPlayerStates`, `FRTS_Statics`, wrapper functions, named constants). The body of a wrapper is where its callers change in one go.

**Buildings/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Buildings/BuildingExpansion/BuildingExpansion.h` | 1 | 610 | wrapper declaration |
| `Buildings/EnergyComponent/EnergyComp.cpp` | 1 | 34 | wrapper definition |
| `Buildings/EnergyComponent/EnergyComp.h` | 1 | 189 | wrapper declaration |

**Enemy/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Enemy/EnemyController/EnemyController.h` | 1 | 90 | wrapper declaration |
| `Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.cpp` | 2 | 29, 210 | named constant for player 1 / player 2; definition of a slot-1 helper |
| `Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h` | 1 | 45 | declaration of a slot-1 helper / human flag |

**Environment/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.cpp` | 1 | 34 | named constant for player 1 / player 2 |
| `Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.cpp` | 1 | 17 | named constant for player 1 / player 2 |
| `Environment/DestructableEnvActor/WallGate/WallGate.h` | 1 | 32 | named constant for player 1 / player 2 |
| `Environment/DestructableEnvActor/WallGate/WallGateNavigation.cpp` | 1 | 16 | named constant for player 1 / player 2 |
| `Environment/DestructableEnvActor/WallGate/WallGateNavigation.h` | 1 | 24 | named constant for player 1 / player 2 |

**FactionSystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantProbes.cpp` | 1 | 24 | named constant for player 1 / player 2 |
| `FactionSystem/TeamColor/FRTS_TeamColor.cpp` | 2 | 17, 125 | named constant for player 1 / player 2; wrapper definition |
| `FactionSystem/TeamColor/FRTS_TeamColor.h` | 1 | 52 | wrapper declaration |

**Game/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Game/GameState/CPPGameState.cpp` | 3 | 220, 361, 395 | named constant for player 1 / player 2; definition of a slot-1 helper |
| `Game/GameState/CPPGameState.h` | 2 | 191, 194 | declaration of a slot-1 helper / human flag |
| `Game/GameState/GameResourceManager/GameResourceManager.cpp` | 1 | 57 | named constant for player 1 / player 2 |
| `Game/GameState/GameUnitManager/GameUnitManager.cpp` | 7 | 1556, 1561, 1566, 1571, 1576, 1829, 1862 | definition of a slot-1 helper |
| `Game/GameState/GameUnitManager/GameUnitManager.h` | 7 | 262, 263, 264, 265, 266, 301, 303 | declaration of a slot-1 helper / human flag |
| `Game/Players/RTSPlayerRelationsSubsystem.cpp` | 4 | 18, 20, 23, 25 | player identity helpers (definition) |
| `Game/Players/RTSPlayerRelationsSubsystem.h` | 2 | 34, 37 | player identity helpers (definition) |
| `Game/Players/RTSPlayers.h` | 16 | 15, 17, 19, 24, 26, 28, 45, 51, 59, 61, 69, 71, 102, 170, 172, 178 | player identity helpers (definition) |
| `Game/Players/RTSPlayerStates.cpp` | 5 | 11, 21, 31, 41, 50 | player identity helpers (definition) |

**GameUI/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `GameUI/IdleUnits/W_IdleUnitButton.cpp` | 2 | 27, 242 | named constant for player 1 / player 2; wrapper definition |
| `GameUI/IdleUnits/W_IdleUnitButton.h` | 1 | 90 | wrapper declaration |
| `GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.cpp` | 1 | 10 | named constant for player 1 / player 2 |
| `GameUI/TrainingUI/TrainingMenuManager.cpp` | 1 | 3595 | named constant for player 1 / player 2 |

**GlobalAbilitySystem/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `GlobalAbilitySystem/GlobalAbilities/GlobalAbility.cpp` | 2 | 279, 281 | wrapper definition; IsOwnedByPlayer body: owner == 1 |
| `GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h` | 1 | 145 | wrapper declaration |
| `GlobalAbilitySystem/GlobalAbilities/AirMinefield/AirDroppedMine.cpp` | 1 | 13 | named constant for player 1 / player 2 |
| `GlobalAbilitySystem/GlobalAbilities/Paratroopers/GA_Paratroopers.cpp` | 1 | 31 | named constant for player 1 / player 2 |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp` | 3 | 492, 494, 497 | wrapper definition; IsPlayerAbilityManager body: owner == 1; definition of a slot-1 helper |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h` | 2 | 124, 125 | wrapper declaration; declaration of a slot-1 helper / human flag |

**Interfaces/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Interfaces/Commands.cpp` | 1 | 4280 | GetPlayerTechManagerForOwner definition |
| `Interfaces/Commands.h` | 1 | 1472 | GetPlayerTechManagerForOwner declaration |

**MainMenu/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `MainMenu/MenuBattles/RTSMenuBattleDirector.cpp` | 2 | 39, 40 | named constant for player 1 / player 2 |

**Music/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Music/DynamicMusic/RTSDynamicMusicSubsystem.cpp` | 1 | 16 | named constant for player 1 / player 2 |

**Player/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Player/CPPController.cpp` | 2 | 342, 4031 | manager accessor on the controller; named constant for player 1 / player 2 |
| `Player/CPPController.h` | 3 | 350, 572, 574 | manager accessor on the controller |
| `Player/CommandTypeDecoder/PlayerCommandTypeDecoder.cpp` | 1 | 28 | named constant for player 1 / player 2 |
| `Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.cpp` | 1 | 20 | named constant for player 1 / player 2 |
| `Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.cpp` | 1 | 26 | named constant for player 1 / player 2 |
| `Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.cpp` | 4 | 21, 55, 87, 181 | definition of a slot-1 helper; wrapper definition |
| `Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.h` | 4 | 29, 34, 46, 63 | declaration of a slot-1 helper / human flag; wrapper declaration |
| `Player/PlayerTechManager/PlayerTechManager.h` | 1 | 101 | constant PlayerTechOwnerIndex = 1 |

**Resources/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Resources/Harvester/Harvester.cpp` | 2 | 54, 2281 | named constant for player 1 / player 2; wrapper definition |
| `Resources/Harvester/Harvester.h` | 1 | 735 | wrapper declaration |
| `Resources/ResourceDropOff/ResourceDropOff.cpp` | 3 | 636, 638, 643 | wrapper definition; named constant for player 1 / player 2; GetIsOwnedByHumanPlayer body: owner == 1 |
| `Resources/ResourceDropOff/ResourceDropOff.h` | 1 | 161 | wrapper declaration |

**RTSComponents/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `RTSComponents/ExperienceComponent/ExperienceComponent.cpp` | 1 | 261 | wrapper definition |
| `RTSComponents/ExperienceComponent/ExperienceComponent.h` | 1 | 105 | wrapper declaration |

**Scavenging/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Scavenging/AutoScavengeTrigger/AutoScavengeTriggerComponent.cpp` | 1 | 14 | named constant for player 1 / player 2 |

**Skirmish/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Skirmish/SkirmishOutcomeSubsystem.h` | 1 | 17 | declaration of a slot-1 helper / human flag |
| `Skirmish/SkirmishSetupTypes.h` | 1 | 119 | declaration of a slot-1 helper / human flag |

**SupplyPoints/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `SupplyPoints/SupplyPointTypes.h` | 3 | 14, 15, 105 | named constant for player 1 / player 2 |

**Units/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Units/Aircraft/GliderDelivery/GliderTankDelivery.cpp` | 1 | 25 | named constant for player 1 / player 2 |

**Utils/**

| file | sites | lines | used for |
| --- | ---: | --- | --- |
| `Utils/RTSBlueprintFunctionLibrary.cpp` | 2 | 2016, 2026 | definition of a slot-1 helper |
| `Utils/RTSBlueprintFunctionLibrary.h` | 2 | 922, 924 | declaration of a slot-1 helper / human flag |
| `Utils/RTS_Statics/RTS_Statics.cpp` | 34 | 71, 77, 90, 97, 98, 101, 110, 119, 132, 145, 149, 158, 175, 185, 189, 198, 211, 224, 226, 275, 285, 396, 402, 411, 468, 480, 484, 521, 538, 555, 740, 748, 755, 763 | first-controller getter (definition) |
| `Utils/RTS_Statics/RTS_Statics.h` | 2 | 66, 112 | first-controller getter (definition) |

## 4. OWNER sites: what each needs

"Owner at hand" is the owner value the code can read at that exact place. "When" says whether the lookup runs per
call or once and is cached. A cached pointer is harder: the owner may not be set yet when it is filled, and a unit
can change owner later (`URTSComponent::OnOwningPlayerChanged` exists; captured trucks, supply points, bunkers).

Target calls: `FRTSPlayerStates::GetResourceManagerOfPlayer`, `GetTechManagerOfPlayer`, `GetControllerOfPlayer`
(they exist, uncommitted). "Missing getter" means `FRTSPlayerStates` has nothing for it yet.

> **Correction from step 2 (lookups rewired per owner).** Three "gate today" entries in 3.1 were wrong and are
> marked there: `UEnergyComp::RemoveFromHumanGrid` and `UpdateEnergySupplied` are gated by `bM_IsOnHumanGrid`, not by
> the owner, so the energy component needs a stored "grid player" before those two can be looked up per owner (a
> lookup with the current owner would never deregister a building that just changed hands);
> `UFreezeStrikeSubsystem::GetDamageCauser` uses the first controller as a fallback for an AI strike. Rewired in
> step 2: `InfantryWeaponMaster` field kit mesh, `EnergyComp` register path and initial low-energy check,
> `RTSBarbedWireLine::ShowInsufficientResourcesText`, `Harvester::SetupPlayerResourceManagerReference`,
> `ResourceDropOff::GetHumanPlayerResourceManager`, `ResourceConverterComponent`, `SupplyPointSubsystem::DeliverCargo`,
> `FieldMine::BeginPlay`. Left: `ResourceDropOff::BeginPlay` cache (caches for every owner), the supply point faction
> and HQ lookups (need a per-player faction and HQ getter), `RTSBarbedWireLine::TryPayForPiece` (no gate).

### 4.1 Owner at hand, looked up per call (easiest)

| Site (function) | Owner at hand | Gate in front today | Note |
| --- | --- | --- | --- |
| `RTSComponents/RTSComponent.cpp` `On…InitializedLookingForUpgrades` (5) | own member `OwningPlayer` | `OwningPlayer != PlayerTechOwnerIndex` in the same function | Gate and lookup sit two lines apart; change both together |
| `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp` `GetShouldShowFieldKitMesh` | `M_OwningSquadUnit->GetOwningPlayer()` | `!= PlayerTechOwnerIndex` just above | Same shape as above |
| `Interfaces/Commands.cpp` `GetPlayerTechManagerForOwner` (+3 callers) | `FRTSPlayers::GetOwningPlayerOfActor(OwnerActor)` | none | One body fixes `ResearchTechnology`, `ExecuteResearchTechnologyCommand`, `GetAreTechnologyRequirementsMet`. Returns null for AI owners afterwards: check each caller handles null quietly |
| `Buildings/EnergyComponent/EnergyComp.cpp` (4 lookups) | `FRTSPlayers::GetOwningPlayerOfActor(GetOwner())` | `GetIsOwnedByHumanPlayer()`; treats "no owner" (`INDEX_NONE`) as human | Has an owner-change hook already. The component must leave the old owner's grid and join the new one |
| `Buildings/BarbedWireLine/RTSBarbedWireLine.cpp` `TryPayForPiece`, `ShowInsufficientResourcesText` | member `M_OwningPlayer` | pay: none (AI lines pass an empty cost and return early); text: `IsHumanPlayer` | Text gate is LOCAL, the manager read behind it is OWNER |
| `Buildings/FieldTrench/RTSFieldTrench.cpp` `TryPayForPiece`, `ShowInsufficientResourcesText`, `RefundPiece` | member `M_OwningPlayer` | same as the wire line | AI trenches start with an empty cost map (`EnemyBaseTrenchComponent`) |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp` `ApplyGlobalAbilityCooldownBonus`, `Remove…`, `GetPlayerGlobalAbilitiesManager` | `RTSComponent->GetOwningPlayer()` | `IsHumanPlayer` in Apply; none in Remove | Missing getter: abilities manager of a player (reachable as `GetControllerOfPlayer(...)->GetGlobalAbilitiesManager()`). Remove must reach the same manager Apply used, also after an owner change |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp` `CheckDoesPlayerHaveUnit` (standalone turret case) | member `M_OwningPlayer` | only reached for the player's manager | Replace `PlayerTechOwnerIndex` by `M_OwningPlayer` |
| `Units/Squads/Reinforcement/SquadReinforcementComponent.cpp` `TryGetResourceManager` | `M_SquadController->RTSComponent->GetOwningPlayer()` (used a few lines away) | none found | Check whether AI squads ever reinforce through this path |
| `SupplyPoints/SupplyPointSubsystem.cpp` `DeliverCargo` | parameter `OwningPlayer` | `!= SupplyPointConstants::PlayerOwner` returns early | Gate and lookup in one function |
| `SupplyPoints/SupplyPointSubsystem.cpp` `GetPlayerBaseTransform` | caller `GetSupplyBaseTransform(OwningPlayer)` has it; this function does not | `== PlayerOwner` in the caller | Missing getter: HQ of a player (`UGameUnitManager::GetPlayerHQ` is slot 1 only) |
| `SupplyPoints/SupplyPoint.cpp` `GetMiniMapIconOfHolder`, `ApplyFlagFaction`; `SupplyPointSubsystem.cpp` `LoadSupplyTruckClass` | `M_CaptureState.OwningPlayer` / `ProgressPlayer` / parameter | `== PlayerOwner` | Missing getter: faction of a player. `GetPlayerFaction` is one value per machine |
| `FactionSystem/FactionFlags/FRTS_FactionFlags.cpp` `SetupFactionFlagsForActorPrimitives` | `RTSComp->GetOwningPlayer()` read on the next lines | `OwningPlayer != 1` gives Soviet | Missing getter: faction of a player |
| `RTSComponents/…/ResearchTechnologyAbilityComp.cpp` `BeginPlay_SetActiveTechAbilityForFaction` | `GetOwner()`'s RTS component | none | Missing getter: faction of a player. Runs at BeginPlay |
| `Requirement/TechRequirement/TechRequirement.cpp`, `Requirement/UnitRequirement/UnitRequirement.cpp` `CheckIsRequirementMet` | parameter `Trainer` → its owner's RTS component | none (trainers are human-only today) | `UnitRequirement` has a `todo` that says exactly this |
| `RTSComponents/…/FieldMine.cpp` `BeginPlay`, `GlobalAbilities/RadixiteNuke`, `Sonnengewehr/SonnengewehrBeam` `GetDamageCauser`, `Enemy/FreezeStrike` `GetDamageCauser` | `M_OwningPlayer` / `M_RTSComponent->GetOwningPlayer()` / constant `FiringPlayer` | `IsHumanPlayer(owner)` | `GetControllerOfPlayer` covers it. What reads the causer (kill credit, XP) is not checked |
| `Player/PlayerResourceManager/PlayerResourceManager.cpp` `GetIsValidPlayerController` | `GetOwner()` (the manager is a component of its controller) | none | Trivial; no player index needed |

### 4.2 Owner at hand, but the pointer is cached (medium)

| Site (function) | Owner at hand | Cached when | Note |
| --- | --- | --- | --- |
| `GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp` `BeginPlay_InitPlayerResourceManager` | owner actor's RTS component | BeginPlay; used for pay, refund, can-pay per tick | **No gate.** AI-owned buildings carry a `UTrainerComponent` too (`EnemyStrategicAIComponent` legacy trainers, `StrikeDivisionSkirmishComponent`), so they cache the player's manager today; a null manager reports an error at line 1182. Whether an AI trainer ever pays through it was not traced |
| `Resources/Harvester/Harvester.cpp` `SetupPlayerResourceManagerReference` | owner actor's RTS component (already read by `GetIsOwnedByHumanPlayer`) | once, behind the human gate | A harvester without RTS component counts as player 1 |
| `Resources/ResourceDropOff/ResourceDropOff.cpp` `BeginPlay`, `GetHumanPlayerResourceManager` | owner actor's RTS component | BeginPlay and lazily on first delivery | Has an owner-change hook. `GetHumanPlayerResourceManager` is the one place deliveries are credited |
| `Game/GameState/GameResourceManager/GameResourceManager.cpp` `GetIsValidPlayerResourceManager` | none inside; `RegisterResourceDropOff` gets `OwningPlayer` as parameter | lazily, one pointer for the whole world | The single cached manager must become a lookup per registered owner |
| `Interfaces/Commands.cpp` `InitAbilityArray`, `UCommandData::EnsureIsValidPlayerResourceManager` | `FRTSPlayers::GetOwningPlayerOfActor(OwnerActor)` | at ability init, repaired lazily | **No gate**: AI units get the first controller's manager too. See 5.5 before touching it |
| `RTSComponents/ResourceConverter/ResourceConverterComponent.cpp` `Init_SetupResourceAndPoolManagers` | `M_RTSComponent->GetOwningPlayer()` | init, behind `PlayerId != 1` | Gate repeated in `OnResourceTick` |
| `RTSComponents/…/ResearchTechnologyAbilityComp.cpp` `RefreshOwnerReferences` | `GetOwner()`'s RTS component | on refresh | — |
| `PickupItems/Items/ResourcePickup/ResourcePickup.cpp` `BeginPlay_CachePlayerResourceManager` | none at BeginPlay; the picking unit's `RTSComponent->GetOwningPlayer()` in `OnTriggerBeginOverlap` | BeginPlay | Move the lookup to pickup time |
| `Scavenging/ScavengeObject/ScavengableObject.cpp` `GetIsValidPlayerController`, `RandomRewardPlayer` | not passed in; the scavenging squad is known to the caller (`BuriedVehicleSite` keeps `M_RecoveringPlayer` this way) | lazily | Needs the scavenging squad's owner passed down |
| `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp` `BeginPlay`, `BeginDestroy` | `RTSComponent->GetOwningPlayer()` | per call, but register and deregister must hit the same manager | Missing getter: build radius manager of a player. No gate today: AI trucks register their radius with the player's manager |
| `Units/Aircraft/VTOLDropship/VTOLDropshipAircraft.cpp` `DeliverResources` | the dropship's RTS component, or the payload's receiver if the mission sets one | per call | No gate. Used by mission deliveries; decide who the receiver is |

### 4.3 No owner at hand (hardest: needs the issuing player passed in)

| Site (function) | What is missing |
| --- | --- |
| `Player/SellMode/RTSSellRules.cpp` `MakeQuote`, `QuoteTrenchPiece`, `ComputeStorageOverflow`, `ExecuteSale` | The selling player. Today "target is owned by slot 1" stands in for "target is owned by the seller". The target's owner is at hand (refund can go to it); the seller is not |
| `Player/ConstructionPreview/BarbedWirePlacement…`, `FieldTrenchPlacement…` `OnPrimaryClick`; `TrenchModificationPlacement…` `FindTarget`, `EnsurePreview` | The player index of the controller that owns the placement component. `ACPPController` has no player index; `FRTSPlayerStates::GetLocalPlayer` is the stand-in until the command router carries the issuer |
| `Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.cpp` (4) | Static helper with only the actors; needs the building player as parameter |
| `Player/PlayerTechManager/PlayerTechManager.cpp` `ApplyTechnologyToCurrentUnits…` (5, `PlayerTechOwnerIndex`) | The player index of the manager's own controller |
| `TechTree/TechItem/TechItem.cpp` (2 lookups; `TryPayAndStartResearch` in `OnClickedTech`) | A widget pays and starts research straight on the first controller's managers. Local today; in multiplayer the click must become a request to the host with the issuing player |
| `Player/ConstructionPreview/TrenchModificationPlacement…` `OnPrimaryClick` (`PayForCosts`) | Same: the placement component pays directly. Needs the issuer, and the payment must run on the host |
| Callers of `FMoveUnitsFromConstruction::MoveOverlappingUnitsForPlayer1Away…` (`CPPConstructionPreview` 3, `TrainerComponent`, `NomadicVehicle::StartBuildingConstruction`, `RTSBarbedWireLine` 2) | The building player. `NomadicVehicle` and the wire line have their own owner at hand; an AI truck that starts building moves **slot 1** units away today |
| `GlobalAbilitiesManager.cpp` `CheckDoesPlayerHave…` (5) → `UGameUnitManager::GetHasPlayer…OfType` | `M_OwningPlayer` is at hand; the unit manager only has slot 1 versions of these queries (and `GetHasAnyAIPlayerUnitOfType` for the rest) |
| `Missions/MissionManager/MissionManager.cpp` `ExecuteGlobalAbility` / abilities manager of player | Owner is a parameter. `== 1` picks the first controller, anything else the AI controller: a second human has no branch |
| `Environment/…/ApartmentGarrisonSelectable.cpp` (constructor default) | Should follow the garrisoning squad's owner, which `ApartmentDestructibleActor::OnSoldierCoverSocketChanged` has |

## 5. Sites where a wrong classification is invisible in single-player and harmful in multiplayer

In single-player the local viewer, the only human and slot 1 are the same player, so every one of these behaves
the same whichever way it is rewired. The harm only shows with a second human.

### 5.1 Gate and lookup must change in the same step
Most economy sites are a pair: `IsHumanPlayer(owner)` (or `== 1`) and, a few lines later, a first-controller lookup.
- Gate becomes "is a human" but the lookup stays: human 2's harvester, drop-off, converter, pickup, supply truck
  and energy building all credit **the host**.
- Gate becomes "is the local player": on the host, human 2's economy stops (nothing is credited at all).
Pairs: `Harvester`, `ResourceDropOff` + `GameResourceManager`, `ResourceConverter`, `ResourcePickup`, `EnergyComp`,
`SupplyPointSubsystem::DeliverCargo`, `RTSComponent` tech upgrades, `InfantryWeaponMaster` field kit,
`BuildingExpansion` cooldown bonus, `FieldMine` / nuke / Sonnengewehr damage causer.

### 5.2 One wrapper, two meanings
- `UGlobalAbility::IsOwnedByPlayer` and `UGlobalAbilitiesManager::IsPlayerAbilityManager` (`M_OwningPlayer == 1`)
  gate **paying costs, mission grants and charges** (HUMAN) and also **the ability panel, hover text, aim UI and
  2D sound** (LOCAL). All HUMAN: the host builds a panel and plays sounds for the other player's manager. All
  LOCAL: the other player's abilities are free and uncounted on the host. The wrapper must be split first.
- `UHarvester::GetIsOwnedByHumanPlayer` and `UResourceDropOff::GetIsOwnedByHumanPlayer` gate both the resource
  binding (HUMAN) and floating text / storage visuals (LOCAL).
- `UPlayerTechManager::PlayerTechOwnerIndex` is used as a gate (HUMAN), as the owner whose units get a tech
  (OWNER) and as "the player" in a requirement check.
- `SupplyPointConstants::PlayerOwner` mixes capture rules (HUMAN), economy (OWNER) and flag / icon / timer / voice
  (LOCAL) in two files.

### 5.3 Presentation with no owner check at all
Correct today only because nobody but player 1 triggers them. With a second human they fire on the wrong screen.
- `SquadReinforcementComponent::Reinforce` (announcer) and `TryPayReinforcementCost` (error text).
- `ResearchTechnologyAbilityComp::TryPlayCompletedAnnouncerVoiceLine`.
- `TrainerComponent` voice line through its cached controller.
- `SquadController` voice lines and selection updates through its cached `PlayerController` (some callers check
  the owner first, some do not).
- Portrait voice lines in `Enemy/` and `SupplyPoints/` ("the enemy did X") play for whoever is the first
  controller, whether or not that player is the target.

### 5.4 Fog start and targeting visibility: LOCAL today, simulation tomorrow
- Fog start sites pick `Fow_Active` for `owner == 1` and passive enemy vision for everyone else
  (`SquadController::SetSquadVisionRange`, `SquadUnit::SetOwningPlayerAndStartFow`, both `MasterObjects/` bases,
  `StandaloneTurret`, `GlobalAbilityVisionBubble`, `FlareProjectile`, `GliderTankDelivery`,
  `RTSTrenchModification::InitVision`, `FowComp::OnOwnerOwningPlayerChanged`).
- `RTSFunctionLibrary::RTSIsVisibleTarget`, `RTSIsVisibleTargetOfOwner`, `RTSGetVisibleToMask` and
  `URTSTargetAcquisition::GetIsEngageableTarget` then let **slot 1 units target only what the local fog shows**
  (`not IsHidden()`), and every other owner use the AI rule.
- Classified LOCAL because the fog picture is the local viewer's. But it decides who may shoot. Treat it as
  HUMAN and human 2's units on the host target through the host player's fog. Leave it and human 2's units see
  like an AI. Neither is right; this group waits for the host visibility grid (design rule 6) and must not be
  touched by a rename step.
- Same family: `GA_SpiesInfiltration` (what counts as hidden), `AirDroppedMine` (conceal mines of non-slot-1
  owners), `LookoutTowerCaptureActor` (fog reveal), `TankMasterCrewRepair` (progress bar hidden "so enemy repairs
  never leak through the fog").

### 5.5 Lookups with no gate that AI units also run
- `ICommands::InitAbilityArray` gives **every** unit, AI units included, the first controller's resource manager,
  and `UCommandData::PayForAbilityCosts` has no owner check. If an AI unit ever uses an ability with a cost, the
  player pays for it today. Not verified whether that happens. Rewiring to "the owner's manager" makes the
  pointer null for AI units, and `EnsureIsValidPlayerResourceManager` then reports an error for each of them: a
  behaviour change in single-player unless the null case is made quiet for non-human owners.
- `NomadicVehicle` registers every truck's build radius, AI trucks included, with the player's manager.
- `VTOLDropshipAircraft::DeliverResources` credits the first controller whoever owns the dropship.

### 5.5.1 UI code that changes the economy directly
- `UTechItem::OnClickedTech` (a widget) calls `TryPayAndStartResearch` on the first controller's tech manager.
- `UTrenchModificationPlacementComponent::OnPrimaryClick` calls `PayForCosts` on its controller's resources.
- `FMoveUnitsFromConstruction` moves slot 1 units off any build site, also when an AI truck builds.
Both pay paths look LOCAL (they sit in UI / input code and use the local controller) but are economy writes. On
a client they would pay on the client's copy only. They are listed as OWNER so they are not swept up by step 7.

### 5.5.2 One "player" value for the whole world
- `ACPPGameState::RegisterPlayerFieldDefenseCostMlt` / `GetPlayerFieldDefenseCostMlt`: one discount list, applied
  inside `GetPlayerBxpData`. Two humans would share each other's Requisition Office discount.
- `UGameResourceManager` caches one resource manager for all drop-offs.
- `UGameUnitManager::GetPlayerHQ`, `GetPlayerCommandVehicle`, `GetHasPlayer…OfType`: slot 1 only. `MissionManager`
  defeat checks, the Blueprint wrappers and the freeze strike target use them.
- `SkirmishOutcomeSubsystem` and `SkirmishSetupTypes` carry `bIsHuman` per slot already (HUMAN done right), but
  `Resolve` accepts exactly one human and `SkirmishMatchSubsystem::MoveHumanStart` moves one start.

### 5.6 The local camera feeding the simulation
- `ARadixiteNuke::GetIsBlastInView` gates the hit-stop (global time dilation) on the local camera.
- `UGeometryDamageComponent::GetShouldDispatchFieldsAtLocation` skips physics fields far from the local camera, so
  destruction would differ per machine.
- `RTSOptimizer` reads the first controller's camera (known, design D7).
- `FreezeStrikeSubsystem::TryGetDebugFallbackTarget` aims at the local camera (debug path).
These are correctly LOCAL; the risk is leaving them local on the host when the result must be the same for
everyone.

### 5.7 TABLE sites that ignore the owner
- `FUnitResistanceDataHelpers::GetUnitResistanceData` and `FRTS_Statics::GetResourceCostsOfTrainingOption` always
  read table 1, whoever owns the unit. Both feed the HUD today. With per-player tables they must take the owner,
  or human 2 sees human 1's upgraded numbers.
- `RTSBlueprintFunctionLibrary` wreck rewards and `RTSSellRules` refunds read table 1 costs. Passing the real owner
  is **not** behaviour-preserving in single-player for AI-owned wrecks (they would switch to the enemy table).
- `FRTS_FactionFlags::GetPrimitiveDataFlagIndexForFaction` and `TankMaster::OnUnitDies_ThrowCrewBodies` hardwire
  "slot 1 is German, everyone else Soviet". A human on slot 2 gets a Soviet flag and Soviet crew bodies.
- `URTSTargetAcquisition::GetAddedAggroRangeForOwningPlayer` gives slot 1 the player aggro range and everyone else
  the enemy value: a balance asymmetry in 1v1.

### 5.8 "Mission" code that runs in skirmish
MISSION is assigned by folder. Three files that non-mission code reaches were taken out and classified per line:
`MissionManager.cpp` (included by `SkirmishOutcomeSubsystem`, the controller and the HUD; it picks the abilities
manager by `OwningPlayer == 1` and runs the lost-HQ / lost-command-vehicle / lost-all-units checks on slot 1
only), `FuelDeliveryDepotComponent.cpp` (used by skirmish AI) and `DirectionFindingManager.cpp` (minimap). Still
counted as MISSION but present in every world: world subsystems without `ShouldCreateSubsystem` that exist in every world
(`PlayerResourceSafetyNetSubsystem`, `PlayerSquadSafetyNetSubsystem`, `PlayerAirDropSubsystem`,
`MissionArrivalForceSubsystem`, `MissionTrainingRestrictionSubsystem`). Before a second human exists, confirm each
is inert in a skirmish match or give it the same treatment as non-mission code.

### 5.9 Slot-number assumptions that read like loops
`for (Player = FirstAIPlayer; Player <= MaxPlayers)` means "every player that is not the human" in
`GameUnitManager` (enemy health bar settings, `GetHasAnyAIPlayerUnitOfType`) and `EnemyControllerSubsystem`.
`SkirmishSetupTypes::Resolve` puts the human on slot 1 and rejects any other count than one human.
`FRTSPlayers::IsAIPlayer` is `!= 1`. A human on slot 2 is treated as an AI by all of these.

### 5.10 AI that only knows the first controller
`FEnemyAttackRoute::FindPlayerHQLocation` and `EnemyRunwaySortieBase::FindPlayerHQ` ask the first controller for
its HQ; `SkirmishPerceptionComponent::TryBindHumanAbilities` listens to the first controller's abilities only.
In co-op the AI would only ever attack and perceive the host. The guard in front
(`AreHostile(Player, RTSPlayers::HumanPlayer)`) looks like a proper relation check and hides it.

### 5.11 One faction per machine
`FRTS_Statics::GetPlayerFaction` reads the game instance. On a client it returns the client's faction and would be
applied to the host's units (flags, supply truck class, research set, minimap icon); on the host the client's
faction is unknown. Every OWNER site in 4.1 marked "faction of a player" depends on this.

### 5.12 Team colour
`FRTS_TeamColor` colours slot 1 units and leaves all others transparent. As LOCAL, each player sees only their own
units coloured; as it stands, every machine colours the host's units. Decide which look is wanted.

## 6. Suggested steps (smallest and safest first)

Each step is behaviour-preserving in single-player if the listed check holds. `FRTSPlayerStates` returns the first
controller's objects for slot 1 and null for every other owner, so a rewire is safe exactly where the old code
already did nothing for non-slot-1 owners: the rows with "yes" in the "gate today" column of table 3.1. Rows with
a bold **no** run for AI-owned instances today and are all in step 8.

| Step | Sites | Why safe | Check before merging |
| --- | --- | --- | --- |
| 1. Managers find their own controller | `PlayerResourceManager::GetIsValidPlayerController` | `GetOwner()` is the first controller in single-player | Component owner really is the controller |
| 2. Tech for the unit's owner | `RTSComponent` (5 gates + 5 lookups), `InfantryWeaponMaster::GetShouldShowFieldKitMesh`, `GlobalAbilitiesManager::CheckDoesPlayerHaveUnit` | Gate and lookup in one function; owner is a member; per call | Non-slot-1 owners still skip, as today |
| 3. Pay and refund on the owner | `RTSBarbedWireLine`, `RTSFieldTrench` (pay, refund), `SupplyPointSubsystem::DeliverCargo` | Owner at hand, per call; AI owners return before the lookup | AI lines and trenches keep an empty cost (the early return happens before the manager is read) |
| 4. Energy grid of the owner | `EnergyComp` (4 lookups + `GetIsOwnedByHumanPlayer`) | Per call, owner-change hook exists | The "no owner counts as human" case keeps reaching slot 1 |
| 5. Cached economy pointers (gated ones only) | `Harvester`, `ResourceDropOff` + `GameResourceManager`, `ResourceConverter` | Same manager as before for slot 1 | Owner is set before the cache is filled; cache is dropped on owner change; baseline resource-over-time counters unchanged |
| 6. Split the two-meaning wrappers | `UGlobalAbility::IsOwnedByPlayer`, `UGlobalAbilitiesManager::IsPlayerAbilityManager`, `GetIsOwnedByHumanPlayer` (harvester, drop-off), `SupplyPointConstants::PlayerOwner` uses | Two wrappers that both return today's value | Each caller moved to the right one (tables 3.2 and 3.7) |
| 7. LOCAL by name | `owner == 1` in `Player/CPPController.cpp`, `CommandTypeDecoder`, `GameUI/` (healthbar, minimap, hover, idle button, combat pings), announcers and voice lines in `Units/`, `Audio/`, `Music/` → `FRTSPlayerStates::IsLocalPlayer` | `GetLocalPlayer` returns 1 | Hot paths (healthbar, minimap icons) get no new per-tick lookup: read the local player once and keep it |
| 8. Ungated lookups (bold **no** in table 3.1) | `ICommands::InitAbilityArray` / `UCommandData`, `GetPlayerTechManagerForOwner`, `TrainerComponent`, `SquadReinforcementComponent`, `TechRequirement`, `UnitRequirement`, `ResearchTechnologyAbilityComp`, `ResourcePickup`, `NomadicVehicle` build radius and unit move-away, `VTOLDropshipAircraft`, `BuildingExpansion` cooldown removal, `ScavengableObject` | **Not automatically safe**: AI owners get null where they got the player's object | Decide per site what a non-human owner does; make null quiet; needs an owner play-test (orders and economy) |
| 9. Issuer-less player code | `RTSSellRules`, placement components, `FMoveUnitsFromConstruction` and its callers, `PlayerTechManager` tech application, `TechItem` pay-and-research, `GlobalAbilitiesManager::CheckDoesPlayerHave…` | Pass `GetLocalPlayer` as the issuer for now | Belongs with the command router work |
| 10. Damage causer controllers | `FieldMine`, `RadixiteNuke`, `SonnengewehrBeam`, `FreezeStrikeSubsystem` | `GetControllerOfPlayer(1)` is the first controller | What reads the causer |
| 11. TABLE | `CPPGameState` accessors (13), then literal `(1, …)` callers | Accessors already take a player index; only the inside changes | Callers that pass literal 1 for AI-owned things (5.7) need an owner decision first |
| 12. AI-TARGET | `FindPlayerHQLocation`, sortie targets, skirmish perception binding, item-site "hostile to slot 1" tests | With one human, "every hostile human" is slot 1 | Skirmish AI suites |
| 13. Slot assumptions | `SkirmishSetupTypes`, `EnemyControllerSubsystem`, `GameUnitManager` AI loops, `IsAIPlayer` | Only when a second human slot is allowed | `FourPlayerSkirmish` suite |
| 14. Per-player faction | every `GetPlayerFaction` OWNER site, `FRTS_FactionFlags`, crew bodies | Needs the per-player state to carry a faction | — |
| Later, not a rename | Fog start and targeting visibility (5.4), camera-gated simulation (5.6), UNSURE sites (3.5.1) | — | Waits for the host visibility grid and owner decisions |

Steps 1 to 4 touch no cached state and no busy file except `GlobalAbilitiesManager.cpp` (step 2) and can go in any
order. Step 5 is the first one that needs the baseline comparison. Steps 6 and 8 touch files other sessions have
open (`GlobalAbilitySystem/*`, `BuildingExpansion.*`).


# M3 multiplayer audit — remaining player-one assumptions

| Classification | Sites |
|---|---:|
| OK-LOCAL | 157 |
| OK-GATED | 281 |
| OK-SOLO | 88 |
| **DEFECT-OWNER** | **33** |
| **DEFECT-TEAM** | **69** |
| **DEFECT-VIEW** | **29** |
| **UNSURE** | **32** |
| **Total classified** | **689** |

**Scope.** Read-only C++ audit of the REV checkout, excluding `Game/Net/**`, tests and smoke code from the findings. I read M3 integration code to establish which legacy paths are bypassed. No files changed, Unreal execution, builds or Git writes.

**Counting.** Counts represent classified lookup or decision sites, including indirect helpers. Related expressions implementing one decision share a row. A defective helper and independently defective callers are counted separately where both require changes. Declarations, comments, unused constants and unrelated numeric matches are excluded. This is a static inventory, not a mechanically verified coverage guarantee.

**Reachability.** The M3 documentation explicitly leaves Berlin mission integration for S8. Mission defects below describe the behavior of the existing C++ parents when used by the planned co-op mission copies. They do not establish that every mission is currently instantiated on the M3 test map. Blueprint-dependent cases remain UNSURE where the intended recipient or configuration cannot be established from C++.

**Most urgent findings.** The reported global-ability bug is confirmed across all five unit categories. Other significant failures include guest resource converters, scavenging rewards, expansion cooldown bonuses, command decoding, single-HQ defeat, Berlin discovery, scripted enemy targeting and collision-channel-based triggers.

## Accessor conventions

The following abbreviations in the fix column refer to existing project accessors.

- **Owner** = `FRTSPlayers::GetOwningPlayerOfActor(Actor)` or the validated RTS component's `GetOwningPlayer()`.
- **Wallet(P)** = `FRTSPlayerStates::GetResourceManagerOfPlayer(this, P)`.
- **Tech(P)** = `FRTSPlayerStates::GetTechManagerOfPlayer(this, P)`.
- **Faction(P)** = `FRTSPlayerStates::FactionFor(this, P)`.
- **Viewer** = `FRTSPlayerStates::GetLocalPlayer(this)`.
- **Human(P)** = `FRTSPlayers::IsHumanPlayer(P)`.
- **Humans** = `FRTSPlayers::CaptureRoles().Human` in a match, with the solo human mask preserved.
- **Hostiles(P)** = `FRTSPlayers::GetActiveHostileMask(P)`.
- **HQ(P)** = `FRTSControllerBinding::Headquarters(this, P)`.
- **Abilities(P)** = owner-routed manager following `AMissionManager::ExecuteGlobalAbility` at lines 455–475. P2's authoritative manager is `ARTSSeatAuthority::Find(this)->Abilities`. A shared accessor would remove duplication.
- **Enemy** = `FRTSPlayers::EnemySeat()` or `FRTSMatchSlots::FirstEnemy()` where appropriate.

File references use unique basenames relative to `RTS_Survival/`. The matching subsystem is given by the section.

## Economy and resources

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-OWNER | ResourceConverterComponent.cpp:74 | InitResourceConverter | P2 converters return before initializing their wallet or timer. | Human(PlayerId), then Wallet(PlayerId). |
| DEFECT-OWNER | ResourceConverterComponent.cpp:615 | OnResourceTick | P2 conversion remains disabled even if initialization is repaired. Capturing a converter also risks retaining the previous wallet. | Human(PlayerId), refresh Wallet(PlayerId) on ownership change. |
| DEFECT-OWNER | ScavengableObject.cpp:499–514,545 | RandomRewardPlayer | The P2 controller's resource component is used instead of the authoritative guest wallet. That component is passive under M3, so the guest can complete scavenging without receiving resources. | Remove the first-controller prerequisite and use Wallet(RewardPlayer). |
| DEFECT-OWNER | MissionUnitOrders.cpp:118 | GivePlayerResources | A mission reward always enters the host economy. | Add a recipient owner and use Wallet(P), or explicitly distribute a team reward. |
| DEFECT-OWNER | PlayerResourceSafetyNetSubsystem.cpp:228–232 | GetPurchaseCost | Host faction prices and expansion discounts determine the guest's recovery requirements. | Read owner-specific stat tables and training prices. |
| DEFECT-OWNER | PlayerResourceSafetyNetSubsystem.cpp:240 | GetShortfall | P1's balance determines whether assistance is needed, regardless of which human lacks resources. | Wallet(P) for the monitored seat. |
| DEFECT-OWNER | PlayerResourceSafetyNetSubsystem.cpp:305 | BuildCrateContents | P1's stock determines how much a recovery crate contains. | Wallet(P) for the recipient. |
| DEFECT-OWNER | PlayerResourceSafetyNetSubsystem.cpp:329 | SendDrop | Assistance always goes to P1's HQ, including when P2 needs it. | HQ(P) and a recipient-bearing drop request. |
| UNSURE | SquadReinforcementComponent.cpp:35 | GetReinforcingPlayer | Missing ownership silently becomes P1 and could charge the host for an uninitialized guest squad. Normal initialized squads resolve correctly. | Establish whether reinforcement can run before ownership registration. Reject missing match owners. |
| UNSURE | ScavengableObject.cpp:263,493 | OnScavengingComplete / RandomRewardPlayer | An unresolved scavenger owner defaults to P1 for the reward and notice. | Verify owner availability for every scavenging entry point. Reject missing match owners. |
| UNSURE | VTOLDropshipAircraft.cpp:84,372 | ConfigureDeliveryPayload / DeliverResources | An unresolved delivery source redirects resources to P1. | Verify all payload producers provide an owned actor. Persist an explicit recipient seat. |
| UNSURE | BuriedVehicleSite.cpp:250 | GetRecoveringPlayerOrHuman | An unresolved recovering squad awards the recovered vehicle to P1. | Verify recovery callbacks preserve ownership. Fail closed in matches. |
| UNSURE | RTSBlueprintFunctionLibrary.cpp:511 | GetDestroyedTankHealth | Wreck health comes from the P1 stat table even for a guest vehicle. | Establish whether wreck health intentionally uses base balance or destroyed-owner upgrades. Use owner-specific data for the latter. |
| UNSURE | RTSBlueprintFunctionLibrary.cpp:531 | GetDestroyedTankVehiclePartsRewardAndScavTime | Tank salvage uses P1's cost table. | Establish the salvage pricing rule and pass the destroyed owner's seat if applicable. |
| UNSURE | RTSBlueprintFunctionLibrary.cpp:572 | GetDestroyedTeamWeaponRewardAndScavTime | Team-weapon salvage and scavenging duration use P1 squad prices. | Verify base versus owner-adjusted salvage. Use `GetSquadDataOfPlayer(P, ...)` if owner-adjusted. |
| UNSURE | RTSBlueprintFunctionLibrary.cpp:624 | GetDestroyedNomadicRewardAndScavTime | Nomadic salvage uses P1's prices regardless of the destroyed vehicle's owner. | Verify the intended price source and use `GetNomadicDataOfPlayer(P, ...)`. |

## Production, construction and building limits

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-TEAM | MissionTrainingRestrictionSubsystem.cpp:64 | RefreshPlayerTrainers | Changing a mission training restriction refreshes P1 trainers only. P2 trainers can retain stale availability despite the common order restriction. | Human(RTSComponent owner). |
| DEFECT-OWNER | BuildingExpansion.cpp:2444–2448 | PostInit_SetupAbilities | Guest-owned expansions initialized through this path obtain P1's ability list on the host. | `GetBxpDataOfPlayer(Owner, MyBxpType, this)` as already used at line 1170. |
| UNSURE | BuildingExpansion.cpp:677 | SetupCollisionHitByEnemy | Unresolved expansion ownership initially selects P1's collision side. A guest expansion could retain incorrect collision if ownership is established later without refreshing primitives. | Verify initialization ordering and reapply owner collision after registration. |
| UNSURE | FRTS_CollisionSetup.cpp:320,381,1006 | SetupEnemyVehicleMovementMeshCollision / SetupArmorCalculationMeshCollision / SetupCollisionWithBuildingPreview_ForOwningPlayer | Guest vehicles use the side-B placement response. Their bodies can block guest placement where host vehicles are ignored. | Trace the grid overlap exclusion list against P2 vehicles. Use placement-owner filtering after querying both channels. |
| UNSURE | TankMaster.cpp:2284 | BeginPlay_SetupCollisionVsBuildings | P2 tanks receive the overlap response used by enemy vehicles, including attached primitives. | Verify placement-grid behavior and separate preview-owner policy from physical collision side. |

## Research and technology

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| UNSURE | W_ActionUIDescription.cpp:189 | OnOverrideDescriptionForTechnology | The selected actor's missing technologies are calculated from the viewer's manager. During takeover, P1 can see P1 prerequisites when inspecting P2 research. | Verify takeover selection and tooltip refresh. Use Tech(Owner) or the corresponding owner mirror. |
| UNSURE | CPPGameState.cpp:652–683 | GetNomadicAbilities / GetSquadAbilities / GetTankAbilities / GetBxpAbilities | These four legacy getters read P1's raw ability tables. No production C++ caller was found in the checkout. | Establish external callers before changing them. Add owner-bearing getters or retire the unused functions. |
| UNSURE | RTSBlueprintFunctionLibrary.cpp:193 | GetPlayerFactionFromGameInst | Reads the game instance's faction directly, bypassing match faction resolution. Guest Blueprint callers could receive an unrelated faction. | Inspect Blueprint consumers. Use Faction(Viewer) or Faction(Owner). |

## Global abilities and airborne delivery

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-OWNER | GlobalAbilitiesManager.cpp:1225 → GameUnitManager.cpp:1528 | CheckDoesPlayerHaveSquad | P1's squad satisfies P2's requirement. A squad owned exclusively by P2 does not. | `GetHasSquadOfTypeForPlayer(M_OwningPlayer, SquadSubtype)`. |
| DEFECT-OWNER | GlobalAbilitiesManager.cpp:1231 → GameUnitManager.cpp:1523 | CheckDoesPlayerHaveTank | Guest tank requirements are evaluated against the host roster. | `GetHasTankOfTypeForPlayer(M_OwningPlayer, TankSubtype)`. |
| DEFECT-OWNER | GlobalAbilitiesManager.cpp:1237 → GameUnitManager.cpp:1533 | CheckDoesPlayerHaveNomadic | Guest HQ or other nomadic requirements use P1's buildings and trucks. | `GetHasNomadicOfTypeForPlayer(M_OwningPlayer, NomadicSubtype)`. |
| DEFECT-OWNER | GlobalAbilitiesManager.cpp:1243 → GameUnitManager.cpp:1538 | CheckDoesPlayerHaveBuildingExpansion | A host expansion unlocks the guest's ability, while a guest-only expansion does not. | `GetHasBxpOfTypeForPlayer(M_OwningPlayer, BuildingExpansionSubtype)`. |
| DEFECT-OWNER | GlobalAbilitiesManager.cpp:1249 → GameUnitManager.cpp:1543 | CheckDoesPlayerHaveAircraft | Guest aircraft requirements inspect P1's aircraft. | `GetHasAircraftOfTypeForPlayer(M_OwningPlayer, AircraftSubtype)`. |
| DEFECT-VIEW | GlobalAbilitiesManager.cpp:873 | GetHoverDescriptionForAbility | The requirement warning can disagree with P2's actual roster through the same five legacy checks. | Reuse the corrected owner-specific requirement query. |
| DEFECT-OWNER | BuildingExpansion.cpp:1646,1775 | ApplyGlobalAbilityCooldownBonus / GetPlayerGlobalAbilitiesManager | A guest cooldown-reducing expansion registers its multiplier on the host's abilities. | Abilities(Owner). |
| DEFECT-OWNER | BuildingExpansion.cpp:1666,1775 | RemoveGlobalAbilityCooldownBonus / GetPlayerGlobalAbilitiesManager | Removing or destroying the guest expansion unregisters against P1's manager. | Retain the registered seat or manager and unregister there. |
| DEFECT-OWNER | GliderTankDelivery.cpp:443–449 | RequestTankSpawn | The glider order retains P2 ownership, but neither tank spawn overload receives it. A standard P1-authored tank can land for the host. | Pass `M_Order.OwningPlayer` as the owner override on both spawn paths. |
| DEFECT-OWNER | GA_AircraftDrop.cpp:271–286 | SpawnTankDropAircraft | The normal path selects a class for the caller but omits the separate ownership override. The exact-class path also omits it. Guest drops can retain the Blueprint's P1 owner. | Pass `GetOwningPlayer()` through both async spawn overloads, before BeginPlay. |
| DEFECT-OWNER | PlayerAirDropSubsystem.cpp:147 | StartRunningAbility | Mission paradrops are initialized as P1 even when intended to replace P2 losses. | Carry the recipient through the payload and call `InitGlobalAbility(P, ...)`. |
| DEFECT-OWNER | PlayerAirDropSubsystem.cpp:189 | GetPlayerGlobalAbilitiesManager | All mission drops use the host's ability manager and flight setup. | Abilities(P). |
| DEFECT-OWNER | NomadicAirDeliveryTypes.h:100 → MissionAirDelivery.cpp:24,38,61 | DeliverPlayerNomadicByCargoPlane / DeliverPlayerHQByMammutGlider / DeliverPlayerVehicleByCargoPlane | All three order constructors retain the default P1 recipient. | Require an explicit owner in match delivery orders. |
| DEFECT-OWNER | NomadicAirDeliverySubsystem.cpp:303,324–325 | StartCargoPlaneRun | Both the carrier and attached payload can retain their Blueprint ownership even when the delivery order says P2. | Spawn aircraft and payload with `Order.OwningPlayer` explicitly. |
| DEFECT-OWNER | MissionAirDelivery.cpp:165–171 | AirDelivery_RegisterPlayerHQ | A delivered guest HQ is offered to P1's controller. Its local-owner guard rejects the registration. | Register through the recipient's authoritative HQ binding and Wallet(P). |
| UNSURE | NomadicAirDeliverySubsystem.cpp:159,224,279,362,469 | GetPlayerGlobalAbilitiesManager | Approach edges and flight paths are derived from P1's start. The intended approach policy for scripted deliveries is unspecified. | Verify whether approach is scripted or recipient-relative. Use Abilities(P) when recipient-relative. |
| UNSURE | RadixiteNuke.cpp:898 | GetDamageCauser | P2's blast and radiation report P1's controller as damage causer. The owner-relative AOE filter is separate. | Check kill credit, experience and damage listeners. Supply an owner-aware damage source. |
| UNSURE | SonnengewehrBeam.cpp:671 | GetDamageCauser | P2 beam damage is passed to `TakeDamage` with P1's controller. | Trace damage attribution consumers and provide a seat-specific causer. |
| UNSURE | FreezeStrikeSubsystem.cpp:758–763 | GetDamageCauser | Human casts first request an AI controller, whose helper can fall back to the default enemy controller, then fall back to P1. | Verify human-cast availability and damage attribution. Branch on Human(FiringPlayer) first. |

## Enemy AI targeting, strategy and perception

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-TEAM | EnemyAttackRoute.cpp:212–217 | FindPlayerHQLocation | The common attack-route helper immediately chooses P1's HQ. P2 is never considered while P1 survives. | Enumerate HQ(P) for hostile human seats and accept a target-selection policy. |
| DEFECT-TEAM | EnemyAttackRoute.cpp:233 | FindPlayerHQLocation | The world-search fallback also requires owner 1. After P1 loses its HQ, attackers can find no HQ despite P2 surviving. | Human(Owner) and hostility to the requesting AI. |
| DEFECT-TEAM | EnemyWaveSpawner.cpp:462 | AppendRouteToPlayerHQ | Scripted waves append only the host HQ or fail to append a destination after its destruction. | Select a living hostile HQ per wave and distribute waves across both. |
| DEFECT-TEAM | EnemyBattalionMuster.cpp:541 | LaunchBattalion | Heavy battalions cannot select the guest base and can abort when P1 has no HQ. | Select from living hostile HQs. |
| DEFECT-TEAM | EnemyRunwaySortieBase.cpp:511–513 | FindPlayerHQ | HQ-targeting sorties only attack P1. | Select HQ(P) from hostile humans. |
| DEFECT-TEAM | EnemyRunwaySortieBase.cpp:524 | FindRandomPlayerUnit | P2 infantry never enter the random sortie target pool. | `GetSquadUnitsOfPlayers(Hostiles(GetEnemyPlayer()))`. |
| DEFECT-TEAM | EnemyRunwaySortieBase.cpp:531 | FindRandomPlayerUnit | P2 tanks and nomadics never enter that pool. | `GetTanksOfPlayers(Hostiles(GetEnemyPlayer()))`. |
| DEFECT-TEAM | FreezeStrikeSubsystem_TryPickTarget.inl:27–29 | TryPickTarget | The safe radius protects only P1's HQ. Guest clusters near their own HQ remain eligible. | Check every protected hostile HQ in `FreezeStrikeRules`, preserving the existing radius. |
| DEFECT-TEAM | SkirmishConstructionComponent.cpp:296–298 | SurveyWorld | Construction planning records P1's HQ as the only human hostile start, biasing defenses and expansion planning. | Append each hostile human HQ to `Survey.HostileStarts`. |
| DEFECT-TEAM | SkirmishDefenseLineComponent.cpp:734–736 | GetThreatPoints | Defensive lines omit the guest's base as a threat direction. | Add threats for every hostile HQ(P). |
| DEFECT-TEAM | SkirmishDefenseLineComponent.cpp:1194–1196 | GetAttackOrigins | Route planning never builds an approach from P2's base. | Enumerate hostile human HQs alongside AI controllers. |
| DEFECT-TEAM | SkirmishWallComponent.cpp:1114–1116 | GetEnemyDirection | The wall planner can face the more distant host even when P2 is the nearest opponent. | Run `Consider` for every hostile HQ(P). |
| DEFECT-TEAM | SkirmishPerceptionComponent.cpp:392–399 | TryBindHumanAbilities | AI subscribes only to P1's ability manager. Guest barrages and airstrikes produce no corresponding ability evidence. | Bind each authoritative human manager, including the guest seat authority, retaining one handle per seat. |
| DEFECT-TEAM | SkirmishPerceptionComponent.cpp:428 | OnHumanAbilityAimed | Hostility is tested against P1 regardless of the actual caster. | Use `Ability->GetOwningPlayer()` and Hostiles(Player). |
| DEFECT-TEAM | SkirmishPerceptionComponent.cpp:442 | OnHumanAbilityAimed | Any guest barrage reaching the handler is attributed to P1. | `ReportBarrage(Ability->GetOwningPlayer(), ...)`. |
| DEFECT-TEAM | SkirmishPerceptionComponent.cpp:446 | OnHumanAbilityAimed | Guest strike markers are recorded under P1, corrupting later evidence correlation. | Store the actual caster's seat. |
| DEFECT-TEAM | SkirmishPerceptionComponent.cpp:447 | OnHumanAbilityAimed | Guest air attacks raise threat evidence against P1. | `ReportAirAttack(Ability->GetOwningPlayer(), ...)`. |
| DEFECT-TEAM | EnemyFallbackSubsystem.h:26 → EnemyFallbackSubsystem.cpp:49,226 | StartFallbackWatch / CheckOneSquad | Default fallback settings watch slot 2. Unmodified Berlin settings can send guest squads fleeing while ignoring Soviet squads, breaking runner discovery. | Resolve the legacy enemy default to Enemy on match installation. Preserve explicit standalone AI settings. |
| DEFECT-TEAM | FunctionLibary.cpp:623–630 | RTSGetVisibleToMask | When the host grid has no answer, P2 is included in the legacy AI visibility mask and excluded from the human visibility bit. Off-grid arrivals and early snapshots can receive incorrect visibility. | Construct fallback masks from the active human and AI roles, preserving shared vision. |
| UNSURE | DecoyRadioTruck.cpp:119–125 | TryStartAfterGameStart | The truck waits only for the host's legacy start-control component. M3 bypasses its ordinary startup. | Establish whether the actor can start before synchronized release. Use the match start gate. |

## Missions, discovery, objectives and defeat

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-TEAM | GameUnitManager.cpp:1829 | GetPlayerHQ | The shared HQ helper searches P1's tank bucket exclusively. It cannot represent the surviving guest HQ. | Add an owner-specific lookup backed by HQ(P), plus a living-human-HQ query. |
| DEFECT-TEAM | DontLoseHQMission.cpp:74–83,117–136 | TryFindAndBindPlayerHQ / HandlePlayerHQDied | The mission binds one host HQ and schedules defeat when it dies, even with P2's HQ alive. | Track both HQs, re-evaluate on every death, defeat only after both are destroyed. |
| DEFECT-TEAM | GameUnitManager.cpp:1796 | GetPlayerCommandVehicle | Commander discovery searches only P1's tanks. | Add `GetCommandVehicleForPlayer(P)` and human-roster queries. |
| DEFECT-TEAM | MissionManager.cpp:512 | StartCommandVehicleWarningSystem | P2's commander is never monitored by the warning system. | Bind warnings per applicable human commander. |
| UNSURE | DontLoseCommanderMission.cpp:72–81,136 | TryFindAndBindPlayerCommandVehicle / HandleCommandVehicleDied | If retained in co-op, the loss of P1's commander can end the entire match despite surviving HQs. | Verify the copied objective chain. Disable this loss rule for co-op or explicitly define team commander requirements. |
| DEFECT-TEAM | MissionManager.cpp:1615 | GetHasPlayerUnitsForLostAllUnitsCheck | P2 squads do not prevent an erroneous lost-all-squads reinforcement trigger. | Query `GetHasSquadOfTypeForPlayer` across Humans. |
| DEFECT-TEAM | MissionManager.cpp:1617 | GetHasPlayerUnitsForLostAllUnitsCheck | P2 tanks do not prevent a lost-all-tanks trigger. | Query `GetHasTankOfTypeForPlayer` across Humans. |
| DEFECT-TEAM | MissionManager.cpp:1619 | GetHasPlayerUnitsForLostAllUnitsCheck | P2 nomadics do not prevent a lost-all-nomadics trigger. | Query `GetHasNomadicOfTypeForPlayer` across Humans. |
| DEFECT-TEAM | MissionManager.cpp:1661 | TryGetLostAllUnitsLocationByType | The commander-location fallback ignores P2's surviving commander. | Select an eligible human commander or the explicit recipient. |
| DEFECT-TEAM | MissionManager.cpp:1664 | TryGetLostAllUnitsLocationByType | The HQ-location fallback fails when only the guest HQ survives. | Enumerate HQ(P) across Humans. |
| DEFECT-TEAM | MissionManager.cpp:1690 | TryGetFallbackPlayerTankLocation | The final tank fallback considers P1 only. | `GetTanksOfPlayers(Humans)`. |
| DEFECT-OWNER | MissionManager.cpp:1756 | ExecuteLostAllUnitsGlobalAbility | The recovery ability is always cast for P1, even after correcting its trigger and destination. | Pass the chosen recipient into the already seat-aware `ExecuteGlobalAbility`. |
| DEFECT-TEAM | MissionBase.cpp:265–266 | DoesPlayerHaveAnySquadsOfType | Guest squads never contribute to objective counts. | Sum `GetPlayerSquadCountOfTypes` across Humans. |
| DEFECT-TEAM | MissionBase.cpp:278–279 | DoesPlayerHaveAnyTankMastersOfType | Guest tanks never contribute to objective counts. | Sum `GetPlayerTankCountOfTypes` across Humans. |
| DEFECT-TEAM | MissionBase.cpp:293–294 | DoesPlayerHaveAnyBuildingExpansionsOfType | P2 expansions cannot satisfy building objectives. | Sum `GetPlayerBxpTotalCountOfTypes` across Humans. |
| DEFECT-TEAM | MissionBase.cpp:307–308 | DoesPlayerHaveAnyAircraftMastersOfType | P2 aircraft cannot satisfy aircraft objectives. | Sum `GetPlayerAircraftCountOfTypes` across Humans. |
| DEFECT-TEAM | MissionBase.cpp:1421–1424,1445–1470 | FindActorInRange | A player search excludes P2. An enemy search can return P2 because the guest uses the enemy object channel. | Query both object channels and filter by Human(Owner) or hostility. |
| DEFECT-TEAM | MissionBaseBuilding.cpp:34,139 | GetIsOwnedByPlayer / GetPlayerNomadicsOfType | P2 nomadics are excluded from mission searches, including Berlin HQ fallback. | Human(Owner). |
| DEFECT-TEAM | MissionBaseBuilding.cpp:34,172 | GetPlayerBuiltBuildingExpansionCountOfTypes | Completed P2 buildings do not count toward construction objectives. | Human(Owner), preserving completion checks. |
| DEFECT-TEAM | PlayerUnitsNearMissionTrigger.cpp:61–70 | GetIsPlayerUnitInRadius | P2 cannot activate proximity objectives, including the derived Forge station sighting trigger. | Query both collision channels, validate a living human-owned unit before returning true. |
| UNSURE | TriggerArea.cpp:67,103–120 | SetupOverlapLogic / OnCollisionBeginOverlap | Blueprint mission areas configured with `OverlapPlayer` exclude P2. `OverlapEnemy` can wrongly fire for P2. | Inspect copied trigger configurations. Introduce a team-aware match filter after a both-channel overlap. |
| DEFECT-TEAM | Mission_BerlinStayUndetected.cpp:333–345 | GetPlayerHQActor | Alarm response and Reichstag attack targeting select P1's HQ exclusively, including the fallback. | Enumerate living hostile HQs or hand the response to the co-op AI coordinator. |
| DEFECT-TEAM | Mission_BerlinStayUndetected.cpp:355–369 | GetPatrolTargetLocation | Patrols prioritize the host even when the guest caused the alarm or is the only remaining base. | Select the responsible or nearest living human HQ. |
| DEFECT-TEAM | Mission_BerlinStayUndetected.cpp:397 | GetClosestPlayerUnitLocation | A fleeing guard's alarm location ignores nearby guest infantry. | `GetSquadUnitsOfPlayers(Humans)`. |
| DEFECT-TEAM | Mission_BerlinStayUndetected.cpp:401 | GetClosestPlayerUnitLocation | The alarm location also ignores guest tanks and nomadics. | `GetTanksOfPlayers(Humans)`. |
| DEFECT-TEAM | Mission_BerlinStayUndetected.cpp:453,482–495 | SendPatrolsToCheckPlayerBase | The eight-minute check routes both patrols toward the host and may send none if its HQ is gone. | Assign one eligible patrol per living human HQ, as specified by the co-op decision. |
| DEFECT-TEAM | Mission_BerlinStayUndetected.cpp:522–537 | StartListeningToPlayerAbilities | Guest reconnaissance and strike orders over protected areas can fail to raise the alarm. | Bind both authoritative ability managers and retain separate delegate handles. |
| DEFECT-TEAM | SecureBaseMission_PollAssaultTrigger.inl:22 | PollAssaultTrigger | A guest unit entering the assault trigger cannot start the response. | Human(Owner). |
| DEFECT-TEAM | SecureBaseMission.cpp:857 | FindLivingIntelSquad | Only P1 is excluded from the enemy intel-squad search. A matching guest squad may be selected as enemy intel. | Require `IsValidAIPlayer(Owner)` or explicit hostility. |
| DEFECT-OWNER | SecureBaseMission.cpp:735–758 | LaunchAirSupport | Support always uses P1's manager and ability owner. | Select the support recipient and use Abilities(P). |
| DEFECT-OWNER | SecureBaseMission.cpp:876–878 | GrantAbilityToPlayer | The guest cannot receive this mission ability grant. | Grant through Abilities(P) for the intended recipient or each eligible human. |
| DEFECT-TEAM | SovietCounterattackMission.cpp:614–621 | GetHQLocation | Ground routes and wave facing use P1's HQ or a fixed fallback even when P2 has a living HQ. | Choose HQ(P) per wave and share the pressure. |
| DEFECT-TEAM | SovietCounterattackMission.cpp:1721 | Positions_FindHeldIndex | P2 dug-in tanks cannot hold defensive positions for the team objective. | Human(Owner), retaining the existing distance and dig-in tests. |
| DEFECT-OWNER | SovietCounterattackMission.cpp:1795–1802 | Positions_OnWavesStart | The all-positions reward goes exclusively to P1, including positions held by P2 after the count fix. | Explicit team-reward distribution through Wallet(P). |
| DEFECT-OWNER | SovietCounterattackMission.cpp:2435–2436 | BaseReinforcements_GetDropPoint | Reinforcements select the host base, ignoring the guest base. | HQ(recipient). |
| DEFECT-OWNER | SovietCounterattackMission.cpp:2522–2526 | DropBaseReinforcements | The host faction chooses the reinforcement payload and glider ability for the entire team. | Faction(recipient), with separate owner-bearing drops. |
| DEFECT-TEAM | MissionPlayerParadrop.cpp:66 | GetParadropPointNearPlayerTanks | Guest tanks are ignored when choosing a reinforcement landing point. The drop can fail with guest-only armor. | `GetTanksOfPlayers(Humans)` or recipient-specific tanks. |
| DEFECT-TEAM | BuildingFreeDropSpots.cpp:94 | GetIsNearUnfoldingNomadic | P2's unfolding buildings are omitted from delivery clearance checks. | `GetTanksOfPlayers(Humans)`, or all affected owners for physical clearance. |
| DEFECT-TEAM | PlayerSquadSafetyNetSubsystem.cpp:118 | CountPlayerSquads | P2 squads do not suppress emergency reinforcement drops. The team can receive replacements while already above its threshold. | Count living squads across Humans or keep separate configured seat thresholds. |
| DEFECT-TEAM | PlayerResourceSafetyNetSubsystem.cpp:173 | GetIsPlayerHQStanding | Assistance can stop when P1 loses its HQ while P2 remains alive. | Check the monitored HQ(P) or any living human HQ for team rules. |
| DEFECT-TEAM | PlayerResourceSafetyNetSubsystem.cpp:184–185 | GetIsPurchaseOwned | A P2 expansion cannot satisfy the recovery purchase condition. | Check the configured recipient or aggregate Humans. |
| DEFECT-TEAM | PlayerResourceSafetyNetSubsystem.cpp:197 | GetIsUnitOwned | Recovery squad ownership checks ignore P2. | Check the recipient or aggregate human squad counts. |
| DEFECT-TEAM | PlayerResourceSafetyNetSubsystem.cpp:204 | GetIsUnitOwned | Recovery vehicle and nomadic checks ignore P2. | Use the recipient bucket or `GetTanksOfPlayers(Humans)`. |
| DEFECT-TEAM | MissionUnitOrders.cpp:33 | GatherPlayerUnits | Scripted route orders omit guest tanks. | `GetTanksOfPlayers(Humans)`, preserving area filtering. |
| DEFECT-TEAM | MissionUnitOrders.cpp:40 | GatherPlayerUnits | Scripted route orders omit guest infantry. | `GetSquadUnitsOfPlayers(Humans)`, preserving squad deduplication. |
| DEFECT-OWNER | MissionArrivalForceSubsystem.cpp:85–112 | StartHQ | Existing HQ discovery and the new HQ spawn both address P1. This cannot establish the required second HQ. | Run a separate arrival context per human, using HQ(P) and explicit spawn ownership. |
| DEFECT-OWNER | MissionArrivalForceSubsystem.cpp:135–140 | TakeOverHQ | HQ registration and mission initialization always use the host controller. | Bind the HQ to its economic owner and apply that owner's starting resources. |
| DEFECT-OWNER | MissionArrivalForceSubsystem.cpp:200 | ScheduleColumns | The entire arrival roster is selected from the host faction. | Faction(P) per arrival context. |
| DEFECT-OWNER | MissionArrivalForceSubsystem.cpp:251–254 | SpawnUnit | Both arrival spawn branches explicitly create P1 units, including any column intended for P2. | Pass the arrival context's owner to both spawn branches. |
| UNSURE | MissionManagerStart.inl:13–14,84 | Resolve / GetPlayerCommander | The match-level faction and commander use the host's choices. Some global mission decisions may intentionally use a lead player. | Identify every co-op mission consumer and use per-seat choices for personal effects. |
| UNSURE | MissionBase.cpp:766–772 → MissionManager.cpp:370 | GetPlayerFaction | Host-authoritative mission logic exposes only one faction to Blueprint consumers. | Inspect copied mission faction branches and introduce an owner argument where grants or rosters differ. |
| UNSURE | MissionBase.cpp:2982,3005,3077–3220 | AsyncSpawnActor / AsyncSpawnActorAtLocation / SpawnPlayer* | Thirteen faction-specific spawn wrappers select the host's variant and rely on default actor ownership. The intended beneficiary of each scripted spawn is content-dependent. | Review every co-op Blueprint call. Use Faction(P) and an explicit spawn owner. |
| UNSURE | MissionUnitOrders.cpp:112 | GetHasPlayerProfileLoaded | A mission waiting for player readiness reads only the host's profile state. M3 bypasses normal profile loading. | Inspect mission consumers and replace match readiness checks with the synchronized start and owner-baseline gates. |

## Supply, capture and scavenging

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-TEAM | EnemySupplyPointResponse.cpp:121 | OnSupplyPointOwnerChanged | A guest capture never causes the scripted Soviet retake response. | Human(ChangedSupplyPoint owner), retaining the first-capture policy. |
| DEFECT-TEAM | SurrenderingCargoTruck.h:111 → SurrenderingCargoTruck.cpp:334,636 | GetIsCaptorUnitWithin / Surrender_ChangeOwnerToCaptor | Default convoy surrender watches only P1 and assigns captured trucks to that fixed seat. Guest units cannot independently capture them. | Search eligible human captors, retain the actual winning owner and transfer the truck to that seat. |
| DEFECT-TEAM | DirectionFindingManager.cpp:217 | GetIsStationHeldByPlayer | A station captured by P2 is reported as unheld. | Human(station owner). |
| DEFECT-TEAM | DirectionFindingManager.cpp:518 | ApplyStationOwner | P2 captures do not activate the real or decoy direction-finding wedges, blocking shared discovery progression. | Human(station owner) in both solver updates. |
| DEFECT-TEAM | AutoScavengeTriggerComponent.cpp:22,36 | Constructor / BeginPlay | The trigger listens only on the P1 object channel, so guest scavengers cannot generate the required overlap. | `OverlapBoth` in matches, followed by human ownership filtering. |
| DEFECT-TEAM | AutoScavengeTriggerComponent.cpp:106 | OnTriggerBeginOverlap | Even if P2 enters the overlap, its squad is explicitly rejected. | Human(Owner), retaining scavenger ability and command checks. |
| UNSURE | OreHeapStation.h:65 → OreHeapStation.cpp:204–206 | KnockOutStation | The default knocked-out owner is 2. An unchanged Soviet-authored station would transfer to the guest. | Inspect co-op asset overrides. Translate legacy enemy defaults through Enemy. |
| UNSURE | WallGate.h:32,180 → WallGate.cpp:89,193–218 | UWallGateRTSComponent / BeginPlay_ResolveAllowedPlayer | A legacy enemy gate with both defaults still at 2 can belong to P2, allowing allies through Soviet defenses. | Inspect gate ownership and placement resolution. Map authored enemy defaults to Enemy before gate initialization. |

## Veterancy and experience

No confirmed direct player-one defect in the experience component. Its misleadingly named `GetIsPlayerOneOwnedUnit` resolves through `FRTSPlayers::IsHumanPlayer`, and the tested branch controls veterancy effects.

The three damage-causer uncertainties in the abilities section remain relevant to kill attribution and experience.

## UI, selection, commands and HUD

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-VIEW | W_IdleUnitButton.cpp:245 | GetIsOwnedByPlayer | The guest's idle-harvester and idle-nomadic searches select P1's units and omit P2's own. | `FRTSPlayerStates::CanLocalControl` or `IsLocalPlayer` according to takeover behavior. |
| DEFECT-VIEW | GameUnitManager.cpp:670 | ApplyPlayerTankHealthBarVisibilityStrategy | Changing friendly tank health-bar settings refreshes only P1's tanks. | Apply to every human bucket, matching the existing squad logic. |
| DEFECT-VIEW | GameUnitManager.cpp:699 | ApplyPlayerNomadicHealthBarVisibilityStrategy | P2 nomadic health bars retain stale settings. | Iterate human buckets. |
| DEFECT-VIEW | GameUnitManager.cpp:705 | ApplyPlayerBxpHealthBarVisibilityStrategy | P2 expansion health bars retain stale settings. | Iterate human buckets. |
| DEFECT-VIEW | GameUnitManager.cpp:712 | ApplyPlayerAircraftHealthBarVisibilityStrategy | P2 air unit health bars retain stale settings. | Iterate human buckets. |
| DEFECT-VIEW | UnitDataHelpers.cpp:222 | GetUnitResistanceData | The selected guest tank or harvester displays P1's resistance upgrades. | `GetTankDataOfPlayer(Owner, ...)`. |
| DEFECT-VIEW | UnitDataHelpers.cpp:232 | GetUnitResistanceData | Guest nomadic resistance tooltips use P1's tables in both vehicle and deployed modes. | `GetNomadicDataOfPlayer(Owner, ...)`. |
| DEFECT-VIEW | UnitDataHelpers.cpp:240 | GetUnitResistanceData | Expansion resistance uses the viewer's table, so inspecting an ally or enemy can display the wrong upgrades. | `GetBxpDataOfPlayer(Owner, ...)`. |
| DEFECT-VIEW | UnitDataHelpers.cpp:244 | GetUnitResistanceData | Aircraft resistance always comes from P1. | `GetAircraftDataOfPlayer(Subtype, Owner)`. |
| DEFECT-VIEW | FRTS_FactionFlags.cpp:19 | SetupFactionFlagsForActorPrimitives | P1's vehicles can receive the guest viewer's faction artwork on a mixed-faction client. | Faction(Owner). |
| DEFECT-VIEW | FRTS_FactionFlags.cpp:70 | GetPrimitiveDataFlagIndexForFaction | P2 vehicles receive Soviet flag indices. The separate M3 team-color painting does not repair this flag selection. | Human(Owner), then owner-specific faction atlas lookup. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:378 | Decode_Character | P2 characters are decoded as enemies, including the guest's own characters. | `FRTSPlayers::AreAllied(Viewer, Owner)`. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:421 | Decode_HpActor | P2 buildings and HP actors are classified as hostile, affecting interactions such as repair. | `AreAllied(Viewer, Owner)`. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:509 | Decode_HpPawn | Guest pawns can produce hostile actions and cursor feedback instead of allied interactions. | `AreAllied(Viewer, Owner)`. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:589 | GetIsActorAlliedToPlayer | Cargo, tow and team-weapon decoding explicitly asks whether the target belongs to faction 1. | Resolve Viewer and compare alliances independently of neutral checks. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:616 | IsOfFaction | The HP pawn branch accepts only P1 ownership. | `AreAllied(Viewer, Owner)`. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:624 | IsOfFaction | The HP actor branch accepts only P1 ownership. | `AreAllied(Viewer, Owner)`. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:632 | IsOfFaction | Guest squad members cannot be recognized as allied through their squad controller. | Compare Viewer against the squad controller's owner. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:643 | IsOfFaction | Guest field constructions are treated as foreign. | `AreAllied(Viewer, Owner)`. |
| DEFECT-VIEW | PlayerCommandTypeDecoder.cpp:651 | IsOfFaction | The generic RTS component fallback rejects all P2 targets. | Centralize the alliance predicate while preserving neutral handling. |
| DEFECT-VIEW | RTSBlueprintFunctionLibrary.cpp:1995 | GetPlayerCommandVehicle | Guest Blueprint consumers receive P1's commander or null. | Viewer-specific command-vehicle getter, with a separate team query for missions. |
| DEFECT-VIEW | RTSBlueprintFunctionLibrary.cpp:2005 | GetPlayerHQ | Guest Blueprint consumers receive P1's HQ or null. | HQ(Viewer), with a separate team query for missions. |
| DEFECT-VIEW | ApartmentDestructibleActor.cpp:238 | OnSoldierCoverSocketChanged | P2 soldiers occupying an apartment never make it selectable for their owner. | Track occupants by human owner and derive local selection eligibility. |
| DEFECT-VIEW | ApartmentGarrisonSelectable.cpp:32 | UApartmentGarrisonRTSComponent | The selectable apartment proxy always has owner 1, even after admitting P2 occupants. | Resolve the relevant occupant seat and use local-control eligibility. |
| DEFECT-VIEW | GameUnitManager.cpp:865 | UpdateActorData | The target snapshot debug display labels P2 actors as enemies. This is diagnostic only. | Test `Unit.OwnerBit & Humans`. |
| DEFECT-VIEW | InfantryWeaponMaster.cpp:426–427 | OnTargetsFound | Debug targeting colors and labels describe P2 fire as enemy fire. | Human(M_OwningPlayer) and an explicit seat label. |
| DEFECT-VIEW | CPPTurretsMaster.cpp:1891–1893 | SetTarget | The updated human-role check still prints “Targeted by P1” for P2 turrets. | Format the actual owning seat. |

The command-decoder findings have gameplay consequences through `CPPController.cpp:4929,6349,6355`. Incorrect local classification can prevent the intended command from being submitted to the authoritative executor.

## Audio and mission notifications

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-VIEW | MissionBase.cpp:1046–1057 | PlayPlayerAnnouncerLine | Mission announcements explicitly target P1. Guest mission and defeat announcements have no equivalent recipient route here. | Publish a shared mission cue or route an owner notice to each intended human. |

## Other gameplay, collision and ownership

| Class | File:line | Function | Two-human failure | Fix direction |
|---|---|---|---|---|
| DEFECT-TEAM | WallTankBreachComponent.cpp:187–195 | OnWallCollisionSetUp | Ordinary breachable walls suppress side-B overlaps, preventing P2 tanks from producing breach events. | Enable both channels for match breach detection and filter the actual tank owner. |
| DEFECT-TEAM | WallTankBreachComponent.cpp:300 | GetIsBreachingTank | P2 medium and heavy tanks are explicitly rejected from ordinary breaching. | Human(tank owner), retaining vehicle-class restrictions. |
| DEFECT-TEAM | WallTankBreachComponent.cpp:309 | GetIsBreachingTank | P1 can breach a P2-owned wall because only owner 1 is protected. | Exclude allied wall owners through `AreAllied`, handling neutral walls separately. |
| DEFECT-TEAM | WallTankBreachComponent.cpp:1753 | GetWallNavArea | Guest-owned walls are assigned enemy breach navigation areas. | Human(WallOwner) for the shared player-side classification. |
| DEFECT-TEAM | WallGateNavigation.cpp:162 | InitializeFilter | Guest tanks cannot plan paths through breachable Soviet walls or heavy-only ruins. | Human(OwningPlayer) for breach eligibility, preserving per-seat gate areas. |
| DEFECT-TEAM | RTSFieldTrench.cpp:1016 | ApplyHumanOwnerWeaponPassThrough | P2 trench pieces do not get the human weapon pass-through rule. Allied shots can be blocked by guest trench geometry. | Human(M_OwningPlayer), preserving AI-channel cover behavior. |
| UNSURE | FRTS_CollisionSetup.cpp:452–462 | SetupNomadicMountCollision | A guest mount blocks P1 vehicles but overlaps P3 vehicles because sides B and A are used as enemy and friendly groups. | Confirm intended cross-seat vehicle physics. Add owner-aware collision policy where alliance matters. |
| UNSURE | RTSNavCollision.cpp:109–115 | BeginPlay_SetupNavigationFilters | P2 receives the enemy navigation area. Whether this affects movement depends on authored filter classes and their consumers. | Inspect match navigation assets. Use Human(Owner) for human-specific filters. |
| UNSURE | RTSPlayerCollision.cpp:273–278 | GetOwningPlayerOfHit | An ownerless side-B collider is inferred as P3 even if it belongs to a P2 Blueprint actor. | Identify unowned guest colliders and resolve their owning actor before using the channel fallback. |
| UNSURE | WeaponData.cpp:62 | ResolveWeaponStateOwner | A weapon with unresolved holder and neutral initialization silently becomes P1. | Verify Blueprint weapon initialization and child-actor ownership. Reject unresolved match owners. |
| UNSURE | FieldMine.cpp:314 | GetMineOwningPlayer | A mine without a valid RTS component inherits P1 targeting and damage ownership. | Establish whether malformed or early-created match mines can reach this fallback. Preserve explicit spawn ownership. |

## OK-LOCAL — counts per file

These sites serve the local controller, viewport, presentation, input, audio, local UI mirrors or local diagnostic controls. Counts are grouped by identical per-file totals. Names without an extension denote `.cpp`.

| Sites per file | Files |
|---:|---|
| 19 | RTS_Statics |
| 18 | InfoTakeoverSubsystem |
| 13 | RTSCheatManager |
| 8 | TrenchModificationPlacementComponent |
| 7 | TrainingMenuManager |
| 5 | BarbedWirePlacementComponent |
| 4 | FieldTrenchPlacementComponent, SellModeComponent, W_SelectedUnitInfo |
| 3 | MissionBase, EnemyRunwayTakeOffCinematic, SquadController, TechItem, W_MiniMap |
| 2 | BulletFlyByAudioSubsystem, IntroCinematicSubsystem, MainGameUI, MissionManager, MissionMarker, FreezeStrikeSubsystem, RTSAudioMixSubsystem, RTSHotkeyProviderSubsystem, SelectableActorObjectsMaster, SelectablePawnMaster, SovietCounterattackHeavyWave, SovietCounterattackMission, TechTree, W_TutorialOvertake |
| 1 | ActionUIManager, AddOnArmorPanelAudioSubsystem, AnimatedTextWidgetPoolManager, BuildingExpansionOwnerComp, CPPTurretsMaster, CameraPawn, CoverFinderExplain, CoverFinderWorldSubsystem, DiginProgressBar, FViewportScreenshotTask, GeometryDamageComponent, GlobalAbility, HpPawnMaster, InfantryWeaponMaster, LandscapeAmbientFxSubsystem, MissionCameraTourSession, MissionCinematicTakeOverSession, MissionLocationIntroSession |
| 1 | RadixiteNuke, RTSBlueprintFunctionLibrary, RTSOptimizer, RTSCameraShakeSubsystem, RTSNoticeRouting, SpatialVoiceLinePlayer, StandaloneTurret, TrackPathFollowingComponent, TrainerComponent, W_BottomCenterUI, W_BxpDescription, W_ItemActionUI, W_OpenTechTree, W_WespeBarrageTakeover |

## OK-GATED — counts per file

The relevant gates are M3 match roles and active masks, registered seat bindings, owner-specific resources and stat tables, local viewer predicates, authoritative guest seat state, owner-specific spawn overrides and downstream ownership rejection.

In particular, the host visibility grid registers P2 **before** installing the match-role mask in `RTSMatchRegistration.cpp:45–65`. The apparent early return in `SetIsHumanPlayer` therefore does not prevent P2 registration. Legacy paratrooper and aircraft AI-handoff checks also reach an explicit human-owner rejection in `EnemyStrategicAIComponent.cpp:209`.

| Sites per file | Files |
|---:|---|
| 20 | RTSBlueprintFunctionLibrary |
| 12 | RTSPlayers.h |
| 8 | GameUnitManager, RTSPlayerStates |
| 7 | ResourceDropOff, SupplyPointSubsystem |
| 6 | BuildingExpansion, CPPGameState, RTSComponent, RTSPlayerCollision, SupplyPoint |
| 5 | EnergyComp, FunctionLibary, Harvester, RTSHostVisibilitySubsystem, RTSPlayerStatesSubsystem |
| 4 | RTSMatchRegistration, RTSPlayerViewsSubsystem, RTSPlayers, RTSSellRules |
| 3 | EnemyControllerSubsystem, EnemyPlacementActor, EnemyStrategicAIComponent, ExperienceComponent, FRTS_TeamColor, FRTS_CollisionSetup, GA_SpiesInfiltration, GameResourceManager, RTSFieldTrench, RTSLocalViewer.h, RTSOwnerReadback, RTSOwnerView, RTS_Statics, ResourcePickup, StrategicAIRequests.h, WallGateNavigation |
| 2 | CPPController, DugInContactWarningSubsystem, EnemyController, FieldMine, FowComp, FreezeStrikeSubsystem, GlobalAbilitiesManager, LookoutTowerCaptureActor, MissionManager, PlayerTechManager, RTSTargetAcquisition, RTSTrenchModification, RTSVehicleCrushSubsystem, ResearchTechnologyAbilityComp, SovietAirSupplyPad, TrainingLayoutSubsystem, WallGate |
| 1 | AAircraftMaster, AirDroppedMine, BarbedWirePlacementComponent, BerlinReichstagTrainingSubsystem, CPPController_SetupPlayerHQReference.inl, ConvoyCombat, ConvoyTypes.h, CrowRoost, EnemyArtilleryBattery, EnemyBaseTrenchComponent, EnemyConvoyBattleTracker, EnemyConvoyRoute, EnemyConvoyRouteBehaviours, EnemyDivisionArmySpawner, EnemyUnitAbilityAIComponent, FlareProjectile |
| 1 | FreezeStrikeSubsystem_TryPickStructureTarget.inl, GA_Paratroopers, GetAsyncTarget, GliderTankDelivery, GlobalAbility, GlobalAbilityVisionBubble, GlobalAbilityHelpers, GA_BuildingParachuteDrop, GrenadeComponent, InfantryWeaponMaster, MissionCameraTour, NomadicVehicle, OreHeapStation, PlayerResourceManager, Projectile, RTSBarbedWireLine, RTSCombatPingSubsystem |
| 1 | RTSHostVisibilityReads.h, RTSMatchSlots, RTSMatchStatTables.h, RTSMinimapIconHelpers, RTSOwnerCapture, RTSPlayerRelationsSubsystem, RTSUnitOwnerSpawning, RTS_VoiceLineHelpers, ReinforcementPoint, RepairPostComponent, SelectableActorObjectsMaster, SelectablePawnMaster |
| 1 | SkirmishAbilityLoadoutComponent, SkirmishBaseDefenseComponent, SkirmishPerceptionComponent, SkirmishScoutingComponent, SovietCounterattackHeavyWave, SovietCounterattackLastWaveTank, SovietCounterattackMission_Positions_Poll.inl, SquadController, SquadReinforcementComponent_Reinforce.inl, SquadUnit, SquadUnitVehicleCrush, StandaloneTurret, SupplyPointTypes.h, TankMaster, TargetTypeIconState, TechItem, TechRequirement, TrainerComponent, UW_HoveringActor, UnitRequirement, W_HealthBar |

## OK-SOLO — counts per file

These cover the separate standalone skirmish launcher and setup, survival director, world campaign, hangar previews, menu and capture worlds, unrelated standalone missions, and legacy construction and profile paths bypassed by M3's controller binding and order submission branches.

| Sites per file | Files |
|---:|---|
| 11 | SurvivalModeDirector |
| 9 | WorldDivisionManager |
| 6 | PlayerProfileLoader |
| 5 | SurvivalSovietBasePreview |
| 4 | LumberMillMission, SurvivalPOIPreview |
| 3 | CPPConstructionPreview, FMoveUnitsFromConstruction, RTSMenuBattleDirector, SurvivalEventSubsystem, W_TurnCounter, WorldPlayerController |
| 2 | FRTS_WorldStatics, MissionManager, RTSShortsDirector, SkirmishSetupTypes, SurvivalDeploymentComponent, SurvivalSovietBaseComponent, W_SurvivalArmySelection, WorldDivisionOwners.h |
| 1 | AbilityPreviewTargets.h, GlobalAbilitiesManager, PlayerStartLocation, PlayerStartLocationManager, RTSMenuBattleCamera, RTSShortsJobTypes.h, RTSShowcaseCaptureSubsystem, SkirmishEnemyController, SkirmishLauncher, SurvivalModeLauncher, SurvivalStartLocation, SurvivalWaveDirectorAirlift, SurvivalWaveDirectorComponent, W_WorldMapTags, WorldBatteryFireRules |

## Recommended repair order

1. **Owner authority.** Fix the five ability requirements, converter gates, scavenging wallet, cooldown registration and airborne payload ownership.
2. **Player interaction.** Correct command decoding, idle selection, faction flags, health bars and resistance descriptions.
3. **Team discovery and defeat.** Introduce shared human-roster, living-HQ and ability-manager enumeration before integrating Berlin.
4. **Enemy response.** Update scripted waves, sorties, skirmish perception, defensive planning and fallback ownership together.
5. **Collision-based gameplay.** Preserve M3's physical collision sides. Correct gameplay queries through both-channel collection followed by ownership and alliance filtering.
6. **Content verification.** Resolve the UNSURE cases against co-op Blueprint defaults, mission recipients and takeover behavior. In particular, check every legacy enemy-owner default of 2 before enabling the copied Berlin map.

**Audit limitation.** No runtime or Blueprint inspection was performed. The source establishes the listed decision paths and M3 gates, but runtime incidence, asset overrides and complete coverage of dynamically dispatched Blueprint callers remain unverified.
# M3 smoke diagnostics after review 2

The comparator reads both files and retains exact multiline signatures, sides and count limits. Retire a row when its fix has been verified. A historical bound only controls regression reporting.

## Verified fixture deficiencies

Rows in `Tools/Multiplayer/m3_fixture_errors.txt`

| Row | Signature | Reason or investigation |
|---|---|---|
| 1 | `LogRTS: Error: Main audio device was invalid while applying audio settings.` | Smoke launches with audio disabled. Applying mixer settings therefore finds no audio device. |
| 2 | `LogRTS: Error: No stochastic decision tree was added to the enemy contorller!` | The small smoke map has no enemy strategic decision tree assigned. |
| 3 | `LogRTS: Error: Variable found unitialised in Object:EnemyStrategicAIComponent /  Variable Name: M_StochasticDecisionTree /  at function: EnsureStochasticDecisionTreeIsValid / ` | The six-second strategic decision callback runs on the same small-map controller with no assigned tree. |

## Game errors to fix

Rows in `Tools/Multiplayer/m3_m2_known_errors.txt`

| Row | Signature | Reason or investigation |
|---|---|---|
| 1 | `LogAutomationTest: Error: LogClass: ObjectProperty FProtoDecoratorWidgetInfo::Widget is not initialized properly even though its struct probably has a custom default constructor. Module:ProtoAnimatedText File:Public/ProtoRichTextWidgetDecorator.h` | Initialize the decorator widget pointer and verify reflection defaults. |
| 2 | `LogClass: Error: ObjectProperty FProtoDecoratorWidgetInfo::Widget is not initialized properly even though its struct probably has a custom default constructor. Module:ProtoAnimatedText File:Public/ProtoRichTextWidgetDecorator.h` | Initialize the decorator widget pointer and verify reflection defaults. |
| 3 | `LogRTS: Error: Attempted to add ability at index that is not empty: 7 in UCommandData::AddAbility /  Owner: Squad_Ger_JagerTrupp_C_#` | Audit duplicate command card registration at index 7. |
| 4 | `LogRTS: Error: Cannot find voice-line type 'ERTSVoiceLine::EngineDamage' in FUnitVoiceLinesData /  for unit voice line type: ERTSVoiceLineUnitType::LightTank` | Populate the missing unit audio data or probability for this event. |
| 5 | `LogRTS: Error: Cannot find voice-line type 'ERTSVoiceLine::GeneralDamage' in FUnitVoiceLinesData /  for unit voice line type: ERTSVoiceLineUnitType::LightTank` | Populate the missing unit audio data or probability for this event. |
| 6 | `LogRTS: Error: Cannot find voice-line type 'ERTSVoiceLine::Stressed' in FUnitVoiceLinesData /  for unit voice line type: ERTSVoiceLineUnitType::LightJagers` | Populate the missing unit audio data or probability for this event. |
| 7 | `LogRTS: Error: Cannot find voice-line type 'ERTSVoiceLine::Stressed' in FUnitVoiceLinesData /  for unit voice line type: ERTSVoiceLineUnitType::RusRegular` | Populate the missing unit audio data or probability for this event. |
| 8 | `LogRTS: Error: Cannot find voice-line type 'ERTSVoiceLine::Stressed' in FUnitVoiceLinesData /  for unit voice line type: ERTSVoiceLineUnitType::Scavengers` | Populate the missing unit audio data or probability for this event. |
| 9 | `LogRTS: Error: Cannot find voice-line type 'ERTSVoiceLine::UnitPromoted' in FUnitVoiceLinesData /  for unit voice line type: ERTSVoiceLineUnitType::LightTank` | Populate the missing unit audio data or probability for this event. |
| 10 | `LogRTS: Error: Could not find commander settings and abilities  for commander: /  CommanderType ERTSCommander::NoCommander` | Check commander selection before granting abilities. |
| 11 | `LogRTS: Error: Did not bind to mag consumed delegate! /  Weapon : WeaponStateLaser_#` | Check weapon ownership and magazine binding on rendered clients. |
| 12 | `LogRTS: Error: Did not find probability for spatial audio in the mapping. Type: EngineDamage` | Populate the missing unit audio data or probability for this event. |
| 13 | `LogRTS: Error: Did not find probability for spatial audio in the mapping. Type: GeneralDamage` | Populate the missing unit audio data or probability for this event. |
| 14 | `LogRTS: Error: Did not find probability for spatial audio in the mapping. Type: UnitPromoted` | Populate the missing unit audio data or probability for this event. |
| 15 | `LogRTS: Error: Failed to cast object: PlayerController to type: ACPPController /  at function: ACPPGameState::NotifyPlayerGameSettingsLoaded` | Avoid gameplay controller casts during lobby travel. |
| 16 | `LogRTS: Error: FindAgentConfig: No Supported Agents are configured in Project Settings.` | Check nav configuration and skip AI navigation setup on replicas. |
| 17 | `LogRTS: Error: Flamethrower Niagara component was not set up!` | Check the flame weapon Niagara attachment and template. |
| 18 | `LogRTS: Error: Fow Manager failed to start the Fog of War subsystem, pending start limit reached! /  See function: AFowManager::StartFow()` | Investigate fog startup dependencies after travel. |
| 19 | `LogRTS: Error: Fow manager could not transfer map extent to player camera controller in begin play. /  See function: AFowManager::BeginPlay_InitTransferMapExtentToPlayerCamera()` | Bind the camera before setting its map extent. |
| 20 | `LogRTS: Error: GetAllAgentConfigs: UNavigationSystemV1::GetCurrent returned null.` | Inspect client calls that request authoritative agent data. |
| 21 | `LogRTS: Error: Invalid VoiceLine in FVoiceLineData` | Repair the invalid voice entry. |
| 22 | `LogRTS: Error: Invalid spatial voice line player on unit: Ger_Vehicle_PanzerII_Luchs_C_# /  ATankMaster::GetIsValidSpatialVoiceLinePlayer` | Check Luchs spatial audio binding. |
| 23 | `LogRTS: Error: No Owning Player found for turret: RTS_BP_EmbTurret_GerPit_Flak88_C_# /  at function: ACPPTurretsMaster::GetOwningPlayerForWeaponInit` | Verify the placed gun ownership chain before weapon setup. |
| 24 | `LogRTS: Error: No commander was set in game instance while it was requested!!Failed to Load PIE settings?` | Inspect the initial commander handoff. |
| 25 | `LogRTS: Error: No laser beam system was set up for the laser weapon!` | Audit the laser beam asset and weapon setup on rendered clients. |
| 26 | `LogRTS: Error: No valid controller found for spatial voice line player; component likely on a non-owned unit.` | Check ownership before spatial audio requests. |
| 27 | `LogRTS: Error: Player faction was requested before it was set. See GameInstance` | Trace early faction lookup before setup activation. |
| 28 | `LogRTS: Error: Selected Montage is null in USquadUnitAnimInstance::StartMontage` | Identify the missing montage for this animation state. |
| 29 | `LogRTS: Error: Sound mix is missing a sound class adjuster entry.` | Repair the sound mix class mapping. |
| 30 | `LogRTS: Error: UAmmoCookOffBehaviour::TryGetAttachment - first mounted turret mesh is invalid.` | Validate turret attachment before cook-off. |
| 31 | `LogRTS: Error: Variable found unitialised in Object:BP_Beh_ArmoredCarExpLvl1_C_# /  Variable Name: M_TrackPathFollowingComponent /  at function: GetIsValidTrackPathFollowingComponent / ` | Check vehicle experience behaviour dependencies. |
| 32 | `LogRTS: Error: Variable found unitialised in Object:Beh_AmmoCookLight_C_# /  Variable Name: M_CookOffAudioComponent /  at function: GetIsValidCookOffAudioComponent / ` | Verify cook-off audio initialization and cleanup. |
| 33 | `LogRTS: Error: Variable found unitialised in Object:Ger_Inf_Kar_C_# /  Variable Name: M_InfantryWeapon /  at function: ASquadUnit::GetIsValidWeapon` | Inspect the child weapon and soldier lifetime at the failing call. |
| 34 | `LogRTS: Error: Variable found unitialised in Object:Ger_Inf_MG34_C_# /  Variable Name: M_InfantryWeapon /  at function: ASquadUnit::GetIsValidWeapon` | Inspect the child weapon and soldier lifetime at the failing call. |
| 35 | `LogRTS: Error: Variable found unitialised in Object:Ger_Inf_Mp40_C_# /  Variable Name: M_InfantryWeapon /  at function: ASquadUnit::GetIsValidWeapon` | Inspect the child weapon and soldier lifetime at the failing call. |
| 36 | `LogRTS: Error: Variable found unitialised in Object:RTS_BP_CameraPawn_C_# /  Variable Name: M_MiniMap /  at function: GetIsValidMiniMap / ` | Check camera and minimap creation order. |
| 37 | `LogRTS: Error: Variable found unitialised in Object:Rus_Inf_Mosin_C_# /  Variable Name: M_InfantryWeapon /  at function: ASquadUnit::GetIsValidWeapon` | Inspect the child weapon and soldier lifetime at the failing call. |
| 38 | `LogRTS: Error: Variable found unitialised in Object:Rus_Inf_Mosin_C_# /  Variable Name: M_SquadController /  at function: ASquadUnit::GetIsValidSquadController` | Check Mosin death and detachment order. |
| 39 | `LogRTS: Error: Variable found unitialised in Object:Rus_Inf_TankCrew_PPSH_C_# /  Variable Name: M_InfantryWeapon /  at function: ASquadUnit::GetIsValidWeapon` | Inspect the child weapon and soldier lifetime at the failing call. |
| 40 | `LogRTS: Error: Variable found unitialised in Object:Rus_Inf_TankCrew_Pistol_C_# /  Variable Name: M_InfantryWeapon /  at function: ASquadUnit::GetIsValidWeapon` | Inspect the child weapon and soldier lifetime at the failing call. |
| 41 | `LogRTS: Error: attempted to find valid VoiceLine Index but the array is empty.Possibly an invalid voiceline was removed. /  see FVoiceLineData::EnsureVoiceLineIndexIsValid() in RTSVoicelines.h` | Repair the empty voice array and validate selection. |
| 42 | `LogRTS: Error: niagara component (CACHED) got invalid! respawning one!` | Trace Niagara lifetime during pooling. |
| 43 | `LogRTS: Error: Cannot find data for unit type 'ERTSVoiceLineUnitType::Harvester' while requesting voice line 'ERTSVoiceLine::OnUnitTrained'` | Add Harvester training audio or explicitly author silence. Solo also requests this line on successful training. |

## Scope of verification

Review 31 leaves the standalone paid-command missing-manager fallback unchanged. Investigate it separately from AI and preview exemptions.

Review 32 remains an integration risk. Exercise two physical machines, repeated disconnects, active specialized projectiles, cover, veterancy, rendered UI and Blueprint-only actions. The live smoke mission row exercises transfer of a fixture objective with its tick and elapsed world time. Berlin objectives and the mission scheduler remain S8 work.

Protocol 18 uses ephemeral [OpenSSL X25519](https://docs.openssl.org/1.1.1/man7/X25519/) and a domain-separated HMAC-SHA256 derivation bound to the match, reservation and both public keys. A passive observer no longer receives the return secret. LAN peers are unauthenticated. An active intermediary could substitute keys. The gameplay link and the local ticket file are separate trust boundaries.

## Live CPU costs in round 11

Each triple gives the frame mean, p95 of 120-frame means and highest individual frame in microseconds. The archived logs contain complete windows only. Individual frame p95 cannot be reconstructed from their means and peaks. Vision runs have no active owner session, so the owner column there measures timer overhead. Owner timing includes publication work in Tick and guest application. Vision covers Step including grid and presentation refresh. Both exclude network driver work and GPU rendering.

| Case | Side | Windows | Owner | Vision |
|---|---|---:|---|---|
| Orders | Host | 53 | 11.74 / 17.86 / 348.7 | 140.93 / 161.40 / 856.7 |
| Orders | Guest | 50 | 32.53 / 37.72 / 261.3 | 108.58 / 129.23 / 766.7 |
| Owner | Host | 53 | 11.81 / 17.10 / 358.7 | 142.30 / 163.72 / 764.5 |
| Owner | Guest | 50 | 32.32 / 36.36 / 257.8 | 107.79 / 127.50 / 373.8 |
| Vision | Host | 30 | 0.03 / 0.03 / 0.3 | 136.77 / 161.02 / 646.4 |
| Vision | Guest | 28 | 0.02 / 0.03 / 0.2 | 105.58 / 131.36 / 684.6 |
| OrdersLoss | Host | 53 | 11.60 / 16.89 / 331.5 | 142.96 / 164.17 / 533.0 |
| OrdersLoss | Guest | 50 | 32.63 / 35.92 / 259.1 | 128.31 / 152.06 / 360.0 |
| OwnerLoss | Host | 53 | 11.77 / 16.92 / 380.7 | 141.37 / 163.37 / 756.2 |
| OwnerLoss | Guest | 50 | 32.51 / 37.75 / 240.5 | 96.63 / 116.26 / 359.6 |
| VisionLoss | Host | 30 | 0.02 / 0.03 / 0.3 | 135.12 / 159.75 / 1889.1 |
| VisionLoss | Guest | 28 | 0.03 / 0.06 / 6.8 | 98.66 / 125.89 / 425.5 |

The next run reports nearest-rank frame p95 within each window, mean, maximum and counts over budget. Targets are diagnostic. Owner has 20 ?s host and 30 ?s guest per frame, allowing the host's observed steady workload and targeting reduced guest card refresh cost. Vision has 60 ?s host and 50 ?s guest for tracking sources and presentation, plus 0.01 ?s per dirty cell capped at 40 ?s extra. These target roughly half the earlier mean on quiet frames. Recheck after the binding cache and incremental circle updates, especially peak cost during heavy movement.

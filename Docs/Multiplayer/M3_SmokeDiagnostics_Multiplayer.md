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

The live performance log reports 120-frame samples on each side. Each system has a 1 ms per-frame budget. Mean, peak and frames over budget are measurements, not automatic gates. Owner timing includes publication work in Tick and the guest application path. Vision timing covers Step including the grid and presentation refresh. Costs exclude network driver work and rendering on the GPU.

# M2 first live fight

H and C refer to lines in Saved/Multiplayer/m2_fight/host.log and client.log. Console lines refer to m2_fight_stdout.txt. Measurements below are from the supplied protocol 8 run. The fixes require matching protocol 9 binaries. The world format is unchanged.

## Measurements

H6695 issued the first 60 + 60 orders for 300 soldiers and 60 vehicles. H30556 still reports 47 + 5. H31731 reports 0 + 0. For a reproducible interval inside combat, subtract H6700 from H31158, using stamps 25.202 to 69.618 seconds. The host emitted 13,587.5 wire B/s, 3,716.8 movement B/s and 7,142.0 M2 B/s in these 44.416 seconds. Connection peak was 21,556.2 B/s, movement peak 10,626.7 B/s and full-run M2 mean 3,246.5 B/s. Caps remain 90,000, 60,000 and 12,000 respectively.

| Kind | Host entry B/s | Host events/s | Client dispatches/s |
|---|---:|---:|---:|
| TraceBurst | 556.5 | 55.881 | 53.292 |
| ShellLaunch | 740.0 | 14.837 | 14.837 |
| ShellImpact | 667.1 | 17.876 | 17.876 |
| Death | 149.8 | 6.979 | 6.979 |
| StrafeVolley | 40.7 | 2.544 inferred | unknown |
| Knockdown | 3.7 | 0.743 inferred | unknown |
| CrewEscape | 6.8 | 0.338 | 0.338 |
| SoldierState | 1,633.5 | unknown | unknown |
| MountAim | 414.1 | unknown | unknown |
| Look | 430.7 | unknown | unknown |
| Break, OneShot, AbilityCast, PlayerNotice, GrenadeThrow, GrenadeExplode and three probes | 0 each | 0 each | 0 each |

Entry bytes include repeats. Batch headers, RPC overhead and object records are outside this breakdown. Counts use the half-open interval of event stamps, independent of send time. Host counts were 2,482, 659, 794, 310 and 15 for the five logged types. The two inferred counts assume two-byte addresses and short ages, consistent with the increments and observed key ranges. Strafe used 1,808 bytes at 16 per entry, knockdown 165 at 5. Variable-width state counts cannot be recovered. Future FIGHT_TOTAL entries count first sends for events and committed records including repeats for state. Trace stops are also identified by FIGHT_CANCEL.

H6700 and H31158 cumulative event/whole-pass means were 0.141136/0.225339 and 0.208603/0.338190 ms. Unwrapping the Unreal frame numbers modulo 1,000 across consecutive FIGHT_TOTAL lines from H2477 gives approximately 2,664 and 4,844 frames. Subtracting the weighted sums and dividing by 2,180 gives **0.291/0.476 ms** in combat assuming one channel tick per frame. H35773 gives 0.186675/0.298707 ms overall. The 0.08 ms event budget was exceeded even over the full run. New totals carry the actual tick count. The comparator separately checks the active order interval against both caps.

C2358?66132 give FRAME interval totals and maxima. For client run seconds 2?23 and 24?69, p50/p95 of the **one-second mean frame times** were 6.13/6.74 and 6.99/9.12 ms (20 and 44 intervals). Each mean is the elapsed lt divided by the last interval's frames. Individual frame percentiles are unavailable in this run. FIGHT_FRAMES now records individual client intervals.

All 1,863 assured identities matched exactly once. Their p95 was 8.10 ms and worst was 39.24 ms (C14895). Worst recorded dispatch was a 120.51 ms TraceBurst (C14925). All 317 Death dispatches had positive lateness, mean 3.854, median 3.72, p95 7.85, maximum 9.87 ms (C14304). These are delays from the host stamp on the render clock. No death cutoff applies. H35773 and C66142 show zero waiting and zero client holds at the end. That cannot establish arrival order. FIGHT_HOLD and FIGHT_DEATH_BEGIN now correlate a retired address and the specific actor, including slot reuse.

## What failed and what changed

| Criterion | Evidence and correction |
|---|---|
| duration, alive, wrecks | H35773 and C66142 ended at 112.853 and 109.333 seconds. Both sides emitted 111 first-sample rows (H33420?33530, C59789?59899), zero second samples and zero dressing samples. Runtime remnants did exist (H8924, C16202). No end-state mismatch can be inferred. run_net_smoke.ps1:230 reserves at least 122 seconds. RTSNetSmokeFight.cpp samples living units on the host/render timeline and compares wreck id, variant, seed, flags, yaw and visibility. Missing coverage fails. |
| facets, return_breaks | No map break. H8797 and C15980 show the same death checksum at runtime key 10 and invalid map key 3. All 26 runtime death checksums matched as a multiset. RTSWorldSmoke.cpp:25 uses the actual dispatch address and falls back to runtime lookup. The drive breaks a real registered destructible at 75 s via RTSNetSmokeFight.cpp:291. No prop or no observed change fails. Runtime deaths are compared separately from map facets. |
| stale_or_away | Zero over 250 ms, two just after the camera moved (C49153, C49162, C49165, return C59607). RTSNetStateChannel_Events.cpp:404 checks the current camera against both burst endpoints before presentation. |
| bursts | 1,784/1,899 soldier cues and 583/583 pawn cues. RTSNetEventSender.cpp:83 batches queued soldier triggers with their original generation. The old sender discarded them on unrelated roster edits. Old logs lack per-drop reasons. RTSNetEventDeliveryTests.cpp:94 covers consecutive generations. Actual weapon starts are now checked separately from dispatch. |
| launch | All 695 ShellLaunch and 836 ShellImpact identities matched. The failed criterion counted sound requests. Old watched bins counted 4,418 host and 5,462 client launches, 87 impacts each. Full logs have 5,070/5,576 launches and 104/104 impacts. SND lacked stamps and weapon identity. WeaponData.cpp:1006 now signals interrupted bursts. WeaponBurst.cpp:104 stops pending replay rounds and ignores older stops. Protocol 9 reserves weapon bit 6 with zero rounds, with a matching known-byte test. The 5 percent limit remains. The exact contribution of cancellations cannot be established retrospectively. |
| own_fire_calls | C1999?52818 counted 1,031 rejected entries. C1997?2005 and C9056 onward show initialization and recurring groups. The old records have no call site. The counter precedes the return, so it proves attempts only. Removed autonomous setup paths on copies in embedded turrets, team weapons, tank weapon unlock, building and trench setup and enemy ability AI. RTSNetSmokeEventLines.cpp:186 records file, line and function on each rejection. Zero remains required. |
| host_cpu | Real overrun. Reduced repeat presentation sampling and redundant validation, stopped iterating impossible mounts, and replaced a full state scan per removal with bounded key removal. See RTSNetStatePoll.cpp:34 and RTSNetStateSender.cpp:8,69. Cost recovery requires measurement. |
| gate 3 | C66473, C66475 and console 42288?42290 show 4 losses and 7 deaths among 32 with no applied damage or damage kills. RTSNetStateChannel_Events.cpp:451 scopes only the target of an authoritative health/max-health Look or Death. RTSNetSmokeHostPlayback.cpp:28 compares before and after against the previous expected value. RTSNetSmokeGateHealth.inl:73?87 reports told_by_host separately. The damage listener and deliberate probes remain active. HealthComponent_TakeDamage.inl:7 rejects client damage before the debit at line 39. |
| scale | Console 42572?42576 expected a march. compare_net_smoke_scale.py:644 dispatches fight telemetry separately. RTSNetSmokeScaleDrive.cpp:380,493 samples both sides. compare_net_smoke_fight.py:77?119 checks total and combat costs, wire, movement, and moving watched soldier/vehicle p95 against 60/50 cm using host interpolation at render time. No host STRACK samples exist in the old run. |

## New error kinds

Raw LogRTS error lines across the whole files total 193 host and 3,739 client versus 58 and 275 in m2_all. The runner reports 192 and 3,731 versus 55 and 269 over its capture. The table compares whole files on each side, normalizing numeric instance suffixes and retaining weapon model numbers and missing variable names. C66473 and C66475 are two additional LogRTSNetSmoke gate failures. LogClass and LogAutomationTest already occurred in the combined run.

| First line | Count | New LogRTS diagnostic |
|---|---:|---|
| H7143 | 20 | `Cannot find voice-line type 'ERTSVoiceLine::Stressed' in FUnitVoiceLinesData` |
| H13216 | 23 | `Variable found unitialised in Object:Rus_Inf_Mosin_C_# Variable Name: M_InfantryWeapon` |
| H18105 | 4 | `Variable found unitialised in Object:Rus_Inf_TankCrew_PPSH_C_# Variable Name: M_InfantryWeapon` |
| H18720 | 1 | `No valid controller found for spatial voice line player; component likely on a non-owned unit.` |
| H23038 | 5 | `Did not find probability for spatial audio in the mapping. Type: UnitPromoted` |
| H26369 | 1 | `Selected Montage is null in USquadUnitAnimInstance::StartMontage` |
| H26530 | 1 | `Variable found unitialised in Object:BP_Beh_ArmoredCarExpLvl1_C_# Variable Name: M_TrackPathFollowingComponent` |
| H30173 | 4 | `UAmmoCookOffBehaviour::TryGetAttachment - first mounted turret mesh is invalid.` |
| H30360 | 1 | `Did not find probability for spatial audio in the mapping. Type: GeneralDamage` |
| H30362 | 1 | `Cannot find voice-line type 'ERTSVoiceLine::GeneralDamage' in FUnitVoiceLinesData` |
| H30722 | 2 | `Variable found unitialised in Object:Beh_AmmoCookLight_C_# Variable Name: M_CookOffAudioComponent` |
| C2106 | 3 | `Failed to initialize variable: PlayerController in actor: Ger_TW_Flak37MM_C_#` |
| C14916 | 13 | `Component: PlayerController is either null or invalid in actor: Squad_Rus_TankCrew_C_#` |
| C15712 | 10 | `Failed to initialize variable: PlayerController in actor: Ger_Weapon_Kar98_C_#` |
| C15714 | 10 | `Failed to initialize variable: PlayerController in actor: Ger_Weapon_MG34_C_#` |
| C20655 | 13 | `Failed to initialize variable: PlayerController in actor: Weapon_GEN_VARIABLE_Rus_Weapon_PPSH-41_C_CAT_#` |
| C21832 | 6 | `Component: RTSComponent is either null or invalid in actor: Actor NULL` |
| C22486 | 6 | `Failed to initialize variable: PlayerController in actor: Weapon_GEN_VARIABLE_Rus_Weapon_M1985_C_CAT_#` |
| C27018 | 6 | `Failed to initialize variable: PlayerController in actor: Rus_Weapon_M1985_C_#` |
| C27020 | 6 | `Failed to initialize variable: PlayerController in actor: Rus_Weapon_PPSH-41_C_#` |
| C39448 | 5 | `the experience owner of the experience component is not valid!` |
| C50297 | 1 | `Failed to initialize variable: PlayerController in actor: Weapon_GEN_VARIABLE_Ger_Weapon_Mauser_C_CAT_#` |
| C51273 | 4 | `UAmmoCookOffBehaviour::TryGetAttachment - first mounted turret mesh is invalid.` |
| C51722 | 2 | `Variable found unitialised in Object:Beh_AmmoCookLight_C_# Variable Name: M_CookOffAudioComponent` |
| C66548 | 1 | `Variable found unitialised in Object:Ger_SquadTW_Flak37MM_C_# Variable Name: M_TeamWeaponMover` |

The biggest repeated client diagnostics include 2,527 spatial voice controller failures (C2609), 403 optimizer failures (C2104), 372 infantry weapon and 73 turret controller failures, 80 squad controller failures and 71 failed selectable casts (62 pawns and 9 objects). The smoke spectator lacks a playing RTS controller. The client now accepts that configuration while retaining the controller when present. See SpatialVoiceLinePlayer.cpp:77, RTSOptimizer.cpp:464, InfantryWeaponMaster.cpp:587, CPPTurretsMaster.cpp:420, SquadController.cpp:4748, SelectablePawnMaster.cpp:96 and SelectableActorObjectsMaster.cpp:64.

SquadUnit.cpp:2992 keeps replay out of the squad order path. ExperienceComponent.cpp:376 gets the copy owner without gameplay initialization. RTSNavCollision.cpp:45 skips authority navigation setup. AmmoCookOffBehaviour.cpp:377 resolves a socket mesh on copies and uses the existing hull placement if there is no binding. TeamWeaponController.cpp:138,187 remembers whether a mover was ever expected, including shutdown after the driver disappears at C66547. The original host asset and initialization errors are still open. No Blueprint assets were changed.

### Editor audit

- [BP] C16463 onward, Env_Dest_T26 ExecuteUbergraph reads AmmoFire before a valid reference exists (54 warnings). C23390 onward, Env_Dest_PZII has 4. Check creation, attachment and teardown for both copy dressing variants. The combined run had two AmmoFire warnings on Env_Dest_Puma.
- [BP] C1930, BP_DeformationManager InitNiagaraDeformSystem reads M_DeformSystem without a valid Niagara component (6 warnings in each run).
- [BP] Check weapon BeginPlay and repeating engagement requests against the new entry names. There was no graph or caller identity in the supplied logs.
- [BP] H7143, H23038, H26369, H30360 and H30362 flag missing voice, probability or montage data. Inspect the host assets separately.

### Verification

Run the two matching editor binaries with `Tools/Multiplayer/run_net_smoke.ps1 -Seconds 122 -DriveFight` and inspect ev_fight, the gate lines and the raw logs. Repeat on the 10 percent loss line. The first run cannot verify these edits. A scripted wall line, trees, apartment and paired air strikes and barrages remain outside this fixture. A single driven prop exercises map destruction. No baseline single-player performance claim follows from these logs.

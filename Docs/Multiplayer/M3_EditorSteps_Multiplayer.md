# M3 editor and packaging steps

The owner approved the new BlueprintCallable launcher **URTSCoopLauncher::OpenCoop** for the separate COOP button. This is the one additive Blueprint entry in S1 through S3. All existing Blueprint signatures and the skirmish menu path stay unchanged.

## S1 to S3 build profile

The direct harness uses RTS_ToCopySmall. The LAN harness uses the engine Entry package for both browser and lobby, then travels to RTS_ToCopySmall. These headless cases need no map or menu asset changes. Run separate processes. The role table supports one live game world per process.

In the multiplayer build profile enable the OnlineSubsystemNull and OnlineSubsystemUtils plugins. The game module declares the OSS dependencies and loads Null dynamically. Check the provider is available in the staged build. Keep the existing net driver and rates. The LAN runner supplies the following Engine overrides per process for development. Apply these to the multiplayer profile for menu play. Leave the solo project defaults alone.

~~~ini
[OnlineSubsystem]
DefaultPlatformService=NULL

[OnlineSubsystemNull]
bEnabled=true

[/Script/Engine.Engine]
LocalPlayerClassName=/Script/RTS_Survival.RTSLanLocalPlayer
~~~

The local player class supplies the connection-bound login proof after travel. Do not copy login options, connection strings or grants into reports.

## Menu and maps

1. Create an empty level at /Game/RTS_Survival/Maps/COOP/Coop_Lobby. Set World Settings GameMode Override to RTSCoopLobbyGameMode. Place two ordinary PlayerStart actors. Leave out gameplay pawns, managers, level scripts and mission actors. Save and distribute identical copies to both machines. Maps/COOP is ignored.
2. Open /Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGameUI. Verify ButtonSkirmish calls OpenSkirmishSetup. Duplicate its appearance in the same menu group beside SKIRMISH. Name the new button ButtonCoop and label it COOP. Bind its own OnClicked to RTSCoopLauncher.OpenCoop(GetOwningPlayer()). Keep the original menu behind the overlay for Back. Preserve the skirmish graph. Compile and save. No widget Blueprint subclass is required.
3. When the approved co-op conversion is available, supply /Game/RTS_Survival/Maps/COOP/Coop_Berlin and /Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/T_CoopPreview. Leave Ger_Berlin untouched. Start stays disabled while Berlin is missing. Verify all three German faction choices, twelve commanders, both training presets and Pz 38(t) Base, A and B against Berlin data. The conversion and start forces are outside this step.
4. Keep the match map's authored game mode defaults, including its ACPPGameState-derived Blueprint with balance data. Travel selects RTSMatchGameMode. Do not reparent the game state. Keep construction scripts inert. Place no gameplay start logic before BeginPlay. Verify both processes load the same level instances and class dependencies.

## Slots, capture and materials

1. On the co-op fixture use distinct start IDs 1 and 2, human owners 1 and 2, and one Soviet controller with ControlledPlayer 3. Set enemy placements, spawn defaults, squadrons and child RTS or Blueprint owner defaults to 3. Replace literal owner comparisons in co-op construction scripts with the existing relations library. Leave solo assets alone.
2. For a rendered capture check, place one ASupplyPoint-derived actor in the fixture persistent level. Tag it S3Capture, set initial owner 0, turn off bRunsSupplies, add a mesh named Flag and leave capture range clear. Enable Net Load on Client and leave gameplay replication off. Distribute the same map to both peers. With zero tagged points the headless test generates one transient point. Multiple tags fail SlotPoints.
3. Follow the [material audit](M3_S3_Multiplayer.md#material-audit) for hulls, turrets, infantry, weapons, buildings and aircraft. Inspect all LOD and child slots and check occupied custom data indices. For unsupported variants duplicate the material and instance for the co-op mesh override. Add MF_TeamColor_MaskGlaze from /Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor before Base Color. Use custom primitive data indices 4 through 7, authored paint masks excluding insignia, and alpha zero pass-through. Preserve shared solo parents and damage variants.
4. Verify both viewers in rendered play, including late weapon attachment, mesh replacement, Camo, minimap markers and capture 3 to 2 to 1 to 0. Check that the neutral flag clears. CPU data checks cannot establish visible shader output. Bind tactical icons to their owner component on assignment and clear them on recycling when S5 wires the HUD.

## Cook and manual checks

Include the StartGame, Coop_Lobby and available Coop_Berlin maps in the multiplayer cook. Exclude the development fixture from shipping. Include the dynamically loaded UI and content directories and assets below.

- /Game/RTS_Survival/Skirmish/UI
- /Game/RTS_Survival/Textures/Resources
- /Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin
- /Game/RTS_Survival/Blueprints/CardSystem/ProfileCardUI/Cards/DT_RTSCards
- /Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_UnitVariants

On a selection tile with tactical plates, verify the glass light follows the owner on selection, tile reuse and transfer. Include /Game/RTS_Survival/Textures/GameUI/UnitIcons/Tactical/Glass/M_UI_TacticalIconGlass in the packaged content. A tile using UW_TacticalUnitIconCorners or UW_TacticalUnitIcon binds automatically during SetupSelectedUnitWidget. The smoke check reads material inputs. Check the visible hull, child turret, soldier and glass masks in a rendered match.

Check the glass layout, focus, Back, cancel and T_EnergyBlueprint_Icon beside the host. Verify this exact tooltip.

> The host does most of the game simulation and should be the person with the most powerful PC.

Use two machines to check discovery, guest departure during lock, cancellation during search and join, host exit, subsequent rehost, direct admission refusal, content mismatch, missing map and return to menu. Verify solo roles and player colours after return. Run RTS.Net.Start.*, RTS.Net.Lobby.* and RTS.Net.Slots.*, the M1/M2 drives, player state, input, tech timer, placement and visibility regressions. Alternate idle solo Berlin and Marder/Stug counter runs against the baseline.

## S4 through S7 integration

### Two-process cases on RTS_ToCopySmall

OrdersLive, OwnerLive, VisionLive, ResumeProcess and ResumeTakeover require no asset edits. Run each clean and with loss5 as listed in runs.txt. The harness spawns the participants, supplies the seat wallet and chooses an existing player start if the numbered tags are absent. ResumeProcess launches a fresh browser process under the same Windows account to read its own protected seat file. ResumeTakeover uses the test-only 12 second deadline. Retain process.txt, client-first.log and client-return.log with the other evidence. On a rendered guest check the local view, terrain and fog textures, camera outline and minimap clicks. Hide and reveal a vehicle and confirm its ammunition display still updates. See [integration notes](M3_S4toS7_Integration_Multiplayer.md) for what these cases measure.

### Extended authored scenarios

OrderGuard and OwnerWire use the existing RTS_ToCopySmall map. Both use a spectator connection. The following full scenarios are **blocked** and excluded from runs.txt. Their assets are absent in Content/RTS_Survival/Maps/UnitTests. Run the scripts below from Source only after preparing the named fixtures. Keep them out of the shipping browser.

### Common gameplay controller and Owner fixture (S5)

1. Duplicate RTS_ToCopySmall as /Game/RTS_Survival/Maps/UnitTests/RTS_M3Owner. Assign the gameplay GameMode defaults with a co-op ACPPController child for both seats. Gate inherited Blueprint BeginPlay before any profile, widget, audio, input or camera creation with Is Local Controller and a valid Local Player. If parent graphs cannot be gated, use a sibling with the same class defaults and only local presentation graphs. Disable auto activation on Blueprint audio and input components. Leave standalone controller and map unchanged.
2. On the local client spawn the configured nonreplicated camera pawn once, set its local view target and set the controller CameraRef Blueprint property to that pawn before InitPlayerController and call InitCameraPawn with the local camera component. Keep one camera report per local viewer. Call InitPlayerController once with local UI and technology map including Tech_HarvesterCapacity. Skip solo pause, profile, grants and force arrival. Check Get Owning Player in widget graphs. Keep input covered until the local baseline. Verify team palette, guest minimap orientation, rally, placement, tech, cooldown, storage warnings, card unlock and sound in rendered runs.
3. Place two distinct PlayerStarts with PlayerStartTag 1 and 2, facing inward, two matching human HQs with storage, Berlin mission starting resource settings and no P1 income. Provide P2 actors tagged OwnerHarvester, OwnerBarracks (trainer with the frozen support card option, enough training time to hold the third job), resource node OwnerResource with exactly two deliveries, legal global ability target OwnerTarget and navigable rally marker OwnerRally. Use actor tags on addressable map actors. Set Tech_HarvesterCapacity research time above 10 s and eligible without unmet prerequisites. Allow the starter commander's first ready ability and enough funds. Verify card catalog and faction variant are cooked.

Use this same controller setup, seat tags, mission resource provider and two working HQs for Orders, Vision and Resume. Both seats must have the frozen loadout and valid storage before interactive input. Keep the HQs outside visibility probe areas. Inspect rendered HUD ownership, tactical icon changes on capture and removal, separate tech progress and a single audio listener per process. Check player 1 selection and camera through a guest action. Run the following with a distinct label for each clean and loss run.

    Tools/Multiplayer/run_net_smoke.ps1 -Label M3Owner -M3Case Owner -JoinerGameController -Seconds 120 -Map /Game/RTS_Survival/Maps/UnitTests/RTS_M3Owner -ExtraClientFlags OwnerTech=Tech_HarvesterCapacity

Repeat with -BadLine loss5. Verify the scenario in [S5](M3_S5_Multiplayer.md) including a single repaired baseline and exactly two deliveries.

### Orders fixture (S4)

For the dedicated Orders proof duplicate RTS_ToCopySmall as RTS_S4Orders in the same folder, preserve its supported start actors, ground, navigation and fog, and use Details > Actor > Tags on placed actors visible on both machines. Use real slot-2 assets of the test faction. Tags must survive puppet initialization. Use ordinary placed ATargetPoint actors for location tags. Rebuild nav and save the map. Do not enable simulation on the guest.

1. Tag one stance-capable P2 pawn S4_ordinary. Tag exactly 64 independent idle P2 movers S4_group. Place navigable markers S4_move_0 through S4_move_4. Keep the first destinations far enough away that movement lasts until replacement. The fifth is the stop marker.
2. Each row N has one S4_N_point marker with optional additional tags sub_D, option_D and flags_D where D is a decimal ordinal. Its transform supplies the click and yaw. Assign S4_N_source on the actual owner actor, S4_N_target on an optional target and S4_N_end on a second marker for lines. Use the first trainer component. Weapon option selects a sorted mount. An expansion uses its parent as source and zero-based slot as option. Cancel uses the live expansion. A modification uses a built trench with option equal to piece index. Use a whole sellable building for sale.
3. N=0 through 21 follows ERTSPlayerCommandType declaration order, row 2 uses StopCommand. N=22 through 67 uses unit kind N-21 in RTSPlayerCommand.h. Give each row independent actors with the requisite active state, targets, tech, cooldown, capacity, ammo, build circle and sight. Use sub_1 for stance and a supported shell ordinal for shell. Trainer remove requires a held queued item. Hold requires a queued item and flags_8. Research and global use sub_D without a source. Use flags_32 for strip abilities. Place barrier and trench turns with an end marker. The driver deliberately submits the stale or invalid version first.
4. N=68 uses a P1 unit for the foreign case. N=69 uses a P2 attacker and a hidden hostile. N=70 uses a legal trainer option for a forged trailing price. N=71,72,73 are one barrier piece and trenches with 38 and 39 pieces respectively. Verify lengths against the selected kit in editor. N=74 modifies a built trench. N=75 crosses invalid slope. N=76 and 77 use the same parent, free slot and socket position. The driver sends those in one pump. Lobby commander and tech tree content must be resident. This map, dependent preconditions and guest puppets are still required for live proof. A normal smoke map without these tags must fail.

    Tools/Multiplayer/run_net_smoke.ps1 -Label M3Orders -M3Case Orders -JoinerGameController -Seconds 90 -Map /Game/RTS_Survival/Maps/UnitTests/RTS_S4Orders

Check matching P1 and P2 effects, prices and spawned identities, map geometry and client layout visually in addition to the automated counts. Run the same case under loss.

### Allied fog and mine fixture (S6)

1. Duplicate the nonshipping M3 test map to /Game/RTS_Survival/Maps/UnitTests/RTS_M3Vision. Keep both starts, map inventory, proxy, spline, pool, destructible and walkable navigation. Use flat ground Z=0 at the probe coordinates. Place exactly one initialized AFowManager at (0,0,0), MapExtent 25600 cm, same on both machines. Remove unrelated human vision from the probe area. Keep test content out of the public browser.
2. On co-op copies only, duplicate the fog manager Blueprint and its draw Niagara system. Keep the existing vector array binding and world-to-UV mapping. Add Niagara user parameter TeamExplored (Array Int32, GPU readable) on the draw component's system. In its unexplored-history pass compute `cell = floor((worldXY - (managerXY - extent)) * 256 / (2 * extent))`. Reject outside [0,256). With `i = cell.y * 256 + cell.x` read `(TeamExplored[i >> 3] >> (i & 7)) & 1` when the array length is 8192. Use that result for explored ground only, never current sight. Preserve the existing transition/brightness. Leave the live draw radius falloff at 0.90. No readback may set actor visibility. Assign the duplicated system to NiagaraDraw and its corresponding initialization references. Disable any copied Blueprint that writes actor hidden state from fog. Verify history at negative coordinates and UV orientation, child meshes, decals, bars and the first resumed frame with a rendered pair.
3. Use the host start provider for these real tagged actors. Use actor Tags, not editor labels. Hold fire, no autonomous movement. VisionHost is a P1 stationary vision unit at (-2400,0). VisionSquad is a P2 ASquadController with one soldier at (2400,0). VisionCarrier is an accessible compatible cargo vehicle at (8800,600), P2 with a short radius below 300 cm and a valid seat and exit. VisionCapture is a P3 stationary capturable unit with RTS component, fog and health at (10000,0). VisionTrigger is a P1 mine-triggering vehicle near (-2400,2600) with a short radius below 300 cm. Give moving pawns M1 tracks. Use actual health and runtime owner registration. Keep the squad and soldier together. Ensure the fixture is ready by simulation second 10.
4. Place three health-bearing field mines at (-3600,800) P1, (-2400,-1600) P2 and (-1200,800) P3. Tag the last VisionEnemyMine. Its class must support the trigger vehicle nav agent and detonate in under two seconds. Keep other units outside trigger range. The drive drops a fourth P3 mine at (-2400,1600) from this class via AAirDroppedMine. Include the class and Soviet air minefield looks in the preload catalogue. Do not preplace a fourth mine.

    Tools/Multiplayer/run_net_smoke.ps1 -Label M3Vision -M3Case Vision -JoinerGameController -Seconds 50 -Map /Game/RTS_Survival/Maps/UnitTests/RTS_M3Vision

Repeat with -BadLine loss5 and verify rendered explored history, ownership transfer, death, private reveal and expiry. A scripted host grant exercises detection. The game still needs its chosen detector rule.

### Pause and return (S7)

Resume, ResumeRetry, ResumeRepair, ResumeTimeout, ResumeEnd, ResumeRepeat and ResumeScale need a playable return fixture through the LAN lobby. The nonshipping lobby selects /Game/RTS_Survival/Maps/UnitTests/RTS_M3Resume or RTS_M3ResumeScale for the scale case. Duplicate the playable test setup under those names. Verify the controller and both HQs on fresh travel. Start with a paused replicated pawn and verify its NetGUID resolves on the replacement connection. Check protected return storage using separate Windows profiles, restart the guest, and verify cleanup after hand-back and departure.

For a normal incident prepare two squads, two vehicles, one live shell, a 39-piece line, one wall, wreck, pool and mine, one in-progress training job and one in-progress research job at simulation second 30. Include the S7 test mission payload. For scale use 300 soldiers and 60 vehicles. Repeat needs fresh jobs and flight observations at seconds 60 and 90. Verify the host can act for P2 while delegated, then loses that control at hand-back.

**Native fixture dependencies remain.** The stage drive supplies the disconnect, retries, freeze samples, section repair and barrier observations. Spawn the trench or wire, wall, wreck and mine through the runtime actor registry. Use one pool with initialized crystal slots. Leave exactly one active P2 training job and one active P2 research job at each cut, including scale. The host samples their deadlines and counts completions against simulation ticks. Avoid unrelated P2 completions in the sample window. The Delegated action driver and parts of SampleLive are still missing. These include takeover actions, negative logins and replay, listener and effect counts, pose and reference validation, first absolute state, stale acknowledgements, early release and budget checks in compare_net_smoke_resume.py. An editor map alone cannot satisfy them. Once those are wired, use -M3Case with the individual names above, -JoinerGameController -Seconds 130 with the fixture installed. The browser selects the package by scenario. Also run ResumeRetry with -BadLine loss5. Missing observations fail the comparator.

Run RTS.Net.Orders, RTS.Net.Owner, RTS.Net.Vision, RTS.Net.Resume and RTS.Net.Start before live fixtures. Repeat the solo, skirmish, input, resource, technology, placement, visibility, movement, scale, pool, runtime actor and fight regressions. Check both Shipping targets and rendered co-op separately.

## Review 2 follow-up

See [fixture diagnostics and game errors to fix](M3_SmokeDiagnostics_Multiplayer.md) for the per-signature checklist, coverage gaps and performance measurements.

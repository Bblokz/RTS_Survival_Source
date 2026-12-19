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

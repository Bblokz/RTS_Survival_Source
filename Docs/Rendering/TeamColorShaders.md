# Team colour shaders for vehicles

**In the game since 2026-11-03: CamoSwap on every German vehicle.** The player picks a team colour in the faction
selection menu; the German hull, turret and body materials repaint their dark camo bands in it. The default ("Camo")
changes nothing. The sections from "Assets" down describe the 2026-10-19 test that compared three shader types on copies
(`MasterMaterials/TeamColorTest/`, still there and unused by the game).

## In the game

### Pieces

| Piece | Where |
|---|---|
| `MF_TeamColor_CamoSwap` (production) | `/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor/` |
| Splice into the German vehicle materials | `Source/Tools/TeamColor/rollout_team_color.py` (run in the editor through the bridge) |
| Which materials | `Source/Tools/TeamColor/team_color_targets.py` (6 hull masters, 32 vehicle materials) |
| Per-camo keys | `pick_team_color_keys.py` from the camo textures (`survey_` -> `inspect_` -> `export_` -> `pick_` scripts) |
| Colour storage | `URTSGameInstance::SetPlayerTeamColor` / `GetPlayerTeamColor`; saved in `USavePlayerProfile::M_PlayerTeamColor` |
| Writing it to vehicles | `FRTS_TeamColor` (`FactionSystem/TeamColor/`), called from `ATankMaster::BeginPlay_ApplyPlayerTeamColor` |
| Picker UI | `UW_FactionTeamColorPicker` / `UW_FactionTeamColorSwatch` (`FactionSelection/TeamColorPicker/`), built by `UW_FactionSelectionMenu::SetupTeamColorPicker` |

### Default look stays exact

The function's Custom node starts with `[branch] if (TeamWeight <= 0) return Base.rgb;`. Team colour weight is the alpha
of custom primitive data 7, uniform per draw, so the branch is coherent: without a team colour (every enemy and neutral
vehicle, and the player's vehicles while "Camo" is picked) the camo passes through bit for bit and the swap maths is
skipped. `FRTS_TeamColor` does not even write the primitive data while the colour's alpha is 0.

### How the colour reaches a vehicle

1. The faction menu loads the saved colour into the game instance before its first hangar preview spawns
   (`FRTS_Profile::LoadSavedPlayerTeamColor`, silent when there is no profile yet).
2. A swatch click stores it on the game instance, saves it in the profile (`FRTS_Profile::SavePlayerTeamColor`; only
   when a profile file exists, so no test profile is ever saved as the player's) and repaints every player vehicle in
   the hangar (`FRTS_TeamColor::ApplyPlayerTeamColorToWorldVehicles`).
3. In a mission every `ATankMaster` owned by player 1 writes the colour to custom primitive data 4-7 of all its
   primitives and of its child actors (turrets) in `BeginPlay`, right after the faction flag (index 0) is set.

Same reach as the faction flags: nomadic trucks and harvesters are tank masters, so they are covered; buildings, wrecks
and parts attached after `BeginPlay` are not. Team weapons are covered since 2026-12-09, the Soviet aircraft since
2026-12-17, the Soviet walls since 2026-12-21 and the Soviet vehicles since 2026-12-23 (sections below).

### Faction logos and flags (2026-12-25)

The Strike Division ("Sturmtrupp") and Breakthrough (Panzer IV across a shield) have new logos, and every faction logo
takes the team colour in one marked part: the light parts of the Strike logo, the shield of Breakthrough, and only the
outer frame of the three Soviet director emblems. **"Camo" (alpha 0) always shows the picture as it was painted.**

| Piece | Where |
|---|---|
| Pictures and masks (source) | `UISkins/Flags/build_team_color_textures.py` -> `UISkins/Flags/TeamColor/` (outer repo) |
| Import and material changes | `Source/Tools/FactionLogos/ue_faction_logos.py` (headless, safe to run again) |
| Minimap rows | `Source/Tools/FactionLogos/ue_minimap_team_icons.py` |
| Shader function | `MasterMaterials/TeamColor/MF_TeamColor_Logo` |
| Tile and flag code | `FRTS_FactionFlags` (`FactionSystem/FactionFlags/`), tests `RTS.FactionFlags` |

- `*_Mask` textures (linear): R = where the team colour goes, G = light and dark. The function returns the picture
  untouched when the team weight (custom primitive data 7) is 0.
- `*_Team` textures (UI): white, brightness in rgb, the painted part in alpha. Drawn over the icon with the team colour
  as tint and only when there is one (minimap: `FMinimapIcon::M_TeamColorTexture`; lobby: `UW_LobbyProfile::AddFactions`).
- `FactionAtlas` has 4x4 tiles, counted down each column: 0 Strike Division, 1 Breakthrough, 2 Shield, 3 Italian (empty),
  4 Forge, 5 Harvest. `MF_Apply4xSquareStamp` uses 4 per axis itself and ignores the older pin of the materials.
- Vehicle materials stamp the logo **after** CamoSwap, or the camo paint would repaint the logo.
  `rollout_team_color.py` skips materials that already do.
- AI vehicles show their director's emblem (`FRTS_FactionFlags::GetDirectorOfPlayer`: the registered director of the
  player, else the one of the mission manager). Units that began play earlier are refreshed when a director registers.
- A human who picked Shield (Rails) keeps a German faction, but wears the Shield emblem on vehicles, supply point flags
  and their minimap icons (`FRTS_FactionFlags::TryGetEmblemDirector`; checked by the suite `ShieldRailPlayer`).
- A real flag is a mesh whose material has the texture parameter `EmblemMask`; `FRTS_FactionFlags::PaintFlags` paints
  only those. It runs for the flag poles and banners on nomadic buildings and for the faction menu banner. The flag of
  a supply point takes the colour of the player whose flag is on the pole, also while it is still being raised.

### Team weapons (2026-12-09)

`ATeamWeapon` writes the colour in `BeginPlay` (`FRTS_TeamColor::ApplyPlayerTeamColorToActor`) and again in
`SetOwningPlayerRuntime` (`RefreshPlayerTeamColorOnActor`: the colour when player 1 owns the gun, alpha 0 otherwise),
so a gun picked up by another crew drops the previous owner's colour. The faction menu repaint
(`ApplyPlayerTeamColorToWorldVehicles`) also walks team weapons.

Guns on building expansions (the Pak 38 emplacement, 2026-12-09 QA "the 50 mm Pak should have team colour too") have no
unit that colours them. `ACPPTurretsMaster::SetOwningPlayer` calls `FRTS_TeamColor::RefreshTeamColorForOwningPlayer`
with the player the turret resolved: colour for player 1, alpha 0 otherwise. Every place the turret's player is set or
changes passes there (weapon setup, `InitTurretOwner`, the owner's `OnOwningPlayerChanged`), so a captured expansion's
gun follows its owner. Vehicle turrets get the same colour a second time from their tank, which is harmless; any player
turret whose material has no team colour node is unaffected. The faction menu repaint walks player turrets too.

The German guns are one-tone Panzergrau (Pak 38, Pak 40, leFH 18, Flak 38) or winter grey (sFH 18) with no camo band,
and CamoSwap keys bands by chroma, so it leaves grey paint alone. They get `MF_TeamColor_GreyGlaze` (same folder)
instead: the same gamma-space overlay with lift as CamoSwap, masked by brightness rather than chroma
(`TC_GlazeDarkMin/Max` 0.04 / 0.12 keep cavities, rubber and soot; `TC_GlazeBrightMin/Max` 0.82 / 0.95 keep polished
wear), lift `TC_GlazeLift` 0.25, at `TC_Strength` 0.25 per material. Same default guarantee: alpha 0 returns the texture
bit for bit. Tuned in captures (`Saved/TeamColorTest/sheet_tw_after1..3.png`): 0.4 with lift 0.45 turned the guns into
red/blue toys and drowned the Mörser camo; 0.2 / 0.25 kept grey steel but blue on the dark Pak 40 was faint; 0.25 reads
in red, blue and yellow and the gun still looks like painted steel. Default (no colour) before/after: Pak 40 at the
lighting noise floor, sFH 18 identical by eye (only the ground's cloud shadow moved). The light-grey Pak 38 and leFH 18
take the overlay's bright half and turned salmon-pink in red at 0.25, so they sit at 0.18 (`LIGHT_GREY_STRENGTH`).
Side effects checked in red: the SdKfz 7 Flak 36 gun is dark and barely shifts; on the SdKfz 251 mortar carrier the hull's
CamoSwap dominates. Overview: `Saved/TeamColorTest/team_weapons_final_sheet.png`.

Delivery test: `Tools/TeamColor/run_team_weapon_team_color_test.sh` (`-TeamWeaponTeamColorTest -TWTCAt=X,Y`,
`UTeamWeaponTeamColorTestSubsystem`) spawns the Pak 40 and Flak 88 squads for the player with Red set on the game
instance and checks primitive data 4-7 on every gun mesh: coloured for player 1, cleared after
`SetOwningPlayerRuntime(2)`, coloured again after handing it back. 6/6 PASS on 2026-12-09 (RTS_ToCopySmall).
It also spawns the Pak 38 building expansion (`RTS_BP_BXP_Pak38`) through `FRTSUnitOwnerSpawning::SpawnUnitForPlayer`
for player 1 and player 2 and checks the turret meshes the same way (player 2: no colour). An expansion's RTS component
is Blueprint-added, so setting its owner on a plain deferred spawn does nothing; use the helper. 10/10 PASS on 2026-12-09.

Edits made headless while the open editor has the asset loaded fail to save (file held); run
`rollout_team_weapon_team_color.py` in that editor through the bridge instead (`exec(open(...).read())`).

| Gun | Paint material | Team colour |
|---|---|---|
| Pak 38 (and the base `BP_TeamWeapon`) | `M_Pak38` | GreyGlaze spliced before Base Color |
| Pak 40 | `M_Pak40` | GreyGlaze |
| leFH 18 (`BP_TW_Lefh`) | `M_LeFH_18_Base` | GreyGlaze (also shows on the Panther II leFH turret gun) |
| 21 cm Mörser | `M_Morser` | GreyGlaze over its camo |
| sFH 18 / leFH 18 (`BP_TW_Sfh18`, `BP_TW_Lefh18`) | `MI_SFH18_Gun`, `MI_SFH18_Trail` | reparented to `MM_RTS_Env_TeamColor` |
| Flak 37 | `MI_Flak38` (gun) + Brummbar hull (shield) | `MM_RTS_Env_TeamColor` + CamoSwap |
| Flak 88 | `MI_Brumbar_Hull_DesertAPO` | CamoSwap (already there; only the colour was missing) |
| 8 cm mortar | `MI_gerMortar` + Brummbar hull | `MM_RTS_Env_TeamColor` + CamoSwap |

`MM_RTS_Env_TeamColor` (`/Game/RTS_Survival/Materials/MasterMaterials/`) is a copy of `MM_RTS_Env` with GreyGlaze before
Base Color: the shared environment master stays untouched, and only the four gun instances above use the copy. Edits
to `MM_RTS_Env` do not reach the copy. `MI_Flak38` and `MI_gerMortar` are also on the SdKfz 7 Flak turret and the
SdKfz 251 mortar, which now take the glaze too. Wheels keep their own materials and stay untinted.
Splice: `Tools/TeamColor/rollout_team_weapon_team_color.py` (headless; inventory and texture export:
`inventory_team_weapon_materials.py`, `inspect_team_weapon_targets.py`). Captures: `team_weapon_team_colors.txt`
through `run_team_color_capture.sh`.

### Soviet aircraft (2026-12-17)

The Soviet airframes were designed with red highlights over white or light paint: cowl rings, fuselage bands, wing
tips, tail and the Pe-2 / Pe-8 wing sweeps. The owner picked (2026-12-17, "Go with A but keep the stars red"): that red
paint takes the player's team colour; the red stars stay red as insignia, and so does the Pe-8's red slogan.

- `AAircraftMaster::BeginPlay` calls `FRTS_TeamColor::ApplyPlayerTeamColorToActor` (player 1 only; AI aircraft and
  "Camo" stay as authored). Aircraft never change owner, so there is no refresh.
- `MF_TeamColor_MaskGlaze` (same folder as CamoSwap): the same gamma-space overlay with lift (`TC_MaskLift` 0.25) as
  CamoSwap / GreyGlaze, weighted by a baked mask instead of a colour key, `TC_Strength` 0.95 like a repainted camo band.
  Alpha 0 returns the texture bit for bit.
- Why a baked mask: a chroma key cannot tell a star from a band. The masks are baked offline by
  `Tools/AircraftTeamColor/make_masks.py` from each diffuse: red paint (r > 1.8 g, r > 1.6 b, chroma > 0.12), with
  panel lines and rivets inside the bands filled in; red components shaped like a star (solidity < 0.72) and small red
  components that do not reach a UV island edge (lettering, numbers) are left out; bare metal (metallic > 0.5) too.
  The overlay keeps the paint's brightness, so seams, chips and grime still show.
- Assets: `T_<Aircraft>_TeamMask` next to each aircraft's textures (linear, Masks compression, power of two: 2048 for
  Su-2 / Yak-3 / MiG-21 / Po-2, 1024 for Pe-2 / Pe-8), sampled with the diffuse's UV0 through a `TeamMask` texture
  parameter. `M_RusStrike_Airframe` (shared by Su-2, Yak-3, MiG-21) defaults it to `T_TeamMask_None` (4x4 black, in the
  TeamColor folder; the engine's Black is an sRGB colour texture and fails a Masks sampler, which broke the material in
  the first try) and `MI_Su2`, `MI_Yak3`, `MI_MiG21` set their own. `M_PO2`, `M_PE2` and `M_PE8` sample their mask
  directly. The Pe-2 and Po-2 propellers (`M_PE2`) and the Pe-8 propellers (`M_PE8`) share their frame's texture and mask.
- Not covered: the Il-2 (`M_SturmovicAtlas`, also on the Su-2 / Yak-3 / MiG-21 propellers): its camo has no red but the
  stars, so nothing changes. The Su-2 attack variant's NS-37 pods (`MI_Su2_NS37Pod`) keep their own texture.
- Tools (`Tools/AircraftTeamColor`, README): `ue_air_inventory.py` (materials and PBR channels), `make_masks.py`,
  `ue_air_team_color.py` (function, mask import, splice; headless, safe to re-run), `capture_sheet.py`.
- Checks: in-game captures in Default / Red / Blue / Yellow (`Saved/AircraftTeamColor/analysis/ingame_RtsCamera.jpg`):
  the red paint follows the colour, stars and the slogan stay red, Default shows the stock paint. Delivery:
  `run_team_weapon_team_color_test.sh` now also spawns a Yak-3 for player 1 (4/4 meshes coloured) and player 2 (none),
  12/12 PASS on 2026-12-17.

### Soviet walls (2026-12-21)

The player's Soviet wall pieces wear one horizontal team colour stripe with dark pinstripes above and below (the
owner picked mock-up D on 2026-12-21).

- Pieces: the 12 `_Soviet` wall Blueprints in `BuildingExpansions/RusBuildings/Wall` (straight, `_Variation`, half,
  quarter, inner corner, left/right connections with and without flag, wired gate and its `_Variation`). All are
  `SM_RustedRefinery_Walkable*` meshes standing on z 0. The plain Rus walls (`M_Nuclear_Tower`) are not covered.
- `MF_TeamColor_WallStripe` (TeamColor folder): a band of object-space height (`LocalPosition`, material offsets
  excluded so the VAT deploy carries it along), `TC_StripeBottom` 180 to `TC_StripeTop` 230 cm, with
  `TC_StripePinWidth` 7 cm of `TC_StripePinColor` (0.06 grey) on each side, on upright and sloped faces
  (|vertex normal z| <= `TC_StripeMaxSlope` 0.9). The paint keeps the texture's grime (its brightness scales the
  colour, gamma space). `TC_StripeStrength` 0.93. Alpha 0 or `TC_WallStripe` 0 returns the texture bit for bit.
- Height: on the walkway side the band covers the sloped step (1.66-2.09 m). From the RTS camera that step is the
  continuous coloured line; close up it is a wide ledge with a kink at the ends. Tried on 2026-12-21: 218-268 cm on
  flat upright faces only (MaxSlope 0.5), cleaner close up but only dashes from the RTS camera
  (`Saved/WallTeamColor/ingame_walls.jpg` has both).
- Materials: `Wall/TeamStripe/M_Nuclear_Tower_Soviet_WallStripe` is a copy of `M_Nuclear_Tower_Soviet` with the
  stripe before Base Color, and `MI_WallStripe_NuclearTowerSoviet2` puts `M_Nuclear_Tower_Soviet2`'s parameters on it
  (the `_Variation` pieces). The shared master is left alone: the Forge Station, gun platforms, cold mortar and air
  control tower use it, and a multiplayer match paints every mesh with its owner's colour. The hole material
  `M_Nuclear_Tower_Soviet_WallHoles` (walls only) has the stripe on the outer-face input A of its hole lerp, so the
  inside of a hole stays dark. `TC_WallStripe` is 1 on both.
- Code: `ABuildingExpansion::bShowPlayerTeamColor` (default false, true on the 12 Blueprints).
  `BeginPlay_SetupTeamColor` calls `FRTS_TeamColor::RefreshPlayerTeamColorOnActor` and again on
  `URTSComponent::OnOwningPlayerChanged`. `OnBuildingExpansionCreatedByOwner` refreshes it too.
- Tools: `Tools/WallTeamColor` (README): mock-ups, `ue_wall_stripe.py` (function, copy, splice) and
  `ue_wall_bps.py` (Blueprints; needs a build with the flag).
- Checks: `run_team_weapon_team_color_test.sh` spawns `Rus_Building_Wall_Soviet` for player 1 (3/3 meshes coloured,
  cleared for player 2, back on recapture) and for player 2 (none): 16/16 PASS on 2026-12-21. In-game captures:
  `Saved/WallTeamColor/ingame_walls.jpg`. The wired gate did not show in the portrait capture (Default too), so its
  stripe is not seen yet; the hole material was not seen damaged.

### Unload cranes (2026-12-22, camo 2026-12-30)

The refinery cranes, the HQ rail crane and the metal depot elevator wear worn team paint on a few solid pieces; the rest
stays the bare tank metal.

| Station | Painted |
|---|---|
| Refinery, knuckle crane | bands on the turret and the outer boom, grab head |
| Refinery, luffing crane | bands on the pedestal, house and jib, mast head, grab head |
| HQ | cross beams over the rail, trolley boxes, grab heads |
| Metal depot | bands on the hood, the hopper and the masts |

Refinery cranes and depot elevator: the armoured parts wear Panther II camo, with the bands on top (owner's pick 2026-12-30,
option 3 in `Saved/Concepts/CranePantherCamo/`). The HQ crane keeps its bare metal.

- Camo material: `M_Crane_PantherCamo` samples `PantherII_Sheet_DesertCamo` inside up to five mesh-space boxes (`PC_Box1..5`),
  bands inside up to three (`TC_Box1..3`); `PC_Hole1..2` stay bare metal. No team colour = the bands go, the camo stays.
- Not touched: lattice boom, tie, rams, jaws, buckets, pulleys and the resources (ingots, crystals, metal in the bins).
- To move camo or bands: edit `PARTS` in `Source/Tools/UnloadStation/ue_panther_camo_cranes.py`, run it, then run
  `ue_crane_camo_streaming.py` (needs a GPU). Without that second step the game loads the camo textures too small (blurry).

The HQ crane and the shared grab heads:

- Material: `M_RefineryCrane_TankMetal` has a paint layer (custom primitive data 4-7) that is off by default
  (`TC_CranePaint` 0). `MI_CraneTeam_<Part>` switches it on inside two boxes in mesh space (`TC_BoxAMin/Max`,
  `TC_BoxBMin/Max`, cm). Paint is dielectric, darkened by the metal's own brightness and worn off on its light scuffs.
  Alpha 0 = the unchanged metal.
- To move the paint: edit `PARTS` in `Source/Tools/UnloadStation/ue_team_color_cranes.py` and run it again. The paint
  code itself (`MASK_HLSL`, `PAINT_HLSL`) is only written when the layer is missing.
- Code: the station is its own actor without an RTS component. `AResourceUnloadStation::InitUnloadStation` paints it with
  the owner of the building it is attached to once its parts exist, and again on that building's `OnOwningPlayerChanged`.
- Test: `-UnloadStationValidate` checks custom data 4-7 on every station mesh (`station_wears_team_color`,
  `station_clears_other_players_color`, `station_follows_owner_change`).

### Soviet field guns (2026-12-23)

Design B, "Berlin band" (owner's pick; designs in `Saved/TeamColorDesigns/SovietFieldGuns/`): one level band over the full
shield from 42 to 74 % of its height, front and back, a ring on the recoil cover and a cross stripe on the trails or the
single deck, each with a dark line along its edges. The paint is worn like the camo below it. Stars, badges, tyres, tracks,
wood, brass, bare steel and the barrel stay clean.

- Guns: ZiS-3, 53-K, BS-3, ML-20, B-4, M-30 (M1938), Bofors, 120 mm and 80 mm mortar, Maxim; plain, Forge (`_Soviet`) and
  veteran (Gvardiya, `M/MI_SovTWVet_*_D5`) paint. Pits and bunkers with these guns use the same materials; the ML-20 pit
  has its own atlas and mask. Without a band: DShK pit (its gun material is shared with the German Twin MG 42 pit) and
  Ampulomet pit.
- `MF_TeamColor_GunBand` sits right before Base Color. It paints a baked mask, `T_GunBand_<Set>` (R = paint, G = dark line,
  B = sand, UV0), so the band follows every pose, the recoil and the pits without numbers per gun. Alpha 0 or `TC_GunBand` 0
  returns the texture untouched (`[branch]` on the uniform weight).
- `TC_RedStepsBack` 1 (Forge guns and the plain ZiS-3, whose desert paint is red): the camo's red turns into its charcoal
  while a colour is on, so only the team colour stands out. `T_GunBand_<Set>_Vet` leaves the veteran star,
  Guards badge, ribbon and gold rings out of the band; `TC_KeepRed` 1 (veterans) also keeps any other bright red free.
- ZiS-3, Bofors, 120 mm mortar, Maxim and M-30 have their own materials with the function inside. 53-K, BS-3, ML-20 and B-4
  instances now have `M_MasterPainter1_GunBand` as parent, a copy of `M_MasterPainter1` (about 245 users, left alone). No
  material changed its path, so meshes, Blueprints and `DA_VeterancyCamo` are as before. `*_Burnt` instances have
  `TC_GunBand` 0: wrecks stay black.
- Test: `Source/Tools/TeamColor/run_team_weapon_team_color_test.sh` checks one Soviet squad per gun and six pits or bunkers next to
  the German ones (player has the colour, another owner does not, back again). Crew props (binoculars, shells) stay plain.
- Bake, build and capture tools: `Source/Tools/SovietGunTeamColor/` (README there). Assets: function next to the other
  `MF_TeamColor_*`; masks and master copy in `Squads/TeamWeapons/Soviet/TeamColor`.

### Soviet base buildings (2026-12-23)

Design B, "Band", 60 % thinner (owner's pick; designs in `Saved/TeamColorDesigns/SovietBuildings/`): one thin line in the
team colour with a dark line above and below, at one height per building, on upright faces.

| Where | Band (cm above the ground) |
|---|---|
| Plain walls and gate, small bunkers, huts, fuel tanks | 195-215 |
| Barracks (not across the slogan plaque) | 201-229 |
| Dome bunker / long bunker / MG bunker | 308-332 / 215-235 / 165-185 |
| HQ | 328-382 (wider than the rest, owner's pick) |
| Factory | 433-477 |
| Cooling towers | 927-963 |
| Refinery G2: tower / crane platform | 1302-1358 / 195-215 |
| All others | `Source/Tools/BuildingTeamBand/band_spec.py` |

- `MF_TeamColor_BuildingBand` (TeamColor folder): object-space height without material offsets, `TB_Bottom`, `TB_Top`,
  `TB_PinWidth`, `TB_MaxSlope` 0.93, and a box to keep free (`TB_Gap*`, the plaque). `TB_MinBlur` is 0.5 cm in mesh units.
  Alpha 0 returns the texture untouched. The heights are in mesh space: a scaled or raised component has its own instance.
- Materials: all in `BuildingExpansions/RusBuildings/TeamBand`. `M_TB_*` are copies of the masters, `MI_TB_*` one instance per
  building part. The originals are shared with scenery and other factions, and in a match every mesh gets its owner's
  colour, so they are left alone. Edits to an original do not reach its copy.
- Shell holes and rubble: `DamagedMaterials` (hole component) and `DamagedMaterialOverrides` (chunk component) of each
  Blueprint point at band copies, so the band stays on a damaged wall. On hole copies the band sits before the scorched rim.
- Construction crane: the finished building uses the default materials of `SM_RusConstructionCrane_Base`, so the band is on
  that mesh.
- Soviet MG guard tower: its event graph calls `SetMaterial` when construction finishes; that pin points at the band copy.
- HQ (`Rus_HQ_Truck`): slots on its own components only; the shared German Forge mesh is untouched. The colour comes from
  `ATankMaster`. The deploy animation is a baked mesh without a band, so the band appears when the HQ is finished.
- The HQ shows the band only (owner, 2026-12-23): its Panther II camouflage keeps its own paint, because `TC_Strength` is 0 on
  `MI_TB_M_PantherII_Sheets_*` and on `MI_RusHQ_Deploy_05`. For the second one the HQ has its own deploy animation
  (`DA_RusHQ_Deploy`, `SM_RusHQ_Deploy`, copies of the Light Forge's; re-copy them when that animation is baked again).
  The packed truck is the shared German Opel (`M_OpelBlitz`): its camouflage still takes the team colour.
- Without a band: the `_Soviet` walls and gates (they keep their 50 cm stripe), `Rus_Zone_*` scenery, supplies, ammo storage,
  barrels, megaphones, the repair post, the cold mortar and the Bofors ring.
- Tools and test: `Source/Tools/BuildingTeamBand/` (README), `-BxpTeamBandTest` (`UBxpTeamBandTestSubsystem`).
- Checks (2026-12-23): 60 buildings, 619/619 in the picture run and 623/623 headless. "Camo" against the original materials:
  no visible change. Single pixels differ from dithering (the bare ground at the edge of the light does the same, mean 0),
  next to moving parts; all 73 material copies have the settings of their source. Overview:
  `Saved/TeamColorDesigns/SovietBuildings/InGame_Band.jpg`.

### Soldiers (2026-12-23)

Owner's pick: an armband on both upper arms and a separate stripe on the left and right of the helmet. No ring around
the helmet and no crown stripe. Robots and walkers get armbands only.

- **Function:** `MF_TeamColor_SoldierBands` (next to the vehicle functions) sits right before Base Color of the soldier
  materials. It cuts the bands by reference-pose position, not by a UV mask: on `SK_Ger_Armored` 44 % of the armband's
  texels are reused by other body parts.
- **Numbers:** shoulder, elbow, helmet rim and texture brightness per material are in `Tools/InfantryTeamBands/bands.py`
  and become the `TC_Band*` parameters (group TeamColor). Material instances inherit them; the two Kumpel instances, the
  backroom hazmat instances and `MI_Esa0_FelsKrieger` hold their own.
- **No colour:** alpha 0 returns the texture unchanged. The reference pose only exists on skinned meshes, so settled
  corpses (instanced static meshes) and weapons on a soldier material show no bands.
- **`M_General`** is shared with buildings and stays untouched: the backroom hazmat instances use the copy
  `M_General_SoldierBands`. `MI_Esa0_FelsKrieger` exists because that walker shares `M_Esa0` with the RedSpine but has
  its arms elsewhere.
- **Single player:** `ASquadUnit::BeginPlay` and `OnOwningPlayerChanged` call `FRTS_TeamColor::RefreshSoldierTeamColor`.
  It writes the body mesh only: some equipment (the pioneers' fuel packs) uses tank camo, which would be repainted. In a
  match `RTSMatchRegistration` paints every mesh of the unit, as before.
- **Not covered:** the mannequin soldiers (`SK_InfantryMaster`) and a new soldier material, until it is added to
  `bands.py` and `ue_soldier_bands.py build` has run.
- **Checked 2026-12-23:** `run_team_weapon_team_color_test.sh` 102/102 (squads, crews, enemy squads, owner change) and
  in-game pictures of 22 soldier types plus veterans. Not checked: a co-op match and a packaged game.
- **Fixed 2026-12-23:** `M_DystopianAtlas` (SturmKommando, LightBringer, their corpses, the MP46) rendered nearly black
  because Metallic and Ambient Occlusion read each other's channel of `T_DystopianAtlas_RAOM`. Now R = roughness,
  G = occlusion, B = metallic (`Source/Tools/InfantryTeamBands/ue_fix_dystopian.py`).

### Soviet vehicles (2026-12-23)

Every Soviet tank, truck, armoured car, harvester and turret carries a Guards chevron in the owner's colour (owner's pick:
design "E2"). The camo below it is never recoloured, so the Forge red stays red.

**The rule, the same for all of them**

| Part | Chevrons | Tip (share of the length, from the rear) | Arm thickness |
|---|---|---|---|
| Hull, faces that look up | 2 | 98.5 % and 40 % | 4.25 % of the hull length |
| Main turret, or the cab of a truck | 1, runs on down the walls | 86 % | 10 % of the turret or cab length |
| Guns, small turrets, tracks, wheels, bolted-on kits | none | | |

**How it works**

- `MF_TeamColor_GuardsChevron` (in `MasterMaterials/TeamColor/`) draws the chevron from the mesh position before skinning,
  so it turns with a skeletal turret. It sits in the 58 Soviet parent materials: under the star and flag stamps
  (`MF_Apply4xSquareStamp`) where a material has them, otherwise right before Base Color. The veteran camos use the same
  parents, so they carry the chevron too.
- One material is often on hull, turret and gun, so the place belongs to the **mesh**. `DA_TeamChevron` holds it for 124
  meshes, `UTeamChevronSettings` in `DefaultGame.ini` names that asset, and `FTeamChevronPlacements` writes it to custom
  primitive data 24-35 each time `FRTS_TeamColor` writes a colour. The struct `FTeamChevronPlacement` explains each number.
- Only meshes on an `ATankMaster` or `ACPPTurretsMaster` get a place. The Factory and PlatformFactory show T-34 and ZIS-5
  meshes as decoration and stay without a chevron.
- Shell holes in walls and wrecks use floats 8-34. Float 35 is above 0 only on a placed mesh, so holes are never read as
  a chevron.
- No colour (alpha 0) or a mesh without an entry returns the texture bit for bit. Wrecks have other meshes and materials
  and show no chevron.
- The Soviet HQ truck is not in this table and has no chevron: the building band above handles it.

Tools, tests and how to add a vehicle: `Tools/SovietVehicleTeamColor/README.md`.

### Which band is repainted

The German schemes share two dark bands over a dunkelgelb base coat: red-brown (about sRGB 0.13-0.19, 0.06-0.09, 0)
and dark green (about 0.05-0.07, 0.09-0.10, 0). The production function keys up to two bands (`TC_KeyColor`,
`TC_KeyColor2`, whose alpha switches the second band on) and every material has its own `TC_KeyColor`, `TC_KeyColor2`,
`TC_Strength`, `TC_KeyMin` and `TC_KeyMax` parameters (group TeamColor; instances override them). `TC_KeyMin` /
`TC_KeyMax` is the key radius in chromaticity: fully repainted within the first, untouched beyond the second (default
0.08 / 0.15). The keys were measured from each camo texture:
saturated pixels in the red-brown hue range (0-32 degrees) and the green range (58-160 degrees), median chromaticity,
kept when the band covers at least 2% of the paint and repaints at most 15% of the base coat.

- **Three-tone camo** (Panzer II/III/IV, 38(t), Hetzer, Panther D, Tiger H1 rail, Maus, Panther II, E-50, King Tiger,
  SdKfz 251, StuG): both dark bands become the team colour (6-47% of the paint), dunkelgelb stays. Strength 0.95.
- **Pale camo** (Brummbar, SdKfz 234/4 turret, SdKfz 9): the brown and green blotches are pale and only about
  0.06 from the dunkelgelb in chromaticity, inside the default key radius. When no band is found the picker retries
  with `TC_KeyMin` / `TC_KeyMax` 0.015 / 0.03 and less saturated band pixels, and keeps the keys when they cover 5-35% of
  the paint (more means the key caught a reddish base coat, or repaints more than a three-tone vehicle: the Jagdpanzer
  IV/70's 38% read clearly stronger). 8-30% of the paint is repainted and the base coat stays.
- **One-tone camo** (SdKfz 250 turret `MI_Sdkfz250`, Sturmtiger, Jagdpanzer IV/70, Panzer I, Panzer II turret, rocket truck):
  no band or blotch to repaint, so the whole paint gets a light tint, strength 0.2. 0.3 already read stronger than the
  three-tone vehicles on colourful camo (Jagdpanzer IV/70, Tiger E). Until 2026-11-03 these (and the pale camos) were
  repainted at 0.7 and changed far more than the rest.
- **One band by hand** (`TARGET_KEY_OVERRIDES` in the picker, 2026-11-04): Tiger E and Panther G repaint a single camo
  band, not a tint over all of it.
  - Tiger E: `MM_Ger_PostApoTank` shows `lerp(TankDiffuse * DiffuseTint, Camo, CamoAlphaStrenght)` and the team colour
    reads that blend. The raw overlay colours sit about 0.3 away from the blend in chromaticity, which is why keys
    measured on the overlay alone (`overlay_png`) missed. The keys are measured on a rebuilt blend instead: the desert
    overlay's red-brown on the hull and turret base (0.03 / 0.06), the forest overlay's brown on the turret
    (0.015 / 0.03). Its two turret materials share one diffuse but not the overlay, so the override goes by material.
  - Panther G green scheme: its olive-green blotches (hue 52-90, too pale for the generic green band) at
    0.015 / 0.03, about 12-16% of the paint, on hull, turret and engine deck alike.
  - SdKfz 231 (`M_sdkfz_231`, no instance of its own): its grey-brown stripes over the sand base at 0.015 / 0.03,
    about 17% of the paint. The stripes are barely saturated, so the shader's paint mask (`PaintMin` / `PaintMax`)
    passes only a fraction of them; `TC_Strength` 8 makes up for that (the swap clamps the weight to 1). An
    override's optional fourth value is its strength.
  - Puma (`M_Puma`, its hull and turret instances, `MI_Puma_RadixGlow_Red` / `_Yellow`) and SdKfz 234/3
    (`M_Sdkfz_234_3`, `MI_Hull_Sdkfz_234_3`): repainted like the SdKfz 250 on 2026-11-04. Their three-tone camo
    (olive, sand, red-brown) gave no band that read as a marking: the pale grey-sand key was speckled over the whole
    vehicle at strength 6 and invisible at 2.5, and the olive key (0.012 / 0.025, strength 1.2) took too much of it.
    `Tools/TeamColor/paint_three_tone_grey_yellow.py` turns the olive blotches (about 22% of the paint) into the dark
    yellow and the sand and red-brown into one Panzergrau base: a neutral grey at the pixel's brightness relative to
    its class paint, since a per-channel gain from the warm brown turned the darker panels blue. Light pixels need a
    greener hue to count as olive, because the 234/3 sand is greenish (hue 48-54). New textures
    `Puma/Materials/SdKfz_234_Puma_GreyYellow_D` and `Sdkfz_234_3/Materials/SdKfz234-3_GreyYellow_D`; the old ones
    are untouched. `M_Puma`'s `DiffuseColorMap` default, the two RadixGlow instances' override, `M_Sdkfz_234_3`'s
    plain texture sample and `MI_Hull_Sdkfz_234_3`'s `TankDiffuse` point at them. Keyed on the yellow at 0.04 / 0.08,
    strength 0.95: the picker's maths keys 82% (Puma; the rest is dark olive mottling kept as it was) and 94% (234/3)
    of the yellow and 0% of the grey and of neutral metal and markings. Checked in captures
    (`Saved/TeamColorTest/pumagreyyellow/`: `puma_234_3_before_after.png`, `puma_list.txt`) of the Puma, DualBarrel,
    RadixiteSniper and 234/3: Red and Blue repaint only the yellow blotches. The 234/3 renders much darker than the
    Puma, so its grey reads close to black; it already did before the repaint (its instance takes the master's
    shading defaults).
  - SdKfz 250 hull (`MI_Sdkfz_250_Hull_DesertAPO`: SdKfz 250, ammo carrier, 250/37 and variants;
    `MI_Sdkfz_250_Hull_Ambulance`): repainted 2026-11-04 so a team colour reads as a marking. Its old camo (sand
    blotches over blue-grey, both low chroma) could only take the one-tone tint, so red read as a brown wash and blue
    as grey. `Tools/TeamColor/paint_sdkfz250_grey_yellow.py` repaints the exported diffuse: the blue-grey stays as the
    Panzergrau base (max - min about 0.02, below the paint mask, so it is never keyed), the dark-brown interior and
    underside panels turn dark grey, and the artist's sand blotches become dark yellow (sRGB about 0.42, 0.36, 0.20,
    fleet dunkelgelb brightness but more saturated), shrunk from about half to a third of the camo panels. Wear,
    rust, shading, the crosses and the alpha carry over; sand that turns grey takes the grey next to it, so no ghost
    of the old pattern stays. The ambulance keeps every pixel that differs from the plain hull (red crosses, canvas
    tarp). New textures `HullTextures/T_Sdkfz_250_GreyYellow_D` and `T_Sdkfz250_Ambulance_GreyYellow_D`; the old ones
    are untouched, so pointing `TankDiffuse` back reverts it. Keyed on the yellow at 0.03 / 0.06, strength 0.95: the
    picker's maths keys 97% of the yellow and 0% of the grey, dark panels, tarp and crosses (the tarp sits about 0.08
    from the key, so the default 0.08 / 0.15 would repaint it). Checked in captures
    (`Saved/TeamColorTest/sdkfz250_greyyellow/`: `sdkfz250_before_after.png`, `sdkfz250_list.txt`): Red minus Default
    changes only the yellow blotches; the grey, the markings and the tarp stay at the lighting noise floor. Out of
    scope: the turret material `MI_Sdkfz250`
    (SdKfz 140, Mechanized Depot), tracks and wheels.
- **Off** (strength 0): Wespe (grey paint); E50 and E75 (custom camo the user keeps, via `TARGET_KEY_OVERRIDES`).
- Exceptions by hand in `pick_team_color_keys.py`: `TARGET_KEY_OVERRIDES` (above), `ONE_TONE_TEXTURES` (SdKfz 250
  turret; the Panther G entries are overridden) and `PALE_FIRST_TEXTURES` (Brummbar side plates) so one vehicle never mixes two looks; `NO_SWAP_TEXTURES` for
  textures that are not the camo.
- `keys_sheet.png` (written by the picker into `Saved/TeamColorTest/`) shows every camo, its swap mask and a red
  preview made with the shader's maths.

To tune one vehicle, change `TC_KeyColor` / `TC_KeyColor2` / `TC_Strength` / `TC_KeyMin` / `TC_KeyMax` on its
material instance (or the material's parameter defaults for vehicles without an instance).

### Splice points

- Hull masters with the `DiffuseTankHull` named reroute (`MM_Ger_PostApoTank_NoBlend` and its RailRed / RailOrange /
  FullUV copies): between the `TankDiffuse` sample and the reroute, before `MF_Apply4xSquareStamp`, so unit markings,
  flags and the shared atlas parts stay untinted.
- Every other material (`MM_Ger_PostApoTank`, `MM_TankHull`, the vehicle materials): right before Base Color.
  Markings there go through the function too; they are low-chroma (black, white) or far from the keys, so they keep
  their colour.

### Checks (2026-11-03)

- **Default unchanged:** 19 German vehicles pictured before and after the rollout (`fleet_baseline.txt`,
  `compare_fleet_default.py`). Before/after differences sit at the same-run lighting noise floor; the five largest
  (JagdPanther, Panther G, SdKfz 251, Brummbar, Tiger E) were checked by eye: only the map's light differs, the camo is
  identical.
- **Colours:** `fleet_team_colors.txt` + `make_fleet_sheet.py` (sheets in `Saved/TeamColorTest/fleet_sheets/`).
  Three-tone vehicles keep the dunkelgelb pattern with the dark bands in team colour (Panzer III, 38(t), Hetzer,
  Tiger H1, King Tiger, Panther D/II, JagdPanther, Maus, E-50, SdKfz 251, trucks). Weak: Panzer IV H (few band
  pixels show from above), Keubel (thin lines). In this first run the one-tone vehicles (Puma, Brummbar, Panther G,
  Tiger E, SdKfz 250) were repainted almost entirely; the pale-camo keys and the 0.3 tint above replaced that
  (`brummbar_check.txt`, `one_tone_check.txt`).
- **Menu:** `run_faction_menu_team_colors.sh` (`-FactionMenuCaptureTeamColors`) clicks red, blue, yellow and Camo; the
  hangar preview's primitive data follows (`0.80,0.02,0.02,1` ... `0,0,0,0`). It backs up and restores
  `Saved/SaveGames`, because every click saves the profile.
- **Cost:** pixel shader instructions (static count, `get_statistics`): `MM_Ger_PostApoTank_NoBlend` 423 -> 500
  (+77; the production function keys two bands), no extra samplers, vertex shader unchanged. At runtime the branch
  skips the maths on every vehicle without a team colour (all enemies and neutrals).

### Not covered

Wheels, tracks, glass, lenses, antennas, nets, MGs, tools, props atlases, crew and the shared environment masters
(`MM_RTS_Env`) are left alone on purpose. The grey Panzer III M Schreck turret (`M_PanzerIIIM_Schreck_DarkGrey`) has no
camo and was left out.

## Assets

| Asset | What it is |
|---|---|
| `MF_TeamColor_CamoSwap` | repaints one camo band (picked with `TC_KeyColor`, default red-brown) in the team colour |
| `MF_TeamColor_PaintTint` | glazes all painted plates toward the team colour; bare metal untouched |
| `MF_TeamColor_CamoTint` | both in one: a light tint over all paint (`TC_TintStrength`, 0.2) plus the keyed band repainted on top (`TC_SwapStrength`, 0.95); either strength at 0 gives the pure version |
| `MF_TeamColor_TopologyAccent` | paints the steep/side plates (turret walls, superstructure sides); flat decks and the turret roof keep their camo |
| `MM_Ger_PostApoTank_TC_<Type>` | duplicate of the tank master with the function spliced in |
| `MI_PZIII_Hull_DesertAPO_TC_<Type>` | copy of the Panzer III hull instance on that test master |
| `M_TigerII_Hull_TC_<Type>` | copy of the King Tiger hull/turret material (a standalone material, not on the master) with the function spliced in |
| `MM_Ger_PostApoTank_TC_CamoTint`, `MI_PZIII_Hull_DesertAPO_TC_CamoTint`, `M_TigerII_Hull_TC_CamoTint`, `MI_TigerII_Hull_TC_CamoTint_GreenKey` | the combined function on both test tanks |
| `MI_TigerII_Hull_TC_CamoSwap_GreenKey` | King Tiger CamoSwap with `TC_KeyColor` set to the camo's dark green |

## Where the function sits in the master

`TankDiffuse` (hull camo, UV x2) -> **MF_TeamColor_*** -> named reroute `DiffuseTankHull` -> `MF_Apply4xSquareStamp`
(icons / crosses) -> lerp with the shared tank atlas (`TankUVs`) -> BaseColor.

Inserting before the stamp keeps unit markings crisp, and the atlas parts (fuel cans, antenna, tools) never get the
team colour. Integrating into the real master later is: drop the function in this same spot, nothing else.
`M_TigerII_Hull` has the same structure (`Hull_low_BaseColor` -> `MF_Apply4xSquareStamp.InDiffuse`); vehicles with their
own materials like it need the function added per material.

## How the colour is applied (all three types)

- Blending happens in gamma space (`pow(x, 1/2.2)`): the camo is dark (median ~0.1-0.2 sRGB), linear maths only darkens.
- The camo's value is **overlaid** with the team colour: wear, grime, panel shading and the stamp all survive, only the
  hue/chroma changes. `TC_Lift` pulls the value toward mid grey so dark camo still reads as the colour.
- `PaintMask` = chroma of the camo (`max - min` in sRGB, smoothstep `TC_PaintMin..TC_PaintMax`): painted plates are
  coloured, bare steel, grilles, tools and soot are grey and never get the team colour. Checked on the Panzer III
  texture: grilles and tool clips fall out cleanly.
- CamoSwap keys one band by **chromaticity** (colour with brightness divided out, `rgb / (r + g + b)` in sRGB): pixels
  whose chromaticity lies within `TC_KeyMin..TC_KeyMax` (0.08..0.15) of `TC_KeyColor` are repainted. Wear and shading
  inside the band stay keyed because brightness is ignored. `TC_KeyColor` is set per camo in a material instance by
  eyedropping the band to swap: default red-brown (sRGB 0.19, 0.085, 0.002); dark green for the King Tiger's ambush camo
  (sRGB 0.07, 0.10, 0.005). The first version keyed only red-brown with `(R - G) / (R + G + B)`; the chromaticity key
  gives the same Panzer III mask (8.4% vs 9.0% of the texture) and works for any band colour.
- TopologyAccent uses the per-pixel world normal: `1 - smoothstep(TC_UpMin, TC_UpMax, PixelNormalWS.z)` colours the
  steep plates, and the red-brown band is left out so the pattern reads through. Normal-map rivets, welds and bevels
  break the colour like chipped paint. It reads geometry, not UVs, so it needs no per-vehicle setup.
  First tried the other way round (colour the up-facing plates): from the RTS camera (about -60 degrees) nearly every
  visible pixel faces up, so it recoloured the whole tank and looked like a stronger PaintTint. Painting the sides
  instead outlines the hull in team colour while the large camo areas on top stay whole.

## How each type behaves on other hull shapes

- **Boxy hulls with vertical sides (Panzer III/IV, StuG):** TopologyAccent gives a clean coloured band around the
  silhouette; CamoSwap and PaintTint behave the same everywhere.
- **Sloped armour (T-34, Panther glacis at roughly 55-60 degrees, N.z about 0.5):** inside the `TC_UpMin..TC_UpMax`
  falloff, so these plates get a partial coat; the more slope, the more camo survives. Tune the window per faction
  master if a sloped tank looks under-coloured.
- **Cast/rounded turrets (T-34/85, IS):** the falloff gives a soft gradient from coloured walls to a camo roof rather
  than a hard edge.
- **Other camos:** CamoSwap needs `TC_KeyColor` set to a band that the camo has and that is visible from above. On the
  King Tiger the default red-brown key only finds a few patches (the visible plates are dunkelgelb and dark green), the
  dark-green key repaints the green stripes and reads clearly. Single-colour camo (Panzergrau, Soviet green) has no
  second band to key; there PaintTint (or CamoSwap keyed on the base colour) is the fallback. PaintTint and
  TopologyAccent need no per-camo setup because they key on paint chroma and geometry.
- **Team colours close to the camo palette (yellow/sand on desert camo):** CamoSwap reads weakly; that is a limit of
  swapping only one band.

## Feeding the team colour per player

`TeamColor` is a vector parameter bound to **custom primitive data 4-7** (RGBA, linear; A = weight, 0 = off). Index 0
is already used by the faction flag (`FRTS_FactionFlags`). Per-primitive data keeps one shared material instance for
every tank (no dynamic instances, batching intact) and different teams on screen at once; a Material Parameter
Collection would only allow one colour per scene. Game code would set it like `FRTS_FactionFlags::SetFlagOnActorAndAllChildren`
does, on every primitive of the vehicle and its turret child actors:
`Primitive->SetCustomPrimitiveDataVector4(4, FVector4(TeamColor.R, TeamColor.G, TeamColor.B, 1.f))`.
Without primitive data the material instance's `TeamColor` value is used (default alpha 0, so tanks look unchanged).

## Testing

`Source/Tools/TeamColor/run_team_color_capture.sh` spawns the Panzer III M offscreen (unit portrait capture,
`Docs/UI/UnitPortraits.md`) once per list entry in `pz3m_team_colors.txt`, swapping the shared hull instance for a
test instance and setting the team colour. New capture-tool switches/fields:

- list entry fields `|Swap=<material path>><material path>|TeamColor=r,g,b[,a]`
- `-UnitPortraitShots=0` takes only the idle picture and spawns no AI controller (the tank otherwise engaged map
  enemies mid-picture: smoke, slewed turret)
- `-UnitPortraitRtsView` adds a steep `RtsCamera` view like the in-game camera
- `-UnitPortraitFixedExposure` uses manual exposure (bias from `EXPOSURE_BIAS`, 2.0 for these runs) so cells are
  exposed alike. The map's light still changes over the ~2 minutes of game time a run takes (the road gets darker
  in some cells), so compare colours within a row more than across rows.

`python make_team_color_sheet.py <captures> <out> [--unit KingTiger] [--variants A,B]` lays the pictures out as shader x
colour sheets per view. `kt_team_colors.txt` does the same for the King Tiger; it starts with `Warmup_` entries because a
test material shown for the first time still compiles its shaders and pictures as the grey default material.
Material edits made while no editor bridge is free (editor closed or in PIE) can run headless:
`UnrealEditor-Cmd <uproject> -run=pythonscript -script=<file> -unattended -nullrhi -DisablePlugins=Fab`.

## Results on the Panzer III M (desert camo, RTS camera)

- **CamoSwap** keeps the most of the artwork while reading clearly as a team: the sand and dark outlines stay, the red-brown
  band becomes the team colour. Yellow barely reads against sand (a limit of swapping one band).
- **PaintTint** gives the strongest team identity; the pattern survives as light/dark, but the whole tank takes the hue.
- **TopologyAccent** keeps almost all camo but gives the weakest identity on this hull: the Pz III's steep plates are
  small and lie in shadow at this sun angle, so from the RTS camera it reads close to the original. It would do more
  on tall-sided hulls, or combined with a low-strength PaintTint glaze.

## Results on the King Tiger (ambush camo)

- **CamoSwap, dark-green key** is the best fit here: the green stripes (also on the gun barrel) become the team
  colour, dunkelgelb and red-brown stay, and the tank still reads as ambush camo. Yellow is weak against dunkelgelb.
- **CamoSwap, default red-brown key** shows the team colour only on a few brown patches: it must be keyed per camo.
- **PaintTint** works without setup but changes the most; on the bright dunkelgelb it turns pastel (blue reads as
  silver-white), so dark team colours lose saturation on bright camo.
- **TopologyAccent** colours the steep turret and hull sides; better than on the Panzer III because the King Tiger's
  turret walls are larger, but still mostly camo from the RTS camera.

## Combined CamoTint and performance

CamoSwap and PaintTint share the same core, so `MF_TeamColor_CamoTint` runs both in one Custom node: tint all paint
lightly, then repaint the keyed band on top (each stage with its own strength and lift). On the Panzer III the tint
makes the sand plates lean toward the team hue, which helps the weakest case (yellow team on sand); on the King Tiger's
bright dunkelgelb a 0.2 tint is barely visible, so raise `TC_TintStrength` per instance there.

Pixel shader instructions from `MaterialEditingLibrary.get_statistics` (SM6, 2026-10-19):

| | Panzer III master | King Tiger material |
|---|---|---|
| Original | 423 | 395 |
| + PaintTint | 461 (+38) | 433 (+38) |
| + TopologyAccent | 473 (+50) | 445 (+50) |
| + CamoSwap | 481 (+58) | 453 (+58) |
| + CamoTint | 496 (+73, +17%) | 468 (+73, +18%) |

No extra samplers or texture samples (the function reuses the camo sample), vertex shader unchanged (554), no new
shader permutations. The cost is base-pass pixel ALU on vehicle pixels only; not profiled in a running mission yet.
Cheaper later if needed: replace the gamma `pow`s with `sqrt`/square (gamma 2.0). Adding the function to the master
means a one-time recompile of every instance on it; vehicles with their own materials need it added per material.


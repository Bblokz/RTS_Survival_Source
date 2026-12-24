# Trench positions (Barriers tab)

A trench position is a fitting set onto one built piece of a runtime field trench (`ARTSFieldTrench`): a gun on a post, or an observation scope. It has no crew of its own. The soldier who holds the trench spot behind it works it, and it does nothing while that spot is empty.

| Position | Expansion type | Price | Who sets it | What it is |
|---|---|---|---|---|
| Trench MG 42 | `BTX_GerTrenchMG42` | 100 radixite | player, Strike Division AI | MG 42 on a post (the HQ truck's single MG 42 turret) |
| Trench Panzerschreck | `BTX_GerTrenchPanzerschreck` | 200 radixite | player, Strike Division AI | Panzerschreck on a firing step (the foxhole's turret) |
| Trench Mortar | `BTX_GerTrenchMortar` | 150 radixite | player | 8 cm mortar on a bed of planks (the mortar half-track's turret) |
| Observation Post | `BTX_GerTrenchObservation` | 75 radixite | player | scissor binoculars, unarmed; a manned post sees 80 m |
| Trench DShK | `BTX_RusTrenchDShK` | none | Soviet AI | DShK on a log post (the DShK pit's turret) |

The four player prices are approved. Prices live in `DeveloperSettings::GameBalance::UnitCosts::Bxps` (`GerTrenchMG42_Radixite` and the like) and reach the menu through `BxpDataHelpers`, like every field defense.

## Code

- **Types:** `Buildings/FieldTrench/Modifications/TrenchModificationTypes` holds one `FTrenchModificationDefinition` per type: the turret Blueprint, the post mesh, the gun's height above the trench floor, the scale the turret is drawn at (`TurretScale`), the soldier's place at the gun (`OperatorDistance` behind its pivot, `OperatorSideOffset` left of its barrel, `OperatorStepHeight` above the trench floor), his three clips (loop, shot, reload), the icon above his vacant spot, the vision of a manned post, and the AI's weight and building points. `TrenchModifications::GetPlayerTypes` lists the four menu options in order.
- **The position:** `ARTSTrenchModification` (same folder). An `AActor` and `ITurretOwner`: the gun is the existing pit turret Blueprint, spawned as a child actor, with its animated crew hidden. It cannot be hit or selected. It belongs to its trench piece and goes with it.
- **The trench:** `FFieldTrenchPieceRuntime::Modification`. `ARTSFieldTrench::FindNearestModificationSlot`, `GetModificationRefusal`, `GetModificationRefusalAtSlot`, `AddModification`, `RemoveModification`, `GetModificationOfPiece`.
- **Placement:** `UTrenchModificationPlacementComponent` on `ACPPController` (`Player/ConstructionPreview/TrenchModificationPlacement`), preview mode `TrenchModificationPreviewMode`.
- **Assets:** `/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions` (always cooked, see `DefaultGame.ini`): `Meshes/SM_TrenchPosition_*`, `Materials/M_TrenchPosition_Steel`, `UI/T_Ger_Bxp_Trench*` with `UI/SB_OptionImage_GerTrench*` (the four option pictures). The meshes come from `Tools/TrenchModifications/blender_generate_trench_positions.py`; `ue_setup_trench_positions.py` imports them and the pictures and writes the menu rows and the layout.

## Where a position may stand

- Only on a piece of a trench, and only on the player's own trench. A trench of another player, or one that nobody dug, refuses.
- Only on a built piece that has cover sockets (`cargo_N`). End caps and pieces still being dug refuse.
- One position per piece (`PieceAlreadyHasPosition`).
- Not with its post within 180 cm of another position's post (`TooCloseToPosition`). Two short pieces side by side would otherwise put two guns into each other.

A position stands at one cover socket of its piece. The post is on the trench's centreline beside that socket. The gun first looks from the socket across the post, so the soldier starts behind it.

The player's cursor picks which way it faces: `ARTSFieldTrench::FindNearestModificationSlot` only takes spots whose gun looks toward the cursor's side of the trench, so moving the cursor across the trench turns the ghost round 180 degrees (it takes the socket on the far wall). Distance is measured to the post on the centreline, which the spots of both walls share. Only where no spot looks that way does it fall back to one facing the other way. Placement test check `ghost_turns_to_face_the_side_of_the_cursor`.

## Setting one (player)

1. The player picks the position in the HQ's **Barriers** tab. `UTrainingMenuManager::OnLeftClickFieldDefenseItem` calls `ACPPController::StartTrenchModificationPlacement` with the menu's price.
2. A ghost of the position follows the cursor. Within 300 cm of a trench spot (`SnapRadius`) it jumps onto that spot. It is green where the position can be set and red where it cannot. The placement panel names the reason.
3. A left click on a green ghost sets the position at once and takes the whole price. Nothing is queued and nothing is built over time. Placing then ends; the next position needs another menu click. A click on a red ghost does nothing. Right click cancels.
4. A player who cannot pay gets the usual not-enough-resources answer, and nothing is set.

The supply crane of the Strike Division shows the same Barriers tab, so positions can be picked there too.

**Selling.** The first click on an upgraded piece sells the position for 75% of its paid cost. The next click sells the bare piece under the normal trench sale rules. A new position can be installed after the first click.

**Menu.** Barriers now holds the trench, the wire, the hedgehogs and the four positions. The four bunkers of the Breakthrough Doctrine no longer fit there and moved to a fifth tab of their own, **Bunkers**, on the Breakthrough HQ only. The menu widget lays out four tabs; `UW_TrainingMenu::NativeOnInitialized_AddMissingSubSectionTabs` adds a copy of the first tab at runtime. `UTrainingLayoutDataAsset` allows the HQ to differ in tab count between factions.

## Who works it

- A soldier who ends on the cover socket behind the position becomes its operator (`ARTSTrenchModification::OnSoldierTookCoverSocket`, and a search a few times a second for a soldier already there). Only a soldier of the position's player counts.
- The soldier operates the emplacement: he steps from his spot to his place at the gun, follows the turret through 360 degrees, and plays the position's clips. A loader works the mortar, and an observer scans at the scope. Stress or suppression pauses the gun or the observation bonus while the operator holds the slot. See "The soldier at the gun" below.
- A vacant position can move an occupant of its own trench piece to its operator spot. After a loss, a surviving squadmate on that piece can take over. A move or attack that takes the soldier away vacates the position.
- An AI with an empty position can also call idle infantry, including dismounted vehicle crew. A later order that requires movement takes precedence.
- An active observation post grants 80 m of vision.

## The soldier at the gun

`ARTSTrenchModification` plays three clips on its soldier, in the `FullBody` slot of the infantry animation Blueprint (`FTrenchOperatorAnimationState`):

| Clip | When | Definition field |
|---|---|---|
| Loop | all the time he works the position | `OperatorAnimationPath` |
| Shot | once per shot or burst (`OnFireWeapon`), unless a shot or reload still plays | `OperatorFireAnimationPath` |
| Reload | when the gun starts a reload (`OnTurretWeaponReloadStart`), played at the speed that ends it with the gun's own reload | `OperatorReloadAnimationPath` |

A ducked soldier (stressed or suppressed) plays none of them: he keeps his cover pose at the gun, and the gun is silent.

| Position | Clips | Place at the gun | Gun height |
|---|---|---|---|
| MG 42 | `Idle_Rifle_Ironsights`, shot `Base_Fire_Rifle_Ironsights`, reload `Reload_Rifle_Ironsights` | 52 cm behind the pivot, 21 cm left, on the 16 cm duckboard | 93 cm post, turret drawn at 0.66 |
| DShK | `Anim_TrenchGunner_*` | 53 cm behind, 15 cm left, on the 16 cm duckboard | 53 cm post |
| Panzerschreck | `Anim_TrenchGunner_*` | 30 cm in front of the pivot, under the tube, on the 12 cm step | 12 cm step |
| Mortar | `AN_Infantry_SpotMortar_Crouched`, reload `AN_Infantry_LoadMortar` | 62 cm behind | bed 24 cm under the floor |
| Observation post | `AN_Infantry_SpotHowitzer_Standing` | 49.5 cm behind (his cover spot) | scope on its own stand |

The numbers are in `TrenchModificationTypes.cpp`, with the measurements they come from. The duckboards are part of the post meshes (`blender_generate_trench_positions.py`); they have no collision.

**The gunner clips are copies.** `Anim_TrenchGunner_Idle`, `_Fire` and `_Reload` (`TrenchPositions/Anims`) are copies of the Panzerschreck pit gunner's clips with the root bone put back on the origin. The pit crew clips are made for a crew mesh that sits unrotated on the pit: their root bone moves the man to his place and turns him a quarter turn. Played on a squad soldier they set him beside the gun, looking across it. `Tools/TrenchModifications/ue_make_trench_operator_clips.py` makes the copies; run it again when a pit clip changes. `ue_probe_operator_clips.py` writes where root, pelvis, head, hands and feet are in a clip.

**Why the machine gunners shoulder the gun.** The DShK pit gunner's own stance holds spade grips 110 cm above his feet, and his feet stand at the height of the gun's foot. A trench gun is raised over bag walls of up to 148 cm, so that stance would need a box of 48 cm or more under him. The shouldered stance holds the right wrist 149 cm above the feet of a rifleman. Each post is as high as brings its gun's grip there for a soldier on the duckboard. The DShK and the Panzerschreck use this stance.

**The trench MG 42 is drawn at two thirds.** The HQ truck's MG 42 turret (`Ger_BP_EmbTurret_HQ_MG42`) is the DShK rig with the MG 42 mesh on its Gun bone at 0.2: a gun of 185 cm, 1.5 times a real MG 42 (122 cm), as long as the DShK the rig was made for. `FTrenchModificationDefinition::TurretScale` draws a position's whole turret smaller, and the trench MG 42 uses 0.66 (the owner approved the smaller gun on 2026-12-08). The whole child actor is scaled, not the MG 42 mesh alone: the `Muzzle` socket stays on the barrel tip and the tripod shrinks with the gun. The turret Blueprint and `UPitMG42VisualComponent` are untouched, so the HQ truck keeps its large gun. At 0.66 the Gun bone lies 71 cm above the rig's origin, the pistol grip 16 cm and the butt plate 49 cm behind the pivot. The gunner plays the squad units' own rifle clips (at his sights, shot, reload): right wrist 141 cm above his feet and 31 cm in front of them, right shoulder over his feet. Measured with an STG soldier on the 93 cm post: his wrist is 4 cm behind the centre of the grip at its height, and the butt plate is 4 cm in front of his shoulder joint at its height.

**The trench MG 42 fires like the HQ's.** On the HQ truck this turret fires a bullet stream (`UWeaponStateBulletStream`: looping `SW_BulletStream_Loop`, `M_BulletStream` flashes and tracers). `ACPPTurretsMaster::SetupTraceWeapon` gives a turret mounted on an `ARTSTrenchModification` the same stream when it carries `Ger_PitMG42_7_92MM`. Damage, range and burst stay those of that weapon entry. The Crew suite checks it (`mg42_fires_the_hq_bullet_stream`).

**Soldier models differ in build.** The same clip puts the hands at a different height on a different soldier model. Measured in game by the pose pictures (right wrist above the feet): German STG soldier (`SK_Ger_Armored`) 149 cm, German Mauser soldier (`SK_Ger_HeavilyArmored`) 149 cm, Soviet armoured Mosin soldier (`SK_Rus_ArmoredMosin`) 149 cm, German scavenger (`SK_PostApoSoldier`) 158 cm. The posts are fitted to the 149 cm build. A scavenger holds his hands 9 cm above the grips. Other models are not measured; measure one with `-SquadClass` (below) before you change a post height for it. The player squads on `TestCover/TestFieldTrench` are scavengers, so a run without `-SquadClass` shows the tall build.

**Where the gun rests.** A gun without a target rests the way the position faces: from the soldier's spot across the post. `ARTSTrenchModification::InitGun` calls `AEmbeddedTurretsMaster::RefreshIdleBaseLocalYaw` for this. A turret spawned as a child actor sets itself up before it is attached, and would otherwise keep its world yaw as its resting yaw and rest at an angle that depends on how the trench lies on the map.

**Placement.** `MoveOperatorWithGun` keeps the soldier's place in the gun's frame (`M_OperatorPlace`). When he takes the gun it starts at where he stands, and moves to the definition's place at 150 cm a second, so he steps up and across instead of jumping. `ASquadUnit::SetEmplacementOperatorPlace` holds him there in every cover pose.

### Pose pictures

```powershell
.\Source\Tools\TrenchModifications\run_trench_pose_gallery.ps1 -PictureDirectory <folder>
.\Source\Tools\TrenchModifications\run_trench_pose_gallery.ps1 -PictureDirectory <folder> -Only DShK -SquadClass /Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_ArmoredMosin.Rus_Squad_ArmoredMosin_C
```

`-Only` pictures one position (part of its type's name). `-SquadClass` makes a squad of that class for the player and pictures its first soldier in place of the map's own squad; each run logs `soldier class=... mesh=...`.

`UTrenchPositionPoseGallerySubsystem` (`-TrenchPositionPoseGallery=<folder>` on `TestCover/TestFieldTrench`, offscreen, about 6 minutes). One soldier mans each of the five positions in turn. The camera stands 3 m away and takes him in his loop from three sides, once from the player's camera, during a shot, twice in a reload, with the gun turned a quarter and a half round (the three post guns), and stressed by a hit (the MG 42). The run checks nothing. Each `picture` line of the log (`RTS_TRENCH_POSE_GALLERY`) holds what he played, how far he stood from his place (`off_place`), his height over his spot, and where his hands and his right shoulder (`shoulder_r`) were in the gun's frame (along the barrel, right of it, above the trench floor). The `gun_part` lines hold where the parts and named sockets of the gun are in the position's frame. Compare the hands with the grips there. Check the GPU has room first (`nvidia-smi`).

Stills do not show sliding feet or the step to the gun. Watch those in game.

## Move preview and cover

The socket behind a position is published as a cover point with `FRTSCoverPoint::bIsEmplacementOperatorSlot`.

- The squad move preview ranks it 500 cm better than its distance (`FSquadMovePlannerSettings::EmplacementOperatorBonus`), so a move order at or near a position puts one soldier behind the gun and the preview shows the regular green trench cover marker with an emplacement-specific icon above the vacant spot.
- Automatic cover ranks it 800 cm better (`EmplacementOperatorHeadStartCm` in the cover finder), so a squad that takes cover near a position fills that spot first.

## AI

`UEnemyBaseTrenchComponent` (on every `AEnemyController`) sets positions onto trenches it dug that are fully built: `TrySetTrenchPosition`. Settings on the component (`FEnemyBaseTrenchSettings`, group Trench Positions):

| Setting | Default | Meaning |
|---|---|---|
| `bSetTrenchPositions` | on | The AI sets positions at all. |
| `TrenchPositionCooldownSeconds` | 30 | Time between two positions. |
| `MaxTrenchPositions` | 10 | Cap for the whole AI. |
| `MaxTrenchPositionsPerTrench` | 2 | Cap per trench. |
| `MinimumTrenchPositionSpacing` | 600 cm | Distance between two positions of one trench. |

The first position of a trench goes near its middle, the next one as far from the others as possible. The type is drawn by weight from the types of the trench's kit that have an AI weight.

| AI | Kit | Types (weight) | Pays |
|---|---|---|---|
| Campaign enemy controller (Soviet) | Soviet | DShK | nothing; the caps limit it |
| Soviet skirmish AI | Soviet | DShK | 1 building point |
| Strike Division skirmish AI | German | MG 42 (3), Panzerschreck (1) | 1 or 2 building points |

- The campaign controller and the Soviet skirmish AI set positions in the trench component's think step, so only while the strategic AI may build.
- The skirmish controller makes positions cost building points (`ASkirmishEnemyController::BeginPlay_SetupTrenchPositions`) and only pays while it keeps 8 points for its build order.
- The Strike Division may not build through the strategic AI, so its own component does it (`UStrikeDivisionSkirmishComponent::PlanTrenches`): it digs one German trench line of 15 m beside its base, facing the nearest hostile base truck, or the nearest hostile skirmish AI's start when the enemy has no trucks (the Soviets) (three lines for the Turtle personality; 3 building points a line), and asks the trench component for positions. It logs `SKIRMISH_STRIKE_TRENCH` and `SKIRMISH_STRIKE_TRENCH_POSITION`. The line waits for a military building and 9 free building points (3 for the line, 6 kept for the build order) and says so once per reason: `SKIRMISH_STRIKE_TRENCH_WAIT waits_for=…`.
- AI positions cost the human nothing and belong to the AI player of the trench.
- Every position an AI sets is logged as `ENEMY_TRENCH_POSITION player=… type=… trench=… positions=…`.

## Testing

Build the DebugGame editor, then:

```powershell
.\Source\Tools\TrenchModifications\run_trench_position_tests.ps1
```

| Suite | Switch and map | Checks |
|---|---|---|
| Placement | `-TrenchPositionPlacementValidate` on `UT_Nomadics` | The four options follow the hedgehogs in Barriers. The ghost snaps onto the piece. Clicks off the trench, on another player's trench, on an undug trench and on a piece that has a position set nothing and cost nothing. A post against a post is refused. Each position costs its price once (100, 200, 150, 75). The first sell click refunds the position and preserves the piece, and the next click sells the piece. |
| Crew | `-TrenchPositionCrewValidate` on `TestCover/TestFieldTrench` | The move preview puts one soldier behind the gun. The squad ordered there mans it. An enemy straight behind the gun's first facing is engaged; the gun turns to it and fires; the soldier walks round the post. A dead operator is replaced from the trench. Suppression retains the operator and pauses fire. A refit on the occupied piece activates the observation scope and spotting pose. Suppression removes its vision until the soldier rises. An attack that requires movement vacates the gun. |
| AI | `-TrenchPositionAIValidate` on `RTS_ToCopySmall` | The campaign controller, a Soviet skirmish AI and a Strike Division skirmish AI each set positions of their kit on their own trench, pay their building points (nothing without points), keep the cap and the spacing, cost the human nothing, and crew the gun. The Soviet skirmish case uses a dismounted tank crew that starts 24 m away. |

Logs go to `Saved/TrenchPositionTests/<timestamp>/`. All three use `-NullRHI`.

In a whole match: `.\Source\Tools\SkirmishAI\run_skirmish_ai.ps1 -Suite DuelStrikeTrench` plays the Soviet AI against a Strike Division with 200 extra building points and passes once the Strike Division has dug its own line and set a position onto it. The Soviet AI sets its DShK positions in the plain duel too, and the Strike Division does in the duels where it reaches its 9 points.

The Crew suite also gives the gun and the squad an attack order while a target search is under way and lets the search answer with another enemy afterwards; both must keep the order (`..._when_a_search_answers_late`). The `leaving` lines show what each soldier aims at while the squad should walk off.

A soldier out of every player's view moves in steps of up to 250 cm and can run past a near cover point. Once his walk is overdue, `ASquadUnit::TryArriveAtCoverPointUnseen` sets him on the point if he is still running, within 350 cm and has a clear line on the navmesh. Without it the soldier called to an unmanned gun sometimes gave up. A run with `-nullrhi` draws nobody, so it never shows that a soldier in view is left alone.

For pictures, add `-CaptureDirectory <folder>`: the suites then render offscreen, the Placement suite writes the Barriers tab with the MG 42's ghost on the trench, and the Crew suite writes every position from both sides of a second trench and the manned gun firing behind its first facing. Check the GPU has room first (`nvidia-smi`).

## Option pictures

Each position has an option picture: the position unmanned on its stand in a run of field trench on sunlit sand, in the look of the gun pit pictures. The weapon is the subject. The picture carries the placard badges of the other building expansion pictures (fort on the left; machine gun, anti-tank infantry, artillery or range on the right). The four German pictures are the menu options. The DShK has a picture of the same make, but no menu row.

Each position also has an operator icon: the weapon alone, with alpha, 128 px. The game shows it at 32 px on a dark backing above the vacant spot behind a position (`FTrenchModificationDefinition::OperatorIconPath`, named in `TrenchModificationTypes.cpp`).

| Position | Option picture | Brush | Operator icon |
|---|---|---|---|
| Trench MG 42 | `T_Ger_Bxp_TrenchMG42` | `SB_OptionImage_GerTrenchMG42` | `T_TrenchOperator_MG42` |
| Trench Panzerschreck | `T_Ger_Bxp_TrenchPanzerschreck` | `SB_OptionImage_GerTrenchPanzerschreck` | `T_TrenchOperator_Panzerschreck` |
| Trench Mortar | `T_Ger_Bxp_TrenchMortar` | `SB_OptionImage_GerTrenchMortar` | `T_TrenchOperator_Mortar` |
| Observation Post | `T_Ger_Bxp_TrenchObservation` | `SB_OptionImage_GerTrenchObservation` | `T_TrenchOperator_Observation` |
| Trench DShK | `T_Rus_Bxp_TrenchDShK` | `SB_OptionImage_RusTrenchDShK` | `T_TrenchOperator_DShK` |

All of them are in `/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/UI`. The PNGs are in `D:/UE_Assets/Icons/TrainingUI`: `Expansions/Ger`, `Expansions/Rus` and `TrenchOperator`.

### How they are made

They are rendered from the game's own meshes and textures, in Blender 4.0 on the CPU, so no editor has to give up the GPU. All scripts are in `Tools/TrenchModifications`. Run them in this order:

1. `.\run_trench_position_icons_ue.ps1 -Step export` runs `ue_export_trench_icon_sources.py` headless. It writes the meshes and textures to `Saved/TrenchPositionIcons/src`. It also writes `src/materials_dump.txt`: the material of every gun mesh slot and of every turret Blueprint component.
2. `python convert_trench_icon_textures.py` turns the exported textures into real PNGs.
3. `blender.exe -b --factory-startup --python blender_trench_position_icons.py` renders to `Saved/TrenchPositionIcons/renders`: per position the option picture, a mask of the position, and the operator icon. The framing per position is in the `ICONS` table, the operator poses are in `OPERATOR`.
4. `python trench_position_icons_finish.py` lifts the weapon off the trench, warms the trench, scales to 256 px and engraves the badges (`Tools/TacticalIconBackgrounds/plans/trench_positions.txt`). It also crops the operator icons to 128 px. It prints the brightness and saturation of each picture; the gun pit pictures are near 0.32 and 0.70.
5. `python trench_position_icons_review.py` builds `Saved/TrenchPositionIcons/TrenchPositionIcons_Review_v2.png`. Judge the pictures there at menu tile size, not at 256 px.
6. `.\run_trench_position_icons_ue.ps1 -Step setup` runs `ue_setup_trench_positions.py` headless with the steps `icons`, `rows` and `report` only. It imports the textures over the same asset names, points the brushes at them and writes the four menu rows. After a change to the pictures only, run it with `-SetupSteps 'icons,report'`: the rows stay as they are, so the data table is not saved again. `-SetupSteps report` saves nothing and logs what is on disk.

Both Unreal steps use the Development commandlet with `-nullrhi`. The runner repeats a step until its done marker is in the log, because headless startup often crashes. Never run `ue_setup_trench_positions.py` without `TRENCH_POSITION_STEPS`: its other steps save the meshes and the menu layout.

A save over a file that another process holds fails with error 32. An open editor holds the assets, and so does a `-game` run that loaded the menu. The runner waits until the files are free and names the holder. The script tries each save again for a few minutes. Its log ends with `TRENCH_POSITION_SETUP DONE`, or with `FAILED` and the assets that did not save.

### The look

- The camera looks across the trench from above and behind the gun. The trench runs from the lower left to the upper right. The weapon points over the far bags at the sand.
- A low warm sun lights the scene along the trench. A blue sky fills the shadows. A softbox beside the camera and a cool rim light from behind give the steel its highlights.
- The sand, the bags and the planks are bright and warm, like the gun pit pictures. The finish step puts a soft dark edge round the weapon, so it reads on a small tile.
- The meshes are loaded with the house PBR icon library (`Tools/BarrageIcons/designs/mesh/game_mesh.py`). It keeps the game's normals. Blender's own OBJ import turns the faces inside out and loses the hard edges.

### Materials the game lacks

Two guns have no material in game. No turret Blueprint assigns one at component level either (`materials_dump.txt`). They show the engine's grey grid in game. This is a game defect, and the pictures do not show it:

- **MG 42** (`/Game/RTS_Survival/Meshes/Weapons/Ranged/StaticDefense/MG42/MG42`): all 17 material slots are empty. `UPitMG42VisualComponent` sets none. The slots do part the gun by material, so the pictures give each slot what the real gun has there: blued steel, a darker barrel, a wooden stock and grip, a field grey belt drum, brass.
- **DShK rig** (`SK_DShKPit_Gun`, also the tripod under the MG 42): its one slot is named `M_IS2`, but the engine's `WorldGridMaterial` is assigned. The material `M_IS2` exists (`Blueprints/Turrets/Russian/HullWeapons/Meshes`), and its texture fits the rig's UVs. The DShK pictures use that texture. The MG 42 pictures paint the tripod field grey.

## Pending visual review

Review the five-tab Breakthrough HQ layout, the four option pictures in the Barriers menu and the generated emplacement models in game.

Open points of the soldier poses (2026-12-08), none decided by the owner:

- The DShK and the Panzerschreck use the shouldered gunner stance; the MG 42 gunner aims as a rifleman. No machine gun has a clip of its own: the DShK reload shows the gunner braced at the gun, and the MG 42 reload is a rifle's magazine change (his hands leave the gun and work under it).
- The duckboards are pale new wood, brighter than the trench, and have no collision. A soldier on the spot who does not work the position stands on the trench floor, 16 cm inside the planks.
- A stressed or suppressed gunner ducks beside the post and plays no clip.
- The MG 42's tripod stands on a plate of 42 cm. At 0.66 its feet still reach 61 cm forward and 50 cm to each side, 34 cm back: they hang in the air beside the post, 93 cm above the floor, and so do the rig's ammunition boxes. The front foot is inside the parapet.
- The mortar has no shot clip; its loader plays the load clip on each reload.
- The MG 42 is drawn at 0.66 on the trench post only. The HQ truck's MG 42 is still 1.5 times life size.
- The posts fit the 149 cm build (see "Soldier models differ in build"). A scavenger holds his hands 9 cm above the grips; other models are not measured. A per-soldier fit is not built. At the MG 42, with the rifle clips, a scavenger's wrist is 13 cm above the grip and his shoulder 8 cm above the butt plate (pictured 2026-12-08).
- The option pictures were rendered again on 2026-12-08 with the duckboards, the 93 cm MG 42 post and the MG 42 at 0.66 (PNGs in `D:/UE_Assets/Icons/TrainingUI/Expansions/Ger|Rus`) and all five are imported. Not yet looked at in the running game's menu. An open editor blocks this import with error 32: run `run_trench_position_icons_ue.ps1 -Step setup -SetupSteps 'icons,report'` with no editor open; the log must end with `TRENCH_POSITION_SETUP DONE`.

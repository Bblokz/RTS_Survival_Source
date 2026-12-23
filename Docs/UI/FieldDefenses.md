# Field defenses (HQ training menu)

Field defenses are emplacements that a trainer builds from its training queue. The player picks one in the **Field Defenses** tab of the German HQ's training menu, places it on the map, and the HQ's queue builds it there.

This is not the field construction ability of squads (`UFieldConstructionAbilityComponent`, hedgehogs and the like). The two share nothing but the construction preview actor, and each has its own preview mode.

## What can be built

| Slot | Expansion type | Requirement |
|---|---|---|
| Pak 40 Pit | `BTX_GerPak40Pit` | none |
| Flak 37 Pit | `BTX_GerFlak37Pit` | none |
| Puppchen Pit | `BTX_GerPuppchenPit` | none (15 s build, see [../Units/GerSmallPits.md](../Units/GerSmallPits.md)) |
| Panzerschreck Foxhole | `BTX_GerPanzerschreckPit` | none (12 s build) |
| leFH 18 Pit | `BTX_GerLeFH18Pit` | Communication Center (the tier II building) |
| sFH 18 Pit | `BTX_GerSFH18Pit` | Communication Center (the tier II building) |
| Flak 88 Emplacement | `BTX_GerFlak88Pit` | Communication Center (see [../Units/GerFlak88Pit.md](../Units/GerFlak88Pit.md)) |
| MG Tower | `BTX_GerTwinMG42Pit` | none (18 s build, see [MG tower](#mg-tower)) |
| Supply Crane (**Economy** tab, Strike Division HQ only) | `BTX_GerSupplyCrane` | Gamma Facility (see [Supply crane](#supply-crane-economy-tab)) |

The Communication Center is the tier II building; Bas confirmed this on 2026-10-15. It is the tier II building because every existing tier II and III requirement already points to it: the Airbase, the Experimental Units Factory and five squad options. The Armory, the other tier II building in the HQ's economy tab, is required by nothing. Commit `321b314b` ("Update T3 factory requirement to med factory + comm center") moved the T3 factory's requirement from the Armory to the Communication Center.

The four pits are no longer expansion options of the HQ. Their training time is `BxpT2BuildTime`, the construction time they had as expansions. Their cost is the expansion cost from `BxpDataHelpers`. The cost is paid per second while the item trains, like any other training item.

- **Slots:** `UTrainingLayoutDataAsset::MakeDefaultHeadquartersLayout`, using `FTrainingLayoutSlot::FieldDefense`.
- **Options and requirements:** `UTrainingMenuManager::InitAllGameFieldDefenseTrainingOptions`.
- **Icons:** the rows `Train_BTX_GerPak40Pit`, `Train_BTX_GerFlak37Pit`, `Train_BTX_GerLeFH18Pit`, `Train_BTX_GerSFH18Pit` and `Train_BTX_GerFlak88Pit` of `DT_TrainingOptions`. They use the `SB_OptionImage_GerPit_*` brushes.

## Flow

1. **Click.** A left click on a field defense checks its requirement, then calls `ACPPController::StartFieldDefensePlacement`. If the trainer already has 8 planned field defenses, the error *"Cannot plan more than 8 field defenses ahead!"* (`EPlayerError::Error_TooManyFieldDefensesPlanned`) is shown instead.
2. **Placement.** The construction preview runs in its own mode, `EConstructionPreviewMode::Construct_FieldDefense` (controller mode `FieldDefensePreviewMode`). The spot is valid when:
   - the whole grid-aligned footprint (`TGameBxpConstructionRules`, 1000 to 1400 cm) is free;
   - the ground under the footprint is flat enough (see *Incline* below);
   - the spot is inside one of the player's building radii.
   
   Hold shift to keep placing more of the same pit.
3. **Queued.** The placement click leaves an `AStaticPreviewMesh` at the spot. A box on the building placement channel blocks exactly the checked tiles, so later previews and other buildings cannot overlap the planned footprint. Player units standing in the footprint are moved out. The click then calls `UTrainerComponent::AddFieldDefenseToQueue`. The queue item carries a `FieldDefenseId` into the trainer's `FTrainerFieldDefenses`, which keeps the spot, the rotation, the preview and later the expansion.
4. **Its turn.** Items ahead of it train first, whatever they are (units, trucks, other pits). The preview waits. When the item becomes the active item:
   - `ARTSAsyncSpawner::AsyncSpawnFieldDefenseExpansion` loads and spawns the normal expansion class. This load runs apart from the player's own expansion placement, so the two never cancel each other.
   - `ABuildingExpansion::StartFieldDefenseConstruction` builds the pit at the preview's spot. Units are moved out again and the preview is removed.
   - The item does not spend time or resources before its pit stands.
5. **Building.** Every queue tick syncs the pit to its item through `ABuildingExpansion::SyncFieldDefenseConstructionProgress`: the progress bar (`UTimeProgressBarWidget::SyncProgressBar`) and the construction animation. The construction animation puts the original materials back slot by slot. The pit pauses whenever its item stops: the player holds the option, the player is short of resources, or the HQ packs up. A held pit stands at its spot with its progress while the items behind it train (see [TrainingQueueHold.md](TrainingQueueHold.md)). When construction starts, the queue clock restarts, so the queue ticks, the HQ's bar, the menu clock and the pit's bar all line up.
6. **Done.** When the item completes, `FinishFieldDefenseConstruction` finishes the pit and the trainer gets `OnTrainingComplete` with the pit. A finished pit has no expansion owner and belongs to nobody's queue.

## Limits and cleanup

- **Planned limit:** at most `MaxPlannedFieldDefenses` (8) field defenses per trainer may wait for their construction. The one under construction does not count.
- **Hold and cancel:** the first right click on the item puts that option on hold; the next right click removes the last placed one of that type. A left click releases the hold. Its preview, or its unfinished pit, is destroyed and the paid part is refunded.
- **Requirement lost:** an item whose requirement fails while it is queued is removed and refunded, like a unit item. Its preview or unfinished pit is destroyed.
- **Pit destroyed while building:** the one-second requirement check removes the item. Nothing is refunded, as for a regular expansion.
- **HQ dies:** `ANomadicVehicle::UnitDies` calls `UTrainerComponent::OnOwnerDies`. That stops the queue and destroys every planned preview and the pit under construction. Finished pits stay. The trainer's `EndPlay` does the same for an owner that is destroyed without dying first.
- **HQ packs up:** the queue pauses, so the pit under construction pauses with it. The previews stay and the queue resumes when the HQ unpacks.

## Incline

`ACPPConstructionPreview::IsFieldDefenseInclineValid` traces the ground at a 5×5 grid over the footprint tiles, on the landscape channel, from 20 m above to 20 m below the preview. Units on the spot therefore do not count as ground. It then fits a plane through the samples. The spot is valid when:
- the plane's incline is at most `DegreesAllowedOnHill` (5°);
- no sample lies more than `MaxHeightDeviationFromPlane` (75 cm) above or below the plane (bumps, ditches);
- every sample found ground.

The preview stats show the plane's incline. The constants live in `DeveloperSettings::GamePlay::Construction::FieldDefense`.

## Testing

`-FieldDefenseValidate` on `UT_Nomadics` runs `UFieldDefenseTestSubsystem` (99 checks on 2026-12-02). It needs a rendered viewport for the mouse step, so run it with `-RenderOffscreen` rather than `-NullRHI`; no window appears. The map holds a German HQ truck on a navmesh. The truck's expansion montage never finishes headless, so after 30 s the scenario calls `ShippingTest_ForceFinishConversionToBuilding`, which is compiled for map tests too. `Test_TrainingUI` does not work: it has no navmesh, so the truck cannot move to its building spot. The scenario:
1. expands the HQ and checks the tab, the removed expansion options and the Communication Center requirement;
2. drives the controller the way the training menu does;
3. plans a Pak 40 pit behind a harvester in training and checks that the preview waits for its turn;
4. checks that the planned footprint blocks the spot and half a footprint over;
5. checks that a 10° slab is refused and a 2° slab accepted, with the measured incline within 0.5°;
6. checks that the pit is built at its spot and its bar stays within 1.25 s of the queue item, also across a 3 s pause;
   it also checks that the pit's gun runs no target search while the pit is under construction (`pit_gun_idle_while_building`) and does once it stands (`built_pit_gun_searches_for_targets`). Pit and bunker Blueprints arm their guns in `BeginPlay`; `ABuildingExpansion::GetCanMountedWeaponsEngage` (asked by turrets and hull weapons through `ITurretOwner`) refuses while the expansion is being placed, built, packed up or unpacked, and entering those states disarms the weapons;
7. cancels a planned pit (nothing refunded) and a pit under construction (exactly the paid ticks refunded);
   between those two it holds a pit under construction from its training item. The harvester behind it trains, the pit's bar stands still, and the item shows ON HOLD. With the player's resources taken away, the harvester's item shows which resource is missing. With both held, nothing trains. A left click releases each one without queueing another. With `-FieldDefenseCapture`, the harvester's item is also rendered in every look into `TrainingItemLooks/`, at its menu size and at three times that size;
8. destroys a pit while it is built and checks that it leaves the queue and the next pit starts;
9. spawns a Communication Center, checks that leFH 18 and sFH 18 unlock, plans a leFH pit and kills the center, which removes the pit and its preview;
10. does what the player does:
    - a click on the Pak 40 item in the Field Defenses tab;
    - the viewport cursor over a free spot, with the preview following it;
    - a left click there;
    - two right clicks on the item: the first holds the option, the second cancels the pit; a left click releases the pits that are left.

    The cursor and clicks go straight to the game's scene viewport, so the machine's own cursor stays where it is. `Slate.EnableSyntheticCursorMoves` is off during this step, so Slate does not move the viewport cursor back to the real one. The press and the release come one frame apart, as from a player.
11. checks that eight pits can be planned and the ninth is refused;
12. checks that killing the HQ destroys the previews and the unfinished pit while the finished pit stays.

```bash
MSYS_NO_PATHCONV=1 UnrealEditor-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -game -unattended -nosound -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -benchmark -fps=30 -DisablePlugins=Fab -FieldDefenseValidate
```

Grep the log for `RTS_FIELD_DEFENSE_TEST`; the last line holds `RESULT PASS` or `RESULT FAIL` with the number of failed checks.

To see the moments themselves, drop `-RenderOffscreen` and add `-FieldDefenseCapture=<folder>`. A game window opens and saves six screenshots with the UI:
1. the planned pit waiting behind the unit;
2. the pit building;
3. the built pit;
4. eight planned pits with the error;
5. the cursor-placed pit;
6. the field after the HQ dies.

The scenario holds the camera for the whole run and aims it itself. Edge scrolling reads the machine's real cursor even in an offscreen run, so wherever the cursor rests could scroll the camera off the test spots and fail the mouse step. In screenshots, a camera scrolled away from the player's vision shows the fog of war as a black frame. If the window holds the mouse, the cursor click is skipped with a `SKIP` line and the pit is planned through the placement path. Run it only with the user's go-ahead; the window takes the screen.

To see the tab itself, run the offscreen UI capture with `-UISnapshot -UISnapshotDelay=35 -UISnapshotFinishTruckAnims -UISnapshotTrainingTab=1` on `Test_TrainingUI`. The trainer captures in `Saved/UISnapshot/` then show the HQ's Field Defenses tab. That map has no Communication Center, so the leFH and sFH pits show as locked.

## Supply crane (Economy tab)

Added 2026-12-06 from the picked concept S5c Umschlag (Blender sources in
`D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/StrikeDivisionCrane/Model`, `cr_build.py`). A crane yard on its own
Sd.Kfz. 9: the grab crane on the truck swings metal resource barrels between stores in a cross-shaped sandbag plot
(16 x 16 m footprint, top 9 m). It is a field defense in everything but the tab: the Strike Division HQ offers it in the
last slot of its **Economy** tab (`MakeDefaultHeadquartersLayout`'s `DoctrineEconomySlot`; the Breakthrough HQ leaves
that slot empty), it is placed with the field defense preview and built by the HQ's queue, and it is locked until the
player has a Gamma Facility. A crane still planned or building when the last Gamma Facility dies leaves the queue; a
finished crane stays.

- **Its own field defense queue** (2026-12-06): a built crane is a second queue for field defenses. Selecting it shows
  the training menu with the HQ's **Field Defenses** and **Barriers** tabs; pits planned there wait in, and are built by,
  the crane's queue while the HQ trains whatever it trains. The HQ keeps both tabs. Trenches and wire are still dragged
  out and paid per piece, outside any queue, as from the HQ.
  - `ABuildingExpansion` implements `ITrainer`. `InitFieldDefenseTrainer` creates the `UTrainerComponent` when an
    expansion for which `Global_GetIsFieldDefenseBuilderBxpType` holds finishes construction (human player only); every
    other expansion returns no trainer and shows no training menu.
  - The tabs come from `UTrainingLayoutSubsystem::BuildFieldDefenseSubSectionsOfHeadquarters`: the HQ layout's tabs whose
    options are all field defenses. Layout edits there reach the crane; the Economy tab (and so the crane itself) never does.
  - A trainer whose options are all field defenses has no rally point (`UTrainerComponent::GetUsesRallyPoint`): no rally
    actor, and a right click with the crane selected is not turned into a rally move.
  - When the crane dies its planned and unfinished pits die with it (`OnOwnerDies`), as at the HQ. Selling it refunds what
    its queue has paid (`RTSSellRules`, `CancelQueueForOwnerSale`).
- Cost 400 Radixite + 150 Metal, 40 s, `T2BxpHealth * 2` with reinforced armour are placeholders (`DeveloperSettings`
  `GerSupplyCrane_*`, `GerSupplyCraneBuildTime`, `BxpDataHelpers`).
- `Global_GetIsFieldDefenseBxpType` leaves it out, so the Requisition Office discount does not apply to it.
- Shell holes: `UWallHoleDamageComponent` on the base mesh, with hole materials on the sandbag and camo-concrete slots
  and the German pit debris, as the other German expansions (the house's Panther sheets moved to the slewing upper,
  which takes no holes). Covered by `-BxpHolesQAValidate` (`Source/Tools/BxpQA/run_holes_test.sh SupplyCrane`: 7 of 7
  aim points hit the base, mesh kept at every health level, 2026-12-06).
- Unreal assets: `/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/SupplyCrane/` (Blueprint
  `Ger_Bxp_SupplyCrane`, meshes, LODs 28k/14k/7k), built by `Source/Tools/StrikeDivisionBxps/supply_crane_build.py`
  (`run_supply_crane_build.sh [steps]`: assets, spawner, items, training). The placard icon
  `T_Ger_Bxp_SupplyCrane` is a placeholder crop of a Blender render, not a `bxp_portraits.py` capture.
- Test: `-FieldDefenseValidateSupplyCrane` on `UT_Nomadics` (`FieldDefenseSupplyCraneTest.cpp`): Economy tab slot,
  Gamma Facility requirement, locked, spawned Gamma Facility unlocks it, planned and built in its training time with its
  mesh and hole component, a second crane planned behind a harvester leaves the queue when the Gamma Facility dies, the
  built one stays. Then the crane's queue: the HQ's two field defense tabs, no rally point, shown when the crane is
  selected; a Pak 40 pit picked in its menu is queued there (not at the HQ), builds in its training time while the HQ
  trains a harvester, and a pit planned when the crane dies is removed with its preview. The rig checks: the built crane
  has its rig at rest, slews 20+ degrees and lowers the grab 50+ cm while its pit builds (capture `crane_rig_working`),
  and returns to rest once the queue is empty.
- **The crane works** (2026-12-06): while its queue counts down a pit, the crane slews to the left store, lowers the grab
  onto it, lifts, swings round the back to the open deck behind the truck, sets down, lifts, swings on to the right
  arm's deck, sets down, and repeats. The grab swings on its rope as the boom turns. When work stops (queue empty, paused,
  held, short of resources) the grab comes up and the crane turns back to its rest pose (the concept pose). Gaps under
  2 s between two pits don't stop it.
  - `UBxpCraneRigComponent` (`Buildings/BuildingExpansion/BxpCraneRig`) drives the static mesh components tagged
    `CraneSlew` (house + boom, `SM_GerSupplyCrane_Upper`, pivot on the turntable), `CraneRope` (`_Rope`, 1 m, scaled
    to length) and `CraneGrab` (`_Grab`, grab + barrels, pivot on the rope end). Work = the owner's
    `UTrainerComponent::GetIsActiveItemCountingDown`. It ticks every frame while moving, 4x a second at rest.
  - `ABuildingExpansion` shows the parts at rest when built, hides them during construction and pack-up (the
    construction mesh is the full `SM_GerSupplyCrane` at the concept pose) and freezes them on death, beside the VAT
    loop meshes. The building mesh is `SM_GerSupplyCrane_Base` (everything that stands still).
  - The stops (slew angle, set-down drop) come from `cr_build.py`'s rig check: it sweeps the moving parts over the whole
    slew range and finds each stop's drop by ray cast (6 cm clearance). Only contact allowed: the house floor on the
    turntable, where the truck's crew bench already reaches 19 cm into the closed house box in the concept pose.
  - The moving parts have no collision; the base uses `SM_GerSupplyCrane_BaseCollision`, with a round block over the
    turntable for every slew angle (the construction mesh keeps `_Collision`, boxes at the concept pose).
    Shell holes stay on the base (the house's Panther-sheet slot moved to the upper, which takes no holes).
  - The Blueprint's `BP_InitBuildingExp` pins keep the full crane for construction and building; the rig component's
    `M_BuiltBuildingMesh` (`SM_GerSupplyCrane_Base`) replaces the building mesh in `InitBuildingExpansion`. The Health
    component notifies on no level, so the copied office's 100 % / 50 % mesh swap never puts the full crane back over
    the rig. Rebuild with the `rig` step after `assets` (DebugGame editor is fine: no graph edits).

## MG tower

The MG tower replaced the Twin MG 42 pit on 2026-12-15. It keeps the enum `BTX_GerTwinMG42Pit` and the old pit's cost and build time.
- **Blueprints:** `GerPits/MGTower/Ger_BXP_GerMGTower`, with the turret `GerPits/MGTower/Turrets/Ger_BP_EmbTurret_MGTower` on the 8 m deck (socket `MG`).
- **Gun:** one gun of three MG 42s on one cradle (`SK_GerMGTower_TripleMG42`, muzzles `Muzzle`, `Muzzle_L` and `Muzzle_R`), with one scavenger behind it. Each MG fires as a bullet stream: the turret sets `bUseBulletStreamForFieldMG42`.
- **Range:** the BXP's `BehavioursWhenBuilt` adds `UBehaviourWeaponMGTowerRange` when the tower finishes. It multiplies the range of `Ger_PitMG42_7_92MM` by 3.
- **Deploy:** the tower has `DeployAnimationData` (`BxpDeploy/BxpMGTower/DA_BxpMGTower_Deploy`). A field defense with deploy data plays its VAT deploy instead of the construction mesh:
  - the deploy follows the queue progress through `SyncFieldDefenseConstructionProgress`;
  - it may run up to 1.25 s ahead of the queue;
  - if it falls more than 2 s behind, it jumps to the queue progress;
  - it holds when the queue is paused.
- **Deploy source:** `Saved/NomadicDeploy/BxpMGTower` (`choreo.py`). The Blueprints were built by `Source/Tools/MGTower/build_mgtower_blueprints.py`.
- **Map test:** `-FieldDefenseValidateMGTower` on `UT_Nomadics`, the same command as `-FieldDefenseValidate`. The test:
  - builds a tower;
  - checks that the deploy rises with the queue and holds on a pause;
  - checks the built mesh, the range behaviour, three bullet-stream MGs at 3x range, and the turret reach;
  - cancels a second tower while it is being built.

## Adding a field defense

1. The expansion needs a `TGameBxpConstructionRules` entry with a footprint, an entry in the async spawner's `BuildingExpansionMap` and `BxpPreviewMeshMap`, and expansion data.
2. Add its option in `InitAllGameFieldDefenseTrainingOptions`, with a requirement if it needs one.
3. Add a `Slot::FieldDefense(...)` to the trainer's layout.
4. Add a `Train_<type>` row to `DT_TrainingOptions` for its icon.

## Field trench (Barriers tab)

The HQ's fourth tab, Barriers, holds procedural defenses that the player drags out. The first one is the field trench, `BTX_GerFieldTrench`. It does not go through the trainer's queue.

The tab's last four options are the trench positions (MG 42, Panzerschreck, mortar, observation post), which are set onto pieces of a dug trench: see [TrenchPositions.md](TrenchPositions.md). Since they were added, the Breakthrough Doctrine's four bunkers have a tab of their own, Bunkers.

- **Picking it:** `UTrainingMenuManager::OnLeftClickFieldDefenseItem` catches the trench and calls `ACPPController::StartFieldTrenchPlacement`, which turns on `EPlayerBuildingPreviewMode::FieldTrenchPreviewMode`.
- **Always German:** the HQ's trench is the German kit, `SM_FieldTrench_*`. The runtime trench is the C++ `ARTSFieldTrench`, with no Blueprint child: `TrenchClass` is the C++ class and no Blueprint overrides it. `UFieldTrenchPlacementComponent` calls `SetKit(EFieldTrenchKit::German)` on it right after spawning it, before any piece exists, so even a Blueprint set as `TrenchClass` cannot make it Soviet. Soviet trenches are dug only by the enemy AI ([../EnemyAI/EnemyBaseTrenches.md](../EnemyAI/EnemyBaseTrenches.md)).
- **Laying it out:** `UFieldTrenchPlacementComponent`, which lives on the controller, handles the clicks (`Player/ConstructionPreview/FieldTrenchPlacement`).
  - Before the first click a short trench (End cap, 125 cm straight, End cap) follows the mouse, laid towards screen right, or out of the anchor the click would snap to. It is red where it could not be built (outside the build radii or too steep).
  - The first click sets the start.
  - The trench then follows the mouse. The path is recorded every 50 cm and planned again whenever it changes.
  - The trench shown is never shorter than `MinimumShownLength` (150 cm of path): while the mouse is still close to the start, the short trench points the last way the mouse went. A click builds exactly what is shown, so a click right after the first one builds that short trench.
  - The second click confirms the trench. Free ends get an End cap; an end joined to a trench anchor gets none.
  - A first click within 3.5 m of a free trench anchor of the player starts the trench on it. While the start is free, the mouse within 3.5 m of a free anchor ends the trench there (it lets go beyond 5 m). See **Trench anchors** below.
  - Right click, Escape, or the HQ dying removes a trench that is not confirmed yet.
  - The trench is cut short before the first piece that would lie outside the build radii or lean more than 15°. If no piece fits, the whole plan shows in red.
- **Planning:** `FieldTrenchLayout::PlanAlongPath` (`Buildings/FieldTrench`) chains kit pieces along the path, using straights of 125, 250 and 500 cm and bends of 15, 30 and 45° (Corner_90 above 75°). The kit's channel is 165 cm wide between the pallet walls and about 4 m over the sandbags (widened 50% on 2026-11-09; Corner_90 legs 218.75 cm, Tee and Cross 437.5 cm long). It works in the kit's port contract (`GerDefenses/FieldTrenches/Exports/field_trench_kit.json`, flipped to Unreal space).
- **Uneven ground:** `ARTSFieldTrench::PlanOnGround` swaps 5 m straights for shorter ones when the ground strays more than 20 cm from a piece.
- **Paying and digging:** `ARTSFieldTrench` holds one static mesh component per piece and lays each piece onto the ground, tilted with the slope. Pieces are dug in order, at 1 s per metre.
  - Each piece is paid for when its digging starts: `GerFieldTrench_RadixitePerPiece` (50 Radixite), whatever its length; End caps and junctions are pieces too. The tooltip cost is that per-piece price.
  - While the player cannot pay, digging waits and checks again twice a second.
- **Trench anchors:** a trench joins an actor at the `TrenchPort_*` sockets of its static meshes. The bigger German pits have them (never at the front); the meshes and sockets are in [../Units/GerPitTrenchAnchors.md](../Units/GerPitTrenchAnchors.md). Every Soviet pit has one at its crew entrance, and trenches can wear the Soviet kit (`EFieldTrenchKit`, `BP_SovFieldTrenchSpline`): [../Units/SovPitTrenchAnchors.md](../Units/SovPitTrenchAnchors.md).
  - `UFieldTrenchAnchorComponent` (`Buildings/FieldTrench/Anchors`) on the actor turns every `TrenchPort_` socket into an anchor. Its `Anchors` list only adds a neck and plug mesh per socket. The pits' Blueprints get it from `Tools/GerPits/ue_gerpit_trench_anchor_components.py`.
  - On a building expansion the anchors exist while it is built, or from the start when it was placed in the level; on any other actor from BeginPlay on, or whenever it calls `SetAnchorsAvailable`. They are listed with `UFieldTrenchAnchorSubsystem`, which finds the nearest free one of the player for the placement.
  - A trench joined at one end is always planned from that anchor out (`FFieldTrenchPlanOptions::StartPort`): its first piece lies on the socket's port and gets no start cap. A trench whose end was snapped is planned from the anchor back to the first click, so it is dug from the pit outwards.
  - While a trench is laid out, a light blue sphere floats 170 cm over every free anchor inside the build radii that the trench could join, from before the first click on (100 cm across, `AnchorMarkerColor` on `M_PreviewMarkerColor`). Until 2026-12-20 it was a 40 cm sphere in the green ghost material, only within 15 m of the mouse, and could not be told from the trench ghosts. The anchor the trench is joined to gets a larger one (150 cm). A trench started on an anchor joins no other, so only that anchor's sphere shows then. The spheres hang on a transient actor the placement spawns once, and hide when placing ends.
  - Confirming claims the anchor; no other trench can join it then. When the trench's first piece is dug, the anchor hides its plug and shows its neck. Removing that piece, or the trench, frees the anchor and closes it again.
  - When the owner dies, packs up or is destroyed, the trench closes the joined end with a built End cap.
  - A trench can be joined at both ends (pit to pit, pit to trench, trench to trench): see *Both ends* under *Trench sides* below.
  - **Trench ends:** once the player confirms a trench, each of its End caps is a trench anchor too, so the next trench can continue it. `ARTSFieldTrench::OfferEndCapsAsAnchors` (called from `StartConstruction`) makes a `UFieldTrenchAnchorComponent` with port anchors (`InitAsPortAnchors`, `AddPortAnchor`) instead of sockets: one per cap, on the cap's port, pointing out of the trench. Only human trenches offer their ends; the enemy AI looks for anchors with `GetFreeAnchorsOfPlayer` and must not chain its own trenches.
    - Snapping, the spheres, the curve out of the port and the end snap work as for a pit's anchor. The new trench's first piece lies where the cap was and gets no cap there.
    - Claiming the end removes the old trench's cap at once, built or not (a cap being dug is refunded). The new trench's first piece takes its place, so the end becomes a stretch of trench. `OnAnchorChanged` on the anchor component tells the old trench.
    - When the joining trench goes (or its first piece is removed), the old trench puts the cap back, built. When the old trench goes, the joining trench caps its end (`OnJoinedAnchorLost`), and that new cap is offered as an end too.
  - **Trench sides (2026-12-22):** a trench started on, or drawn onto, the side of the player's own trench opens it with a junction. Near the side of a Tee without a branch the Tee becomes a Cross.
    - `FieldTrenchSideJoin` (`Buildings/FieldTrench/SideJoin`) works out the junction, as pure geometry: some straights of the old trench go, and the Tee plus shorter straights take exactly the same ground. The Tee slides to the spot nearest the mouse that straights can fill on both sides. `Straight_62` (62.5 cm, all three kits) is the filler that makes a 5 m straight enough for a Tee; fillers stretch by at most about 40%.
    - The mouse joins within `SideJoinSnapRadius` (3 m of the junction's middle) and lets go at `SideJoinReleaseRadius` (4 m). A trench end or pit port that is nearer wins. Drawn onto a side, the branch opens to the side the drag came from; started on a side, it follows the mouse to the other side.
    - While laying out, a second ghost shows the junction and the panel says "T junction" or "Crossing". The old trench only changes on confirm (`OpenSideForJoin`): dug pieces are replaced by dug ones, planned by planned ones, for free, and never with more refunds than were paid for.
    - The branch is one more end anchor of the old trench, so the rest works as for trench ends: when the joining trench goes the branch gets a cap, and when the junction is sold the joining trench caps itself.
    - **Kinds of junction (2026-12-22):** all are found by the same search; the nearest one that suits the drag wins.

      | Junction | Where | Branch |
      |---|---|---|
      | `Tee`, `Cross` | 437.5 cm of straight | 90 degrees |
      | `Tee_Compact`, `Cross_Compact` | 250 cm of straight, when a full Tee would lie more than 50 cm further away | 90 degrees |
      | `Y_45`, `Y_45_Back` | 437.5 cm of straight, when the drag comes in at less than 62 degrees to the trench | 45 degrees, towards the second or the first port. Entered from the other port they serve the other side, so two pieces cover all four ways |
      | `Tee`, later `Cross` | a `Corner_90`: the Tee takes the corner's place, so either of its two outsides can be opened, or both (a Cross). Needs a straight (at least 125 cm) at the leg that becomes the branch | 90 degrees |
      | `Tee_Bend_15`, `Tee_Bend_30`, `Tee_Bend_45` | the outside of a 15, 30 or 45 degree bend with at least 62.5 cm of straight on both sides | square to the middle of the bend |

      - A branch port has to stay 2.1 m clear of the rest of the trench, for a Y also 1.25 m further out (`GetIsBranchClear`).
      - A drag that starts on a side first shows a square branch. It turns into a Y or slides along by up to 1.25 m while the first 5 m are drawn, then it stays.
      - The panel says "T junction", "Y junction" or "Crossing".
    - In a match only the path is sent. The host finds the join again from the path's first point (`FindSideJoinAtBranchPort`).
    - **Both ends (2026-12-22):** a trench that starts on a join can end on one too: a pit port, a trench end or a trench side, also twice on the same trench. `FieldTrenchClosing::PlanBetweenPorts` picks bends and straights that end on the second port. Pieces only come in fixed lengths, so it spreads the last few degrees and centimetres over the seams (at most 3.5 degrees in one seam), and stays within 4 m of the drag.
      - When the pieces do not fit at the mouse, the junction may slide up to 3 m along the joined trench (`UFieldTrenchPlacementComponent::FindReachableEndJoin`, in `FieldTrenchPlacementLink.cpp`). When nothing fits, the trench ends in a cap as before and the panel says there is no room to join there. Ports less than about 2 m apart mostly do not fit.
      - **Sideways shift (2026-12-23):** when two joins nearly line up, two `Bend_45_Tight` (62.5 cm legs) turned opposite ways, with any straight between them, move the trench 1-2 m sideways. Each costs as much as 1.5 m of detour in the search, so ordinary bends win where they fit. From a gap of about 3.5 m nearly every shift of 1-2 m fits; below about 3 m most still do not. The piece is only used to link two joins, never along a free drag.
      - Digging starts at the first join. The trench at the far end keeps its cap until the last piece is dug (`TryClaimAnchor(..., bIsClosedUntilJoined)`), so it never has an open hole.
      - In a match only the drag path is sent; it ends exactly on the second port. The host finds both joins again and plans the same link, with a little slack for the whole-centimetre copies of the guest (`bAllowsRoundedPorts`).
    - **Crossing in one drag (2026-12-23, `FieldTrenchPlacementCrossing.cpp`):** a drag that goes over the middle of an own trench and more than 4 m past it crosses it. What was drawn up to it stays as a trench of its own (`FFieldTrenchCrossingLeg`), a Cross is shown in the crossed trench, and the drag goes on from the far side. One drag can cross several trenches.
      - The Cross goes in square, up to 3 m along the trench from where the mouse went over it; the trenches on both sides bend towards it. It never goes into a corner or onto a Y, because the drag would not go straight on there.
      - Moving the mouse back over the crossed trench (1 m past its middle, within 8 m of the crossing) takes the crossing back.
      - Without room for a Cross the drag behaves as before, and the panel says so. A drag over the trench it starts at only opens that trench's other side, and a trench less than 4 m from the start of the drag is not crossed (`ShortestWayToCrossingCm`).
      - All parts together count for the 60 m of one drag, the length and the cost in the panel. One click confirms them all.
      - In a match every part is a trench order of its own. The first is sent at the click; the others wait for the host's receipt (`OnOrderReceipt`), because they join what the part before them leaves. When the first is refused, the others are dropped.
    - Not possible: a junction on the inside of a bend, in two bends that touch, or in less than 2.5 m of straight, and a junction where a piece is being dug or carries a trench position.
  - To give another building anchors: add `TrenchPort_<Name>` sockets to its mesh (on the trench's centreline, at ground level, +X pointing out), add the component, and list the neck and plug meshes if it has them. A building that is not a building expansion and gets its sockets later calls `SetAnchorsAvailable`.
- **Cover:** built pieces give their `cargo_N` sockets to the cover finder through `IRTSCoverSocketSource`. Soldiers are snapped onto the sockets, which lie on the trench floor (level with the planks: 5.5 cm German, 8.5 cm Soviet; until 2026-11-10 they were 60 cm under the ground).
- **Wall height (2026-11-10):** the walls are about 128 cm (German: two stacked pallets, seven bag courses) and 134 cm (Soviet: eleven logs, ten courses) high, so a crouching soldier is hidden from an enemy at eye height: crouched helmet tops are 104-124 cm above the feet (`SK_RussianSoldier` ~104, scavengers ~118, Project24 ~124). 1.25x-scaled infantry (SturmKommando, LightBringer) still shows. Behind the revetment every piece and neck has a two-sided mud backing up to 3 cm under the rim (`Piece.backing`, exempt from the generator's hidden-triangle cull via the `keep` face layer), because the culled bag berm was see-through from an enemy's eye height. The pit necks were rebuilt to the same height; where a neck meets a lower pit wall there is a step. `DigStartDepth` is 150 cm so a piece being dug starts out of sight. Never reimport the kit while PIE runs: the build sets `bDoFastBuild` on the asset, which saves unwelded LOD0 and empty LODs 1-3 (the piece vanishes beyond close range); restore such a `.uasset` from git and reimport.

- **Drawing trenches in the level editor:** place `BP_FieldTrenchSpline` (`Environment/Trenches/FieldTrench`, C++ `ARTSFieldTrenchSpline`) and edit its `TrenchPath` spline in the viewport: drag points, alt-drag to add one, Delete to remove one. Each edit reruns the construction script, which plans the trench with `PlanOnGround` (the same planner as the player's drag) and lays the pieces onto the ground under the spline, so the trench updates while points are dragged.
  - Settings (Details, Field Trench|Spline): `MaximumStraightLength` (125-500 cm), `MaximumTrenchLength`, `PathSampleSpacing`. `SnapSplinePointsToGround` puts the spline points on the ground. The Result group shows piece count, length and the steepest piece.
  - The pieces are built (cover from BeginPlay) and are construction-script components, saved with the level; edit the spline, not the pieces. Always place the Blueprint: the editor does not rerun construction on a plain C++ actor.
  - **Joining** (`bSnapEnds`, `SnapRadius` 3.5 m): a spline end near a pit's `TrenchPort_` socket, a free end of another spline trench, or the side of another spline trench joins it; the Joining group shows `StartJoin`/`EndJoin`. Sockets are read straight off the meshes (`UFieldTrenchAnchorComponent::GetAnchorSocketPorts`), since the editor has no anchor registry. The spline point is not moved; the plan snaps.
    - The path within 4 m of a joined port is replaced by the port's axis, so the trench comes straight out of it. A trench joined at its start leaves from the port; one joined at its end closes onto it: the last straight is laid again, stretched (`FFieldTrenchPiecePlacement::LengthScale`) to land on the port. That is also how pit to pit works in the editor.
    - End to end: the joining trench starts on (or closes onto) the other's open end; neither has a cap there. At the side: the other trench puts a Tee nearest the joining end (at least 4 m from its ends, 6 m between Tees) and the joining trench starts on, or closes onto, its side port.
    - The trench whose end moved owns the join. Its rebuild first rebuilds the trenches it joins (old and new), then plans onto their ports, then rebuilds the trenches joined to it; a set of rebuilding trenches stops loops. Deleting a trench rebuilds its partners. Moving a pit does not rebuild its trench until the trench is edited (or `RebuildTrench` is pressed).
    - In game a joined anchor is claimed and shows its neck (retried for 5 s, as level-placed expansions offer anchors a tick late); when the pit goes the trench caps that end.
  - Each piece's ground is looked for within 20 m of the spline height, so keep the spline near the ground (snap it). The ground trace ignores other trenches and joined pits. A closed spline is laid as an open trench.
  - The Blueprint is made by `Source/Tools/FieldTrench/create_field_trench_spline_bp.py`, which also checks it on the open map. `check_field_trench_spline_joins.py` checks the joins (pit, pit to pit, end to end, Tee both sides, unjoin, delete) on `TestFieldTrench`.

## Barbed wire line (Barriers tab)

The Barriers tab's second option, after the field trench, is barbed wire, `BTX_GerBarbedWireLine`. The player drags out a line, like the trench, and it does not go through the trainer's queue.

- **Picking it:** `UTrainingMenuManager::OnLeftClickFieldDefenseItem` catches it and calls `ACPPController::StartBarbedWirePlacement`, which turns on `EPlayerBuildingPreviewMode::BarbedWirePreviewMode`. `UBarbedWirePlacementComponent` on the controller (`Player/ConstructionPreview/BarbedWirePlacement`) handles the clicks.
  - Before the first click, one ghost piece follows the mouse, laid towards screen right.
  - The first click sets the start.
  - The line then follows the mouse. The path is recorded every 50 cm.
  - The second click confirms the line.
  - Right click, Escape or the HQ dying removes a line that is not confirmed yet.
  - The placement panel (shared with the trench) shows what a click does, the length, the cost while strung and whether an end is joined.
- **Pieces:** `ARTSBarbedWireLine::PlanAlongPath` (`Buildings/BarbedWireLine`) lays straight pieces 400 cm apart along the path. The mesh is 4.14 m long, so neighbouring coils overlap a little.
  - A free end lands within half a piece of the mouse.
  - A line shorter than one piece is one piece long, pointing the last way the mouse went.
  - At most 120 m per drag (30 wire pieces or 40 hedgehogs).
- **Snapping (no anchors):** both ends snap within 3.5 m (let go beyond 5 m) to an *open end* of the player's other wire. An open end is the end of a standing or coming piece that no other piece continues from, of its own line or another line (`ARTSBarbedWireLine::FindOpenEndNear`; ends within 75 cm count as joined).
  - A new line therefore continues an existing line end to end.
  - A destroyed piece leaves two open ends. A short line drawn from one to the other patches the gap.
  - The end also snaps to the line's own start once the line is three pieces long, closing a ring.
  - A closing end lands exactly on its target: the last piece is pulled back along the path and overlaps the one before it. Pieces are never stretched.
- **Buildable:** the line is cut before the first piece that has no ground, leans more than 20°, has its centre outside the build radii, or stands on an obstacle. If the first piece already fails, the whole plan shows in red.
  - Obstacles (`ARTSBarbedWireLine::GetIsPieceOnObstacle`) are what the building grid refuses: anything on the building placement channel in a box over the coil (from 25 cm above the ground), such as building meshes (the HQ's `BuildingMeshComp` included), pits and walls.
  - Soldiers don't count: they step out of the way. Vehicles ignore the channel. Barbed wire doesn't count, so lines may join and cross.
- **Stringing and paying:** pieces are strung in order, at 1 s per metre (4 s a piece). Each piece rises 130 cm out of the ground with the wire's own material.
  - Each piece is paid for when stringing starts: `GerBarbedWireLine_RadixitePerPiece` (20 Radixite per 4 m piece). The tooltip cost is that per-piece price, lowered by a Requisition Office like the other field defenses.
  - A piece waits while the player cannot pay, and while a unit stands on its spot. The player's own units there are ordered away. After 10 s it is strung anyway, so a wreck or an enemy cannot stall the line forever.
- **Every piece is the scavengers' wire:** a finished piece becomes its own `Ger_BarbedWire_FieldConstruction` actor (`AFieldConstruction`, 300 health), spawned at the piece's ground transform. Each piece therefore:
  - takes weapon damage and collapses on its own;
  - blocks infantry through its `RTSNavCollisionEnvObstacle` (`RTS_NavArea_BlockChar`, the engine's failsafe box of 250×40×100 cm rotated with the piece), while vehicles path through.
- **Crushing by any vehicle:** the wire's Blueprint makes its static mesh crushable by any vehicle (`SetupCrushDestructionOverlap`, `AnyTank`), with `SetupFieldConstructionMeshCollision`: vehicles of every player overlap it, and hostile shells hit it.
  - `SM_RTS_Barrier_BarbWire` has one convex hull over the whole coil (−207..207 × −64..61 × −4..120 cm); the hull is what vehicles overlap.
  - Only the piece under the hull goes; its neighbours stay.
  - The hull is thin. A test trace from the side meets it at about 80 cm, so most bullets aimed at soldiers behind the wire pass through it, as for the scavengers' wire. Shell blasts reach it (radial damage).
  - The editor's `get_simple_collision_count` reports 0 for this mesh; at runtime the body setup has the convex element. Don't trust that python count.
- **Death:** when a piece dies, its nav modifier is switched off at once (`URTSNavCollision::EnableAffectNavmesh`), so infantry fits through the gap before the collapsed wreck is gone. The line removes itself once none of its pieces is left; the wire actors never depend on it.
- **Menu row:** `Train_BTX_GerBarbedWireLine` in `DT_TrainingOptions`, with the brush `Environment/BarbedWireLine/UI/SB_OptionImage_GerBarbedWireLine`, made by `Source/Tools/FieldDefenses/ue_add_barbed_wire_line_row.py`.
  - The brush shows the scavengers' barbed wire icon, `T_FieldConstruction_Barbedwire`; `ue_barbed_wire_line_icon_fallback.py` sets it.
  - A picture in the trench picture's style (real wire pieces along a bend on its olive ground) was tried, and the tools are kept in `Source/Tools/FieldDefenses`:
    1. `ue_barbed_wire_line_icon.py` renders it in a `-RenderOffscreen` editor.
    2. `barbed_wire_line_icon_grade.py` matches the ground to (144, 146, 114).
    3. `ue_barbed_wire_line_icon_import.py` imports it and saves the brush.
  - On 2026-11-26 the render showed only the ground plane, without the wire. `T_BxpOption_GerBarbedWireLine` holds that failed picture and is not used. Fix the render before switching the brush to it.
  - A save fails with error 32 while another editor or a game holds the package.

Map test: `-BarbedWireValidate` on `UT_Nomadics` (`UBarbedWireLineTestSubsystem`, log prefix `RTS_BARBED_WIRE_TEST`). It runs headless with `-nullrhi`. It checks:
- the menu click and the hover piece;
- a bent drag, and payment per piece;
- that every piece is a scavenger wire actor with a BlockChar modifier and a mesh that overlaps vehicles;
- that shots on the AI's weapon channel hit a piece;
- the infantry path across the line (with the RTS character query filter, as infantry plans):
  - blocked;
  - open after one piece is destroyed by a small radial shell blast (its neighbours stay);
  - blocked again after the gap is patched end to end;
- a new line starting exactly on an open end;
- a Panzer IV (player) crushing only the piece it is put on;
- a stand-alone scavenger wire, spawned as a squad builds it, crushed by an enemy T-34;
- that a line drawn into the HQ stops before the HQ's building mesh;
- that cancelling removes only the unconfirmed line.

The nav checks wait at least 1 s, then measure every tick until the path changes (at most 20 s); rendered runs rebuild navigation tiles more slowly. When the gap check fails, the test logs the infantry path's points (`nav_path`).

The test passed 33 of 33 checks on 2026-11-25.

```bash
MSYS_NO_PATHCONV=1 UnrealEditor-Cmd.exe RTS_SurvivalShorts.uproject /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -game -unattended -nullrhi -nosound -benchmark -fps=30 -DisablePlugins=Fab -BarbedWireValidate
```

To see the wire, run with `-RenderOffscreen` instead of `-nullrhi` and add `-BarbedWireCapture=<folder>`. It saves six screenshots: planned, stringing, built, the gap, patched and crushed, and the scavenger wire crushed. Check GPU memory first.

## Hedgehog row (Barriers tab)

The Barriers tab's third option, right after the barbed wire, is a row of anti-tank hedgehogs, `BTX_GerHedgehogLine`. It is placed the same way as the wire: the same component, preview mode and panel, with the hedgehog line class.

- **Code:** `ARTSHedgehogLine` (`Buildings/BarbedWireLine/RTSHedgehogLine`) is an `ARTSBarbedWireLine` with other defaults. `UBarbedWirePlacementComponent::StartPlacement` takes an `EBarrierLineKind` (`BarbedWire`, `Hedgehogs`) and spawns `HedgehogLineClass` for hedgehogs. `UTrainingMenuManager` calls `ACPPController::StartBarbedWirePlacement(Trainer, Cost, EBarrierLineKind::Hedgehogs)`. The panel says SET HEDGEHOGS, "Row end" and "(N hedgehogs)".
- **Every hedgehog is the squads' hedgehog:** each piece becomes its own `Ger_Hedgehog_FieldConstruction`, the actor a squad builds. Each hedgehog therefore:
  - blocks light and medium tanks (and infantry) through `RTS_NavArea_BlockCharLightMedium`, while the heavy tank navmesh goes through;
  - is crushed by heavy tanks only (`ECrushDestructionType::HeavyTank`). Only the hedgehog under the hull goes;
  - gets the scanned cover a lone hedgehog gets (the cover finder probes it as a thin obstacle), plus socket cover of its own (below).
- **Socket cover (2026-12-06):** the scan alone did not reliably give row hedgehogs cover in play, so each finished hedgehog also publishes four crouch sockets at once: two on each side of the row, facing it (`bPiecesGiveSocketCover`, on for hedgehogs, off for wire).
  - The hedgehog meshes carry no cover sockets: `SM_RTS_Barrier_TankTrap_Hedgehog`, which shows while the hedgehog stands, and the `BP_Military_Dest_Hedgehog` designers place alike. `ARTSBarbedWireLine::RegisterPieceCover` lays the sockets out from the piece mesh's bounds: `CoverSocketStandOff` (50 cm) beyond the mesh's side across the row, `CoverSocketHalfSpacing` (70 cm) either way of its middle along the row.
  - `URTSCoverFinderWorldSubsystem::RegisterSocketCoverOfSpawnedActor` publishes them like mesh cover sockets: the name (`crouch_...`) gives the kind, and the point moves onto navmesh the infantry filter allows.
  - The hedgehog's own nav area (BlockCharLightMedium, grown by the agent radius) reaches past the mesh, and unevenly. So each socket steps back from the hedgehog, 10 cm at a time, up to `CoverSocketMaxStepBack` (200 cm), to the first spot soldiers may stand on (`FRTSSpawnedCoverSocket::MaxStepBackToNavigation`). A socket with no such spot within that distance, such as one against a wall, publishes no point.
  - The nav area only reaches the navmesh after a rebuild, so the actor is read again 3, 6 and 9 s after it is built. A re-read that finds the same points keeps the old ones, so soldiers already holding them stay.
  - A hedgehog that dies loses its points at once (`UnregisterSocketCoverOfActor`); a destroyed one loses them through the usual destroyed-actor cleanup.
  - The nav area is centred on the actor, but the mesh sits 47 cm off the actor's origin across the row. So soldiers on socket points hold about 0.9 m from the steel on one side and about 1.85 m on the other. The same holds for a squad's single hedgehog.
  - Lone squad hedgehogs and designer-placed `BP_Military_Dest_Hedgehog` are unchanged: they have no sockets and keep the scanned cover only.
  - Known, for every hedgehog: the cover scan's points around a hedgehog (crouch in its open frame and close beside it) are inside the area that keeps infantry out, so no infantry path reaches them (0 of 3 for a lone squad hedgehog and for `BP_Military_Dest_Hedgehog` in the test). The move preview still offers them; the row's socket points are the ones soldiers can walk to.
- **Spacing:** 300 cm per hedgehog, so the steel hulls leave gaps of about 73 cm. Nav modifiers grow by the agent radius (light tank 120 cm), so no gap under 240 cm lets a light or medium tank through. Infantry (radius 35 cm) is blocked too, because the hedgehog's area also blocks characters: in the test, the infantry path goes around the row.
- **Line settings** (on `ARTSBarbedWireLine`, for both lines):
  - `bCentrePieceMeshOnSpan`: the hedgehog mesh's pivot is not at its centre. With this setting, each actor is moved so the mesh's bounds centre sits on the drawn row.
  - `ClosingFit`: when a row closes onto an open end, `SpreadEvenly` lays equal spans (`round(length / 300)` hedgehogs) instead of pulling the last hedgehog back over the one before it. Wire keeps `OverlapLastPiece`.
  - `ObstacleQueryHalfDepth` and `GroundSampleHalfDepth`: the size of the obstacle and ground checks across the piece (wider for hedgehogs).
- **Snapping:** hedgehog rows snap only to hedgehog rows, and wire only to wire (`FindOpenEndNear` takes the line class).
- **No stacking (2026-12-06):** wire may cross wire (`bMayStackOnOwnKind` true). Hedgehogs set it to false, so `ARTSBarbedWireLine::GetIsPieceStackedOnOwnKind` cuts a hedgehog row before the first hedgehog whose footprint overlaps one of these:
  - a standing or coming hedgehog of another hedgehog row (any player);
  - a living squad hedgehog that belongs to no row;
  - an earlier hedgehog of the same row, for a drag that crosses itself.
  - Footprints are the mesh bounds box turned with the piece, shrunk to 90% because the crossed beams don't fill the corners.
  - A hedgehog that shares an end with the new one (within 75 cm) never counts, so continuing a row, also around a corner, patching a gap and closing a ring still work.
  - Destroyed and dying hedgehogs don't count, so their gap can be filled at once.
  - `UBarbedWirePlacementComponent::KeepBuildablePieces` runs the check after the other buildable checks.
- **Cost and speed:** `GerHedgehogLine_RadixitePerPiece` is 30 Radixite per hedgehog. Setting takes 1 s per metre, so 3 s per hedgehog. A hedgehog rises 180 cm out of the ground.
- **Assets:**
  - `Source/Tools/FieldDefenses/ue_add_hedgehog_line_row.py` makes the menu row `Train_BTX_GerHedgehogLine` and the brush `Environment/BarbedWireLine/UI/SB_OptionImage_GerHedgehogLine`, which uses the squads' icon `T_FieldConstruction_HedgeHog`.
  - `ue_add_hedgehog_line_layout_slot.py` puts the slot after the wire in the saved `DA_TrainingLayout`.

Map test: `-HedgehogLineValidate` on `UT_Nomadics` (`UHedgehogLineTestSubsystem`, log prefix `RTS_HEDGEHOG_LINE_TEST`, headless with `-nullrhi`). It checks:
- the closing fit of both lines;
- that the hedgehogs are in the Barriers tab right after the wire;
- the menu click and a straight 24 m row, paid per hedgehog;
- that every piece is the squads' hedgehog with the LightMedium area, centred on the row;
- that the widest gap is under 240 cm;
- that hedgehog rows snap only to hedgehog rows;
- the nav paths across the row: light and medium tanks blocked, heavy tank straight through;
- cover points on every hedgehog and on a lone squad hedgehog;
- socket cover on both sides of every row hedgehog (points the hedgehog itself provides), and an infantry path from that side of the row to every socket point;
- the move preview's planner (`FSquadMovePlanner`), with the cursor just beside the middle hedgehog and facing across the row, puts all four soldiers of a squad in row-hedgehog cover, from either side. The log also lists every hedgehog's cover by type next to a lone squad hedgehog and a `BP_Military_Dest_Hedgehog`, and runs the cover explain on three of them;
- stacking, with three drags through the placement component:
  - a 6 m control row in front of the row plans 2 hedgehogs;
  - the same drag continued across the row keeps the same 2 hedgehogs, where it would plan 4 if stacking were allowed;
  - a row continued from the row's open end, square to it, keeps both hedgehogs;
- that a hedgehog planned on a lone squad hedgehog counts as stacked, and one beside it does not;
- crushing: a Pz 38(t) and a Panzer IV crush nothing, and a Tiger crushes only the hedgehog it is put on.

On 2026-12-06, with socket cover, it passed 33 of 33 checks: all 32 socket points reachable 6.6 s after the row stood, and the preview put 4 of 4 soldiers in row cover from each side, 3 of them on socket points. `-BarbedWireValidate` still passed (35 checks).

Map tests:
- `-FieldDefenseValidateTrench` on `UT_Nomadics`: the menu click, the two clicks along a bent path, digging with per-piece payment, waiting while the player cannot pay, and cancelling.
- `-FieldDefenseValidateTrenchAnchor` on `UT_Nomadics`: a Flak 37 pit is built (a Pak 40 pit until 2026-12-15, when that pit was raised and lost its trench port) and offers its rear anchor. A trench clicked near the anchor starts on its port, claims it, and shows the neck once the first piece is dug. Once it is fully dug, selling its piece on the anchor frees the anchor, hides the neck and caps the rest of the trench; the rest is then removed. A trench drawn across in front of the pit and stopped beside its anchor snaps its end and is planned from the anchor. Its first piece must sit on the port (`end_snapped_plan_is_laid_from_the_anchor`, any port of the first piece, since a bend entered by its second port has its origin at the far end). It must also curve in without a knot: no Corner_90, and no two pieces four or more apart within 150 cm (`end_snapped_plan_curves_into_the_anchor_without_a_knot`). Until 2026-11-30 the snap-hunting wobble beside the anchor folded the trench into stacked corners. Now `FieldTrenchLayout::LeadPathOutOfPort` replaces the drag within `AnchorReleaseRadius` of the port with an arc–straight–arc lead-in at the bend radius. The lead-in rejoins the drag where it needs at most 30° more turning than the drag itself. Near the drag's end it is an arc and a straight to the mouse, or straight out of the port while the mouse is inside the turning circle. The anchor spheres are checked along the way: the joined sphere on the start anchor and no other (`start_anchor_shows_the_joined_sphere`, `trench_from_an_anchor_shows_no_other_sphere`), a plain sphere over the anchor while the mouse is 10 m away (`anchor_in_range_shows_a_sphere_before_the_snap`), the joined sphere once the end snaps, and none after confirming. Selling the pit (`RTSSellRules::ExecuteSale`) caps that trench. Then the two Breakthrough bunkers are placed as in a level: each offers its two anchors on their sockets, and a trench is laid and dug from every anchor. The pit's capped trench is removed first: since the kit was widened it ran across the Flak 88 bunker's door anchor, and a trench is never laid over another one (that failed `bunker_plan_leaves_the_anchor` until 2026-11-25). When a plan from a bunker anchor comes out empty, the test logs `INFO trench_path` lines with what the ground trace hits along it.
- `-FieldDefenseValidateTrench` also checks that the dug player trench is all `SM_FieldTrench_*` (German) pieces.
- `-FieldDefenseValidateTrenchSideJoin` on `UT_Nomadics` (`FieldDefenseTrenchSideJoinTest.cpp`): a trench is drawn onto the side of a dug one at 72 degrees (Tee), another starts opposite it (Cross), one joiner is destroyed, the Cross is sold, and a trench is started on the side of one that is not dug yet, with the mouse going to the other side. After each step every port of every piece must meet exactly one facing port. It also checks that the host finds every join a guest is shown on its rounded copy, runs the host's own check (`FRTSPlacementValidator::TrenchPlan`) on the guest's path and expects the same trench, and checks that the junction has cover sockets, collision and vehicle ramps. Four pictures with `-FieldDefenseCapture=<folder>`.
- `-FieldDefenseValidateTrenchJunction` on `UT_Nomadics` (`FieldDefenseTrenchJunctionTest.cpp`): plans 1500 junctions at random places of a trench with bends and checks that every kind is offered, that none leaves a gap and that the host finds the same one. A corner opened on both outsides must become a Cross. Then draws a Y each way, a branch on both bends, a compact Tee and its crossing, and a Y that turns along the trench. Checks the ghost, the host's plan, that every port is closed, cover and vehicle ramps, and that banks beside a neighbour's channel are cut. Then one Y branch is destroyed, and the 30 degree bend junction and a Y are sold; after each, every port must meet one other and the banks are cut again. Pictures with `-FieldDefenseCapture=<folder>`.
- `-FieldDefenseValidateTrenchLink` on `UT_Nomadics` (`FieldDefenseTrenchLinkTest.cpp`): trenches joined at both ends: side to side, end to end, side to the side of a trench that is not dug yet, twice on one trench, and from a port (a stand-in actor for a pit) to a trench end. Each must show both junctions, close without a gap, be laid the same by the host's check, and keep the far trench capped until its last piece is dug. One without room must end in a cap. Then a link is destroyed before it is dug, the far piece of a link is sold and a joined trench is destroyed; each time every port must meet one other. It also plans 400 links between random ports and 264 between trenches that nearly line up, and lays one sideways shift with two `Bend_45_Tight`. Pictures with `-FieldDefenseCapture=<folder>`.
- `-FieldDefenseValidateTrenchCrossing` on `UT_Nomadics` (`FieldDefenseTrenchCrossingTest.cpp`): one drag crosses one trench (taken back once first), two trenches, a trench at a slant, and one after starting on a side. Each must show its Cross, leave no gap, give cover and let vehicles over; the two-trench drag is laid through the host's check. Drags without room, over the trench they start at, or from right beside a trench must not cross. Then a Cross is sold.
- `-FieldDefenseValidateTrenchEndJoin` on `UT_Nomadics` (`FieldDefenseTrenchEndJoinTest.cpp`): a straight trench is laid and dug for free and fast; it must offer both caps as anchors. Hovering with a new trench 20 m beside it, before any click, must show the light blue sphere over both ends (`far_hover_marks_the_free_*`, picture `TrenchEndJoin_FreeEndsMarked`). A trench clicked beside its far end starts on that end's port with no cap there, and confirming it removes the old cap. A trench drawn onto its start end snaps its end and is laid from that port, and the start cap goes too. Destroying the first joiner puts the far cap back, built. Destroying the base trench caps the trench joined to its start, and that cap is offered as a new end.
- `-FieldDefenseValidateTrenchMouse` on `UT_Nomadics`, with `-RenderOffscreen` (it fails at once in a visible window that owns the cursor): the player's way, with viewport mouse events and the real cursor trace, no test cursor. The HQ is selected, the Barriers tab opened and the trench item clicked. The hover trench must show under the cursor and snap to the Flak 37 pit's anchor. The first click and the confirming click are each held past the controller's `TimeHoldLeftMarquee` and must not start a marquee or change the selection. The trench is dug and must open the pit's neck. A barbed wire click is held the same way, then a control hold without any line placement must start the marquee (so the other checks can fail). `trench_pieces_drawable_<moment>` checks every piece's mesh has vertices in every LOD (also in `-FieldDefenseValidateTrenchAnchor`). The trench leaves the pit's rear port and turns away from the HQ, so most of it lies on open ground. With `-FieldDefenseCapture=<folder>`: the empty ground close up before the trench (`TrenchMouse_0_Before_Close`), hover, drawing, dug at the default zoom, dug at the farthest zoom, the joined anchor close up, and the same close camera as the first picture with the trench dug (`TrenchMouse_6_Dug_Close`).
- 2026-11-27: the German kit was invisible in game. Its 13 `SM_FieldTrench_*` assets had gone bad from being reimported over themselves (earth bank, 2026-11-12). LODs 1–3 were empty (`SetLODGroup` over an existing asset saves an empty raw mesh into them), so from the RTS camera, which draws LOD 1+, nothing showed. Loading the cached render data hit "SerializedElementSize == ElementSize". Builds of those assets also gave garbage bounds and distance-field volumes (NeverStream on, unwelded vertices), and the renderer hit "OriginX <= OriginMax" when a dug piece turned opaque. Patching LODs or build settings only moved the garbage around. The same FBX files imported into fresh assets build correctly with four LODs, so `Tools/FieldTrenches/ue_field_trench_fix_empty_lods.py` deletes the 13 pieces and imports them again at the same paths, then checks both kits (LOD vertices, bounds, NeverStream; `TRENCH_KIT_CHECK_ONLY=1` only checks). The import script drops any LOD the reducer leaves empty. The Soviet kit, the ramps and every pit/bunker neck and plug were fine. `trench_pieces_drawable_*` also checks each piece's distance-field volume.
- Marquee: while a trench or wire line is laid out, and for the press whose click started or finished one, `ACPPController::CPPMarqueeSelectionStart` does nothing (`GetIsLineBarrierPlacementActive`, `GetIsPressFromLineBarrierClick`).
- `-FieldDefenseValidateEnemyTrenches` on `UT_Nomadics`: the enemy AI's base trenches ([../EnemyAI/EnemyBaseTrenches.md](../EnemyAI/EnemyBaseTrenches.md)). The player's HQ trench, started beside them, stays German.
- Anchor Blueprints: `Tools/FieldTrench/audit_trench_anchor_blueprints.py` (headless `-nullrhi` editor, `-ExecCmds="py <file>"`) reads every German pit, both Breakthrough bunkers and the Soviet pits without spawning them. It checks that each has one TrenchAnchors component and that the expected `TrenchPort_` sockets exist on the mesh the expansion swaps to when built. It also checks that the ports lie flat at ground level and point away from the owner, and that every neck and plug names a real socket and mesh. Result: `Saved/TrenchAnchorAudit/result.txt`. On 2026-11-25: 173 checks, PASS, after `Ger_BXP_GerPit_Mortar`'s mesh component default was changed from `SM_GerFlak88Pit` to `SM_GerMortarPit` (`fix_mortar_pit_template_mesh.py`); a level-placed mortar pit showed the Flak 88 pit and offered its anchors.
- The placement panel (Docs/UI/PlacementPanel.md) is checked in `-FieldDefenseValidate` (`placement_panel_clear_of_preview`) and `-FieldDefenseValidateTrench` (`placement_panel_clear_of_trench`, with the camera on the trench); run them `-RenderOffscreen`.
- `-CoverFinderValidateRuntimeTrench` on `TestCover/TestFieldTrench`: runtime cover publishing, a piece removed and added again, a dug trench on uneven ground, and the full stand-up cycle in a runtime trench.
- `-FieldTrenchSellValidate` on `TestCover/TestFieldTrench` with `-NullRHI`: trench pieces sold with a squad in the trench; the trench closes itself around every gap. See [SellMode.md](SellMode.md#field-trench-pieces).

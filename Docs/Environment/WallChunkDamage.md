# Wall chunk damage and procedural wall holes (prototypes, 2026-11-09)

Two prototypes to compare side by side:
- **D, baked chunks:** `Rus_Wall_Concrete_Long` (`UWallChunkDamageComponent`), below.
- **A + B, procedural holes:** `Rus_Wall_Concrete_Long_Holes` (`UWallHoleDamageComponent`), in its own section further
  down.

Both use `WallDamageShared.h/.cpp`: the hole and collapse settings, hit resolution, hole radius, the debris bursts
(`NS_AddOnArmorPanelDebris`), the ground trace and the collapse sound. A hit gives both walls the same hole radius and
health cap, so they compare fairly.

Option D of `WallHitMasking.md`, built on `Rus_Wall_Concrete_Long` (and its child `_Long_Soviet`, which inherits
it). The wall is cut into 100 chunks baked into one mesh. Shells knock out the chunks around the hit through a masked
material, and the chunks fly as pooled Niagara debris. When the wall dies, every chunk left flies off and the actor is
destroyed. No geometry collection and no Chaos.

## Pieces

| Piece | Where |
|---|---|
| `make_wall_chunks.py` | `Tools/WallChunks/`. Blender 5, headless. Builds the slab of `SM_Wall_14` (X -2260..0, Y -20..0, Z 0..500), cut into a jittered 20 x 5 Voronoi grid (seed 9113). Each chunk is a closed prism with its own vertices. UV0 = the slab's planar map. UV1 = a placeholder for the generated lightmap. UV2.x = the chunk index. Slot 0 `Concrete` holds the slab faces, slot 1 `ConcreteBroken` the fracture faces. Also writes 8 typical chunks as debris pieces, and `<name>_layout.json` (centres, areas, which piece and scale each chunk flies off as). Exports are in `Tools/WallChunks/Exports/`. |
| Meshes | `Blueprints/Buildings/Walls/RusWalls/Meshes/Chunks/`: `SM_Wall_14_Chunks` (1,808 tris, one LOD, box collision, lightmap UVs in channel 1), `SM_Wall_14_Chunks_Debris_0..7` (16-28 tris, no collision). Imported with the legacy FBX importer, `import_uniform_scale=100`. |
| `UWallChunkLayout` | `Environment/DestructableEnvActor/WallChunkDamage/WallChunkLayout.h`. Asset user data on the chunk mesh: chunks, debris pieces, the masked material per slot, the half thickness. Mask constants: UV channel 2, custom primitive data 8..12, 20 chunks per float, at most 100 chunks. |
| `RTS.WallChunks.ApplyLayout` | `WallChunkLayoutAuthoring.cpp`. Args: `Mesh=<chunk mesh> Json=<layout json> Damaged=<slot 0 mat>\|<slot 1 mat> [Debris=<folder>]`. Reads the JSON and stores the layout on the mesh. |
| `RTS.WallChunks.FinishMaskedMaster` | Same file. Args: `Material=<masked copy>`. Clears the opacity-mask constant that a duplicated opaque master keeps, then re-derives `bCanMaskedBeAssumedOpaque`. Without it the mask compiles to a constant (PS 322 instead of 337) and nothing is hidden. Python cannot reach that flag. |
| Materials | `M_RusBunker_Concrete_WallChunks` is a masked copy of `M_RusBunker_Concrete` (the material the Blueprint puts on the wall), with the chunk mask (Custom node, CPD 8..12), `WallChunkTint` and `WallChunkRoughnessAdd`. `MI_RusBunkerConcrete_05_WallChunks` is for the slab faces; `..._WallChunksBroken` is for the fracture faces (tint 0.6, roughness +0.3). Both carry SandStrength 0.568, as on `MI_Rus_BunkerConcrete_05`. Used with Niagara mesh particles. |
| `UWallChunkDamageComponent` | Same folder. `ADestructableEnvActor::TakeDamage` forwards each hit to it, before the death check. On death it binds `OnDestructableEnvActorDied`. |
| Debris | The add-on armour system `NS_AddOnArmorPanelDebris`, unchanged: one burst per debris piece, at most 20 per burst, uniform scale per chunk. |
| Hook | `AProjectile::GetWeaponCalibre()` (new getter). |

## Behaviour

- **The intact wall is opaque.** The mesh slots and the Blueprint override stay `MI_Rus_BunkerConcrete_05`. The first
  hit that removes a chunk swaps both slots to the masked instances, once. An undamaged wall pays nothing for the
  mask.
- **Hit position.**
  - Point damage gives the impact. Shells set `HitInfo.Location`.
  - Other damage events use the causer's position (splash). Splash further from the slab makes a smaller hole.
  - Distances are measured on the wall face (mesh X/Z), so both faces hole through alike.
- **Hole radius.**
  - From a projectile: calibre x 0.85 cm. 37 mm gives 31 cm, 75 mm 64 cm, 150 mm 128 cm, capped at 220 cm.
  - From anything else: sqrt(damage) x 5 cm.
  - Below 20 mm nothing happens.
  - Chunks whose centre is inside the radius go. A direct hit also takes the nearest chunk when the radius is 45 cm or
    more, and by chance (radius / 45) when it is smaller. That only happens when the chunk centre lies within the
    radius + 75 cm: shrapnel reuses its shell's old impact point, which can be far along the wall.
- **Health cap.** While the wall stands, at most ceil(lost health x 0.65 x 100) chunks are gone, and never the last
  one. The hit that kills the wall removes nothing itself; the collapse throws everything.
- **Debris.** The pieces leave the face the shell went through, spread away from the impact, and get an upward kick
  and tumble. They bounce on the ground plane, lie flat and shrink away after 3.6 s. A wall hidden by fog of war
  throws nothing.
- **Death.** Every chunk left is thrown at 1.3x speed along the last shot. The chunk mesh loses its collision and is
  hidden. `Collapse_Cue` plays with `Att_Collapse` and `SC_Collapse`. The actor is destroyed after 4.5 s. The
  Blueprint's explosions and `StoneDestroyed` decals are unchanged. Its `CollapseMesh` call, the make-struct nodes
  feeding it and the `GeometryCollection` component were removed.
- **Not visual:** collision, nav and line of sight do not change while the wall stands. The hole is only a picture.

## Checks (PIE on `UT_VehicleObstacle`, 2026-11-09)

- `Debug_FireTestHit` hits of 37 / 75 / 88 / 150 / 105 mm removed 1 / 2 / 2 / 6 / 3 chunks. Holes and flying chunks
  show. The neighbours' fracture faces show as a thin broken edge. Pictures: `Saved/WallChunks/holes_rts_view.png`,
  `holes_closeup.png`, `collapse_0.png`.
- Point damage through `TakeDamage` (no projectile) of 60 / 200 / 600 removed 0 / 1 / 3 chunks. The wall has 1400
  health at run time and a reduction of 9.
- Death by `ApplyDamage`: all 100 chunks thrown, life span 4.5 s, nothing left after it but the decals.
- **Not tested:**
  - a real shell, which is the calibre path through `AProjectile`;
  - splash without a point event;
  - fog of war;
  - a packaged build: the debris folder is always cooked, but the `Chunks` folder is referenced normally.

## A + B: procedural holes (`Rus_Wall_Concrete_Long_Holes`)

The plain `SM_Wall_14` (12 tris). No chunk mesh is needed: the holes are computed in the material from the wall's
local position.

| Piece | Where |
|---|---|
| `UWallHoleDamageComponent` | `WallChunkDamage/WallHoleDamageComponent.h/.cpp`. Finds its mesh by `WallMeshComponentName` (default `StaticMesh`). `DamagedMaterials` and `DebrisMeshes` are set on the Blueprint component. |
| Material | v2 library `Tools/WallChunks/make_wall_holes_material.py`. `masked_master_for` builds `<Master>_WallHoles` next to any opaque master (for this wall `RusBunkers/Materials/M_RusBunker_Concrete_WallHoles`). `make_holes_instance` makes the instance per slot and mesh, here `Meshes/Holes/MI_Rus_BunkerConcrete_05_WallHoles`: a copy of `MI_Rus_BunkerConcrete_05` reparented onto the masked master, with the grid shape of `SM_Wall_14` (along X, -2260 to 0, Z 0 to 500, cell 150, 15 x 3). `two_sided=True` is for thick or hollow meshes. `make_debris_pieces` makes the chunk pieces in a wall's own material. |
| Custom primitive data | 8-10: grid cells, one bit per cell, 20 per float. 11-34: 6 holes as (mesh X, mesh Y, mesh Z, radius); radius 0 means the slot is unused. The holes are spheres in mesh space, so they work on towers and thick walls. |
| Hooks | `ADestructableEnvActor::TakeDamage` (environment walls). `AHPActorObjectsMaster::TakeDamage` (building expansions, towers) passes the health before and after, plus the max. Repairs: the component binds to the owner's `UHealthComponent::GetOnHealthHealed()`, which fires on every heal that raised the health, and calls `OnOwnerHealed`: the newest holes and then cells close until the damage fits the health. (Until 2026-11-10 repairs came through `OnHealthChanged`, which only fires at the health notify levels, so most owners never closed a hole.) |
| Rollout | `Tools/WallChunks/AGENT_BRIEF.md`: how the other Soviet walls and towers were converted. |

- **B, holes.** A hit cuts a round hole at the impact, using the same radius rule as D. The noise warps its edge, and a
  scorched, rougher rim surrounds it.
  - A hit inside an existing hole widens that hole instead (distance + 0.7 x the radius).
  - There are 6 slots. When they are full and the wall has a grid, the oldest hole is baked into the grid cells it
    covers, which frees its slot. Without a grid (`GridAxis = NoGrid`, used for towers), the oldest hole merges with
    its nearest neighbour into one sphere around both.
  - The grid runs along mesh X or Y (`GridSettings.GridAxis`, which must match the instance's `WallGridAlongY`). When
    the mesh changes (a building expansion finishing construction), the component re-reads the bounds and grid on
    the next hit and drops damage it recorded on the old mesh.
- **Death on building expansions:** the pieces fly, but the mesh stays for the building's own death (vertical sink).
  `CollapseIntoPieces(false)` runs from `OnUnitDies`.
- **A, cells.** The grid cells are 1.5 m. A hole at least 0.75 of a cell wide (113 cm, so shells of about 133 mm and up)
  also knocks out the whole cell it hit. A knocked-out cell keeps a ragged strip of concrete, up to 30 cm wide, along
  its border.
- **Health cap:** the removed area is at most lost health x 0.65 x the wall area. A hit that would pass the cap gets a
  smaller hole.
- **Debris:** D's 8 chunk pieces, one per 0.45 m² removed (at most 12 per hit), scaled to the area each stands for.
- **Collapse:** the pieces sit on a 1.1 m grid over what is still standing. The rest matches D.
- **Shader:** PS 437 against 319 for the opaque master (+118, v2). The intact wall stays opaque until the first hole.
- **v2 check (PIE, debug hits):** 8 hits of 37-150 mm on `_Holes` gave 6 holes and 6 baked cells. The 150 mm hit
  broke its cell, and the overflow baked the oldest hole into cells. Picture: `Saved/WallChunks/holes_v2_check.png`.

### Closed shapes: towers and trees (2026-11-09, v3)

On the walls, debris flew out along the mesh's Y axis, with the shot, and started at random points in the hole
sphere. On a closed tower that sent pieces into the hollow inside, or along an axis unrelated to the face that was
hit, so many hits seemed to throw nothing. Changes:

- **Debris on closed shapes** (`GridAxis = NoGrid`, so towers and trees): pieces start on the struck surface,
  `AnchoredPieceSurfaceOffset` (8 cm) outside it and spread over 0.6 x the hole radius. They fly out along the
  outward direction, which mixes the direction away from the mesh's vertical axis with the direction back toward the
  shooter (`FWallHolePieceAnchor`, `MakePieceAnchor`, `ThrowDebrisPieces(..., OutwardDirection)`). Walls with a grid
  are unchanged.
- **Every hit bites.**
  - A hit inside an existing hole now grows it by at least 0.25 x its own radius.
  - A hole already at `MaxHoleRadius` still throws pieces chipped off its outer rim band (0.8 to 1 x the radius).
  - Before, such hits threw nothing.
- **`HoleCentreOutsetShare`** (`GridSettings`, default 0): moves the hole sphere back toward the shooter by this
  share of its radius. It bites a scoop of radius x (1 - share) deep instead of a ball centred on the surface. Trees
  use 0.5, so a hole doesn't cut a trunk through.
- **Already-masked sources:** `make_wall_holes_material.py` multiplies the source's own opacity mask with the holes
  (`keep_source_opacity`) and keeps its clip value. This covers the camo-net material.

**Guard towers** (all 6):
- **Hole materials on every slot.** The camo slots (`M_Russian_CamoPattern_Tent` and `_Opaque`) had none, so shells
  hitting the nets left no hole. They now use `MI_M_Russian_CamoPattern_Tent_WallHoles` and `..._Opaque_WallHoles`
  in `RusBunkers/Holes`.
- **Soviet MG towers** keep their own `MI_SM_Rus_GuardMgTower_*_Soviet_WallHoles` in an inherited-component override.
  `Rus_BXP_GuardTowerMG` → `_Soviet` → `_Soviet_Propaganda` is a Blueprint chain. Edit inherited components with the
  UECP `edit_component_property` action; Python `SubobjectDataSubsystem` edits on a child write the parent's template.
- **Hole size:** `HoleRadiusPerCalibreMm` 1.1 (was 0.85), so 37 mm gives about 41 cm and 75 mm about 82 cm.
- **Debris, user tuned:** first raised to `AreaPerDebrisPiece` 1200 / max 14. The user found that too much, so it is
  now 3600 / max 5 (two thirds fewer). More visible holes, not more pieces, was what was missing.

**Dead trees** (`BP_Scorch_Dest_DeadTree`, `_DeadTree_Radixite`, `BP_Scorch_Dest_DeadWillow`):
- **Component:** a `WallHoleDamage` component on `StaticMesh`, with:
  - `NoGrid`;
  - `HoleCentreOutsetShare` 0;
  - `HoleRadiusPerCalibreMm` 0.4 (max 40 cm);
  - `AreaPerDebrisPiece` 300, max 8 per hit;
  - `bCollapseIntoChunksOnDeath = false`, so the trees keep their geometry-collection death.
- **Materials:** `MM_RTS_Env_WallHoles` and `MM_RTS_EnvRadixite_WallHoles`, built with `inner_tint`. Back faces are
  darkened toward charred wood (`WallHoleInnerDarken` 0.75, `WallHoleInnerColor` (0.14, 0.085, 0.05)). On the
  Radixite master, back faces emit nothing.
- **Instances:** `DeadTrees/Materials/Holes/MI_Env_DeadTree_1_WallHoles` and `MI_Env_DeadTree_Radixite_WallHoles`.
  The willow twig slot is untouched. PS: 322 → 453 and 333 → 466 (two-sided).
- **Debris:** 6 wood pieces cut from the real trunk (`DeadTrees/Debris/SM_DeadTree_Debris_0..5`, plus Radixite
  copies), made by `Tools/WallChunks/Trees/make_tree_debris.py`.
  - Bark faces keep the tree's UVs; broken faces map to the palest wood strip of the atlas.
  - They render with the masked instances, which carry the Niagara usage flag.
- **Trees die fast** (300 health × 0.7–1.2, damage reduction 5), so a tree shows one to three holes before its
  geometry-collection death.
- **Outset is 0 on trees.** The trees collide with 6 convex hulls (simple as complex), and in places the hull sits
  10 to 20 cm outside the bark. With outset 0.5, a hole centred back from the hull point bit only air there: at 2 m
  on SM_RTS_DeadTree_2, nothing showed. Centred on the hit with radius 0.4 x calibre, all three test holes (75, 88
  and 75 mm at 1.1, 2.0 and 2.9 m) showed without cutting the trunk. Picture:
  `Tools/WallChunks/Trees/tree_holes_v4.png`. Keep the outset for meshes whose collision matches the render surface.
- **Verified in PIE, 2026-11-09:** the live values of all 6 towers are right. Test hits on Rus_BXP_GuardTower made
  large holes through the camo net with the net pattern kept (`Tools/WallChunks/Trees/guardtower_holes_v3.png`).
- **Build:** the tower debris change (anchor, minimum growth, rim chips) is in the full editor build of
  2026-11-09 23:26.

## D on the Soviet bunkers (baked concrete chunks, 2026-11-09)

The user picked A + B for walls and towers, and the cheaper D for the bunkers, which are large. The mega bunkers are
out of scope; they get their own destruction.

- **Only concrete is chunked.** `Tools/WallChunks/fracture_concrete_chunks.py` (Blender 4.0, headless) imports the
  Unreal FBX export and keeps LOD0 only. It cuts the faces of the named concrete materials into 3D Voronoi cells
  (farthest-point seeds on the surface, `bisect_plane` per neighbour plane), caps closed cuts on a new last slot
  `ConcreteBroken`, and leaves every other slot untouched. It writes the chunk id into a new UV layer (127 for
  non-concrete faces), passes the UCX hulls through, and exports up to 8 typical chunks, solidified, as debris
  pieces.
- **Unreal side:** `Tools/WallChunks/bunker_chunks_ue.py`.
  - `import_chunked` makes a fresh import: a reimport into a copy merges slots by name and scrambles them. It removes
    LODs (the mask is LOD0-only), turns Nanite off, and copies simple collision, trace flag, sockets and lightmap
    settings from the source.
  - `make_chunk_instance` builds `<Master>_WallChunks_UV<n>` masked masters, finished by
    `RTS.WallChunks.FinishMaskedMaster`.
  - `build_layout` runs `RTS.WallChunks.BuildLayoutFromMesh`. That reads the chunk ids back from the mesh, so there is
    no coordinate conversion, and picks the debris piece per chunk by area.
- **`UWallChunkDamageComponent` v2:**
  - 3D distances;
  - building-expansion hooks for hits and repairs (repairs bring chunks back, newest first);
  - the construction gate;
  - the chunk mesh found by `ChunkMeshComponentName`, re-checked per hit;
  - `DamagedMaterialOverrides` per Blueprint;
  - `ThrowDeathPieces(MaxPieces, SpeedScale)`, the bunker death: a handful of the bunker's own chunks is shot out
    while the bunker sinks (`VerticalDestruction` with destruction smoke). No crumble.
- **Prototype:** `Rus_BXP_MGBunker` / `SM_RusBunker_MG_Chunks`, 40 chunks, 2.0k → 3.7k tris, PS 338 against 319.
  Debug hits and real fire hid chunks in PIE.
- **Rollout:** `Tools/WallChunks/BUNKER_AGENT_BRIEF.md`, one agent per bunker mesh.

### Rollout result (2026-11-09)

- **Converted:** `Rus_BXP_MGBunker` (40 chunks), `Rus_BXP_AutoCn`, `Rus_BXP_Bunker02_ZIS`, `Rus_BXP_Bunker05`, the Dome
  bunker and its Garrison child, `Rus_BXP_LongCamoBunker`, `Rus_BXP_MGBunkerOneCamoed`, `Rus_BXP_RusBunker03` and its
  Soviet child, and `Rus_Building_AdminBunker`. Most have 100 chunks, the cap.
- **Each one has:**
  - the chunk mesh on `BuildingMeshComponent` and in `BP_InitBuildingExp`;
  - `WallChunkDamage` with no auto collapse;
  - the stage-mesh swaps removed;
  - the geometry collections removed;
  - death by `VerticalDestruction`, destruction smoke and `ThrowDeathPieces`.
- **Runtime check:** every Blueprint was spawned in one PIE session to read the aim points and chunk mesh.
  `Rus_BXP_MGBunker` still showed the C++ default points, because its points were set on the class default and those
  don't apply at runtime. It now sets 8 points in its construction script, and they show at runtime. All the others
  were already right. Set aim points in the construction script, not the class default.
- **Agent fixes:**
  - Copy-paste init meshes (`SM_RusBunker_MG` / `SM_BXP_37mm_BuildingMesh`) fixed on several Blueprints.
  - On ZIS, MGBunker and Admin, the wreck or resource spawn moved after the sink.
  - `Rus_BXP_MGBunkerOneCamoed`'s sink `DeltaZ` changed from 300 to 500.
  - Admin's `MaxHiddenShareWhileAlive` is 0.4.
  - A stray Make Array in `Rus_BXP_RusBunker03`'s construction script was removed.
- **Still open:**
  - Several construction (build-up) meshes are still the 37 mm one.
  - The Admin resource spawn now waits about 7 s.
  - No ruin stays after RusBunker03's sink.

## A + B on the garrison bunkers (2026-11-09)

`BP_Garrison_Bunker_1`, `BP_Garrison_Bunker_2` and `BP_Garrison_RusBunker_1` (`GarrisonableBuildings/`) use the
procedural holes, not D.

- **Hook (C++).** `AGarrisonableBuilding` keeps its health in a `UHealthComponent` and overrides `TakeDamage`, so the
  base forwarding never ran. Its `TakeDamage` now reads the health before the hit and calls
  `ForwardDamageToWallHoles`: `SetOwnerMaxHealth` + `OnOwnerDamaged` with the health actually lost (after the health
  component's armour), health after = 0 on the killing hit. Repairs reach the component through the health component's heal event, like every other owner. The
  component is looked up per hit (`FindWallHoleDamage`), not cached, so the class layout did not change.
- **Component** `WallHoleDamage` on each Blueprint: `WallMeshComponentName = Bunker`, `NoGrid`,
  `HoleRadiusPerCalibreMm` 1.1, `AreaPerDebrisPiece` 3600 / max 5 (the tower values),
  `bCollapseIntoChunksOnDeath = false`. The death stays the Blueprint's own `VerticalDestruction` sink.
- **Graphs:** the `_At50` `SetStaticMesh` swaps (and their switch) were removed from Bunker_1 and Bunker_2.
  RusBunker_1 still sets the destroyed materials on death, so its holes vanish while it sinks.
- **Materials** (all `two_sided`):
  - German: new masters `M_GerCamoConcretePalet_Atlas_WallHoles` (masked source, its mask kept) and
    `M_GerSandBagScaffold_Atlas_WallHoles`; per-mesh instances in `Bunkers/Holes/` (`MI_SM_GarisonBunker_<n>_GerCamoConcrete_WallHoles`,
    `..._GerSandBag_WallHoles`). PS 457 vs 339 and 438 vs 319.
  - Rus: `RusBunkers/Holes/MI_SM_RusInfBunker_03_RusConcrete_WallHoles` (on `M_RusBunker_Concrete_WallHoles`, the
    Blueprint overrides slot 0 with the plain master) and `..._RusCamo_WallHoles`. PS 437 vs 319, 427 vs 310.
- **Debris:** `Bunkers/Holes/SM_GarisonBunker_Debris_0..7` (shared by both German bunkers),
  `RusBunkers/Holes/SM_RusInfBunker_03_Debris_0..7`.
- **Aim points** are the C++ defaults, (0, 0, 100) and (0, +-50, 100). The bunkers are centred on their origin, so
  shells hit the face toward the shooter around 1 m up; holes spread by the shooter's angle, not by the points.
- **PIE check** (`UT_VehicleObstacle`): debug hits cut holes on all three; real fire from 9 player tanks raised the hole
  counts (Bunker_1 2 -> 6) and killed Bunker_2 and RusBunker_1, which sank normally. Pictures:
  `Saved/WallChunks/garrison_bunkers/holes_overview.png`, `rusbunker_close.png`.

## Side-by-side vehicle test (PIE, `UT_VehicleObstacle`, 2026-11-09)

Both walls stood on flat ground about 25 m south of the map's player vehicles: D at (13000, -3300), A+B at
(15700, -3300). Each wall was attacked by one Tiger II, one Panzerjäger I and one T-26 (`AttackActor`), with 5000
test health set in PIE only. Real shells went through `AProjectile`: both walls lost material where the shells hit and
threw debris. After a few volleys D had lost 7 chunks and A+B had 5 holes. Pictures:
`Saved/WallChunks/vehicles_side_by_side_1.png` and `_2.png`. With their real 1400 health, both walls also died to
fire and collapsed (`vehicles_3.png`).

Not seen: the A cell break needs a hole of 113 cm or more, so a 133 mm+ shell (or holes filling all 8 slots), and none
of the test guns is that big.

**Aim points.** Weapons aim at the target's `AimOffsetPoints`. `Rus_Wall_Concrete_Long`'s construction script set
three points at the wall's end: (-450, 0, 0), (-240, 0, 150) and (-600, 0, 180). The actor origin is the end of
`SM_Wall_14`, so every shell hit the last 6 m at the base. Both prototype walls now use (-500, 0, 300),
(-1130, 0, 200) and (-1760, 0, 320), which spreads the hits over the face. The Soviet child inherits them. The other
concrete walls still have their own construction-script points.

## Concrete fences and walkable walls (A + B, 2026-11-10)

The same procedural holes are now on the Military environment walls. Hits reach the component through
`ADestructableEnvActor::ForwardDamageToHoleComponents`, which both `ADestructableEnvActor::TakeDamage` and
`ADestructableActorHealth::TakeDamage` call. The second class keeps its health in a `UHealthComponent`. It passes
that component's max health to the hole component in `BeginPlay`.

| Blueprint | Mesh | Grid | Death |
|---|---|---|---|
| `BP_Dest_Military_ConcreteFence_1` / `_2` | `SM_Scorch_MilitaryWalls1` | AlongX | collapse into pieces, then destroy; geometry collection removed |
| `BP_Dest_PostApo_ConcreteFence` / `_Long` | `SM_Scorch_Fence_Concrete` | AlongY | `CollapseIntoPieces(false)`, then its own sink |
| `BP_Dest_PostApo_ConcreteFenceCorner` | `SM_Scorch_Fence_Concrete_Corner` | NoGrid | same |
| `BP_Dest_PostApo_ConcreteFenceGate` | `SM_Container_FenceGate` | AlongY | same |
| `BP_Military_Dest_WalkableWall_Master` / `_Middle` / `WalkableGate` (`ADestructableActorHealth`) | refinery walkable wall / gate | AlongY | `CollapseIntoPieces(false)`, then explosions and sink; the 50 % mesh swap is removed |

- **Materials.** In `Military/ConcreteWall/Holes/`:
  - `M_ScorchAtlas_WallHoles` is the new master. The Military wall instance is two-sided, because the wall is 92 cm thick.
  - The gate's instance uses the existing `M_container_blue_WallHoles`.
  - The walkable walls reuse the refinery walls' instances and debris (`RusBuildings/Wall/Holes`).
- **Debris.**
  - Concrete: the Russian walls' `SM_Wall_14_Chunks_Debris_*`.
  - Gate: 4 copies of the HayShed corrugated shards in the container material (`SM_ContainerGate_Debris_*`).
- **Aim points**, set in the construction scripts:
  - Military walls: along X.
  - Gate: its origin is the hinge end, so the points sit along Y from 80 to 260.
  - Walkable wall Master: along -Y. The WalkableGate keeps its own points.
- **Checked in PIE:**
  - Debug hits cut holes in all nine.
  - `apply_point_damage` killed `Fence_1` (pieces flew, then it vanished), and the PostApo fence and gate (sink plus pieces).
  - The map's tanks killed the walkable Master with real fire.
- **Non-uniform mesh scale.** Holes are spheres in mesh space, and the radius is in mesh units. A component scaled
  unevenly therefore stretches them: `Fence_2` (X × 3) and `PostApo_ConcreteFenceLong` (Y × 3) get holes three times
  wider than they are tall. Any level instance scaled unevenly has the same problem. Not fixed.

## 53K gun pits (A + B, 2026-11-10)

`Rus_BXP_53KPit` and `Rus_BXP_53KSectorPit` (`BuildingExpansions/Rus53KPit/`) use the procedural holes on their
sandbag ring. They had no geometry collection and no `_At50` swap, so the graphs and aim points are unchanged.

- **Component** `WallHoleDamage` on each Blueprint: `WallMeshComponentName = BuildingMeshComponent`, `NoGrid`, with the
  hole and grid settings of `Rus_Wall_SandbagRound` (`HoleRadiusPerCalibreMm` 0.85, `AreaPerDebrisPiece` 4500, max 12).
  `bCollapseIntoChunksOnDeath = true`: the pits die through `DestroyAndSpawnActors`, and the debris is world-spawned
  Niagara, so the sandbags still fly after the actor is gone.
- **Materials:** `Rus53KPit/Meshes/Holes/MI_SM_53KPit_Rus_SandBag_01_WallHoles` and
  `MI_SM_53KSectorPit_Rus_SandBag_01_WallHoles`, copies of `MI_Rus_SandBag_01` on the existing
  `MM_Rus_SandBag_01_WallHoles`, two-sided. PS 427 against 308.
- **Debris:** the sandbag walls' `RusWalls/Meshes/Holes/SM_Rus_SandBag_Debris_0..7`.
- **Not covered:** the rear trench-neck meshes (`SM_53K*Pit_TrenchNeck_Rear`, wood) and the gun (child actor) get no
  holes. The aim points stay at the gun, 1 m up in the centre.
- **Repair** (fixed 2026-11-10, C++): repairs used to reach the holes only through `OnHealthChanged`, which fires
  at the health notify levels. Both pits have no notify levels, so a repaired pit kept its holes. The same was true of
  the guard towers. And everything from 76 to 100 % health is one level, so holes made above 75 % could never close.
  Now `UHealthComponent` broadcasts `GetOnHealthHealed()` on every heal that raised the health. `UWallHoleDamageComponent`
  and `UWallChunkDamageComponent` bind to it in `BeginPlay`. The old calls in `AHPActorObjectsMaster::OnHealthChanged` and
  `AGarrisonableBuilding::OnHealthChanged` are removed. When a repair closes the last hole or chunk, the slots go back to
  the materials they had before the first hit, so a repaired building is opaque again.
  - **Check** (throwaway DebugGame editor, real `UHealthComponent::Heal` through `USingleHealBehaviour`): at 30 % health
    with debug holes, healing to 70 % closed the newest holes (53KPit 4 → 3, 53KSectorPit 5 → 2). At 100 % all holes
    were gone and `MI_Rus_SandBag_01` was back. `Rus_BXP_MGBunker` (chunks) also went 7 → 0 chunks with its
    `M_RusBunker_Concrete` restored. Script: `Tools/WallChunks/pit_repair_test.py` (header has the command line).
  - **Shared editor** (Development rebuilt 2026-11-10): the same heal path in PIE took both pits from 4 and 3 holes to
    0, with `MI_Rus_SandBag_01` back. Picture: `Saved/WallChunks/Pits53K/pit_repaired.png`.
- **PIE check** (`UT_VehicleObstacle`): real tank fire cut holes in the sector pit (4 holes before its death), and both
  pits threw 10 and 18 pieces on death. Debug hits of 50 to 105 mm cut clean breaches through the ring. Pictures:
  `Saved/WallChunks/Pits53K/pit_debug_holes.png`, `sector_debug_holes.png`.

## Ampulomet pit (A + B, 2026-11-10)

`Rus_BXP_AmpulometPit` (`BuildingExpansions/RusAmpulometPit/`) has the same setup as the 53K pits, on its sandbag ring
only (r 160 to 270 cm, z 0 to 71, plus the sandbags around the gun base).

- **Component** `WallHoleDamage`: `BuildingMeshComponent`, `NoGrid`, `DamagedMaterials = [None, None, MI]`, so the
  earth berm (`MI_RTS_DesertGround_Stones`) and the wood keep their materials and get no holes. The hole, grid and
  collapse settings match the 53K pits: 0.85 cm per mm, 4500 / max 12, collapse on death.
- **Material:** `RusAmpulometPit/Meshes/Holes/MI_SM_AmpulometPit_Rus_SandBag_01_WallHoles`, two-sided, on
  `MM_Rus_SandBag_01_WallHoles`. PS 427 against 308.
- **Debris:** `RusWalls/Meshes/Holes/SM_Rus_SandBag_Debris_0..7`.
- **Unchanged:** the graphs, the death (`DestroyAndSpawnActors`) and the aim points (the C++ defaults, 1 m above the
  centre). The mesh's collision (27 convex hulls) sits on the bags: debug traces hit the ring at r 211 to 287.
- **PIE check** (`UT_VehicleObstacle`): debug hits of 37 to 105 mm cut holes through the bags, with the dark inside of
  the bags showing. Real tank fire swapped the slot and cut holes, and killed one pit normally. Pictures:
  `Saved/WallChunks/AmpulometPit/debug_holes_close.png`, `debug_holes_closeup2.png`, `real_fire_3.png`.

**`Rus_BXP_DShKPit`** (`BuildingExpansions/RusDShKPit/`) has the same setup on its sandbag ring (r 120 to 230 cm, z up
to 97): `RusDShKPit/Meshes/Holes/MI_SM_DShKPit_Rus_SandBag_01_WallHoles` (two-sided, PS 427 against 308) on slot 2, earth
(slot 0) and wood (slot 1) untouched. Graphs, death and aim points unchanged. PIE: debug hits of 37 to 105 mm cut holes
in the bags; real tank fire swapped the slot, threw sandbag pieces and killed the pit at its real 720 health, which
then died normally. Pictures: `Saved/WallChunks/DShKPit/debug_holes.png`, `real_fire.png`. Test note: changing
`RTSComponent.owning_player` on a spawned pit at runtime left it taking no damage afterwards; use a fresh actor.

## Large tent (A + B, 2026-11-10)

`Rus_Building_LargeTent` and its child `Rus_Building_LargeTent_Soviet` (`BuildingExpansions/RusBuildings/`), on
`SM_RusLargeTent` (one slot, 19 x 9 x 2.75 m).

- **Component** `WallHoleDamage` on the parent, inherited by the Soviet child: `BuildingMeshComponent`, `NoGrid`,
  `HoleRadiusPerCalibreMm` 1.1 (the tower value, see below), `AreaPerDebrisPiece` 3600 / max 5, collapse on death.
  The Soviet child overrides `DamagedMaterials`, `DebrisMeshes` and `HoleSettings` on the inherited component. The
  override is a full copy, so later changes to the parent's settings do not reach it.
- **Materials** in `RusBuildings/Tent/Holes/`, two-sided on the existing `MM_RTS_Env_WallHoles` (the dead-tree master),
  with the inside darkened (`WallHoleInnerDarken` 0.6, colour (0.06, 0.055, 0.045)): `MI_SM_RusLargeTent_RusTent_WallHoles`
  (copy of `MI_RusTent`) and `MI_SM_RusLargeTent_RusTent_Soviet_WallHoles` (copy of `MI_RusTent_Soviet`, parented to
  the first, so it keeps only its own camo diffuse). PS 437 against 318.
- **Debris:** thin fabric scraps, the 8 hay-shed sheet shards in tent material: `SM_RusLargeTent_Debris_0..7` and
  `SM_RusLargeTent_Soviet_Debris_0..7`.
- **Graph changes:** the empty `GeometryCollection` component (no rest collection, unused) was removed. The
  `BP_InitBuildingExp` building mesh was `SM_RusBunker_MG`, a copy-paste slip that turned the tent into an MG bunker
  whenever construction finished; it is now `SM_RusLargeTent`. The construction mesh is still `SM_BXP_37mm_Construction`.
  The death (`DestroyAndSpawnActors` + rubble obstacle) is unchanged.
- **Aim points** set in the construction script: (0, 0, 120), (±600, 0, 110), (±300, 0, 160), spread along the tent
  instead of the C++ default cluster at the centre.
- **Collision (tightened 2026-11-10):** `SM_RusLargeTent` had 4 convex hulls that wrapped the guy ropes and stakes,
  up to 1.9 m outside the fabric low down, so holes centred on those hits missed the cloth. It now has 3 boxes on the
  fabric itself: the body (x ±721, y ±235, z 0 to 202) and two 60 cm roof slabs (±17.26° roll) up to the
  ridge at 275. Traces land on the walls, roof and ends exactly; the ropes and stakes no longer collide. All 5 test
  hits of 37 to 105 mm now show. The old hulls are in `Saved/WallChunks/LargeTent/SM_RusLargeTent_collision_backup.txt`.
  The hole size stays at 1.1 cm per mm (the tower value): fabric tears wider than sandbags.
- **PIE check** (`UT_VehicleObstacle`): runtime values right on both. Real tank fire tore 6 large holes along each tent
  (dark inside, scraps on the ground), and a Soviet tent at its real 4000 health died normally. Pictures:
  `Saved/WallChunks/LargeTent/real_fire_2.png`, `soviet_real_fire.png`, `base_debug_r11.png`.

## German gun pits (A + B, 2026-11-10)

The eight `GerPits/Ger_BXP_GerPit_*` Blueprints (Flak37, LeFH18, Flak88, Mortar, Pak40, Panzerschreck, Puppchen,
SFH18) have procedural holes on the pit static mesh only. The crew skeletal meshes, the gun child actor and every other
component are untouched (user requirement). Agent brief: `Tools/WallChunks/PIT_AGENT_BRIEF.md`.

- **Component:** `WallHoleDamage` on each Blueprint (their parent `RTS_BP_BuildingExpansion` has none):
  `BuildingMeshComponent`, `NoGrid`, outset 0, `HoleRadiusPerCalibreMm` 0.85 (as the Soviet pits; was 1.1 until the
  real-fire test), `AreaPerDebrisPiece` 3600 / max 5,
  `bCollapseIntoChunksOnDeath = false`, collapse cue/attenuation/concurrency as `BP_Garrison_Bunker_1`. Hits arrive
  through `AHPActorObjectsMaster::TakeDamage`; no C++ change. Repairs closing the holes need the
  `UHealthComponent::GetOnHealthHealed()` hook from the 53K pit session (in the Development build since 2026-11-10).
  **Repair checked** (PIE, shared editor, 2026-11-10): all 8 at 30 % health with 5-6 debug holes, healed through
  `USingleHealBehaviour` (real `Heal`) to 100 %: 0 holes on every pit and every slot back on the mesh's own material
  (Flak 88: 4 slots; Mortar: its unholed `M_Flak88_Ammo` slot untouched). Small pits are fully closed by about 70 %.
  Picture: `Saved/WallChunks/Pits53K/gerpit_flak88_repaired.png`.
- **Shared materials** (NoGrid, so one set serves every pit mesh), in `GerPits/Meshes/Holes/`, all two-sided:
  `MI_GerPit_GerCamoConcrete_WallHoles` (PS 457 vs 339), `MI_GerPit_GerSandBag_WallHoles` (438 vs 319),
  `MI_GerPit_GerAmmoBox_WallHoles` (441 vs 323), `MI_GerPit_Flak88Ammo_WallHoles` (409 vs 290). New masters
  `M_Ger_AmmoBox_WallHoles` and `M_Flak88_Ammo_WallHoles`. `DamagedMaterials` follows each final mesh's slots
  (Panzerschreck has no atlas slot; Flak 88 has a 4th shell slot).
- **Debris:** `SM_GerPit_Debris_0..7`, the wall chunk pieces in the sandbag instance.
- **Graphs:** none of the pits had `_At50` swaps, geometry collections or a death graph. Death stays the C++
  `UPitDefenseComponent::HandlePitDeath` sink, which swaps no materials, so holes stay visible while it sinks.
- **Aim points** were the class defaults in the open centre (where the gun stands). Each construction script now sets 4
  points on the sandbag ring at wall height, measured from the mesh (e.g. Pak40 (+-425, 0, 45) / (0, +-425, 45)).
- **Mortar:** the pit ends up with `SM_GerMortarPit` via `BP_InitBuildingExp`; the component template still shows
  `SM_GerFlak88Pit` (copy-paste leftover). A pit spawned without running construction kept `SM_GerFlak88Pit` in PIE.
- **PIE check** (`UT_VehicleObstacle`, debug hits of 75 and 37 mm on the shooter-facing rim): all eight cut 2 holes and
  swapped to the hole materials; the Pak40 ring shows full-height breaches
  (`Saved/WallChunks/GerPits/pak40_holes.png`). Debris masters carry the Niagara mesh usage flag.
- **Real fire works (PIE, 2026-11-10).** Four pits placed temporarily in the editor level with `OwningPlayer = 2`
  (removed afterwards, map not saved), attacked by the map's Tiger IIs, T-26s, Panzerjäger Is and E-100 under
  `log LogWallHoleDamage Verbose`. All 11 logged hits on Pak40 and Flak88 were direct, at full calibre radius (52 cm for
  45 mm, 97 cm for 88 mm, at the then 1.1 cm per mm), and cut or widened holes; both pits reached 6 holes with breached rings and sandbag debris
  (`Saved/WallChunks/GerPits/realfire_flak88_pak40.png`, `realfire_6holes.png`). No death within the session.
- **Earlier no-hole damage explained.** In the first session Pak40 took 16 hits of about 34 damage, 3 a second, all
  logged `radius=0 direct=1`: machine-gun-class fire under `MinCalibreMm` 20, which makes no hole by design. Hitscan
  weapons (`UWeaponState::FluxDamageHitActor_DidActorDie`) pass no damage causer and are skipped as well.
- **Test recipe:** pits spawned in PIE are player-owned, and `ChangeOwningPlayer` at runtime does not redo their
  collision, so the player's tanks never fire at them. Place them in the editor level with `OwningPlayer = 2` before PIE.
- **Open:**
  - `UPitDefenseComponent` adds `PitWeaponHitCollider`, a 5 x 5 x 3.5 m box over the gun and crew, from just above the
    pit mesh up, that blocks projectiles. A hit on it lies above the mesh bounds; `ApplyHit` clamps it to the bounds
    top, so on the large pits such a hole would sit over the gun in the air. Not seen in the real-fire test (flat tank
    fire at the rim aim points hit the ring), but arcing or high fire could hit it. A fix would trace along the shot
    onto the pit mesh (complex) and skip the hole when nothing is hit. **Fixed 2026-11-12** by the hole guard (see
    "Remaining weapon pits").
  - **Cursor (2026-11-12):** the collider also blocks `ECC_Visibility`. The crew and gun meshes have no collision, so
    before this the cursor passed through the gun to the ground. Hovering a pit's gun showed no attack marker, and only
    the sandbags did (seen on the 53K pits).
    - Hovering or clicking the gun now resolves to the pit.
    - Check (DebugGame, `Tools/WallChunks/Pits2/lead_gun_hover_test.py`): 6/6 cursor-angle traces at the gun hit the
      pit on 53K, 53K Sector, Ger Pak40 and B4.
    - Side effects: a cursor location over a pit's gun is now the top of the box, not the pit floor. A Visibility
      ground trace from above (impact decals) stops on the box.
  - Pack-up / unpack restore the cached materials; the holes come back on the next hit (the swap is re-checked per hole).

## Barracks and cooling towers (A + B, 2026-11-10)

`Rus_Building_Barracks`, `Rus_Building_CoolingTowers` and its child `_Soviet` (`BuildingExpansions/RusBuildings/`) have
procedural holes on one shader each, as the user asked: the barracks shader (slot 0) and the cooling-tower shader
(slot 0). Sandbags and the KV-1E turret head keep their materials (`None` in `DamagedMaterials`). Agent brief:
`Tools/WallChunks/BARRACKS_COOLING_AGENT_BRIEF.md`.

- **Component** `WallHoleDamage` (own on the barracks, on the cooling-tower parent; the Soviet child overrides
  `DamagedMaterials` and `DebrisMeshes` on the inherited component): `BuildingMeshComponent`, `NoGrid`, outset 0,
  0.85 cm per mm, `AreaPerDebrisPiece` 3600 / max 5, `bCollapseIntoChunksOnDeath = true`.
- **Materials:** new masters `M_MasterPropMaterial_WallHoles` (source already masked, its mask kept; PS 423 vs 305) and
  `CoolingTowersMeshes/Materials/M_CoolingTowers_WallHoles` (PS 465 vs 347); two-sided NoGrid instances
  `RusBuildings/Materials/Holes/MI_SM_Rus_Barrack_Barrack_WallHoles`,
  `CoolingTowersMeshes/Materials/Holes/MI_SM_Rus_IndustrialCooling_M_CoolingTowers_WallHoles` and
  `..._MI_CoolingTowers_Soviet_WallHoles` (+ `_Parent`). Debris 8 pieces per look.
- **Library gap:** `M_CoolingTowers` feeds BaseColor and Roughness from a `BreakMaterialAttributes` node;
  `make_wall_holes_material.py` relinks by the first output, so Roughness got BaseColor. Fixed by hand on the new
  master; the library does not detect this.
- **Graphs:** geometry collections removed; the barracks' 50 % / 100 % and the towers' At66 / At33 / 100 %
  `SetStaticMesh` swaps removed (effects kept). Both had `BP_InitBuildingExp` `NewBuildingMesh = SM_RusBunker_MG`
  (copy-paste bug: a constructed building became the MG bunker); now their own meshes. The construction mesh pin is
  still `SM_BXP_37mm_Construction` on both (not changed).
- **Deaths:**
  - Barracks: unchanged `DestroyAndSpawnActors` (scavenge parts, `BP_Obstacle_RusBarracks_Destroyed`, explosion,
    destroy after 1 s); the hole debris flies from the collapse.
  - Cooling towers (user: vertical sink with plenty of smoke): `VerticalDestruction` 1300 cm over 8 s with tilt,
    `NS_DestructionSmoke_Large` x1.5 as CollapseFX, two `NS_DestructionSmoke` x1.3 and two
    `NS_RTSDebrisExplosion_Huge` (ground smoke, x2.5) over the footprint, the old explosion and collapse cue; the barrel
    scavenge spawn now runs from `BP_OnVerticalDestructionComplete` (offset z +1300). The Soviet child inherits it.
- **Aim points** (construction scripts): barracks (+-430, 0, 200) / (0, +-260, 200); towers (0, -450, 300),
  (0, 250, 300), (+-380, -100, 900).
- **PIE** (`UT_VehicleObstacle`): debug hits on both; the map's enemy wave cut real holes in the barracks and the Soviet
  tower; the new tower death sank in a dust cloud covering the footprint. Pictures in `Saved/WallChunks/Barracks/` and
  `Saved/WallChunks/CoolingTowers/` (`parent_holes.png`, `death_sink_smoke_1.png`).
- **Open:**
  - The barracks' thin hut shell merges into one 4-5 m breach at an end once the 6 slots are full (seen with test
    health raised to 400 000; at 4000 it should die sooner).
  - The Soviet tower's `Bp_OnHealthChanged` resets slot 0 to `MI_CoolingTowers_Soviet` at each health level, which hides
    the holes until the next hole-making hit.
  - `SetMeshToBuildingMesh` resets every slot to the mesh's own materials after construction, so built towers lose
    their BP material override (older behaviour).

## Wire fence and electricity pylons (A + B, deaths unchanged, 2026-11-10)

`BP_Industrial_Dest_FenceWire`, `BP_Electricity_GroundPole1` and `BP_Electricity_SinglePole1`–`3`. Holes only:
`bCollapseIntoChunksOnDeath = false`, and each Blueprint keeps its own death.
- The fence keeps `CollapseMeshWithSwapping` to a random destroyed mesh.
- The pylons keep `CollapseMesh` into their geometry collection, then the destroyed-mesh swap in `BP_OnMeshCollapsed`.

**Death keeps its look.** Each `BP_OnUnitDies` now starts with `SetMaterial(<mesh>, 0, None)`. The override the
holes set is cleared, so slot 0 falls back to the mesh's own material. Without it, the destroyed mesh the Blueprint
swaps to would inherit the masked holes material. `EmptyOverrideMaterials` is not Blueprint-callable.

| Blueprint | Mesh component | Instance (`Industrial/Holes`) | Grid |
|---|---|---|---|
| FenceWire | `StaticMesh` (`SM_RTS_Fence_Wire_1`) | `MI_SM_RTS_Fence_Wire_1_Fence_WallHoles` | AlongY |
| GroundPole1, SinglePole1 | `StaticMesh1` (`SM_Electric_trellis_1`) | `MI_SM_Electric_trellis_1_WallHoles` | NoGrid |
| SinglePole2 / 3 | `StaticMesh1` (`SM_Electric_trellis_2` / `_3`) | `MI_SM_Electric_trellis_2` / `_3_WallHoles` | NoGrid |

- **Fence master** (`M_Fence_WallHoles`, next to `M_Fence`). `M_Fence` is already masked: the chain link is the
  base-colour alpha with clip 0.3333. The copy multiplies the hole visibility into that alpha and keeps the 0.3333
  clip. Built by `merged_fence_master()` in `Saved/FarmBuildings/holes/pole_holes_build.py`. PS 449 against 331.
- **Trellis masters** (`M_Electric_trellis_<n>_WallHoles`). Built by the library; the instances are two-sided. PS 445
  against 327.
- **Debris:** 8 pieces per source mesh in `Industrial/Holes/Debris`, cut from the props' own geometry with the
  original UVs.
  - Built by `D:/Blender/BlenderProjects/BlenderTanks/IndustrialDebris/build_industrial_debris.py`. The source FBX
    exports are in `Saved/FarmBuildings/holes/export`; import scale is 1.
  - Fence: chain-link shards, post and rail pieces.
  - Pylons: braces, a leg segment, X, K and leg joints, kinked bars.
  - The pylon members are 1–2 cm slivers, so the pieces are thin edge-on.
- **Aim points:** unchanged, the C++ default of 1 m at the actor centre.
- **Checked in PIE:**
  - Debug hits cut holes in all five.
  - The chain link stays intact around a fence hole, and pylon members show cut ends.
  - Debris flew from both.
  - On death, the fence swapped to its destroyed mesh with `MI_Fence`, and the pylon ran its geometry collection.
    Both reset to their own material first.

## Refinery buildings, main concrete only (A + B, 2026-11-10)

`Rus_Zone_Refinery1..4` (`BuildingExpansions/RusBuildings/`, building expansions) have holes on their main concrete
only: the slot each Blueprint overrides with Russian bunker concrete. Every other slot (industry atlas, metal, red
paint) keeps its material and gets no holes. One agent per Blueprint (`Tools/WallChunks/REFINERY_AGENT_BRIEF.md`).

- **Component** `WallHoleDamage` on each Blueprint: `BuildingMeshComponent`, `NoGrid`, outset 0,
  `HoleRadiusPerCalibreMm` 0.85, `AreaPerDebrisPiece` 3600 / max 5, `bCollapseIntoChunksOnDeath = false` (their own
  explosions + `VerticalDestruction` death stays). Debris: `SM_Wall_14_Chunks_Debris_0..7`.
- **Materials** (shared, `RusBuildings/Refinery/Holes/`, two-sided, PS 437 vs 319):
  `MI_Refinery_RusBunkerConcrete_WallHoles` and `MI_Refinery_SovietConcrete_WallHoles` (+ `_Parent`), both on
  `M_RusBunker_Concrete_WallHoles`.

| Blueprint | Mesh | Holes slot | Concrete share of faces | Result |
|---|---|---|---|---|
| Refinery1 | `SM_Steel_refinery_09` | 4, `MI_SovietConcrete` | 66 % | Works on the west, south and north faces since the collision was rebuilt (below). The east face is recessed under a roof, and convex hulls fill that space, so holes there still miss. |
| Refinery2 | `SM_Steel_refinery_08` | 2, `M_RusBunker_Concrete` | 89 % | Works. The -Y side is covered by panels in front of the concrete. |
| Refinery3 | `SM_Steel_refinery_07` | 2, `M_RusBunker_Concrete` | 91 % | Works. Aim points moved onto the concrete in the construction script: (-450,-100,250), (300,400,300), (0,-300,800), (0,-500,1200). |
| Refinery4 | `SM_Steel_refinery_03` | 2, `M_RusBunker_Concrete` | slot 2 is 42 thin posts | A hit severs a post. The real concrete surface is slot 3, `M_Concrete`, which uses material attributes: the library refuses it. |

- **Refinery1 collision rebuilt** (2026-11-10, user's pick over a C++ surface trace). The old 19 auto convex hulls sat
  0.4-4 m outside the concrete. `SM_Steel_refinery_09` now has 64 hulls (`StaticMeshEditorSubsystem.set_convex_decomposition_collisions(mesh, 64, 32, 1000000)`;
  higher precision, 8M, was worse). Still simple-as-complex. Gap from collision to the visible concrete along shots,
  median (share within 30 cm), old -> new: west 200 cm (2 %) -> 27 cm (61 %), south 99 (13 %) -> 30 (51 %),
  north 51 (21 %) -> 34 (42 %), east 524 (4 %) -> 251 (20 %). The east wall is recessed 14-20 m under an overhang;
  convex hulls can't follow that. Measured with `Tools/WallChunks/Refinery/collision_gap.py` (rays vs render
  triangles, system Python + numpy) and verified headless with `refinery1_headless_test.py`: 3 collision-hit shots
  on the west face cut visible holes (`Saved/WallChunks/Refinery/Refinery1/headless_west_close.png`), where the same
  test showed nothing before. Holes there are a little smaller than elsewhere (the hole centre is 20-30 cm in front
  of the face). Units now also collide closer to the visible building; maps with a baked navmesh around this mesh
  (`EnemyBaseLvlInstances`, the IndustrialZone `Assembly` demo map) may want a navmesh rebuild.
- **Repair** works on all four: 0 holes and every slot back on its pre-hit material at 100 %. These buildings are so
  large that holes only start closing above about 94-98 % health (the area cap is far from reached).
- **Found, not fixed:**
  - All four call `BP_InitBuildingExp` with `NewBuildingMesh = SM_RusBunker_MG` (construction mesh
    `SM_BXP_37mm_Construction`): a copy-paste leftover. Finishing construction or cancelling a pack-up would turn the
    refinery into the MG bunker mesh. Placed or spawned refineries are not affected.
  - Refinery2's slot 0 is overridden with the engine debug material `VertexColorViewMode_RedOnly`.
  - Refinery1, 2 and 4 keep the C++ default aim points (around the centre, 1 m up); proposed points are in the agents'
    reports. Refinery4: when all 6 slots are used, a merged hole can sit between posts and make a severed post whole.

## PostApo ruins (A + B, deaths kept, 2026-11-11)

Seven `ADestructableEnvActor` ruins in `DestructableEnvActor/PostApo/`: `BP_Dest_PostApo_Nuclear`, `_Construction`,
`_HighRise1`, `_HighRise2`, `_DestroyedChimney`, `_Crane` and `_Crane2_Damaged`. Hits arrive through
`ADestructableEnvActor::TakeDamage`; no C++ change. Agent brief for the modelling work:
`Tools/WallChunks/POSTAPO_AGENT_BRIEF.md`.

- **Component** `WallHoleDamage` on each Blueprint (no shared parent): `StaticMesh`, `NoGrid`, `AreaPerDebrisPiece`
  3600 / max 5, `bCollapseIntoChunksOnDeath = false`, collapse cue / attenuation / concurrency as the PostApo fences.
  - Concrete ruins (Nuclear, Construction, HighRise1/2, Chimney): 1.1 cm per mm (the tower value; these are 10-20 m
    tall), max 220 cm, outset 0.
  - `Crane`: 0.5 cm per mm, max 60 cm, outset 0. The mast is a 40 cm lattice, so a hit cuts it through and the part
    above hangs in the air. Shallow near-face bites (outset 0.5, max 40) were tried and barely showed; the user chose
    cutting through.
  - `Crane2_Damaged`: 0.85 cm per mm; holes on the scorch slot and the container slot, glass (slot 2) untouched.
- **Materials** in `PostApo/Holes/`, NoGrid and two-sided, so one instance serves every mesh:
  `MI_PostApo_ScorchAtlas_WallHoles` on the existing `M_ScorchAtlas_WallHoles` (PS 421 vs 303) and
  `MI_PostApo_ContainerBlue_WallHoles` on `M_container_blue_WallHoles` (423 vs 304).
- **Death:** each `BP_OnUnitDies` now starts with `CollapseIntoPieces(false)`, then runs its own `VerticalDestruction`,
  explosions and smoke unchanged. What is left of the surface flies off while the ruin sinks.
- **Aim points** were the C++ default cluster 1 m up at the centre, so every shell hit the base. Each construction script
  now sets them right after the parent construction script. They come from `Saved/PostApoHoles/aim.py`: the middle of
  complex-trace entry hits at 1.5 / 3.5 / 6 / 9 m, plus two side points on the wide ruins. Example: HighRise1 (47,0,150),
  (47,0,400), (2,0,700), (±200,0,300).
- **Collision.** Shells trace simple collision, and most of these meshes had one auto convex hull wrapped round the
  whole ruin. Measured with `Saved/PostApoHoles/gap.py` (horizontal rays, simple vs complex hit), share within 30 cm of
  the visible surface, 1 hull -> 64 auto hulls (`set_convex_decomposition_collisions(mesh, 64, 32, 1000000)`):
  Nuclear 10 -> 96 %, Chimney 43 -> 96 %, Crane 81 -> 95 %, HighRise1 84 -> 94 %, HighRise2 78 -> 86 %,
  Construction 36 -> 42 %, `SM_Scorch_Crane_Destroyed` 30 -> 70 %. Those two now use agent-fitted boxes, built in
  Blender from the render triangles and applied with `Saved/PostApoHoles/apply_collision.py`:
  - Construction: 35 axis-aligned boxes, one per slab, column and cross wall. 100 % within 30 cm, no rays blocked
    on air.
  - Scorch crane: 58 oriented boxes. 98 % on the gap.py rays, and 87 % on a denser sample the fit never saw. The
    cables and the flat plates on the ground have no collision.
  Units now also collide closer to the visible ruins; maps with a baked navmesh around them may want a rebuild.
- **Debris:** 8 pieces per ruin in `PostApo/Holes/Debris/`, cut in Blender from each mesh's own geometry by two agents
  (`D:/Blender/BlenderProjects/BlenderTanks/PostApoDebris/build_concrete_debris.py` and `build_crane_debris.py`).
  Imported at scale 1 with `Saved/PostApoHoles/debris_import.py`, using the hole instances (they carry the Niagara flag).
  - Concrete: facade, slab and shell chunks, 20-84 tris each; two pieces per set have a re-bar stub. Cut faces use
    the atlas rubble tile at at least 0.12 UV/m, because the buildings' own density smeared to grey.
  - Highrise crane: lattice chords, X straps, a cab shard.
  - Scorch crane: boom chords, joints and a track chunk, plus 2 container shards that use the container instance.
- **Headless check** (`Tools/WallChunks/PostApo/postapo_headless_test.py`, throwaway DebugGame editor on
  `RTS_ToCopySmall`): collision-hit debug shots at every aim point cut 3-5 holes per ruin and swapped the slots. A forced
  death of HighRise2 threw the pieces while it sank. Pictures are in `Saved/WallChunks/PostApo/`. Test notes: the map has
  no owner to reveal the ruins, so the script runs `ShowFlag.PostProcessMaterial 0` (fog of war). Shoot and view from +Y,
  the sunlit side. Frames taken more than about 40 s into PIE went black on this map.

## PostApo power stations (holes + full sink + own rubble, 2026-12-24)

All ten stations in `DestructableEnvActor/PostApo/`: `BP_Dest_PostApo_MasterPwrStation1` and `_PwrStation2..10`. Stations 2-6, 8 and 9
inherit from the master; 7 and 10 stand alone, so an event-graph change has to be made in three Blueprints. Berlin and Co-op Berlin
place 1, 3, 5, 7 and 9. No C++ change. Checked headless only: never seen in play and never rendered.

- **Component** `WallHoleDamage` on the master, 7 and 10 (children override the values): `StaticMesh`, `NoGrid`, 3600 cm2 per piece / max 5.
  Yards 0.6 cm per mm, max 90 cm; lattice pylons (1, 3, 10) 0.5 cm per mm, max 70 cm.
- **Materials** in `PostApo/Holes/`: `MI_PwrStation_Metal_WallHoles`, `MI_PwrStation_Metal4_WallHoles`. Pads and concrete posts get no holes.
- **Death:** `CollapseIntoPieces(false)`, then `VerticalDestruction` with `bDestroyPostVerticalCollapse` on. `Delta Z` is now the full height plus
  the rise from the tilt (430-2530 cm; it was 150-500), over `Collapse Time` (4-6 s). Tilt 2-6 degrees (was 8-25), yaw 0-4 (was -40..20),
  so the sinking station still matches its rubble.
- **Rubble:** `VerticalCollapseRemnantClass` = `PostApo/PwrStationRubble/BP_PwrStation_Rubble_001..010`: one mesh each (2,000-8,800 triangles, 3 LODs),
  no collision, no navigation, one dust puff. The remnant only spawns while `bDestroyPostVerticalCollapse` is true.
- **Collision:** the 4 convex hulls per mesh are replaced by 19-64 fitted boxes. The first box or two (z -60..25) are ground plates that keep
  the yard closed for navigation, as the old hulls did; the total blocked area is within about 10 % of the old one. On station 1 it shifted: about 110 m2 newly blocked, 104 m2 newly open. Lattice counts as solid.
- **Aim points:** 4-6 per station on machines and legs, class defaults.
- **Debris:** `SM_PwrLattice_Debris_0..7` (1, 3, 10) and `SM_PwrYard_Debris_0..7` (the rest).
- **Scripts:** `Saved/PwrStations/` (`table.py` holds the per-station values, `do_wire.py` is re-runnable, `do_verify.py` reads everything back);
  Blender: `D:/Blender/BlenderProjects/BlenderTanks/PowerStationRubble/`.

## Garrison PostApo highrises (A + B, death kept, 2026-11-11)

`Garrison_PostApo_HighriseLarge1` / `_HighriseLarge2` / `_LargeHorizontal` (`GarrisonableBuildings/PostApoNuclear/`).
Hits arrive through `AGarrisonableBuilding::ForwardDamageToWallHoles` (see "A + B on the garrison bunkers"); no C++.

| Blueprint | Mesh (`Meshes/Civilian/AbandonnedNuclear/`) | BP mesh scale | Debris |
|---|---|---|---|
| HighriseLarge1 | `SM_DestroyedHighrise_Large_2` | 1.4 | `SM_GarrisonHighrise_Debris_0..7` |
| HighriseLarge2 | `SM_DestroyedHighrise_Large_1` | 1.4 | same |
| LargeHorizontal | `SM_DestroyedHighrise_HorizontalLarge_1` | 2.5 | `SM_GarrisonHorizontal_Debris_0..7` |

- **Mesh scale.** Every hole length and area setting is in mesh units, so a uniformly scaled `StaticMesh` makes holes
  and debris S times bigger in the world. Settings are the world targets divided by S (areas by S²). World targets:
  1.2 cm radius per mm calibre (75 mm -> 90 cm), max 3 m, min 15 cm, 5.5 per sqrt damage, one piece per 0.36 m², at
  most 5. So `HoleRadiusPerCalibreMm` 0.857 / 0.48, `MaxHoleRadius` 214 / 120, `AreaPerDebrisPiece` 1837 / 576.
  Level instances scaled further get bigger holes too.
- **Component** `WallHoleDamage`: `StaticMesh`, `NoGrid`, `HoleCentreOutsetShare` 0, `bCollapseIntoChunksOnDeath`
  false; the death stays the Blueprint's `VerticalDestruction` sink. No graph removals were needed (no geometry
  collection, mesh or material swaps).
- **Material:** one slot, `M_ScorchAtlas`. `PostApoNuclear/Holes/MI_GarrisonPostApo_ScorchAtlas_WallHoles` on the
  existing `M_ScorchAtlas_WallHoles`, NoGrid, two-sided (the ruins are open shells). PS 421 vs 303.
- **Collision.** Shells trace simple collision, and each mesh had one convex hull standing 0.7-3 m in front of most
  facades (balconies, wings, open floors), so holes would have centred in air. Now 64 auto hulls
  (`set_convex_decomposition_collisions(mesh, 64, 32, 1000000)`); rays landing within 30 mesh-cm of the render surface:
  Large_2 59 -> 77 %, Large_1 28 -> 68 %, Horizontal 43 -> 77 % (`Saved/PostApoGarrisonHoles/gap.py`; 128 hulls
  only added ~5 points). The concave hulls can change the navmesh around placed instances: rebuild nav on maps that
  use them.
- **Debris:** cut in Blender from the meshes' own facades (window corners, slabs, slab edges with re-bar, corner
  chunks), original UVs on outer faces, broken concrete from the atlas on cut faces. Scripts:
  `D:/Blender/BlenderProjects/BlenderTanks/PostApoGarrisonDebris/build_setA_garrison_highrise_debris.py` and
  `build_setB_horizontal_debris.py`; FBX in `Saved/PostApoGarrisonHoles/debris_out/`, imported at scale 1 with the
  holes MI. The horizontal block is a thin open shell (8 cm facade), so its pieces were thickened to 9-15 cm.
- **Aim points** (construction script, after the parent call): highrises (0,0,200), (200,-150,600), (-200,150,1000),
  (0,0,1400); horizontal (0,0,250), (-1200,0,500), (1200,0,750), (0,0,1000). The C++ default of 1 m put every shell on
  the ground floor of a 23 m block.
- **Scripts:** `Saved/PostApoGarrisonHoles/` (`add_components.py`, `aim_points.py`, `import_debris.py`, `gap.py`).
- **Not tested in PIE** yet (the user tests).

## Remaining weapon pits (A + B, 2026-11-12)

The last ten pit expansions got the procedural holes, so every weapon pit now has them. There are 22 in all: the 8 German
and 4 Soviet pits done earlier, plus these 10. Agent brief: `Tools/WallChunks/PIT2_AGENT_BRIEF.md`; scripts: `Tools/WallChunks/Pits2/`.
No C++ change.

- **Shared:** `/Game/SandBagPack/Materials/Holes/MI_RusPit_SandBag_01_WallHoles`, a NoGrid two-sided copy of the 53K
  instance on `MM_Rus_SandBag_01_WallHoles`, serves every Soviet sandbag slot. Note: `Content/.gitignore` ignores
  `SandBagPack`, the same as the master and `MI_Rus_SandBag_01`. TwinMG42 uses the German `GerPits/Meshes/Holes` set.
- **Settings:** NoGrid, 0.85 cm per mm, max 220.
  - Soviet pits: debris `SM_Rus_SandBag_Debris_0..7`, `AreaPerDebrisPiece` 4500 / max 12.
  - TwinMG42: debris `SM_GerPit_Debris_0..7`, 3600 / 5.
  - `bCollapseIntoChunksOnDeath`: false on TwinMG42, BS3 and the mortar pit (they sink); true on the six B4/ML20 pits
    since 2026-11-12, when their wreck death was fixed (see "Pit deaths" below). Captured B4 inherits true.
- **Single-mesh pits:** the component is on `BuildingMeshComponent`.

  | Blueprint | Mesh | DamagedMaterials | Collision |
  |---|---|---|---|
  | `Ger_BXP_GerPit_TwinMG42` | `SM_GerPit_TwinMG42_Sandbags` | Ger sandbag, Ger ammo | trimesh (unchanged) |
  | `Rus_BXP_BS3Pit` | `SM_BS3Pit` | RusPit | **7 hulls → complex-as-simple** |
  | `Rus_BXP_120MortarPit` | `SM_Rus120MortarPit` | RusPit | trimesh (unchanged) |
  | `Rus_BXP_B4HowitzerSteppedSquarePit` | `SM_B4Pit_SteppedSquare` | RusPit | trimesh (unchanged) |
  | `Rus_BXP_ML20TwinShouldersPit` | `SM_ML20Pit_TwinShoulders` | RusPit | 13 hulls kept |

  - **BS3 collision:** 43 % of rays hit within 30 cm of the bags, and 76 rays were blocked above them. V-HACD gave
    no better hulls. Backup: `Saved/WallChunks/Pits2/agentA_SM_BS3Pit_collision_backup.txt`.
  - **ML20 Twin Shoulders:** 98 % within 30 cm.
- **Two-mesh pits:** `Rus_BXP_B4HowitzerPit` and its child `Ger_BXP_CapturedB4Pit`, `Rus_BXP_ML20Pit`,
  `Rus_BXP_B4HowitzerConcretePit` and `Rus_BXP_ML20ConcretePit` keep their bags in a separate `Sandbags` component (same
  transform) next to the concrete/earth emplacement.
  - **Component:** `WallMeshComponentName = Sandbags`, `DamagedMaterials = [RusPit]`. The emplacement gets no holes.
  - **Collision on `Sandbags`:** it was `NoCollision`. It is now QueryOnly, ignores every channel and doesn't affect
    navigation.
  - **Trace responses:** a BeginPlay arm after `BP_InitBuildingExp` copies the owner-dependent `TraceEnemy` /
    `TracePlayer` responses from `BuildingMeshComponent`, so only enemy fire hits the bags. That is the same moment C++
    sets up the main mesh, so pits built in game are covered too.
  - **Collision on the meshes:** `SM_B4Pit_Sandbags` went from 1 default hull to complex-as-simple. Backup:
    `Saved/WallChunks/Pits2/SM_B4Pit_Sandbags_collision_backup.txt`. The mesh is shared with ML20Pit and
    `BP_Obstacle_B4Pit_Destroyed`, whose Sandbags stay NoCollision. `SM_B4ConcretePit_Sandbags` was already trimesh.
  - **CapturedB4Pit:** it had its own Sandbags override on NoCollision; it is fixed. It also has two PitDefense
    components.
- **Aim points** were the class defaults in the pit centre. Each construction script now sets 3-4 points on the bag
  ring at wall height, for example:
  - TwinMG42: (110,0,55), (-180,0,45), (190,±420,45);
  - B4/ML20 standard: (±480,±480,175), on the 47 cm bag band (r 630-716, z 147-195) on top of the concrete ring;
  - concrete pits: (750,0,50), (0,750,50), (300,-750,50), (-750,450,50).
- **Checks** (throwaway Development editor, `UT_VehicleObstacle`, enemy-owned pits, real tank fire):
  - **Debug hits:** 37-105 mm hits cut holes and swapped the material on all ten.
  - **Pictures:** `Saved/WallChunks/Pits2/<pit>/`, for example `BS3/agentA_debug_close.png`,
    `Mortar120/agentA_realfire_4.png` and `B4HowitzerPit/run4/real_fire_4_crop.png`.
  - **Own gun:** the B4/ML20 concrete pits fired 28 shells without hitting their own bags. The shells leave at z 520+;
    the bags top out at 87.
  - **Real fire, B4 standard:** 110 hits, 35 on or near the bags, 14 visible holes.
  - **Real fire, B4 concrete:** 33 hits, 26 near, 19 visible holes.
  - **Real fire, ML20 concrete:** 110 hits, 4 visible holes, because almost all fire was 30 mm flak at about 0.2 HP,
    which leaves the health-based hole budget empty.
- **Phantom holes (fixed 2026-11-12, C++ guard):** `FWeaponTargetingData` cycles through all four aim points
  whatever side the shooter is on, so about half the shells aim across the pit. They burst on the gun, the crew or
  `PitWeaponHitCollider` in the middle.
  - `ApplyHit` clamps the hit to the target mesh's bounds, and a big pit's bounds include its interior. Such a burst
    used to take a hole slot and throw debris in mid-pit without cutting any bags. In the B4 standard run 57 of 110
    hits were of this kind.
  - **The guard:** `ApplyHit` now asks `GetDoesHoleTouchWallMesh` first. It overlap-tests the hole sphere against the
    wall mesh's body: simple shapes, then complex.
    - A sphere clear of the mesh cuts nothing, throws no debris and takes no slot. The damage still applies, and
      `RTS_WALL_HOLES skip` is logged at Verbose.
    - A mesh without query collision keeps the old behaviour.
    - Applies to every `UWallHoleDamageComponent` user, not only pits.
  - **Checked** (throwaway DebugGame editor):
    - B4 standard: 4 debug hits on the bags cut holes; 4 mid-pit 30 mm bursts were skipped (holes stayed at 4); under
      real fire 20 hits were skipped and the near ring still breached (`Pits2/B4HowitzerPit/guard/real_fire_2.png`).
    - All 20 surface debug hits still cut on `Rus_Wall_Concrete_Long_Holes`, `Rus_BXP_GuardTower`,
      `BP_Scorch_Dest_DeadTree`, `Rus_BXP_53KPit` and `Ger_BXP_GerPit_Pak40` (`Tools/WallChunks/Pits2/lead_guard_walls_test.py`).
  - **Still open:** the aim-point choice ignores the shooter's side, so half the shells on big pits still spend their
    hit on the gun instead of the near wall.
- **Bugs found here, fixed the same day:** see "Pit deaths (fixed 2026-11-12)".

## Pit deaths (fixed 2026-11-12)

Two bugs from the pit rollout above. The user picked the behaviour.

- **Rule (C++, `ABuildingExpansion::UnitDies`):** for a pit with `UPitDefenseComponent`, the Blueprint decides.
  - **Implements `BP_OnUnitDies`** (`GetHasBlueprintDeath`, i.e. `IsFunctionImplementedInScript`): the wreck replaces
    the sink. `UPitDefenseComponent::HandlePitDeathWithoutSink` plays the crew deaths, sandbag explosion and scorch
    decals and disables the weapon-hit collider. Then `BP_OnUnitDies` runs `DestroyAndSpawnActors`: the wreck obstacle
    and destroyed gun appear and the pit is destroyed after 1 s.
  - **Doesn't implement it:** the `HandlePitDeath` sink, as before.
  - **Why not sink, then wreck:** `FRTS_Collapse` spawns at the owner's current location, so after the 3.5 m sink the
    wreck would land underground. A pit with no `PitDefense` still just calls `BP_OnUnitDies`.
- **Wreck pits:** B4 standard, Stepped Square and Concrete, ML20 standard, Concrete and Twin Shoulders, and Captured B4
  (it inherits the B4 standard graph).
  - `WallHoleDamage.bCollapseIntoChunksOnDeath = true` on all six; Captured inherits it. The bags now fly as chunks,
    as on the 53K pits.
  - Captured B4 had a duplicate `PitDefense1` with the same defaults as the inherited `PitDefense`. It is removed:
    `FindComponentByClass` only ever handled one, and the second collider survived the death.
- **Sink pits:**
  - **Dead graphs removed:** 53K, 53K Sector, Ampulomet, DShK, BS3 and Assembly Yard had `BP_OnUnitDies` graphs that
    spawned nothing (an explosion and a destroy at 1 s). The graphs never ran. They are deleted, so "implements
    `BP_OnUnitDies`" means "has a wreck to spawn", and these pits keep sinking.
  - **Unchanged:** the German pits (no graph).
- **Mortar pit:** `Rus_BXP_120MortarPit` got a `PitDefense` component, the sink. Its crew has `GunPitCrewComponent`,
  so the crew death montages play. It also gets the weapon-hit collider over the crew. `bCollapseIntoChunksOnDeath`
  stays false.
- **Test:** `Tools/WallChunks/Pits2/pitdeath_test.py` (run with `pitdeath_run_headless.sh`, throwaway DebugGame editor)
  kills all 23 PitDefense pits in PIE on `UT_VehicleObstacle` (yaw 30°) and checks the outcome per pit (21 before the
  German Flak88/Mortar fix below).
  - **Result:** 21/21 PASS in each of the last three runs (logs `Saved/WallChunks/Pits2/pitdeath_run4..6.log`).
  - **Verdicts fail on:** a pit still alive at 12 s; a sink pit that never sank; a wreck pit that sank; wrong wreck
    classes; a wreck offset from the pit's XY, Z or yaw; a collider not NoCollision while the dead pit is still there.
  - **Sink pits:** they sink about 100 cm in 0.5 s, are gone after the sink and spawn no wreck.
  - **Wreck pits:** they don't sink. Both wreck actors sit at the pit's XY, Z and yaw (offset 0); the pit is gone by
    2-4.5 s. The bags throw 20-71 chunks (`RTS_WALL_HOLES collapse ... threw=`).
  - **Overlap:** the wreck spawns once its class has loaded, and the pit is destroyed 1 s after that. For about 1 s
    the pit mesh (bags already thrown) and the wreck overlap, under the explosion.
- **Weapon-hit collider fix:**
  - **Bug:** on the old code the collider read QueryOnly again 0.5 s after death in 2 of 3 runs, on sink and wreck
    pits alike, although `HandlePitDeath` had switched it off.
  - **Fix:** `RefreshWeaponHitCollider` now returns once the death has started. In 3 of 3 runs the collider reads
    NoCollision at every check.
  - **Cause, likely but unconfirmed:** the only code that sets QueryOnly is `RefreshWeaponHitCollider`, reached from
    BeginPlay and `OnBxpConstructed` (`OnFinishedExpansionConstruction`). The test pits die 12 s into PIE, perhaps
    before their construction timer ends. If so, a pit that dies while still under construction also gets
    `OnFinishedExpansionConstruction` (turrets re-engage, mesh swap); that is not fixed.
- **`Ger_BXP_GerPit_Flak88` and `Ger_BXP_GerPit_Mortar`:** they never died. Like the Soviet mortar pit, they had no
  PitDefense and no `BP_OnUnitDies`, and at 0 HP they stayed. Both now have a `PitDefense` component and sink; their
  turrets have `GunPitCrewComponent`. The test checks them as sink pits: 23/23 PASS (`pitdeath_run7.log`).
- **Shared editor:** its Development DLL predates this C++ change, so PIE there still sinks the wreck pits until it is
  rebuilt.

## Brandenburg Gate ruin (A + B, 2026-11-12)

`Environment/Landmarks/BrandenburgGate/BP_BrandenburgGateRuin` is the war-damaged gate as a destructible environment actor.
The user asked for: the procedural damage shader, 10 000 health, 20 damage reduction, and on death a vertical
destruction with a lot of smoke. It is a copy of `BP_Dest_PostApo_HighRise1`, so it keeps that Blueprint's parent calls,
`SetupComponentCollisions` and `CollapseIntoPieces(false)`; the rest is new. Scripts:
`Tools/Landmarks/ue_brandenburg_gate_destructible.py` (materials, debris, the Blueprint copy and its components) and
`Tools/Landmarks/gate_headless_test.py`. The graphs were edited through UECP and are described here.

- **Materials.** `M_BG_Sandstone_Procedural_WallHoles` is the masked copy of the gate's sandstone master, which is itself
  a copy of the Breakthrough concrete master. The two-sided NoGrid instances are `Holes/MI_BG_Sandstone_WallHoles` and
  `MI_BG_SandstoneBroken_WallHoles`, child of the first; both keep the intact instances' overrides and switches. PS 712
  against 593 intact. The master uses no custom primitive data of its own, so slots 8-34 are free for the holes.
  - Bronze (slot 2) and rebar (slot 3) get no holes.
- **Debris.** The 8 wall chunk pieces are copied as `Debris/SM_BG_Gate_Debris_0..7` in `MI_BG_SandstoneDebris_WallHoles`.
  That instance has the curvature map, baked fields and rebar off, because the chunks have no gate LightMapUV.
- **Component** `WallHoleDamage` on `StaticMesh`, as the PostApo ruins: NoGrid, outset 0, 1.1 cm per mm, max 260 cm,
  `AreaPerDebrisPiece` 3600 / max 6 per hit, up to 160 collapse pieces, `bCollapseIntoChunksOnDeath = false`.
- **Health.** The construction script sets `Health` 10 000 and `DamageReduction` 20; the class defaults match. The
  reduction is flat per hit (`ADestructableEnvActor::TakeDamage`), so hits of 20 or less do nothing.
- **Aim points** (mesh space, front +Y): (-369,0,700) and (±800,0,600) on the piers, (±1475,0,500) on the outer
  columns, (0,0,1600) and (1000,0,1500) on the entablature, (±2500,0,400) on the gate houses. A point in the open centre
  arch, (0,0,700), let shots pass through and was moved.
- **Death** (`BP_OnUnitDies`):
  1. `CollapseIntoPieces(false)` throws the surface pieces.
  2. `VerticalDestruction`: sinks 2800 cm over 12 s, yaw 0-3 degrees, pitch/roll 1.5-4 degrees, and destroys the actor
     at the end, so the nav modifier and the collision go with it. CollapseFX: `NS_RTSDebrisExplosion_Huge`
     (`SetScaleColorLifetime`: size 3, lifetime 2.5, particles 8, ground offset 300, dust colour (0.85,0.78,0.68)) at
     scale (2.5,2.5,3), with `Cue_LargeBuilding_Collapse`.
  3. Three `NS_DestructionSmoke_Large` (one at the centre, x2.5; two at x ±2000, x2) and six `NS_DestructionSmoke`
     around the footprint.
  4. Three `Huge_Debris` explosions, at the centre and at x ±2200, 0.5, 2.5 and 4 s after death.
  5. `SpawnSmokeWave` at death and after 3, 6 and 9 s. Each wave puts three `NS_RTSDebrisExplosion_Huge` along the
     gate (x -2200 / 0 / 2200) with ground smoke on, size 1.8, lifetime 3, particles 6 and the dust colour. They are
     placed from `DeathTransform`, the transform stored at death, so they stay on the ground while the mesh sinks.
     Without the waves the smoke was gone by 6 s, halfway through the sink.
- **Headless check** (RTS_ToCopySmall, `Saved/BG_Gate_Check/destructible/`):
  - Health and reduction: runtime health 10 000 and reduction 20. A 15-damage hit changed nothing; a 100-damage hit
    took 80.
  - Holes: all 9 aim points hit the collision, 6 holes were open after the test hits, and the frieze holes show.
  - Death: the gate sank 7.6 m at 3 s and 22.6 m at 9 s, and was gone after 14 s. The dust cloud covers the footprint
    from 0.6 s to 11.5 s.
- **Collision gap.** The 16 UCX boxes sit up to 2.2 m in front of the stone in places (between columns, on the gate
  house fronts). Hits there make a hole sphere that may not reach the surface, so those hits show debris but no hole.
  Fitted boxes per column and wall, as on the PostApo Construction ruin, would fix it.
- **Six holes at a time.** With NoGrid, older holes merge into their nearest neighbour, capped at 260 cm. On a 65 m gate
  that means old holes far from new ones disappear.
- In Ger_Berlin the gate is still the static mesh `POI_BrandenburgGateRuin` (step_poi of the Berlin map build).

## Berlin ruin kit (A + B, 2026-11-12)

The 22 kit pieces for `Ger_Berlin` (`BP_BerlinRuin_*`, children of the graph-less `BP_BerlinRuin_Base`):
- NoGrid holes on slot 0 only;
- death by `bCollapseIntoChunksOnDeath`;
- navigation blocked by `NavArea_Null` dynamic-obstacle boxes fitted to the UCX hulls.

They are built by `Tools/BerlinMap/ruinkit/ruin_blueprints_build.py`. See `BerlinRuinKit.md` for the settings, the real
tank fire test and the weak spots.

## Rus factory A2 (A + B, no damage meshes, 2026-11-15)

`Rus_Building_Factory` (`BuildingExpansions/RusBuildings/`; A2 crane remodel applied IN PLACE on 2026-11-15 after testing
on the copy `Rus_Building_Factory_A2`, same scripts with `RUSA2_TARGET_BP`; backup of the old asset in
`Saved/Backup_RusFactory_2026-11-15`) shows damage only through procedural holes, as the user asked: no
At66 / At33 / destroyed meshes. Script: `Tools/RusFactoryA2/ue_rusfactory_a2_holes.py` (execute_uecp_script,
`allow_destructive`).

- **Component** `WallHoleDamage`: `BuildingMeshComponent`, holes on slot 0 (`MI_concrete2` slot =
  `MI_Rus_BunkerConcrete_05`) only; metal, camo nets, sandbags and the atlas trim get `None`. Grid, hole and collapse
  settings copied from `Rus_Building_Barracks` (NoGrid, outset 0, 0.85 cm per mm, 3600 / max 5,
  `bCollapseIntoChunksOnDeath = true`).
- **Material:** `FactoryA2/Holes/MI_SM_Rus_WarFactory_A2_MI_Rus_BunkerConcrete_05_WallHoles` (two-sided, NoGrid) on the
  shared `M_RusBunker_Concrete_WallHoles`, PS 438 vs 319; debris `SM_Rus_WarFactory_A2_Debris_0..7`.
- **Graph:** the 100 / 66 / 33 % `SetStaticMesh` swaps removed; `ExplosionsAt66` / `At33` run straight from the
  health switch. The unused `GeometryCollection` (GC_Rus_Bunker05) and its unconnected `CollapseMesh` removed. Death
  unchanged (`DestroyAndSpawnActors`, barrels, explosion, destroy after 1 s), plus the hole pieces flying and the crane
  machinery hiding.
- **Collision:** the original `SM_Collision_RusWarFactory` (83 tris, complex as simple). Measured in Blender against the
  visible concrete: front 70 %, back 100 %, right 90 % of rays within 30 cm (collision a few cm behind the face); the
  gate side and its corner are poor (25 % / 15 %: the collision skips the wing walls), so holes there can sit inside.
  The new crane tower has no collision.
- **Headless check** (`Tools/RusFactoryA2/rusfactory_a2_holes_headless_test.py`, throwaway DebugGame editor,
  RTS_ToCopySmall): 8 debug hits on the front, east, back and roof all struck the collision and cut holes (6 slots
  full, then merging); slot 0 swapped to the holes instance, other slots unchanged; at 60 % and 30 % health the mesh
  stays SM_Rus_WarFactory_A2 with the holes. Pictures `Saved/RusFactoryA2/Holes/` (east face holes + debris clear; the
  front face is in shadow on that map; the 30 % shot is grey, probably the At33 explosion smoke over the camera).
- **Open:** aim points still the class default; a front hit at the bastion's corner (mesh x -600) struck the
  collision ~1.5 m behind the face (no visible hole).

## Soviet air control tower (A + B, 2026-12-01)

`Rus_Building_AirControlTower` (`RusBuildings/AirControlTower/`, type `BTX_RusAirControlTower`) is a copy of
`Rus_Building_CoolingTowers` with the Shukhov tower mesh `SM_Rus_AirControlTower` (concept E; Blender source
`SovietsStuff/AirControlTower`, tools `Source/Tools/SovietAirControlTower`).

- **Holes** (`ue_act_holes.py`): slot 0 `MI_SovietConcrete` -> `Holes/MI_SM_Rus_AirControlTower_MI_SovietConcrete_WallHoles`
  (PS 438 vs 319, on the existing `M_RusBunker_Concrete_WallHoles`), slot 1 `M_ZoneIndustry_Atlas2` ->
  `..._M_ZoneIndustry_Atlas2_WallHoles` on the NEW master `M_ZoneIndustry_Atlas2_WallHoles` (PS 423 vs 304); lattice steel and
  glass get `None`. Two-sided, NoGrid; `HoleRadiusPerCalibreMm` 1.1, `MaxHoleRadius` 180; 8 debris pieces in the camo look.
  Trap: the holes library defines `HOLES = 6`; a calling script that reuses the name `HOLES` breaks `_inject` with
  "'str' object cannot be interpreted as an integer" and leaves an unsaved half master (delete it before retrying).
- **Mesh sockets** `Exp1..Exp4`, `Fire1` feed the inherited `ExplosionsAt66/33` (drum, lattice, radio hut, cab).
- **Death:** `VerticalDestruction` 2300 cm over 10 s, pitch/roll 3-7, cooling-tower smoke; the radar stops, switches to
  `PhysicsActor`, simulates and is pushed off the roof; barrels spawn at +2300 (ground) from `BP_OnVerticalDestructionComplete`.
- **Radar:** `Radar` mesh at (0, 0, 1940) turned by `RadarSpin` (RotatingMovement, 36 deg/s, updated component set on
  BeginPlay); hidden and stopped during construction.
- **Aim points:** (+-460, 0, 160), (0, 460, 160), radio hut (620, -460, 150). Not the cab or lattice: their hulls sit 1.3-2.5 m outside the visible surface, so hits there leave little or no visible hole.
- **Headless check** (`act_headless_test.py`, RTS_ToCopySmall): health 1110 (6 medium-tank shots), radar +108 deg in 3 s,
  6 holes from 6 of 7 debug hits (one aimed above the cab), both slots swapped, sink -2090 cm at 9 s, radar on the ground,
  actor gone at 14 s. Pictures `Saved/AirControlTower/`.
- **Berlin:** `ACT_Rus_Building_AirControlTower` (folder `Berlin/AirControlTower`, owner 2) at (-2753, -40438), yaw 80,
  next to `Rus_Building_AdminBunker`, outside the star ring and arms, 3.4 m from the dead-tree crowns; no nav rebuild
  (Berlin is DynamicModifiersOnly and buildings are not carved into the baked mesh). Backup before the save:
  `Saved/AirControlTower/backup/`.

## Field holes and tank breaches on the Rus concrete walls (2026-11-16)

The 9 Rus concrete walls (`Rus_Wall_Concrete_Corner`, `_CornerNoFlag` (+`_Soviet`), `_Long` (+`_Soviet`, `_Holes`),
`_LongSandBags` (+`_Soviet`), `_LongSandBagsNoFlag`) no longer use the 6-slot custom-primitive-data mask. With 6 slots,
a wall shot many times merged its oldest holes (no grid) or baked them into 1.5 m cells (grid), which read as big odd
shapes. All other users of `UWallHoleDamageComponent` keep the slot mode unchanged.

### Field mode (`MaskStorage = FieldTexture`)

- `FWallHoleField` (`WallHoleField.h`) keeps the wall face, unrolled along its centre line (`FieldSettings.
  WallPathPoints`, 2 or 3 points; empty = long axis of the bounds), as a small CPU-written BGRA8 texture, 6 cm per
  texel: R front face, G back face, B tank breach. Each texel stores `f = 1 - distance / radius` (f > 0 = gone), as the
  maximum over all holes, so there are no slots and nothing merges. 
- A shell hole is a circle on the struck face. It reaches the other face as `sqrt(R² - thickness²)` when it is wider
  than the wall is thick (20 cm concrete: almost always; 112 cm sandbag wall: only big shells).
- A hit inside an existing opening is a shell through the hole (collision has no holes): deep inside, it widens that
  hole by a quarter of its own radius (aimed fire keeps biting at its aim points); near the rim it bites its own
  circle out of the edge. A cluster of hits leaves a ragged, lobed opening, not one inflated round hole.
  Over `FieldSettings.MaxHoles` (160) the nearest hole grows instead.
- The first damage creates the texture (transient, `NAME_None`: a name unique in the component collided in the
  transient package and two walls shared one texture) and a dynamic instance per damaged slot; full repair puts the
  opaque materials back. Repair closes holes, then breaches, newest first, and rebuilds the field.
- Removed area, the health cap and the collapse sampling read the field, so overlaps are not counted twice.
- Materials: `Tools/WallChunks/make_wall_field_holes_material.py` builds `M_RusBunker_Concrete_WallHolesField` and
  `MM_Rus_SandBag_01_WallHolesField` from the opaque masters, and `<WallHoles MI>Field` instances (two-sided, darkened
  back faces, `WallFieldRebar` 1 on concrete, 0 on sandbags). One texture sample + two noise samples: PS 424 / 413
  instructions against 438 / 427 for the slot masters.

### Tank breaches (`UWallTankBreachComponent`)

- **Who breaks what:** only the human player's (player 1) medium and heavy tanks break walls, and only walls of the AI
  side (the Soviet walls). A Soviet tank never breaks, damages or plans through its own wall; a missing RTS component
  means no breach. The breachable Rus walls also ignore all damage from their own side (`AWallActor::TakeDamage`:
  shells, splash, bombs, abilities; the attacker is the projectile's shooter, else the causer's or instigator's RTS
  component), and a point hit inside a fallen breach does nothing (the shell flies through the gap).
- **Nav:** at setup the wall's own blockers (actor nav modifier, nav-blocker child actors) switch off and boxes along the
  wall's centre line (1.8 m half depth) take over in `UNavArea_BreachableWallEnemyOwned` (`..._PlayerOwned` on a
  player wall: nobody plans through it). `URTSWallGateNavQueryFilter` builds the filter per querier: player medium and
  heavy tanks get the area at cost 1 plus a 3 m entering cost (a gap or gate right beside them wins); everyone else
  excludes it. Unfiltered queries (convoy routes, survival planners) see an obstacle's cost. The 4 `RTS_NavFilter_*`
  Blueprints were reparented onto that filter (2026-11-16); without it the walls block every unit (`NavArea_Null`).
  Fallen breaches are left open for everyone (30 cm inset per side).
- **The break:** the hull's footprint (width from the tank's nav radius, length from its colliding bounds) is clipped
  against the centre line every 0.05 s; the breach is the union of what it covered plus 25 cm per side, from the ground
  (a ragged 18 cm stub stays) to the hull's height. A step that cuts nothing new is skipped; a tank through an existing
  gap breaks nothing, plays nothing and is not slowed.
- **The fall:** 0.45 s after the first break the slab over the hull drops and the edges crumble out to a V
  (0.45 cm per cm of height) over 0.3 s. A stretch between the V and a free wall end narrower than 0.6 x the wall height
  falls too. Dust rises, rubble (22 pieces of the wall's debris meshes, 0.7-1.7 m, no collision) lands at the gap
  edges, mostly on the exit side, a rubble decal stays, and flags or poles on that stretch of the wall topple along the
  tank's travel and drop to the ground (0.7 s), where they stay.
  Broken rebar (one mat, bars of random length into the gap) stays in the edge band; the rim is pale fresh fracture.
  Under fog of war only the dust and sound are left out.
- Debris only comes from wall that was standing and outside the hull, falls along the tank's travel (push 0.45, fall
  0.2 speed). The wall loses `removed share x max health` (applied after the update loop, it can kill the wall); a
  wall without health collapses as from a kinetic hit. Breaches do not use up the shell hole budget.
- While its hull pushes through, a medium tank is held to 40 % travel speed (heavy 60 %), half turn rate and
  acceleration (`ATankMaster::SetMobilityRestriction`, source = the breach component), released once it is clear.
- Setup: `RTS.WallBreach.ConfigureRusWall` (`WallTankBreachAuthoring.cpp`) via `Tools/WallChunks/Breach/
  wall_breach_setup.py`. Child walls only get their own damaged materials; field mode, breach and nav are inherited.
- Test: `sh Tools/WallChunks/Breach/run_breach_test.sh <run>` (throwaway DebugGame editor on `RTS_ToCopySmall`;
  walls owned by player 2): player Pz IV through the long wall and the corner, player Tiger through the sandbag wall,
  player Luchs round, a Soviet Pz IV against (and teleported onto) its own wall, friendly fire and a shot into a breach,
  all 9 Blueprints, 45 + 28 debug hits, per-querier paths before and after, lethal damage after a breach. Pictures come
  from a scene capture in the PIE world. Results in `Saved/WallChunks/Breach/<run>`.
- Mission replay (2026-11-16, run `mission2`): `BREACH_SCRIPT=mission_wall_replay.py BREACH_MAP=/Game/RTS_Survival/Maps/
  GerMissions/Ger_IntroMission sh run_breach_test.sh <run>` opens the map in a throwaway editor (never saved), lists
  every Rus wall's runtime setup (all 11 there: owner 2, breach component, breachable nav area) and sends a player
  Tiger, placed before play, through a Soviet wall with open ground on both sides: it broke through
  `Rus_Wall_Concrete_LongSandBagsNoFlag` (21 % of the face removed) and came out 14 m behind it.
- Collision gap: once a breach has fallen, the mesh stops blocking projectiles, weapon traces and visibility; query-only
  boxes along the standing stretches (the mesh's own responses, no tank channels) block them instead, rebuilt per breach
  and switched off when the wall dies. Shells and sight lines pass the gap; the mesh keeps the tank overlap.
- Not done: sandbag walls are cut like concrete (their rubble is sandbag pieces, but no slumped bag pile); rubble has no
  collision (it lies at the gap edges and would otherwise snag units the nav does not know about).

### Berlin ruin walls: heavy tanks only (2026-11-16)

Owner's request: "on the berlin map we have many ruins walls; not full ruin buildings. only for those walls make sure
they are damageable by heavy tanks like we just implemented that for the soviet walls", then "make sure the heavy
vehicles can drive through those walls; right now they avoid them".

- **Which pieces:** the wall pieces `BP_BerlinRuin_B1_Facade1St_A/B`, `B2_Facade2St_A/B`, `B3_Facade4St`,
  `B4_Firewall`, `B5_CornerL`, `B6_Stub_A/B`. Not the E-series building shells, the B7 wall cores or the B8 debris beds.
  Setup: `Tools/WallChunks/Breach/berlin_ruin_breach_setup.py` (`run_berlin_breach_setup.sh`); the kit builder
  `ruin_blueprints_build.run()` calls it at its end, so a kit rebuild keeps it.
- **Settings:** `bHeavyTanksOnly`, `bBreachUnownedWall` (the ruins have no RTS component), 75 cm side margin (Rus 25),
  250 cm nav half depth, 60 cm thick wall line at mesh x = 0 (B5: the two legs of the L). Material
  `MI_BerlinRuin_Wall_HolesField` on `M_BerlinRuin_WallHolesField` (no rebar, brick-brown inner tint, two-sided).
- **Why heavies avoided them:** every piece has hidden `NavBlock_NN` boxes (dynamic obstacles, `NavArea_Null`). At play
  the breach component sets them to `UNavArea_BreachableWallHeavyOnly`; the filter opens that area for player heavies
  with **no entering cost** (a ruin is a wall box plus heap boxes, each entered separately: the 3 m Rus cost added up
  to a detour). Two engine traps on the way: `UShapeComponent::SetAreaClassOverride` only stores the area, so the box
  is pushed with `FNavigationSystem::UpdateComponentData`; and the nav setup must not run on a ruin that already died.
- **Tall or short pieces come down whole:** B3 and B4 (`bKillWhenTopFalls`) clear their whole run when the top falls,
  then die. Any wall whose fallen breach leaves 95 % of the face removed (the free-end rule takes B1, B2 and B5 whole)
  dies too, so the kit's own death (debris, dust, sink) plays instead of an invisible live wall.
- **Remnants keep the gap:** when a breached ruin dies, the kit's boxes stay off, the centre-line nav blocks stay at
  ground level (exact world box, no longer rebuilt from the owner when the remnant sinks:
  `URTSNavCollisionEnvObstacle::SetKeepExactBoxWhenOwnerMoves`) in `NavArea_Null`, the weapon blocks ride on the
  sinking mesh, and death heaps that would land on the open breach are dropped from `DeathHeapsSmall/Large`. A dead
  remnant is never breached again; a ruin killed before any tank came keeps the kit's full nav.
- **Test:** `BREACH_SCRIPT=berlin_ruin_breach_test.py sh run_breach_test.sh <run>`: Tigers through B1, B2, B3, B5,
  B6 (paths through before: heavy only), a Pz IV round B2, a Tiger round a dead B4, then B6 killed after its breach
  (paths through for all four agent types). Passed in run `berlin6`; the Rus wall test passed again after (`r20`).
- **Maps:** the B pieces on Ger_Berlin need no map change (the mesh never carved the navmesh; the boxes switch at play).

### Wire fence: every vehicle breaks it (2026-11-18)

Owner's request: `BP_Industrial_Dest_FenceWire` should react to vehicles like the Soviet concrete (take damage from
the crossing, not die outright), crushable and damageable by all vehicles, light ones too.

- **Mode:** `FWallTankBreachSettings::bAnyVehicleBreaks`: light, medium and heavy vehicles of every player break it,
  whoever owns it (the fence has no RTS component); infantry go round. The mesh overlaps `COLLISION_OBJ_ENEMY` too, so
  AI vehicles raise the overlap. Push speed shares: light 0.75, medium 0.85, heavy 0.9 (`LightTankPushSpeedShare` new).
- **Nav:** `UNavArea_BreachableAnyVehicle`: plain ground for unfiltered queries and planners
  (`URTSClosedBreachableWallsQueryFilter` leaves it open), as the old `BlockCharLight` area was. `URTSWallGateNavQueryFilter` opens it for any Light/Medium/Heavy querier of a known side (cost 1,
  entering cost 100: fences stand in chained runs) and excludes it for characters. The BP's own
  `RTSNavCollisionEnvObstacle` (`RTS_NavArea_BlockCharLight`) is switched off at play like the Rus wall modifiers.
- **Old crush replaced:** the BP still calls `SetupCrushDestructionOverlap` (instant kill by medium/heavy);
  `ADestructableEnvActor::SetupCrushDestructionOverlap` now returns early on any actor with a
  `UWallTankBreachComponent`, so the breach decides (no Berlin ruin or Rus wall calls it).
- **Holes:** field mode, `M_Fence_WallHolesField` (field master of the masked `M_Fence`, chain-link alpha kept) and
  `MI_SM_RTS_Fence_Wire_1_Fence_WallHolesField` (no rebar, two-sided). Wall line mesh x = -8 from y -7 to 358
  (chain-link plane; posts lean to -80), thickness 10. VSlope 0.15, EdgeBand 30, stub 4 cm, 8 rubble pieces of the
  fence debris, no decal, small dust, the fence's metal destruction cue, top falls after 0.15 s.
- **Health:** the BP sets its health to 125 at BeginPlay. A Luchs (262 cm hull) tears ~92 % of a 3.6 m panel (10 HP
  left, one post stub stands); a Pz IV or Tiger takes 99.6 % and the 95 % rule kills it into the BP's own destroyed
  mesh (with `MI_Fence`). A chained neighbour is held up (free-end rule) and only clipped by wide hulls (Tiger).
- **Setup:** `Tools/WallChunks/Breach/fence_breach_setup.py` (`run_fence_breach_setup.sh`); new authoring args
  `AnyVehicle=1 NoDecal=1 LightShare= MediumShare= HeavyShare= StubHeight= EdgeBand= DustScale= HealthScale=
  TopDelay= TopDuration= RubblePieces=`.
- **Test:** `BREACH_SCRIPT=fence_breach_test.py sh run_breach_test.sh <run>` (applies the setup in memory first):
  rows of 5 chained fences; player Luchs, Pz IV, Tiger, Puma, Kettenkrad and an enemy (player 2) Luchs each cross the
  middle one (`FENCE_FROM_DISK=1` tests the saved Blueprint without the in-memory setup). Run `fence2` (2026-11-18,
  ALL PASSED): all six breached, crossed straight (|dx| <= 25 cm), fence damaged; before: all vehicle
  paths through the row, infantry round; after: the gap open for everyone. Shell hits: a 75 mm test hit cuts a hole;
  a 20 mm test hit 40 cm in front cut none (test geometry, see below); on the face it cuts a hole.
- **Saved and checked (2026-11-18):** Blueprint saved after the Development rebuild; run `fence3_disk`
  (`FENCE_FROM_DISK=1 BREACH_EXE=UnrealEditor.exe`, the saved asset on the Development editor): ALL PASSED.

### All destructible fences (2026-11-18)

Owner's follow-up: "there are more fences in the game; find them and implement this the same way: procedural damage +
damage when driven into". `Tools/WallChunks/Breach/fence_breach_setup.py` now configures every destructible fence from
one table (wall line, thickness, field materials per slot, settings):

| Blueprint | Who breaks it | Field material(s) | Line (mesh space) |
|---|---|---|---|
| `Industrial/BP_Industrial_Dest_FenceWire` | any vehicle, any side | `MI_SM_RTS_Fence_Wire_1_Fence_WallHolesField` | x -8, y -7..358 |
| `Airport/BP_Airport_Dest_FenceWire` | any vehicle, any side | `Airport/Holes/MI_Fence_02_M_Inst_WallHolesField` | y 0, x -3..373 |
| `Military/ConcreteWall/BP_Dest_Military_ConcreteFence_1` / `_2` (X x3) | medium + heavy, any side | `MI_SM_Scorch_MilitaryWalls1_ScorchAtlas_WallHolesField` + `MI_M_Barbed_1_WallHolesField` (barbed wire slot) | y 0, x -326..326, 92 cm |
| `BP_Dest_PostApo_ConcreteFence` / `Long` (Y x3) | medium + heavy, any side | `MI_SM_Scorch_Fence_Concrete_ScorchAtlas_WallHolesField` | x 0, y -170..170, 20 cm |
| `BP_Dest_PostApo_ConcreteFenceCorner` | medium + heavy, any side | `..._Corner_ScorchAtlas_WallHolesField` | L: x 0 y -170..0, y 0 x 0..175 |
| `BP_Dest_PostApo_ConcreteFenceGate` | medium + heavy, any side | `MI_SM_Container_FenceGate_ContainerBlue_WallHolesField` | x -5, y -3..338, 10 cm |

- **New mode** `FWallTankBreachSettings::bAnySideBreaks` (concrete): medium and heavy vehicles of every player, whoever
  owns the fence; nav area `UNavArea_BreachableAnySideMediumHeavy` (filter opens it for medium/heavy of a known side,
  entering cost 300; plain ground for planners), the same classes the old `BlockCharLight` area and MediumOrHeavy crush
  allowed. Concrete keeps the Rus wall break (V 0.45, rubble decal, `Collapse_Cue`), the gate a lighter metal one.
- **Airport fence** had no holes: the authoring command adds a `WallHoleDamage` (`AddHoles=StaticMesh Debris=...
  OwnDeath=1`, the Industrial fence's chain-link debris). `OwnDeath`: the BP keeps its destroyed-mesh swap;
  `UWallHoleDamageComponent` now restores the intact materials when an owner that keeps its own death dies
  (`OnDestructibleOwnerDied_KeepOwnDeath`, before the BP death runs), so the swapped mesh never shows the hole material.
- **Health** (set by the BPs at BeginPlay): wire 125, Military 250 / 166, PostApo and gate 150. A Pz IV takes ~74 % of a
  Military panel (65 HP left); PostApo panels and the gate go whole and die into their own death.
- **Not changed:** `Obstacles/Industrial/BP_Industrial_WireFence_VehiclePartsSquare` (indestructible obstacle, not a
  destructible actor), `BP_Prx_Airfield_Fences` (procedural proxy), the spline fences and walls
  (`BP_DestSpline_*`, incl. the farm fence: instanced segments with their own per-segment crush, no hole component),
  the marketplace sample BPs, barbed wire and hedgehogs (barricades).
- **Authoring** `NoSave=1`: compile in memory only (tests); the test passes it unless `FENCE_FROM_DISK=1`.
- **Test** `fence_breach_test.py`, run `fences3` (2026-11-18, in memory): ALL PASSED, 11 lanes: Luchs through both wire
  fences, enemy Pz IV through the airport fence (dies into `SM_RTS_Fence_WireBlack_Destroyed_*` with `Fence_02_M_Inst`),
  Pz IV / Tiger through Military 1/2, PostApo, gate and a corner flanked by long fences, enemy Tiger through PostApo Long;
  Luchs into Military 1 and PostApo: no breach, no damage, drives round. Paths per agent before/after; 20 mm and 75 mm
  test hits cut holes in a wire and a concrete fence. Test pitfalls: a debug hit is a splash point (a 17 cm hole must sit
  on the face; 40 cm in front cuts nothing), and a short row (8.5 m) is rightly driven round (entering cost 300).
- The earlier note on the 20 mm miss (`MinHoleRadius`) was wrong: it was that splash-distance test geometry.
- **Saved** 2026-11-18 20:35: all 8 Blueprints saved by `run_fence_breach_setup.sh` after a Development rebuild
  (the airport fence got its `WallHoleDamage` component). Run `fences_disk` (`FENCE_FROM_DISK=1`, Development
  `UnrealEditor.exe`, the saved Blueprints): ALL PASSED, same 11 lanes and both test hits.

### PostApo concrete fences: own debris, baked Long panel, crumble in place (2026-12-01)

Owner's request (the walls round the Berlin power station): the concrete particles must make sense ("give it its
own") and the walls must be fully dynamically crushable, with no vertical death. Applies to `BP_Dest_PostApo_
ConcreteFence`, `_Long`, `_Corner` and `_Gate`.

- **Own debris.** `Military/ConcreteWall/Holes/Debris/SM_ScorchFence_Debris_0..7` are cut from
  `SM_Scorch_Fence_Concrete` in Blender (`D:/Blender/BlenderProjects/BlenderTanks/ScorchFenceDebris/
  build_scorch_fence_debris.py`). They are slab chunks of the panel's 10 cm centre slab, post pieces and chips, two
  with rebar stubs, on `M_ScorchAtlas` with the source's UVs. They replace the Rus walls' `SM_Wall_14_Chunks_Debris_*`
  for shell-hole pieces, breach debris, rubble and the death. The gate keeps its sheet-metal shards.
- **Baked Long panel.** `SM_Scorch_Fence_Concrete_Long` is three real panels in a row (`build_scorch_fence_long.py`,
  Y -510..510, one box collision). `_Long` now uses it at scale 1. It used to stretch one panel Y×3, which made shell
  holes 3:1 ovals and stretched the texture. Its wall line is `0,-510;0,510`.
- **No vertical death.** `FWallTankBreachSettings::bCrumbleInPlaceOnDeath` (authoring arg `Crumble=1`). When the wall
  dies, from shells or from a breach that took nearly all of it, `UWallTankBreachComponent::OnWallDied_CrumbleInPlace`
  cuts one breach over the whole run. Everything standing falls to the jagged stub with its rebar, and the debris flies
  along the last tank travel or shot. Dust rises along the run, one collapse sound plays, a rubble decal lands every
  5 m, and rubble lies along the whole length (`RubblePieces` per 4.5 m, 14 on these fences). The nav and weapon blocks
  go and the stub has no collision. The actor stays: it neither sinks nor vanishes.
  - `RubbleMaxMeshScale` (authoring `RubbleMaxScale=`, 1.6 on the concrete panels) caps how far a rubble piece is scaled
    up from its debris mesh. Rubble is sized 70-170 cm, so a 30 cm chip of a 10 cm slab used to lie up to 6x thick.
  - The hole component keeps its field materials on that death (`SetKeepDamageOnOwnerDeath`).
  - The Blueprints' `BP_OnUnitDies` no longer runs `CollapseIntoPieces(false)` and `VerticalDestruction`; the event
    goes straight to the old Scavenging branch (`Tools/WallChunks/ConcreteFence/rewire_fence_deaths.py`). The two old
    nodes are left orphaned, because `delete_nodes` is refused headless.
- **Authoring:** `Breach/fence_breach_setup.py` (`POSTAPO_ARGS`: `SetDebris=`, `Crumble=1`, `RubblePieces=14`,
  `StubHeight=14`); `ConcreteFence/import_fence_assets.py` imports the meshes and switches the Long template. The new
  `SetDebris=a|b` arg replaces the debris of an existing hole component.
- **Trap: placed instances keep stale component values.** The authoring writes the component templates without
  propagating to placed actors. If a map is open while the Blueprints are re-authored, its instances keep the old values
  as per-instance overrides, and saving the map writes them out. Ger_Berlin got the old debris, the 3.4 m line and no
  crumble that way; `ConcreteFence/respawn_placed_fences.py` respawned its 33 panels.
  `ConcreteFence/check_map_fences.py` lists the instance state per map: all six maps that use these fences match.
- **Tests:**
  - `fence_breach_test.py` gained `postapo_long_pziv` (a Pz IV takes 38 % of the 10.2 m panel; it stands, 92 HP left)
    and shell kills of a Long panel and a corner (`KILLS`).
  - Every dead PostApo fence must crumble: same Z, still visible, no collision, rubble on the ground, at least 85 % of
    the face removed.
  - Run `crumble1` (`FENCE_FROM_DISK=1`, Development): all crumble checks and both kills passed (dz 0, 14-32 rubble
    pieces, 97 % removed, ScorchFence debris). The only failures were the old intact-material check on dead fences,
    which no longer applies to crumbling fences and was changed.
  - Run `crumble2` (after the rubble cap, saved Blueprints, Development): **ALL PASSED**. That is all 12 lanes, both
    shell tests and both kills.
  - `mission_wall_replay.py` gained `BREACH_LABEL_PREFIX`, `BREACH_STAND_OFF` and `BREACH_KILL_OTHER=1` (a heavy hit
    on a second panel, crumble checks).
  - Ger_Berlin run `berlin_fence2` (never saved): a player Tiger drove straight through a `BER_Power_Wall_*` panel and
    took 46 % of it; the panel stood at 81 HP. A neighbouring panel killed by a heavy hit crumbled in place: dz 0, no
    collision, 32 rubble pieces, ScorchFence debris.
    - The run reads "failed" only because the Luchs control lane crossed through the station's deliberate
      missing-panel gap, 4 s before the Tiger.
- **Military walls too** (`BP_Dest_Military_ConcreteFence_1/_2`, same day):
  - **Own debris:** `SM_ScorchMilWall_Debris_0..7`, thick chunks cut from `SM_Scorch_MilitaryWalls1`
    (`D:/Blender/BlenderProjects/BlenderTanks/ScorchMilWallDebris/`).
  - **Baked mesh:** `_2` uses `SM_Scorch_MilitaryWalls1_Long` at scale 1 (three walls, X -976..976, wall line
    `-978,0;978,0`); it used to stretch one wall X×3.
  - **Death:** `Crumble=1` and `RubbleMaxScale=1.6`. `Crumble=1` also switches off the hole component's
    collapse-and-vanish death (`Editor_SetCollapseIntoChunksOnDeath(false)`).
  - **Setup:** `ConcreteFence/import_milwall_assets.py` and `setup_military_walls.py`, run headless with no map open.
  - **Maps:** `check_map_fences.py` (maps found through the asset registry) shows every placed instance on all 15
    maps matching the Blueprints.
  - **Test:** run `crumble4` (`fence_breach_test.py` with `military1` and `military2` kills; the military lanes are
    under the crumble checks): **ALL PASSED**. All 12 lanes, both shell tests and all 4 kills passed.
    - Both killed military walls crumbled in place: dz 0, no collision, MilWall debris, 98 % removed; 32 rubble pieces
      on `_1` and 66 on `_2`.
    - Lanes: a Pz IV broke `_1` (74 % removed, 65 HP left), a Tiger broke `_2` (28 %, 120 HP left), and a Luchs was
      blocked by `_1`.
- **Destruction critic** (independent review of the debris previews, kills and breaches): own debris on both
  families, no vertical death anywhere, and the breaches read as tank-sized jagged gaps. Three fixes followed:
  - The fence rubble lay as fat lumps. It is now `RubbleMaxScale=1.0` (real size, 10 cm shards) with `RubblePieces=20`.
  - Stray chips floated at the fence breach edges. The fence edge band went from 110 to 50 cm.
  - The military walls left too little rubble for their volume. They now use `RubblePieces=40`.
  - Run `crumble5` after the fixes: **ALL PASSED**. Rubble per kill: 45 on the Long panel, 20 on the corner, 58 on
    Military `_1`, 120 on Military `_2`. The pictures show clean breach edges, flat shards and a heap that fits the
    wall.
- **Clean Ger_Berlin replay** `berlin_fence3` (`BREACH_LABEL_PREFIX=BER_Power_Wall_02`, a mid-side panel):
  **MISSION PASSED True, KILL PASSED True**.
  - A Tiger drove through (46 % broken, 80 HP left) and the Luchs control drove round.
  - The killed neighbour crumbled in place.
- **Remnant rule:** a fence breached to 97.8 % with a few HP left stays standing as a remnant until it is killed (the
  corner lane in the tests).

### Berlin garden walls (2026-12-08)

The owner asked for low-to-medium cover walls round the ruins ("gardens") on SK_Spreeinsel: crushable by medium
tanks and procedurally destructible.

- **Meshes.** `D:/Blender/.../CustomMapItems/Environment/BerlinGardenWalls/Model/gen_garden_walls.py`. Eight pieces
  follow the ruin-kit conventions:
  - 4 m runs Low_A/B and Med_A/B;
  - 8 m runs LowLong_A and MedLong_A;
  - Pier_Low and Pier_Med.

  All walls are 45 cm thick plastered brick with a pilaster on the +X end and UCX hulls. They are densified so the
  vertex paint has vertices to vary on.
- **Heights follow the cover finder.** The scan's crouch trace is at 90 cm, its standing trace at 144 cm above the
  probe.
  - Low walls top out at 1.20 m, and their pilasters, caps and the low pier at 1.34 m. They give crouch cover.
  - Med walls top out at 1.88 m and their pilasters at 2.28 m. They give standing peeks at ends and gaps.
  - The first low pilasters reached 1.61 m. Every probe near one hit it with the standing trace, so the whole low wall
    published standing-peek points and no crouch points. Keep every part of a low piece under about 1.40 m.
- **Blueprints.** `/Game/RTS_Survival/Blueprints/Environment/Berlin/GardenWalls/BP_BerlinGarden_*` are copies of
  `BP_Dest_PostApo_ConcreteFence`, configured by `Source/Tools/BerlinMap/garden/garden_walls_build.py`:
  - `AnySide=1 Crumble=1 MeshNoNav=StaticMesh`;
  - field holes on `MI_BerlinRuin_Wall_HolesField`;
  - ruin-kit brick debris (24 rubble pieces, max scale 1.2).
- **Health comes from a data table, not the class default.** The PostApo construction script copied with the Blueprint
  sets Health from `DT_RTS_DestructableEnvActorData` with a literal row (`Dest_Crate03`, 150), so every garden piece
  first had 150.
  - `garden_walls_health.py` gives the walls their own table `GardenWalls/DT_BerlinGardenWalls`, with rows
    `Dest_BerlinGarden_*`: Low_A 450, Low_B 380, Med_A 650, Med_B 560, LowLong 900, MedLong 1300, Pier_Low 300,
    Pier_Med 380.
  - It points each Blueprint's `K2Node_GetDataTableRow_0` (UserConstructionScript) DataTable and RowName pins at that
    table with `RTS.Blueprint.SetPinDefaults`.
  - The shared table is untouched.
- **Test.** `GARDEN_WALLS=1 sh run_breach_test.sh garden6` (fence_breach_test.py, Blueprints from disk, on
  RTS_ToCopySmall) gave **ALL PASSED True**:
  - Breaches with the health left afterwards:

    | Piece | Tank | Health before → after |
    |---|---|---|
    | Low_A | Pz IV | 450 → 58 |
    | Low_A | enemy-owned Pz IV | 450 → 59 |
    | Low_B | Pz IV | 380 → 49 |
    | Med_B | Pz IV | 560 → 61 |
    | MedLong | Pz IV | 1300 → 680 |
    | Med_A | Tiger | 650 → 44 |

  - The Luchs goes round LowLong and Med.
  - Shell holes appear in Low and MedLong.
  - Killed Med, LowLong and Pier_Med crumble in place.
  - Cover probe (`COVER_LANES`, scan points beside the intact Luchs-lane walls): LowLong gives 5 crouch points on each
    face. Med gives 4 + 4 standing peeks on each face.
- **Test traps fixed.**
  - `across_paths` took its querier tanks from the old fence lanes. With no querier, the filter sees an unknown side
    and shuts every breachable area, so medium and heavy tanks "went round" the intact walls. Queriers are now chosen
    per mode (`QUERIERS`).
  - A player lane 27 m from the enemy lane drew the enemy Pz IV into a gunfight.
  - The test map has no navmesh at x 27200.
- `NavArea=RTS_NavArea_BlockCharLight` in the build script only affects the Blueprint's own nav modifier, which the
  breach component takes over at play (`TakeOverWallNav`).

### Cathedral statues (2026-12-09)

- **Blueprints.** `/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/R5/BP_DomStatue_A..F` (SK_Domruine) are copies
  of `BP_Dest_PostApo_ConcreteFence`, configured by `Source/Tools/SkirmishMaps/dom_r5_build.py`:
  - `AnyVehicle=1 Crumble=1 MeshNoNav=StaticMesh`, wall line across the plinth (`Path=0,-side/2;0,side/2`,
    `Thickness=side`), stub 24 cm, 14 rubble pieces of their own debris (`SM_DomStatue_Debris_0..4`);
  - health 360 to 480 from their own table `Dom/R5/DT_DomStatues` (rows `Dest_DomStatue_*`), pins set with
    `RTS.Blueprint.SetPinDefaults` like the garden walls.
- **One hole material per mesh slot.** The statue meshes have two slots (stone shell, rubble core). With
  `Materials=<one MI>` only the shell was cut and a crumbled statue left its core standing at full height. Pass
  `Materials=a|b`, one field material per slot.
- **A thick, thin-waisted piece.** A hole only counts where its sphere touches the mesh: a 20 mm hit (17 cm hole) in
  front of the figure at mid height touches air and cuts nothing, the same hit on the plinth does. Real hits lie on
  the surface, so this only matters for test points.
- **Test.** `DOM_STATUES=1 BREACH_SCRIPT=fence_breach_test.py sh run_breach_test.sh dom_statues4` gave
  **ALL PASSED True**: Luchs, Pz IV, Tiger and an enemy-owned Pz IV break the statue in their way (health down to 21 to
  32 of 360 to 480), 20 mm and 75 mm hits cut holes, killed statues crumble in place. The test editor needs a
  renderer (`BREACH_EXTRA=-RenderOffscreen`): under `-nullrhi` the spawn-by-class calls of the test crash the editor
  (viewport hit proxy, divide by zero).

### Cathedral cover pieces and the heavy-only mode (2026-12-09)

- **New mode** `FWallTankBreachSettings::bAnySideHeavyBreaks` (command flag `AnySideHeavy=1`): heavy vehicles of every
  player break the piece, whoever owns it; medium and light vehicles and infantry go round. Nav area
  `UNavArea_BreachableAnySideHeavy` (`WallGateNavigation.h`): the vehicle filter opens it for a heavy tank of a known
  side and excludes it for everyone else, and it is in the closed list of `URTSClosedBreachableWallsQueryFilter`, so
  planners treat it as a wall. `bAnyVehicleBreaks` and `bAnySideBreaks` win when set too. `HeavyOnly=1 Unowned=1`
  (human player's heavies only) is a different rule and stays as it was.
- **Blueprints.** `/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/R6` (SK_Domruine), copies of
  `BP_Dest_PostApo_ConcreteFence`, configured by `Source/Tools/SkirmishMaps/dom_r6_build.py` from
  `dom_r6_kit.json` (wall line `path_cm` and `thickness_cm` per mesh, written by the Blender script `gen_dom_r6.py`):
  - 16 x `BP_DomCover_*` (wall stubs, a window wall, tracery, corners, an arch springer, column drums, blocks, a
    pinnacle, a rubble bank; 1.2 to 2.8 m high): `AnySide=1 Crumble=1 MeshNoNav=StaticMesh`, baked nav area
    `RTS_NavArea_BlockCharLight`, stub 20 cm, 20 rubble pieces, health 480 to 820;
  - 4 x `BP_DomBlock_*` (gable, tower corner, fallen pier, vault; 2.6 to 3.6 m high, 6.2 to 7.4 m long):
    `AnySideHeavy=1 HeavyOnly=1 Unowned=1 Crumble=1`, baked nav area `RTS_NavArea_BlockCharLightMedium`, stub 32 cm,
    30 rubble pieces, health 3,200 to 3,800. `HeavyOnly` and `Unowned` are only there for an editor built before the
    new flag: such a build then lets the human player's heavy tanks through instead of medium ones.
  - One hole material per mesh slot (`MI_BerlinRuin_Wall_HolesField`), debris = the ruin kit's brick pieces plus three
    statue stone pieces, health from their own table `Dom/R6/DT_DomCover` (rows `Dest_DomCover_*`, `Dest_DomBlock_*`).
  - L-shaped pieces (`Corner_A`, `Corner_B`, `Block_Tower_A`) have a wall line of two legs; the breach boxes follow
    both.
- **Test.** `fence_breach_test.py` has two more modes, `DOM_COVER=M` and `DOM_COVER=H`
  (`DOM_COVER=M BREACH_SCRIPT=fence_breach_test.py BREACH_EXTRA=-RenderOffscreen sh run_breach_test.sh <run>`), both
  **ALL PASSED True** (runs `dom_cover_m1`, `dom_cover_h1`, saved Blueprints, DebugGame editor):
  - M: a Pz IV breaks a stub, drums, blocks and a bank, a Tiger a window wall, an enemy-owned Pz IV a pinnacle (health
    down to 44 to 78, 88 to 94 % of the face gone, Pz IV slowed to about 145 cm/s); a Luchs goes round a stub and a
    tracery wall; paths before the breach: heavy, medium and enemy medium through, light and infantry round, after it
    all through; cover points on both faces (crouch at the low stub, crouch and standing at the tracery wall); 20 mm
    and 75 mm hits cut holes; seven more models killed by damage crumble to the stub and lose their collision.
  - H (fence kind `heavy`): a Tiger of player 1 breaks a gable and a vault, a Tiger of player 2 a fallen pier (health
    3,200 to 3,600 down to 463 to 1,142); a Pz IV of either side and a Luchs go round; paths before the breach: both
    heavy queriers through, medium, light, infantry and the planner filter round; standing cover on both faces of the
    fallen pier; gable and tower corner crumble when killed.
- **Not covered by the test:** the L-shaped pieces were only killed, not driven through (the test lane takes a
  straight wall line).

### Adversarial reviews after completion (2026-11-16)

Two read-only reviews of the finished work (code, logs, pictures). What changed:

- **Free ends:** the free-standing minimum is capped at `MaxFreeStandingWidth` (250 cm), and an end touching another
  wall piece (`ADestructableEnvActor` within 40 cm beyond the path end) counts as held up: a breach 3.5 m from the joint
  of two chained long walls stops short of the joint and leaves the neighbour untouched (test lane `H_chain_medium`).
- **Tall walls:** the top's fall lasts `TopCollapseDuration` per 2 m of wall over the hull. Berlin ruins use `VSlope`
  0.15 (setup arg; brick over a ragged hole holds nearer vertical): B2 now keeps both ends (46 % removed instead of
  98 %); B1 (7 m) and B5's legs still come down whole and die (any fallen breach over 95 % of the face kills the wall).
- **Lanes:** each crossing records the stretch its hull cut (`M_TankLanes`). Kit nav boxes switch off only in a lane
  (heaps beside it keep blocking), and death heaps are dropped only over a lane. Rubble grows with the fallen run (up to
  3x `RubblePieces`).
- **Nav gap:** `NavGapInset` is -25 (blocks stop 25 cm short of the jagged edge). The engine grows every block by the
  agent radius, so the old +30 left a Pz IV gap (310 cm) narrower than a medium agent (320): a Soviet medium now paths
  through a gap a Pz IV broke (checked on lanes A, D, H).
- **Ruin cost:** player heavies pay 1.05 per cm in the ruin area (the area grown by the agent radius on both sides).
  1.15 already made B5 (a corner with a 6 m rubble core) a detour, which the owner asked against.
- **Weapon blocks** follow the fallen V in 50 cm columns (tops merged within 20 cm); shells and sight lines pass over
  its shoulders. Shell holes still block (as before the breach).
- **Back-face holes** count as removed area (front or back channel), so a shell on the far face of a thick sandbag wall
  swaps the material, writes the mask and counts against the health cap (test `back_face`).
- **Hanging wall:** after each hit and every field rebuild, `FWallHoleField::FindUnsupportedIslands` flood-fills from
  the two foot rows; wall held only by bridges inside 20 % of a hole radius beyond its edge, or by nothing, is removed
  on both faces and thrown as debris (pieces over 400 cm²).
- **Re-entrancy:** a new crossing only arms the update timer; overlaps raised during the update loop are queued.
- **Tests:** all passed on the finished state: `r23` (Rus walls, incl. back face, chained walls, pier, Soviet medium
  through a gap), `berlin12` (Berlin), `mission10` (Ger_IntroMission: a player Tiger through a Soviet sandbag wall).
- **Hole edges in cm:** shell holes store `f = (radius - distance) / 40 cm` (`HoleEdgeScale`) instead of
  `1 - distance / radius`. The shader is unchanged, but its edge noise (about +-15 cm) and scorch ring (about 12 cm) are
  now the same on every hole; before they scaled with the radius, so big holes wobbled by most of a metre and wore a
  metre of soot (the melted look). No material asset changed. The support test for hanging wall uses 14 cm.
- **Piers:** when a breach's top starts and again when it finishes falling, a stretch between it and a breach that has
  already fallen, narrower than the free-standing minimum, falls with it (test lane `J_pier_medium`: two Pz IVs 5.6 m
  apart; a sight line through the middle of the pier passes afterwards).
- **Unfiltered planners:** the strategic AI waypoints (`StochasticHelpers`), convoy routes, survival POI/base/start
  checks and wanderers query with `URTSClosedBreachableWallsQueryFilter` (every breachable wall area excluded, all else
  the navmesh's defaults), so they never route through an intact wall. A cost threshold was tried first and dropped:
  `NavArea_Obstacle` (scorched city) has the same 1e6 cost.

### Post-completion review rounds (2026-11-16, on the finished build)

Round 1 (on `r23`/`berlin12`/`mission10`), acted on:
- **Hole shapes:** shell holes are jittered 7-corner polygons (corner radius +-24 %, rotation and jitter seeded by the
  hole's spot, so a field rebuild draws the same shape) instead of circles: straight fracture edges and corners.
- **Slivers:** a solid texel with broken-through texels within 2 texels on two opposite sides (under about 18 cm) falls
  with the hole even while still joined (no debris for slivers).
- **V start:** the V starts at the lower of 0.8 x hull height and half the wall's height, so a wall barely taller than
  the hull no longer gets a straight-sided doorway.
- **Hull height:** clamped to the tank's nav agent height (the colliding bounds include gun, antennas and hatches:
  Pz IV 375 cm, now 250; Tiger 300).
- **Chained walls:** only a living wall piece with a hole component holds an end up (not a dead one, a crate, a fence).
- **Ruin death heaps:** a missing `DeathHeapsSmall/Large` array is reported (`ReportError`) instead of skipped quietly.
- **Planners:** the cost threshold replaced by `URTSClosedBreachableWallsQueryFilter` (see above).
- **Mission replay:** the broken route read and the nav-build probe (it fired an engine ensure from Python) are gone;
  a player Luchs 8 m along the wall is the negative control (it must not drive straight through; at 3 m vehicle
  avoidance pushed the Tiger aside). Ger_IntroMission `mission12`: Tiger through within 183 cm of its line, 24 % of the
  sandbag wall removed, the Luchs never crossed.
- **Ger_Berlin replay** (`berlin_map1`: `BREACH_MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin
  BREACH_WALL_PREFIX=BP_BerlinRuin_B BREACH_ACROSS=forward`, never saved): a player Tiger ordered 30 m across a ruin
  block drove through `BP_BerlinRuin_B1_Facade1St_A` and the B1 piece chained to it (the chained ends kept both gaps
  partial: 39 % and 58 % removed) and then through a B2 (63 %), crossing after 6 s; the Luchs went round (43 m off its
  line). The replay's verdict is now "crossed and the picked wall breached"; the drift off the straight line (5.7 m
  here, round the city's rubble) is kept as information.
Round 2 (on `r24`/`berlin13`/`mission12`/`berlin_map1`), acted on; then `r25` and `berlin14` passed (one run each):
- **Splash:** weapon blocks are `ECC_WorldDynamic`, not the mesh's destructible type: area damage queries that type
  and hits every component, so a breached wall took splash once per block. Shells and sight find blocks by channel.
- **Late widening:** a hull that keeps cutting after the top fell (oblique crossings) widens its lane; when it leaves
  the wall the free ends are checked again and nav, weapon blocks and flags catch up (`RefreshAfterLateWidening`).
  Flags never start a second fall.
- **Breach islands:** breach steps run the hanging-wall/sliver pass too (before, the next shell anywhere on the wall
  dropped them).
- **Memory:** a field's texels are allocated on its first write; until then every reader sees intact wall (hundreds
  of Berlin pieces are never damaged).
- **Infantry at walls:** nav blocks reach the wall's half thickness + 40 cm (at most `NavBlockHalfDepth`); the engine
  grows them by each agent's radius. Infantry now path 0.8-1.1 m from a Rus wall's centre (was over 2 m).
- **Own breach:** the pier check skips its own breach by index, not by float equality.
- **Rubble instanced** (owner's request, 2026-11-16): each wall keeps one `UInstancedStaticMeshComponent` per debris
  mesh (no collision, no nav, world-space instances, not attached, so a sinking remnant leaves them); a breach adds
  instances instead of up to 66 components (`r26`: wall A's rubble is 7 instanced components). `r26` and `berlin15`
  passed.
- Larger follow-up, not done: put the heavy-only area on the ruin kit's `NavBlock` boxes at authoring time instead
  of switching 426 pieces when Ger_Berlin starts (measure first).
Final-state reviews A and B (2026-11-16, read-only, on the `r26`/`berlin15` build; nothing changed after them). Open
pointers, for the owner to pick:
- Look: shader edge noise (+-15 cm) is not in the CPU field, so the island/sliver pass misses the lacy threads the
  shader draws; move the noise to the CPU write, keep about +-3 cm in the shader (medium). Rebar draws 20 cm cell
  outlines: draw bars across the edge only (small; the field masters are dedicated copies, so editing them is safe).
  First contact cuts the whole hull outline at once: grow the cut with the push (medium).
- Correctness: islands that fall during a breach are written as shell holes (R/G, not B): they count against the
  shell budget and weapon blocks treat them as standing (small). A chained neighbour holds an end up even where it has
  a fallen breach at the joint (small). Rubble is sized from `M_TankLanes.Last()` instead of the crossing's lane (small).
  Dead Rus walls keep their nav blocks for 4.5 s while invisible (small). Cover finder still offers cover across a
  fallen gap (the mesh stays `ECC_Destructible` with full collision) (medium).
- Persistence and performance: rubble and toppled flags vanish with the wall actor (world subsystem, medium). Walls
  overlap Soviet units for nothing (overlap player objects only, small). Breach steps re-scan and re-upload the whole
  field every 0.05 s (dirty regions, medium). Ger_Berlin sets up 423 ruins' nav in one frame (measure; baking the area
  into the kit needs `CollectKitObstacleBoxes` to keep Null as the kit's own area).
- Design and authoring: no per-instance "unbreachable" switch for mission walls (small). Setup re-runs replace the
  whole settings struct (tuned Blueprint values lost), save Blueprints with a missing material, resave unconditionally,
  and the Berlin setup execs an absolute path (small). The Rus 3 m entering cost understates the slowdown (small).
- Checks: Lumen/distance fields may still darken the gap (check in the Lumen view). AGENTS.md: a few raw `IsValid` on
  members, a const function that edits the owner by reflection, two functions over 60 lines, one-line lambdas.
- Tests: `real_fire` is not part of `all_passed`; captures are too dark to judge the look.
Owner-picked fixes from the final-state reviews (2026-11-16; `r28` and `berlin16` passed):
- **Wall falling with a breach is breach:** an island or sliver next to breach texels is removed on all three channels
  (R, G and B), so it no longer uses up the shell hole budget and weapon blocks treat it as open air.
- **Chained ends:** a neighbour only holds an end up where its own field is not in a breach at the probe point.
- **Rubble per crossing:** rubble is sized from the crossing's own lane (`LaneIndex`), not the last lane added.
- **Dead Rus walls:** their nav blocks are destroyed at death (the wall is hidden at once; the actor lives 4.5 s);
  ruins keep the remnant handling.
- **Overlap events:** the wall overlaps the human player's objects only; an AI-side overlap response becomes ignore.
- Verification: `r27` did not finish (PIE at about 4 s per frame while a game and the intro cinematic render ran on
  the machine); re-run once the machine was free: `r28` (Rus walls) and `berlin16` (Berlin pieces) passed.
- Not taken: making ruin breaches costlier (the owner asked for heavies to drive through); spall-coloured rim, rebar
  in shell holes and one-sided breach noise (shader asset changes on shared masters); rubble as ISM and in the wall's
  colour; fog-of-war and 160-hole stress runs. The Python nav-build probe in the RTS_ToCopySmall tests still fires one
  handled engine ensure per run (a static Blueprint call on the class default object), harness only.
- **Mission replay:** Python's synchronous path queries return nothing on Ger_IntroMission (even 6 m from any wall),
  and the tank's own path following does not expose its route to Python. The replay therefore judges the drive: a
  tank only drives where its route goes, so the Tiger must cross the wall line within 3 m of the straight line front
  -> back (run `mission10`: crossed after 10 s, 196 cm off the line at most, 21 % of the sandbag wall removed).

## Shells through walls (2026-12-06)

Opted-in flat walls let shells fly on through them instead of exploding on the concrete. The hole is still cut.

- **Opt-in:** `UWallHoleDamageComponent::bLetShellsPassThrough` (default off). It only works on flat walls: field mode,
  or slot mode with a grid along X or Y. Towers, pits and other `NoGrid` shapes never pass shells. It is on for the 9 Rus
  concrete walls, the 6 Military/PostApo concrete fences and the 3 walkable walls (set with
  `RTS.WallHoles.SetShellPassThrough Blueprint=<bp> [Value=0|1]`, script `Tools/WallChunks/PassThrough/pass_through_setup.py`).
- **The wall decides:** `GetIsOpenThroughAt(point, direction)` follows the shell's path to points just inside both faces,
  measured from the wall's centre plane (the collision can be thicker than the drawn wall, such as sandbags). It is true
  only when both points are removed, or when the wall has collapsed. Shots within about 17° of the face never pass
  (cos 0.3, computed, not tested). On corner walls (two-segment field paths), a path that would run on into the other
  leg never passes: the shell ignores the whole mesh once through, so it would cross that leg without a hole.
- **AP, APHE, APHEBC, APCR, railgun** (`AProjectile::GetIsWallPunchingShell`): damage the wall first, so the hole is cut
  from the shell's calibre. If the wall then reports open through, the shell keeps flying. It spawns the concrete impact
  without blast or AOE, keeps 75% of its penetration and 85% of its damage, and ignores the struck wall mesh. Its next
  trace starts at the wall, so a unit right behind is not skipped. Otherwise it explodes there, without a second hit.
  "Sufficient calibre" falls out of the field: the far face only opens when the hole is larger than the wall's thickness
  (Rus walls 20 cm, walkable walls 2.6 m). Observed on the Rus long wall: 75 mm always went through, while 20 mm and
  37 mm single hits did not. Sustained 20 mm fire on one spot grows that hole until it does go through (hit 56 of 62).
- **HE, HEAT and the rest:** they only pass openings that already go through.
- **The target is always struck:** a shell passes an existing opening only when that wall is not its weapon's target
  (`UWeaponState::GetCurrentTargetActor`, stored at launch). Fire ordered on a wall therefore keeps damaging it, even when
  its few aim points already sit inside holes. Barrage shells never punch through.
- **Tests** (`Tools/WallChunks/PassThrough/run_pass_through_test.sh`, 2026-12-06, RTS_ToCopySmall, DebugGame):
  - r1: a Pz IV G attacked a Soviet long wall. Both 75 mm APHE shells punched it and the wall 8 m behind it
    (`through=1`), and both walls lost health. A Luchs on the same setup made 47 hits, all `through=0`, and its wall
    behind stayed at full health.
  - r2 (lanes C to E added): a shell passed the pre-opened wall behind its target without damaging it (`through opening`).
    Shells that landed outside the opened stretch punched it normally. A Military concrete fence (field mode) let a
    75 mm shell through to the wall behind, then died. A walkable wall (slot mode, grid branch) stopped its shell. The
    Luchs bored through after 56 hits, so the lane B check is now "the first 10 hits stop".
  - Not exercised: HE/HEAT shells (the test shooters only fired AP/APHE), corner walls, and walls already placed in
    mission maps (the flag was confirmed only on freshly spawned walls: a Soviet child wall and a fence).
- Log: `LogProjectileWallPass Verbose` prints `RTS_WALL_PASS` for every punch (calibre, shell enum, through) and every
  pass through an opening.

## Nomadic buildings (2026-12-23)

`ANomadicVehicle` forwards hits to an optional `UWallHoleDamageComponent` on its Blueprint (`WallMeshComponentName` = `BuildingMeshComp`).
Used by the four placed Breakthrough buildings (`Docs/Units/BreakthroughPlacedBuildings.md`); nomads without the component behave as before.

- **Only as a building.** `ANomadicVehicle::TakeDamage` feeds the component while the status is `Building`, and `GetIsOwnerInTransition`
  refuses everything else, so a truck or a building under construction never gets a hole.
- **Packing up** calls `ClearAllDamage()`: all holes close and the intact materials return, because the mesh is going away.
- **Death.** The component listens to `OnUnitDies`, which is broadcast before the Blueprint death event removes the actor, and throws the
  pieces (`CollapseIntoPieces(false)`). A sale uses the same delegate and is skipped. `NoteIncomingShot` keeps the direction of the
  killing hit, because the owner dies inside `Super::TakeDamage`.
- **Co-op:** holes are published like every other owner's; a guest has not been tested with these buildings.
- **Test:** `-NomadicHolesValidate`, script `Tools/BreakthroughBuildings/run_holes_test.sh`.

## Open points

- The collapse reads as a blast, not a falling wall. Tune `CollapseSettings.DeathSpeedScale`, or add a slumping
  variant. Nothing is left on the ground after 3.6 s; the geometry collection left pieces for 30 s. A rubble mesh
  could stay.
- The holes have clean polygon outlines. The rim band (scorch and cracks) would cost hit positions in CPD; see the
  shader numbers in `WallHitMasking.md`.
- Chunks can float once everything under them is gone.
- Other walls: `SM_Wall_13` (corner, two slabs) needs its own run of the script (two slabs, its own outline). The
  sandbag wall and the refinery walls need a different cut.
- Save/load does not restore holes. Environment walls do not heal.
- Rus walls (fixed 2026-11-16): the original nav blockers stopped about 1.8 m short of the wall's end at the actor
  origin, so infantry and light vehicles pathed through there. The breach component's boxes now cover the full length.
- **Debris sizing (fixed 2026-11-09).** `BuildLayoutFromMesh` compared a chunk's triangle area, which counts every
  surface the chunk spans, with a debris piece's one-sided bounds area. So nearly every chunk got the largest piece,
  at up to 2×.
  - **Fix:** both are now measured the same way: the product of the two largest bounds sides. The pieces are copies of
    real chunks, so a chunk now maps to a piece of its own size at about 1.0×. `FWallChunk.Area` is unchanged.
  - **Applied:** all 9 bunker layouts were rebuilt with `Tools/WallChunks/rebuild_bunker_layouts.py`. Every bunker now
    uses all 8 pieces, at an average scale of 0.96 to 0.99 (before: one piece took 53 to 99% of the chunks).
  - **Checked:** PIE test hits on the Admin bunker threw chunk-sized pieces (`Tools/WallChunks/Bunkers/admin_debris_fix.png`).
- **LODs:** chunk meshes are LOD0-only (ZIS has 28k triangles at every distance). They need reduced chunk LODs, or the
  original LODs at range with the mask off.
- **Chunk budget:** the fracture tool also cuts undersides and hidden inner faces, so large bunkers get coarse 2 to 4 m
  chunks. Either skip faces that point down or are hidden, or raise the 100-chunk cap with more CPD floats.
- A white dome shows where the smoke renders on `UT_VehicleObstacle`. It may come from the map.

## Ruins with floors (2026-12-29)

`Docs/Environment/BerlinClimbableRuins.md`. What they use of this system: `UWallHoleDamageComponent::OnFieldChanged` tells after every
hit or breach that the wall has changed, `NavHalfHeight` of the tank breach keeps its nav boxes below the first floor, and the breach
leaves components with the tag `ClimbableRuinFloor` alone.

## Sections that fall (field mode; 2026-12-27)

A wall that loses its hold comes down as large pieces of itself. Off by default; on for the Berlin ruins.
`FWallSectionFallSettings SectionFall` on `UWallHoleDamageComponent` switches it: with `Look` (a `URuinFallSettings`, the
class the Paris ruins use) empty, a wall behaves exactly as before.

**When a section falls**

| Cause | What falls | Motion (`EWallFallKind`) |
|---|---|---|
| Shells | loose parts, and wall over an opening that is too wide to carry it (`FWallHoleField::AddLostSpans`) | `Loose` |
| Heavy tank, contact | the part the hull shoves out | `Pushed`, ahead of the hull |
| Heavy tank, passing | the wall over the hull | `Overhead`: hits the hull, slides off |
| Breach that brings down the whole run | the whole wall | `Toppled` |
| Death by gunfire | everything above a ragged line, `DeathFallShare` of the height | `Toppled`; the stump sinks as before |

- **Span rule:** wall over a gap falls inside a cone; its height is half the gap / `SpanSpread`. A pier narrower than
  `MinPierWidth` carries nothing. The wall holds on until `MinSpanArea` has lost its support, so several hits add up to one
  large fall. Loose parts under `MinArea` only throw debris.
- **Windows** count as gaps only together with damage: the mesh is traced once per mesh to learn where it has wall
  (`UWallSectionFallSubsystem::FindMasonry`).
- **Fallen sections go to the breach channel** of the field, so they do not use up the shell-hole budget, and shells and
  sight pass there. Navigation does not change: only a tank's breach opens the way.
- **A wall of which only a stump is left dies** (under 8 % of its wall above 70 cm).

**Code**

| File | Holds |
|---|---|
| `WallHoleFieldSections.cpp` | span rule, cutting a section into pieces, a mask texture per piece |
| `WallHoleSectionFalls.cpp` | the component's side: when, which kind, materials of the pieces, death |
| `WallSectionFallMotion` | the flight: fixed steps, seeded, tanks as boxes. No engine objects, unit tested |
| `WallSectionFallSubsystem.cpp` | pieces as copies of the wall mesh, one clock for all |
| `WallSectionFallEffects.cpp` | dust, sound layers, shake, stones, rubble that stays |

- **Pieces on a tank** (`KeepOffHull`): real contact of the turned box of the piece with two boxes per tank (hull and turret).
  It strikes, rubs, tips over the edge its middle is past and is worked off to the nearer side. Do not hold a piece up by
  its upright box: that box grows as the piece turns, and the piece hangs in the air. The foot of a slab on its edge
  crumbles on the roof (`CrumbleFoot`, up to half its length), or the slab balances there. Test: `WallSections.OnTank`.
- **Limits:** 72 flying pieces at once (a fall gets at most half of what is free; with none left it has dust, noise and rubble only), 18 puffs and 18 clouds per 2 s, 1200 stones per mesh (then the oldest move).
- **Ground smoke** (2026-12-28): with a `UWallFallSettings` as `Look` (`WallFallSettings.h`, child of the Paris class) every
  blow on the ground also makes large brown clouds, on top of the thin dust. A whole fall earns `area / AreaPerCloud` clouds
  (1 to `MaxPerFall`), handed out as its pieces land (`SlamPart` of it when they slam flat), so the smoke rolls out with the
  wall. Size follows the weight of piece and section and the speed of the blow. Own limits: `MaxPerHit`, `MaxPerFall`,
  `MaxAlive` for the whole map. Ruins without pieces get `CollapseShare` of the clouds at `CollapseScale`, spread over
  `CollapseSeconds`. Berlin: `DA_BerlinWallFall` with `NS_BerlinFallSmoke`, the smoke of the crushed garden and cemetery
  walls (`NS_Deploy_HeavyDust`: translucent, no dither) in a warmer brown. Values and colours: `GROUND_SMOKE` and
  `SMOKE_COLOURS` in `ruin_fall_build.py`; `FALL_ONLY=look` saves only these two assets, the Blueprints stay untouched.
- **Network:** host and guest each compute the fall from the same holes. Snapshots and late joins show the result without
  the fall. In the fog of war only the rubble appears.
- **Slot-hole walls** (E-series, B7, B8) with a `Look` get dust, sound, shake and rubble at their death
  (`PlaySlotWallCollapse`); no pieces.
- **Mask of a piece (12-28):** every piece is a copy of the whole wall mesh, and its mask texture clamps at the border. The
  mask therefore holds everything the piece shows (window openings too), with a cut-away margin. When it was sized by the
  masonry alone, an opening at the border repeated over the wall: pieces from the ground floor carried strips of every
  storey above with them, and tumbling pieces swung blocks into the sky.
- **One lump per piece (12-28):** wall across a window from the rest of its piece joins the piece it touches (`JoinLumps`).
- **What hangs on the wall** (sheets, ladders, flags) lets go as the top starts to fall (`OnTopStartsFalling`), one step per frame.
- **Setup:** `RTS.WallHoles.SetSectionFall Blueprint= Look=<asset|none> [MinArea=] [MinSpanArea=] [SpanSpread=] [MinPier=] [PieceArea=]
  [MaxPieces=] [DeathFall=]`. Berlin: `Tools/BerlinMap/ruinkit/ruin_fall_build.py`.
- **Tests:** `RTS.Environment.WallSections` (field, pieces, motion, ground smoke); pictures:
  `Tools/WallChunks/Breach/berlin_ruin_fall_test.py`.

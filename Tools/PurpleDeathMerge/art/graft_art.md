# Crawler graft for Ram and Quill Walker

The orchestrator can run `Source/Tools/PurpleDeathMerge/art/import_grafts.py` after the editor-use status check. It evaluates the offline cut, checks output names, and creates the mesh, close skin and glass, baked material and atlas, tell material, and cook label in `/Game/RTS_Survival/Units/PurpleDeath/Merge/Art`. If an output already exists, the import exits before creating anything. The cook label explicitly includes the mesh, all four local materials, the baked atlas, the existing specimen parent and Crawler normal map, and available local sound inputs. The mesh path and close cut still serve as Panel's icon source.

`python -B Source/Tools/PurpleDeathMerge/cut_grafts.py` verifies the three original model records and prints the manifest. The optional `--write-geometry` switch saves a compact payload under `Saved/PurpleFaction/merge/agents/graft`. The deferred import does not require that file. The report lists each cut and its result in `crawler_graft_manifest.json`.

The cut matches `head` on Flesh and Glass and the front `leg_01_b` and `leg_02_b` on Bone at a mean weight of 0.5 or greater. It trims the collar at source Z 124 cm and talons at Z 55 cm. The close cut retains every original glass position and its static specimen material, centre and radii. At distance, flesh and ivory are baked into vertex colours. The same 20 donor glass planes share a 128 × 128 atlas. It samples the five-turn red interior from each pane in rest space and pads the tile borders. The baked material pulses only that interior mask.

| View | Triangles | Sections | Geometry |
|---|---:|---:|---|
| Close | 1,409 | 2 | Original Crawler LOD1 cut with static glass |
| At 30 m | 594 | 1 | Crawler LOD2 cage, pair of talons and panes |
| At 50 m and beyond | 180 | 1 | 44 collar, 60 outer rib, 56 claw and 20 pane triangles |

The far collar uses two 12-point contours from the donor's Flesh surface. The 30 cage ribs keep their outward quads from the source LOD3 prisms. The two far talon bases sit 1.346 cm and 0.188 cm from the cage. Ram and Walker mount scales stay at 0.447477 and 0.729384. The skin, ivory and pane palette contains no volcanic glass.

Asset screen sizes are 1 / .020 / .01165. Using the game capture reference of 90° FOV and the engine's default vertical FOV axis gives projected diameters of .011779 / .007068 for Ram and .019200 / .011520 for Walker at 30 / 50 m. The reference distances measure line of sight to the graft, so 56° pitch needs no height conversion. Gameplay zoom reaches 52 m of spring arm according to `Config/DefaultGame.ini:433`. The reference FOV is in `GrenadeThrowPreviewTestSubsystem.cpp:58`. The View also selects the baked tiers at 30 m and 50 m for the local camera to enforce the budgets across FOV and host scales. Both baked tiers omit claw twitch. Concurrent cord, fan, wire and spring geometry totals at most 88 triangles in one section if all four draw together.

## Local audio inventory

The following paths share the directory `/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds/`. Source descriptions come from `Source/Tools/PurpleDeathGrowth/sounds/pd_listen.py:21,28,30,33–34`. The creature attenuation `Att_PD_Single` also appears in `Source/Tools/PurpleDeathUnits/play/build_blueprints.py:152,220`. The Crawler stab, Ram drill and quill shot cues are already paired with weapon actions in that file at lines 185, 236 and 245.

| Moment | Object path in that directory | Evidence or gap |
|---|---|---|
| Payment | `S_PD_Lancet_Strike.S_PD_Lancet_Strike` | Pierce by the growth Lancet. Pitch varies with the paid count and plays at most four times per rolling second in the local world. |
| Half | `S_PD_NestClench.S_PD_NestClench` | Cloth-and-tissue tension stand-in. Dedicated glass tension is missing. |
| Completion | `S_PD_NestClenchDeep.S_PD_NestClenchDeep` | Deeper nest clench stand-in. Dedicated low double knock is missing. |
| Cancellation | `S_PD_VehicleFreed.S_PD_VehicleFreed` | A quiet release stand-in. Dedicated exhale is missing. `S_PD_Breath` is a loop. |
| Breach fan | `S_PD_Lancet_Warning.S_PD_Lancet_Warning` | Existing short dry ticks at the frozen origin. Dedicated lateral tick pattern is missing. |
| Wire placement | — | Missing taut pluck. The existing `S_PD_Cord` is a loop. |
| Wire spring | `S_PD_CordSnap.S_PD_CordSnap` | Local cut-cord snap at the visible contact. |
| Order acceptance | — | Missing dry scrape and local acceptance event in the frozen View handoff. Contact is a later transition. |

Game captures still need to check moving clearance, uneven ground, donor recovery after cancellation, death, red thread and silhouette at each LOD transition, cue balance and actual render cost. The donor lunge settles through the existing solver. Immediate lunge cancellation remains unavailable. The cord draws absorption when the actual donor was visible, then the effect is released. The game never spawns a replacement donor or debris.

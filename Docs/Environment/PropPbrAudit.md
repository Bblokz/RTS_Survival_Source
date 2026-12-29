# Props that still need PBR work (2026-12-26)

**Progress, evening of 2026-12-26 (rows 1-6 and 20-26 were worked on; the row texts below describe the state before that):**

| Rows | State |
|---|---|
| 3, 4, 5 | Fixed and saved; shaders compile; not seen in game |
| 6 | Saved: Kursk (2), Paris streets (accepted on the real map), pylons (3), and 9 more masters with the same fault. Also saved 12-27: `M_BerlinFurniture`, `M_Prypyat_PropWood`, `M_BF_Trim`, `MM_Rus_SandBag_01` (`_WallHoles`). The three generator scripts are fixed but not run |
| 2 | All eight instances saved (last two 12-27); dead willow and log compared in a test scene |
| 1 | Saved 12-27, compared before/after in a test scene. Roughness = R with the sRGB decode undone. The mossy concrete part of the atlas has no RAOM data (all 0): there roughness is 0.9 and specular stays 0, as before. A constant specular 0.5 there washes the moss out to grey |
| 21, 22, 24, 25 | Done and saved, compared before/after in a test scene |
| 20, 23 | Done and saved 12-27, rendered from the saved files |
| 26 | Not a fault: the black scratches are the owner's choice of 2026-11-17 |

Nothing is pending. Backups: `Saved/PbrAudit/backup_look/` and `backup_before_wiring/`.

The audit itself was read-only and nothing was rendered for it. Scope: 4,855 meshes used by 36 maps or the environment
Blueprints, 1,017 lit materials in use. Values come from the material graphs and the texture pixels. `M_OldCar` is left out (other session).
"Maps" = maps that reference it, not how often it is placed. "Crushable" = at least this many Blueprints
with crush setup, own or inherited (crop fields, trees and spline fences crush in C++ and are not counted).
Whether a prop *looks* flat is a prediction until someone sees it in game.

## A. Wrong or missing wiring (small fixes)

The wiring faults are read straight from the graphs. Which channel holds what is inferred from the pixels: confirm it when fixing.

| # | Material | Props | Maps | Crushable | What is wrong | Fix |
|---|---|---|---|---|---|---|
| 1 | `BarrierAtlas_RAOM_Mat` | hedgehogs, tank traps, barbed wire, road barriers, pylons (9) | 23 | 7 | Roughness map (R) is plugged into Specular; Roughness is empty (= constant 0.5) | Move the R wire to Roughness |
| 2 | `MI_Env_DeadTree_1` (+ `_Ash`, `MI_WinterLarch_Bark`, wall-hole versions) | dead trees, snags, larch trunks (44+) | 26 | 26 | Wood is 84% metallic: the map's blue channel feeds Metallic but looks like AO/cavity | `UseMetallicTexture` off, `MetallicScalar` 0 |
| 3 | `M_DumpsterAtlas` | dumpsters (10) | 2 | 3 | Roughness map (A) is plugged into Specular; Roughness is empty | Move the A wire to Roughness |
| 4 | `M_PostApoBridges` | broken road bridges (7) | 3 | - | No roughness, though `T_PostApoBridgeAtlas__Roughness` exists | Wire the existing map |
| 5 | `M_BigGenerator` | big generator (1) | 2 | - | No roughness or metallic, though `Big_generator_metallic` exists | Wire metallic, derive roughness |
| 6 | 8 `_WallHoles` masters: `M_BerlinFurniture`, `M_KU_Destructible`, `M_KU_DestructibleR2`, `M_ParisStreets`, `M_Prypyat_PropWood`, `M_Electric_trellis_1/2/3` | same props while they use the shell-hole material | - | - | Roughness reads red (AO, or metallic on the pylons) instead of green | `Source/Tools/WallChunks/make_wall_holes_material.py:237` connects output `''`; it must pass the original output name, as `make_wall_field_holes_material.py:289` does. Same line in `WallChunks/bunker_chunks_ue.py:166` and `WreckHoles/make_wreck_holes_material.py:191`; the masters those two made were not checked. Then fix the 8 masters |

## B. No roughness (and mostly no metallic) map at all: needs new maps, like the cars

| # | Material | Props | Maps | Crushable |
|---|---|---|---|---|
| 7 | `M_PostApo_CarAtlas2` | post-apo cars 1, 2, 3, 5 (their second material, `M_PostApo_CarAtlas_1`, is fine) | 6 | 5 |
| 8 | `M_CactusAtlas` (+ Blue) | cacti (22) | 8 | 19 |
| 9 | `M_ScavObj_VehicleParts` | scavenge vehicle-part piles (4 + fracture versions) | 5 | - |
| 10 | `M_Barbed_1` | barbed wire on military walls and refinery walls (11) | 3 | 4 |
| 11 | `M_ForgottenHosuesNuclear_Atlas` | forgotten houses and warehouses (5); has metallic, no roughness | 4 | - |
| 12 | `M_IndustryRotor` | industry rotors (3); only a colour texture, no normal | 1 | - |
| 13 | Destroyed tanks: `M_T34_`, `M_KV_1_`, `M_KV_IS_`, `M_IS_1_`, `M_T28_`, `M_BT_7_`, `M_sdkfz_231_` `Destroyed`, `M_ScavObj_Puma`, `M_PZ15cm_`, `M_PzI150mmBison_DF_` `Destroyed` | tank wrecks | found through environment assets, no direct map use | - |
| 14 | `M_DeadTreeMasked` | dead willow cards (5); colour only, constant 0.5 (wood wants about 0.9) | 14 | 1 |

## C. Metal props with no metallic, or one flat value

| # | Material | Props | Maps | Crushable | Evidence |
|---|---|---|---|---|---|
| 15 | `M_General` (`MI_Props_1`, `_2`, `_3`) | airport barrels, fences, drain pipes, missiles, floodlights, crates | 26 | - | Master has no Metallic input. Roughness is good. Biggest single win |
| 16 | `M_ScorchAtlas` | cranes, water tank and tower, silo, pipes, scaffolding, steel structures; also concrete fences and highrises | 23 | 7 | No Metallic input. Roughness is good. Needs a mask, since concrete shares it |
| 17 | `M_PoleSteel` | street poles (5) | 15 | 6 | Roughness 0.03, metallic 0.92: close to a mirror, no variation |
| 18 | `M_Electric_trellis_1/2/3` | power pylons | 7 | - | Roughness about 0.31 and metallic 0.90, nearly constant |
| 19 | `MI_metal` (`MM_seamless_tiled`) | power station, fallen crane, container platform (23) | 6 | - | Roughness 0.21 +-0.01, metallic fixed 0.6 |
| 20 | `M_Prypyat_PropMetal`, `M_Prypyat_PropPaint` | fuel drums, service crates, barricade, metal debris | 5 | 4 | Constants only (0.72/0.52 and 0.68/0.38), no normal |
| 21 | `M_SteelTowersAtlas` | steel towers (10) | 2 | 9 | Metallic 0. Roughness is good |
| 22 | `M_PolesieSigns` | road and rail signs (8) | 2 | 8 | Constant 0.78, metallic 0, no normal |
| 23 | `M_OW_Kit` (15+ instances) | Oder-Warthe stations, Leitturm relay, clue props, ore base parts (53) | 8 | - | Every instance is one roughness and one metallic number, no normal |
| 24 | `M_WAR_LCT_Shader`, `M_WAR_LivingRiver` | Warsaw street and river props (about 40) | 1 | 11 + 17 | Constant 0.80-0.95, metallic 0 |
| 25 | `M_FarmTractor` | STZ-1 and S-65 tractors and wrecks | 6 | 2 | Same profile as the old cars: metallic 0.01-0.02, normal almost flat (slope 0.008), roughness 0.81 +-0.08 |
| 26 | `MI_SupplyPoint_CraneSteel` | supply point crane (4) | 7 | - | Codex: `PaintMetallic` 0 also zeroes the bare scratches, so chips never look like steel |
| 27 | `M_FL_FL_*` (split steel, charred cab, oxide, T-34 parts) | Frozen Lake convoy wrecks | 5 | 1 | Metallic 0 on steel; rubber, steel and oxide show the same roughness numbers (0.67 +-0.05) |
| 28 | `M_container_blue/gray/green/white` | containers, cabins, silos | 16 | 5 | Roughness and normal are good, but paint is 80-100% metal. Mild |

## D. Concrete, stone or wood marked as metal

| # | Material | Props | Maps | Value |
|---|---|---|---|---|
| 29 | `MI_concrete` (`MM_seamless_tiled`) | power station rubble (10) | 6 | metallic 0.70 |
| 30 | `M_RusBunker_Concrete` + instances and hole versions | Soviet bunkers, ForgeStation, industrial walls (21) | 6 | metallic 0.60, roughness clips to 1.0 |
| 31 | `MI_ModernRoad_stone/_wood`, `MiModernRoad_road` | modern bridge | 2 | metallic 0.50 |

## Order I would do it in
1. Section A: mostly rewiring, no new textures. Items 1 and 2 cover 23 and 26 maps.
2. Section D: one number each.
3. `M_General` and `M_ScorchAtlas` metallic masks (15, 16).
4. Post-apo cars, vehicle parts and cactus maps (7, 8, 9) and tractors (25), with the old-car bake approach.
5. The rest per mission.

## Left alone on purpose
- `M_BerlinRuin`, `M_ParisRuin` and their hole versions are Fully Rough for performance.
- Foliage, birds, cloth and glass with constant roughness.

## Not flagged by the numbers (not the same as proven good)
`M_MasterPainter1` (military crates, silo, truck), `M_BerlinFurniture`, `M_FarmBuildings`, `M_ZoneIndustry_Atlas2`,
Greenhouse and Wrack steel. The numbers cover a whole texture, so one flat region in an atlas can hide.

## Not judged
- 124 materials on Material Attributes masters (QuarryEnv, IndustrialZone, Megascans) could not be scored. The instances sampled from
  the main masters carry roughness and normal textures, so low suspicion.
- 214 materials depend on vertex colour, world position or shader code. Two Codex agents read the 115 masters with shader code:
  `Saved/PbrAudit/codex/custom_*_out.json` (9 flat, 24 weak, 8 unknown).

## Needs a look in game (GPU)
Hedgehogs, a dead tree, a street pole, a power pylon and a tractor beside a tank, to confirm the ranking before new maps are made.

Per-material numbers, meshes and maps: `PropPbrAudit.csv`.

## Normal maps (2026-12-27)
Checked by strength (average slope) and direction (Unreal wants DirectX green). Maps made by Codex `gpt-6.2-sol`, scripts in
`Source/Tools/PropNormals` (they were run from `Saved/PbrAudit`, paths assume that), old assets in `Saved/PbrAudit/normals/backup`.

| State | What |
|---|---|
| Saved, stronger map | `T_Metal_1_N`, `T_Metal_2_N`, `T_Steel_1_N`, `T_Electric_trellis_1/2/3_N`, `T_PostApo_HouseAtlas_Normal`, `T_RoadBlock1_1_Normal`, `T_RoadBlock2_2_Normal`, `T_woodpallet_Normal`, `T_WAR_Esc_Ashlar_N`, `T_WAR_RIV_Hull_N`, `T_WAR_RIV_Paint_N`, `T_PSeine_Steel_N`, `T_PSeine_Hull_N`, `T_PSeine_Props_N` (28 Dec) |
| Saved, had none | `M_PostApoBridges`, `M_BigGenerator`, `M_Land_rig`, `M_Prypyat_RidgeConcrete` (+ `_WallHoles`), `M_Prypyat_KitSteel` (uses the PropMetal normal). One extra texture sample each |
| Saved 28 Dec, stronger map | `T_BerlinFurniture_N`, `T_BF_Radar_FieldSteel_NormalDX`, `T_BF_Trim_NormalDX` |
| Tried and put back | `T_Metal_Gold_N` (scrap metal, ore, polished marble, copper: washed out the dark tones), Frozen Lake wreck materials (stronger map shows the UV seams) |
| Direction fixed 28 Dec (`flip_green_channel`) | the 17 textures in `flip.txt`, without `T_FL_Fracture_NormalDX` (also upside down, but weak and shared with the ice: left) |
| Looked at, left | `T_Pump_Station_N` (old map is good) |
| Upside down on live tanks, owner's call | T-34/85, Panzer III E, Panther, BT-7, KV-1, IS-1, Panzer IV, Marder |

`normals_proof.py` renders a dome in both directions: the DirectX dome looks raised, the other one dented. The first render showed
too much grain on the generator and bridge concrete and rough window glass on the house; `after_render_fixes.py` corrects these.
Land rig and `M_Prypyat_RidgeConcrete_WallHoles` compiled but were not rendered.

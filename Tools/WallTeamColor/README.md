# Soviet wall team colour stripe

The player's Soviet walls show one team colour stripe with dark pinstripes (1.8-2.3 m, upright and sloped faces).
Details: `Docs/Rendering/TeamColorShaders.md`, "Soviet walls".

| Script | What it does |
|---|---|
| `run_inventory.py` | Headless, read-only: wall Blueprints, meshes (OBJ) and textures to `Saved/WallTeamColor/inventory` (reuses `AircraftTeamColor/ue_air_inventory.py`). |
| `wallrender.py` | Software renderer with a per-pixel shader that sees texture colour, object-space position and normal. |
| `stripe_mock.py` | Stripe variants A-E on two walls -> `Saved/WallTeamColor/mock/stripes.jpg`. |
| `pieces_mock.py [max_nz]` | One stripe on every wall piece, both faces. |
| `run_users.py` / `ue_wall_users.py` | Headless, read-only: who uses the wall materials, the hole material chain, the `_At50` meshes. |
| `ue_wall_stripe.py` | Headless (via `infcamo.run_python`): `MF_TeamColor_WallStripe`, the `M_Nuclear_Tower_Soviet_WallStripe` copy, its `_Soviet2` instance and the splice into `M_Nuclear_Tower_Soviet_WallHoles`. Safe to re-run; the stripe numbers are at the top. |
| `run_bps.py` / `ue_wall_bps.py` | Headless on the DebugGame editor: the 12 `_Soviet` wall Blueprints point their mesh at the stripe material and set `bShowPlayerTeamColor`. Needs a build that has that property. |

In-game check: `Source/Tools/UnitPortraits/run_capture.sh Saved/WallTeamColor/capture_list2.txt ...`
(`-UnitPortraitRtsView`), and the delivery test `Source/Tools/TeamColor/run_team_weapon_team_color_test.sh`.

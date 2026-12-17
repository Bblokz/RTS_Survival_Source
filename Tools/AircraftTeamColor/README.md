# Soviet aircraft team colour study (2026-12-17)

Offline study for putting the player team colour (custom primitive data 4-7, `FRTS_TeamColor`, same as the vehicle
CamoSwap / GreyGlaze in `Docs/Rendering/TeamColorShaders.md`) on the Soviet airframes. Nothing in Content is changed;
work files go to `Saved/AircraftTeamColor`. The owner gives pointers for the procedural mask next.

| file | what |
| --- | --- |
| `ue_air_inventory.py` + `run_inventory.py` | headless, read-only: aircraft Blueprints, slot materials, which texture/channel feeds Base Color, Normal, Metallic, Roughness, AO; exports textures and frame meshes |
| `aircraft.py` | frame list (mesh, diffuse, normal, packed PBR + channel order) and twcamo bake (`python aircraft.py`) |
| `features.py` | metal / normal detail / red key / AO as textures to render in 3D |
| `panels.py` | cuts the paint into panels along the panel lines (normal-map high-pass, AO lines; Pe-8: its metallic map) |
| `drafts.py` | mask drafts A (red paint), B (panels by place: nose, fin, wing tips), C (B + red bands, stars kept) |
| `render_sheet.py`, `compare_sheet.py` | software renders (RTS camera, rear-low, top, RTS size) |

Frames: Il-2 (`M_SturmovicAtlas`, also all prop meshes), Su-2 / Yak-3 / MiG-21 (`M_RusStrike_Airframe` instances, RAOM:
R rough, G AO, B metal), Po-2 (`M_PO2`, ORM: R AO, G rough, B metal), Pe-2 (`M_PE2`: diffuse + normal only, no PBR map),
Pe-8 (`M_PE8`: its "metallic" texture is a grey panel-line map, ~0.11-0.17 everywhere; overlapping cockpit UVs).

## In the game (2026-12-17, owner's pick: draft A, stars kept red)

`make_masks.py` bakes `masks/T_<Aircraft>_TeamMask.png` (red paint; stars, lettering and bare metal left out) and
`ue_air_team_color.py` (run through `run_team_color.py`, headless) builds `MF_TeamColor_MaskGlaze`, imports the masks
and splices the function before Base Color of `M_RusStrike_Airframe` (Su-2, Yak-3, MiG-21 instances), `M_PO2`, `M_PE2`
and `M_PE8`. `AAircraftMaster::BeginPlay` writes the player's colour. In-game check: `capture_sheet.py` after a
portrait capture of `Saved/AircraftTeamColor/capture_list.txt`. Details: `Docs/Rendering/TeamColorShaders.md`
"Soviet aircraft".

"""Statistics of every material made for SK_Kursk (GPU editor only; a -nullrhi editor compiles no real shaders). Read-only.

    python ku_cmd.py --timeout 900 ku_shader_check.py

Afterwards search the editor log for "Failed to compile" and "too many SRVs"."""
import unreal

MATERIALS = ("/Game/RTS_Survival/Materials/ground/Landscape/Kursk/M_LS_Kursk", "/Game/RTS_Survival/Materials/ground/Landscape/Kursk/MI_LS_Kursk",
             "/Game/RTS_Survival/Materials/Sky/M_LF_KurskSky", "/Game/RTS_Survival/Blueprints/Environment/Trenches/SteppeFieldTrench/Materials/M_SteppeFieldTrench",
             "/Game/RTS_Survival/Maps/Skirmish/SK_Kursk/MI_KU_StreamWater2")
paths = [p for p in MATERIALS]
for folder in ("/Game/RTS_Survival/Blueprints/Environment/Kursk/Materials", "/Game/RTS_Survival/Blueprints/Environment/Trenches/SteppeFieldTrench"):
    paths += [str(p).split(".")[0] for p in unreal.EditorAssetLibrary.list_assets(folder, True) if "/M_" in str(p) or "/MI_" in str(p)]
for path in sorted(set(paths)):
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        print("absent", path)
        continue
    s = unreal.MaterialEditingLibrary.get_statistics(unreal.load_asset(path))
    print("%-24s pixel %d vertex %d samplers %d vt %d" % (path.rsplit("/", 1)[1], s.num_pixel_shader_instructions, s.num_vertex_shader_instructions,
                                                          s.num_samplers, s.num_virtual_texture_samples))

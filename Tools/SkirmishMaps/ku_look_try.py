"""Light and ground variants on a few views (GPU editor; changes the open map in memory only)."""
import importlib
import ku_capture as cap
import ku_light
import unreal

VARIANTS = {
    "ash": dict(sun_lux=5.0, sun_color=(1.0, 0.89, 0.74), sky_cube="/Game/RTS_Survival/Materials/CubeMaps/RTS_AshfallCube_Tex", sky_intensity=1.8,
                sky_color=(0.80, 0.88, 1.0), saturation=0.88, contrast=1.02, gain=(1.0, 1.0, 1.0), shadow_tint=(0.97, 1.0, 1.05)),
    "frost": dict(sun_lux=5.0, sun_color=(1.0, 0.86, 0.68), sky_cube="/Game/RTS_Survival/Materials/CubeMaps/RTS_FrostDawnCube_Tex", sky_intensity=1.8,
                  sky_color=(0.90, 0.95, 1.0), saturation=0.88, contrast=1.02, gain=(1.0, 1.0, 1.0), shadow_tint=(0.97, 1.0, 1.05)),
}
MI = "/Game/RTS_Survival/Materials/ground/Landscape/Kursk/MI_LS_Kursk"
VIEWS = ("rts_hill_west", "bridge", "hero_from_west", "kolkhoz")


def ground(**scalars):
    mi = unreal.load_asset(MI)
    for k, v in scalars.items():
        mel = unreal.MaterialEditingLibrary
        print(k, mel.get_material_instance_scalar_parameter_value(mi, k), "->", v)
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    unreal.MaterialEditingLibrary.update_material_instance(mi)


def run(name, tag, views=VIEWS, wait=70, **more):
    importlib.reload(ku_light)
    ku_light.apply(**dict(VARIANTS.get(name, {}), **more))
    return cap.shots_hrs(tag, wait_ticks=wait, only=views)


def tint(**vectors):
    mi = unreal.load_asset(MI)
    for k, v in vectors.items():
        unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v, 1.0))
    unreal.MaterialEditingLibrary.update_material_instance(mi)


VARIANTS["dusk"] = dict(VARIANTS["ash"], sun_lux=5.5, sun_color=(1.0, 0.84, 0.62), sky_intensity=1.5, sky_color=(0.70, 0.82, 1.0), bias=-0.75,
                        contrast=1.06, saturation=0.95, shadow_tint=(0.94, 1.0, 1.08), vignette=0.32)
VARIANTS["storm"] = dict(VARIANTS["ash"], sun_lux=6.5, sun_color=(1.0, 0.87, 0.68), sky_intensity=1.3, sky_color=(0.62, 0.78, 1.0), bias=-1.05,
                         contrast=1.05, saturation=1.0, shadow_tint=(0.92, 1.0, 1.10), vignette=0.34)

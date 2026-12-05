"""Renders the metal rails resource mesh as a cut-out for compose_harvest_metal_icon.py (commandlet only, never the
shared editor; run_render.ps1 starts it). Uses the global ability icon renderer (ue_render_unit.py via
render_ability_parts.py) on the empty template map; the renders land in Saved/GlobalAbilityIcons/renders as HMI_<job>_*.

The rails are the field that reads as the HUD's metal icon (a stack of steel beams). The camera looks down at the pile
from higher up, like the radixite in T_AB_Harvest.
"""
import unreal

STUDIO_MAP = "/Engine/Maps/Templates/Template_Default"
METAL = "/Game/RTS_Survival/Blueprints/Resources/Metal/Meshes/"
LOG = "[HarvestMetalIcon] "

unreal.EditorLoadingAndSavingUtils.load_map(STUDIO_MAP)
unreal.SystemLibrary.execute_console_command(None, "r.TextureStreaming 0")
exec(open(r"D:/UE5Projects/RTS_Survival/Source/Tools/GlobalAbilityIcons/render_ability_parts.py").read())

TOP = dict(elevation=34.0, padding=0.95, res=1024, light_intensity=9.0, ambient_intensity=3.0)
RAILS = METAL + "SM_MetalResource_rails"
# The beams are about 15x longer than the stack is thick and read as sticks at 32 px; shortened along their length
# they make a compact beam stack like the HUD's metal icon. Which local axis is the length is not known up front, so
# both are rendered; the yaws put the beam ends three-quarters towards the camera (azimuth 40).
SHORT_X = (0.2, 1.0, 1.0)
SHORT_Y = (1.0, 0.2, 1.0)
HMI_JOBS = {
    "Rails_SX_Y5": dict(parts=[dict(asset=RAILS, yaw=5.0, scale=SHORT_X)], azimuth=40.0, **TOP),
    "Rails_SX_Y75": dict(parts=[dict(asset=RAILS, yaw=75.0, scale=SHORT_X)], azimuth=40.0, **TOP),
    "Rails_SY_Y5": dict(parts=[dict(asset=RAILS, yaw=5.0, scale=SHORT_Y)], azimuth=40.0, **TOP),
    "Rails_SY_Y75": dict(parts=[dict(asset=RAILS, yaw=75.0, scale=SHORT_Y)], azimuth=40.0, **TOP),
}

# A commandlet never ticks: the first capture can come out before shaders and textures are in, so render twice.
for attempt in range(2):
    for name, job in HMI_JOBS.items():
        job = dict(job)
        parts = job.pop("parts")
        unreal.SystemLibrary.execute_console_command(None, "Editor.AsyncAssetCompilationFinishAll")
        try:
            render_scene("HMI_" + name, parts, sockets=POINTS, **dict(LOOK, **job))
            unreal.log(LOG + "RENDERED HMI_%s pass %d" % (name, attempt + 1))
        except Exception as error:
            unreal.log_error(LOG + "render %s failed: %s" % (name, error))
unreal.SystemLibrary.execute_console_command(None, "r.TextureStreaming 1")

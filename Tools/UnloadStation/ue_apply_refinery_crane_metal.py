# Puts the refinery tanks' metal (M_RefineryCrane_TankMetal, made by ue_make_refinery_crane_metal.py) on both refinery
# unload cranes. The grab head and jaws are the HQ crane's meshes, so the refinery gets its own copies and the HQ crane
# keeps its steel. The rope stays as it is.
# Headless, with no editor or game holding the crane assets:
#   UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
# Set the environment variable RTS_DRY_RUN=1 to check everything without saving. Idempotent.
import os

import unreal

BASE = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/'
DST = BASE + 'GerEco/OpelBlitz_Ref/UnloadCrane'
HQ_DST = BASE + 'SKDFZ-7/UnloadCrane'
METAL = DST + '/M_RefineryCrane_TankMetal'
MESHES = ['SM_RefUnload_Portal', 'SM_RefUnload_Turret', 'SM_RefUnload_Boom1', 'SM_RefUnload_Boom2',
          'SM_RefUnload_Ram1Cyl', 'SM_RefUnload_Ram1Rod', 'SM_RefUnload_Ram2Cyl', 'SM_RefUnload_Ram2Rod',
          'SM_RefTwin_LuffPedestal', 'SM_RefTwin_LuffHouse', 'SM_RefTwin_LuffBoom', 'SM_RefTwin_LuffJib',
          'SM_RefTwin_LuffTie']
# Refinery copy -> (HQ mesh, station property).
COPIES = {
    'SM_RefUnload_GrabHead': ('SM_HQUnload_GrabHead', 'grab_head_mesh'),
    'SM_RefUnload_Jaw': ('SM_HQUnload_Jaw', 'jaw_mesh'),
}
STATIONS = ['BP_RefineryUnloadStation', 'BP_RefineryTwinUnloadStation']
DRY_RUN = os.environ.get('RTS_DRY_RUN') == '1'
LOG = 'RTS_CRANE_METAL'


def log(msg):
    unreal.log_warning('%s %s' % (LOG, msg))


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing %s' % path)
    return asset


def copy_mesh(name, source):
    path = '%s/%s' % (DST, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return load(path)
    copy = unreal.EditorAssetLibrary.duplicate_asset('%s/%s' % (HQ_DST, source), path)
    if copy is None:
        raise RuntimeError('copy failed: %s' % path)
    return copy


def set_metal(mesh, metal):
    # Team-painted parts wear an instance of the metal or of the camo (ue_team_color_cranes.py,
    # ue_panther_camo_cranes.py): keep it.
    current = mesh.static_materials[0].material_interface
    if current is not None and current != metal and current.get_base_material().get_name() in (metal.get_name(), 'M_Crane_PantherCamo'):
        log('%s keeps %s' % (mesh.get_name(), current.get_name()))
        return
    slots = len(mesh.static_materials)
    for slot in range(slots):
        mesh.set_material(slot, metal)
    log('%s slots=%d -> %s' % (mesh.get_name(), slots, [m.material_interface.get_name() for m in mesh.static_materials]))


def set_station_meshes(name, copies):
    bp = load('%s/%s' % (DST, name))
    cdo = unreal.get_default_object(bp.generated_class())
    for copy_name, (_, prop) in COPIES.items():
        cdo.set_editor_property(prop, copies[copy_name])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log('%s %s' % (name, [cdo.get_editor_property(prop).get_name() for _, prop in COPIES.values()]))
    return bp


metal = load(METAL)
copies = {name: copy_mesh(name, source) for name, (source, _) in COPIES.items()}
meshes = [load('%s/%s' % (DST, name)) for name in MESHES] + list(copies.values())
for mesh in meshes:
    set_metal(mesh, metal)
stations = [set_station_meshes(name, copies) for name in STATIONS]
if DRY_RUN:
    log('DRY RUN, nothing saved')
else:
    failed = [a.get_name() for a in meshes + stations if not unreal.EditorAssetLibrary.save_loaded_asset(a, False)]
    log('SAVE FAILED %s' % failed if failed else 'saved %d assets' % len(meshes + stations))
log('DONE')

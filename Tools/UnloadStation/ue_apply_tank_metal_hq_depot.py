# Puts the refinery tanks' metal (M_RefineryCrane_TankMetal, see ue_make_refinery_crane_metal.py) on the HQ loop crane
# and on the metal depot's bucket elevator. The rope, crystal and ingot meshes stay as they are.
# Headless, with no editor or game holding the assets:
#   UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
# Set the environment variable RTS_DRY_RUN=1 to check everything without saving. Idempotent.
import os

import unreal

BASE = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/'
REFINERY = BASE + 'GerEco/OpelBlitz_Ref/UnloadCrane/'
HQ = BASE + 'SKDFZ-7/UnloadCrane/'
DEPOT = BASE + 'GerEco/Opel_MetalVault/UnloadElevator/'
METAL = REFINERY + 'M_RefineryCrane_TankMetal'
MESHES = [HQ + 'SM_HQUnload_Rail', HQ + 'SM_HQUnload_TrolleyBody', HQ + 'SM_HQUnload_GrabHead',
          HQ + 'SM_HQUnload_Jaw', DEPOT + 'SM_DepotElevator_Frame', DEPOT + 'SM_DepotElevator_Apron',
          DEPOT + 'SM_DepotElevator_Bucket', DEPOT + 'SM_DepotElevator_Pulley']
DRY_RUN = os.environ.get('RTS_DRY_RUN') == '1'
LOG = 'RTS_CRANE_METAL'


def log(msg):
    unreal.log_warning('%s %s' % (LOG, msg))


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing %s' % path)
    return asset


def set_metal(mesh, metal):
    # Team-painted parts wear an instance of the metal or of the camo (ue_team_color_cranes.py,
    # ue_panther_camo_cranes.py): keep it.
    current = mesh.static_materials[0].material_interface
    if current is not None and current != metal and current.get_base_material().get_name() in (metal.get_name(), 'M_Crane_PantherCamo'):
        log('%s keeps %s' % (mesh.get_name(), current.get_name()))
        return
    for slot in range(len(mesh.static_materials)):
        mesh.set_material(slot, metal)
    log('%s -> %s' % (mesh.get_name(), [m.material_interface.get_name() for m in mesh.static_materials]))


metal = load(METAL)
assets = [load(path) for path in MESHES]
for mesh in assets:
    set_metal(mesh, metal)
if DRY_RUN:
    log('DRY RUN, nothing saved')
else:
    failed = [a.get_name() for a in assets if not unreal.EditorAssetLibrary.save_loaded_asset(a, False)]
    log('SAVE FAILED %s' % failed if failed else 'saved %d assets' % len(assets))
log('DONE')

"""Probe: the DShK pit gun's material slots, M_IS2's skeletal usage, and material overrides in the DShK turret BP."""
import unreal
GUN = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Meshes/SK_DShKPit_Gun'
TURRET = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Turrets/RTS_BP_EmbTurret_RusDShKPit'
IS2 = '/Game/RTS_Survival/Blueprints/Turrets/Russian/HullWeapons/Meshes/M_IS2'
def log(*a): unreal.log('WPD ' + ' '.join(str(x) for x in a))
mesh = unreal.load_asset(GUN)
for m in mesh.get_editor_property('materials'):
    log('slot', m.get_editor_property('material_slot_name'), m.get_editor_property('material_interface').get_path_name() if m.get_editor_property('material_interface') else None)
is2 = unreal.load_asset(IS2)
root = is2
while isinstance(root, unreal.MaterialInstance): root = root.get_editor_property('parent')
log('IS2', type(is2).__name__, 'root', root.get_path_name(), 'skeletal', root.get_editor_property('used_with_skeletal_mesh'))
bp = unreal.load_asset(TURRET)
cdo = unreal.get_default_object(bp.generated_class())
for c in cdo.get_components_by_class(unreal.MeshComponent):
    log('cdo comp', c.get_name(), [m.get_path_name() if m else None for m in c.get_editor_property('override_materials')],
        c.get_editor_property('skeletal_mesh_asset').get_name() if isinstance(c, unreal.SkeletalMeshComponent) and c.get_editor_property('skeletal_mesh_asset') else '')
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
for h in sds.k2_gather_subobject_data_for_blueprint(bp):
    o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h))
    if isinstance(o, unreal.MeshComponent):
        mats = o.get_editor_property('override_materials')
        log('bp comp', o.get_name(), [m.get_path_name() if m else None for m in mats])
for p in unreal.EditorAssetLibrary.find_package_referencers_for_asset(GUN, False):
    log('ref', p)

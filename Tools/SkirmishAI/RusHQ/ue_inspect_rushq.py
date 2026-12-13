"""Inspect what the Soviet skirmish HQ (Rus_HQ_Truck, a Light Forge child) is built from. Read-only, no saves."""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/RusHQ/'
FORGE = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT1/Opel_LightForge/Ger_Forge_Truck'
GER_HQ = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck'
BOFORS_BXP = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bofors'
MESHES = [
    '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT1/Opel_LightForge/BuildingMeshes/SM_Ger_Forge_BuildingMeshNew',
    '/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors/Meshes/SM_Bofors_Base',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetBase',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetLong',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetDark',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetLong_Net',
    '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/Russian/Mosin/SM_InfWeapon_Mosin',
]
SUBOBJECTS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary


def t3(v):
    return [round(v.x, 2), round(v.y, 2), round(v.z, 2)]


def components(path):
    bp = unreal.load_asset(path)
    rows = []
    for handle in SUBOBJECTS.k2_gather_subobject_data_for_blueprint(bp):
        data = LIB.get_data(handle)
        obj = LIB.get_object_for_blueprint(data, bp)
        if obj is None:
            continue
        row = {'name': str(LIB.get_variable_name(data)), 'class': obj.get_class().get_name()}
        if isinstance(obj, unreal.SceneComponent):
            parent = obj.get_attach_parent()
            row['parent'] = parent.get_name() if parent else ''
            row['socket'] = str(obj.get_attach_socket_name())
            row['loc'] = t3(obj.get_editor_property('relative_location'))
            r = obj.get_editor_property('relative_rotation')
            row['rot'] = [round(r.pitch, 2), round(r.yaw, 2), round(r.roll, 2)]
            row['scale'] = t3(obj.get_editor_property('relative_scale3d'))
            row['tags'] = [str(t) for t in obj.get_editor_property('component_tags')]
        if isinstance(obj, unreal.StaticMeshComponent):
            mesh = obj.get_editor_property('static_mesh')
            row['mesh'] = mesh.get_path_name() if mesh else ''
        if isinstance(obj, unreal.ChildActorComponent):
            cls = obj.get_editor_property('child_actor_class')
            row['child_class'] = cls.get_path_name() if cls else ''
        if obj.get_class().get_name() == 'NomadicBuildingTurretComponent':
            row['turret_name'] = str(obj.get_editor_property('M_ChildActorComponentName'))
        rows.append(row)
    return {'components': rows}


def mesh_info(path):
    mesh = unreal.load_asset(path)
    if mesh is None:
        return {'missing': True}
    box = mesh.get_bounding_box()
    sockets = []
    for name in ['Banner', 'Crane', 'Flag', 'Roof', 'Turret', 'Attachment', 'BXP1', 'BXP2', 'BXP3']:
        socket = mesh.find_socket(name)
        if socket:
            sockets.append({'name': name, 'loc': t3(socket.get_editor_property('relative_location'))})
    materials = []
    for index in range(mesh.get_num_sections(0)):
        material = mesh.get_material(index)
        materials.append(material.get_path_name() if material else '')
    return {'min': t3(box.min), 'max': t3(box.max), 'sockets': sockets, 'materials': materials}


def export_obj(path, name):
    task = unreal.AssetExportTask()
    task.object = unreal.load_asset(path)
    task.filename = OUT + name + '.obj'
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    ok = unreal.Exporter.run_asset_export_task(task)
    print('[RusHQ] export', name, ok)


result = {'forge': components(FORGE), 'ger_hq': components(GER_HQ), 'bofors_bxp': components(BOFORS_BXP),
          'meshes': {p.rsplit('/', 1)[1]: mesh_info(p) for p in MESHES}}
for asset in ['/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier']:
    sk = unreal.load_asset(asset)
    b = sk.get_bounds()
    result['soldier'] = {'origin': t3(b.origin), 'extent': t3(b.box_extent)}
with open(OUT + 'inspect.json', 'w') as f:
    json.dump(result, f, indent=1)
export_obj(MESHES[0], 'SM_Ger_Forge_BuildingMeshNew')
print('[RusHQ] done')

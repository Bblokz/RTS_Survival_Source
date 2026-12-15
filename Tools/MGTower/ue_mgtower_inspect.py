"""Read-only: lists the components and key defaults of the Twin MG 42 pit, its turrets and the HQ MG 42 turret, so the
MG tower blueprints can copy what they need. Prints MGTOWER_INSPECT lines."""
import unreal

PIT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/TwinMG42Pit/Ger_BXP_GerPit_TwinMG42'
HQ_MG = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Turrets/Ger_BP_EmbTurret_HQ_MG42'
CDO_KEYS = ['DeployAnimationData', 'BehavioursWhenBuilt', 'TargetPreference', 'bUseBulletStreamForFieldMG42']


def log(*parts):
    unreal.log('MGTOWER_INSPECT ' + ' '.join(str(p) for p in parts))


def components(bp_path):
    bp = unreal.load_asset(bp_path)
    if not bp:
        log('missing', bp_path)
        return
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sub.k2_gather_subobject_data_for_blueprint(bp)
    log('==', bp_path)
    for h in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if obj is None:
            continue
        extra = ''
        if isinstance(obj, unreal.ChildActorComponent):
            cls = obj.get_editor_property('child_actor_class')
            extra = 'child=' + (cls.get_path_name() if cls else 'None')
        elif isinstance(obj, unreal.SkeletalMeshComponent):
            mesh = obj.get_editor_property('skeletal_mesh_asset')
            extra = 'mesh=' + (mesh.get_path_name() if mesh else 'None') + ' anim=' + str(
                obj.get_editor_property('anim_class'))
        elif isinstance(obj, unreal.StaticMeshComponent):
            mesh = obj.get_editor_property('static_mesh')
            extra = 'mesh=' + (mesh.get_path_name() if mesh else 'None')
        try:
            parent = obj.get_attach_parent()
            socket = obj.get_attach_socket_name()
            rel = obj.get_editor_property('relative_location')
            extra += ' parent=%s socket=%s rel=(%.0f,%.0f,%.0f)' % (parent.get_name() if parent else None, socket,
                                                                     rel.x, rel.y, rel.z)
        except Exception:
            pass
        log('  ', obj.get_name(), obj.get_class().get_name(), extra)
    cdo = unreal.get_default_object(bp.generated_class())
    for key in CDO_KEYS:
        try:
            log('  cdo', key, cdo.get_editor_property(key))
        except Exception:
            pass


components(PIT)
components(HQ_MG)
components('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/TwinMG42Pit/Turrets/Ger_BP_EmbTurret_TwinMG42')
log('done')

"""Give the Kuebel wheel mesh the second material slot its section asks for (it showed the grey default material)."""
import unreal as u
P='/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Keubel/Meshes/SK_Wheels_Keubel_Chasis'
s=u.load_asset(P); S=u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem)
def show(t): u.log('KUB %s slots %d, section slots %s'%(t,len(s.get_editor_property('materials')),[S.get_lod_material_slot(s,0,i) for i in range(S.get_num_sections(s,0))]))
show('before'); m=list(s.get_editor_property('materials'))
if len(m)==1:
    m.append(u.SkeletalMaterial(material_interface=m[0].get_editor_property('material_interface'), material_slot_name='KW_Wheel_Second'))
    s.set_editor_property('materials',m); show('after'); u.log('KUB saved %s'%u.EditorAssetLibrary.save_loaded_asset(s,False))

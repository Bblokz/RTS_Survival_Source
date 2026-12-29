"""A mesh with nothing but the bone `root`: the seed from which import_units.py grows every skeleton. blender --background --factory-startup --python make_seed.py"""
import bpy
bpy.ops.wm.read_factory_settings(use_empty=True)
bones = bpy.data.objects.new("Armature", bpy.data.armatures.new("Armature"))
bpy.context.collection.objects.link(bones)
bpy.context.view_layer.objects.active = bones
bpy.ops.object.mode_set(mode="EDIT")
root = bones.data.edit_bones.new("root")
root.head, root.tail, root.roll = (0, 0, 0), (0, .1, 0), 0
bpy.ops.object.mode_set(mode="OBJECT")
bpy.ops.mesh.primitive_cube_add(size=1)
box = bpy.context.object
box.vertex_groups.new(name="root").add(range(8), 1, "REPLACE")
box.parent = bones
box.modifiers.new("Armature", "ARMATURE").object = bones
bpy.ops.object.select_all(action="SELECT")
bpy.ops.export_scene.fbx(filepath="D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/models/Work/seed.fbx", use_selection=True, object_types={"MESH", "ARMATURE"}, global_scale=1.0,
                         apply_unit_scale=True, apply_scale_options="FBX_SCALE_ALL", axis_forward="-Y", axis_up="Z", add_leaf_bones=False, bake_anim=False)
print("SEED")

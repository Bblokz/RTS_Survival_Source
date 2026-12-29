"""Inside the game: cracks.py <CrackGlow>  puts the trial slab (Tests/Look/MI_PD_Bulge_L_Crack) on the ground that the tusks break; cracks.py off = the saved one again."""
import sys
import unreal as E
n = 0
for c in list(E.ObjectIterator(E.InstancedStaticMeshComponent)):
    if c.get_owner() is None or not c.static_mesh or c.get_world() is None or c.static_mesh.get_name() != "SM_PD_Bulge_L":
        continue
    m = None
    if sys.argv[1] != "off":
        m = E.MaterialLibrary.create_dynamic_material_instance(c, E.load_asset("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Look/MI_PD_Bulge_L_Crack"))
        m.set_scalar_parameter_value("CrackGlow", float(sys.argv[1]))
    c.set_material(0, m); n += 1
E.log("PD_SWAP cracks %s on %d components" % (sys.argv[1], n))
try:
    for p in ("Materials/Organisms/M_PD_Spine", "Materials/Organisms/MI_PD_Bulge_L", "Tests/Look/M_PD_SpineCrack", "Tests/Look/MI_PD_Bulge_L_Crack"):
        a = E.load_asset("/Game/RTS_Survival/Environment/PurpleDeathGrowth/" + p); s = a and E.MaterialEditingLibrary.get_statistics(a)
        if s:
            E.log("PD_SWAP instructions %s: vertex %d, pixel %d, samplers %d, textures %d" % (p, s.num_vertex_shader_instructions, s.num_pixel_shader_instructions, s.num_samplers, s.num_pixel_texture_samples))
except Exception as e:
    E.log("PD_SWAP no instruction count: %s" % e)

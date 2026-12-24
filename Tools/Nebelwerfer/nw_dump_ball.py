"""Lists the primitive components of the Nebelwerfer gun next to the gun it was copied from."""
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403
for path in (GUN, '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/BP_TW_Sfh18'):
    if not EAL.does_asset_exist(path):
        log('missing', path); continue
    for name, c in components(unreal.load_asset(path)).items():
        if isinstance(c, unreal.PrimitiveComponent):
            mesh = None
            for prop in ('static_mesh', 'skeletal_mesh_asset'):
                try:
                    mesh = c.get_editor_property(prop)
                except Exception:
                    pass
            log(path.split('/')[-1], name, c.get_class().get_name(), mesh.get_path_name() if mesh else None, 'loc', c.get_editor_property('relative_location').to_tuple(),
                'vis', c.get_editor_property('visible'), 'hidden', c.get_editor_property('hidden_in_game'), 'scale', c.get_editor_property('relative_scale3d').to_tuple())
finish('BALL')

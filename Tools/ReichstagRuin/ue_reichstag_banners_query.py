"""Read-only: where are the actors the banner bounds test flagged, and how close do their meshes come to the cloth?"""
import json
import unreal

MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinReichstagBanners/fit/query_report.json'
LABELS = ['BER_Tree_164', 'BER_Tree_029', 'DET_B_rt_post_0002', 'BER_Log_29', 'ATM_Sheet_L0_002', 'DET_B_rt_hedgehog_0001',
          'DET_B_rt_hedgehog_0002', 'DET_B_rt_hedgehog_0003', 'DET_B_rt_hedgehog_0004', 'DET_B_rt_hedgehog_0011']
unreal.EditorLoadingAndSavingUtils.load_map(MAP)
ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
res = {}
for a in ea.get_all_level_actors():
    l = a.get_actor_label()
    if l not in LABELS:
        continue
    o, e = a.get_actor_bounds(False)
    comps = []
    for c in a.get_components_by_class(unreal.PrimitiveComponent):
        bo, be, _r = unreal.SystemLibrary.get_component_bounds(c)
        comps.append({'comp': c.get_name(), 'cls': c.get_class().get_name(), 'visible': c.is_visible(),
                      'origin': [round(bo.x), round(bo.y), round(bo.z)], 'ext': [round(be.x), round(be.y), round(be.z)]})
    loc = a.get_actor_location()
    res[l] = {'loc': [round(loc.x), round(loc.y), round(loc.z)], 'bounds_o': [round(o.x), round(o.y), round(o.z)],
              'bounds_e': [round(e.x), round(e.y), round(e.z)], 'folder': str(a.get_folder_path()), 'comps': comps}
json.dump(res, open(OUT, 'w'), indent=1)
unreal.log('RTBQ done %d' % len(res))

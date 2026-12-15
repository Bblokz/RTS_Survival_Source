"""Reopen the saved package in a fresh editor and check the map, rail instances and starts."""
import unreal as u

path = '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder'
u.EditorLoadingAndSavingUtils.load_map(path)
world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
assert world.get_path_name().split('.')[0]==path
actors = u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
labels = {a.get_actor_label():a for a in actors}
for name in ['Landscape','Oder','OderDeck','res_radix','res_metal','Marienkirche_Nave','DepotBay0']:
    assert 'FO_'+name in labels,name
for line in ['FO_tram_line','FO_rail_main']:
    count = labels[line].get_component_by_class(u.HierarchicalInstancedStaticMeshComponent).get_instance_count()
    assert count>0
    u.log_warning('TRAM %s %d'%(line,count))
starts = [a for a in actors if a.get_class().get_name()=='RTS_PLayerStart_C']
assert len(starts)==1
p = starts[0].get_actor_location()
assert abs(p.x-1500)<1 and abs(p.y+33000)<1 and p.z>1800
u.log_warning('TRAM verified %d actors, start %s, %d blocks'%(len(actors),p,sum(n.startswith('FO_blk_') for n in labels)))
u.SystemLibrary.execute_console_command(world,'RebuildNavigation')
for name,coords in [
    ('street',[(1500,-33000,1800),(-500,-26200,1800),(-7800,-17200,100),(-9000,-11000,0)]),
    ('town',[(-9000,-11000,0),(-2500,4500,0),(8500,29000,0)]),
    ('crossing',[(8500,29000,0),(9000,36800,0),(9500,40000,0)]),
    ('lane',[(15000,-27000,1800),(16000,-17500,0)])]:
    route,reached = u.ConvoyRouteLibrary.build_navigable_route(starts[0],[u.Vector(*q) for q in coords],800.,'FO_'+name)
    pts = route.get_editor_property('points')
    u.log_warning('TRAM nav %s reached %s length %.1fm'%(name,reached,u.ConvoyRouteLibrary.get_route_length(route)/100))

import sys
from pathlib import Path
sys.path.insert(0, str(Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Source/Tools/TramMap'))
import gardens
walls = [a for a in actors if a.get_actor_label().startswith(gardens.PREFIX) and '_Wall_' in a.get_actor_label()]
for host, _, _, _ in gardens.LOTS:
    prefix = gardens.PREFIX+host+'_'
    assert all(prefix+'Soil'+str(i) in labels for i in range(2)), host
    assert sum(a.get_actor_label().startswith(prefix) for a in walls) >= 4, host
for wall in walls:
    assert wall.get_class().get_name().startswith('BP_BerlinGarden_')
    assert any('TankBreach' in c.get_class().get_name() for c in wall.get_components_by_class(u.ActorComponent)), wall.get_actor_label()
plants = sum(a.get_component_by_class(u.HierarchicalInstancedStaticMeshComponent).get_instance_count()
             for name, a in labels.items() if name.startswith(gardens.PREFIX+'SM_GF_'))
assert plants > 0
assert labels[gardens.PREFIX+'SM_GardenBench'].get_component_by_class(u.HierarchicalInstancedStaticMeshComponent).get_instance_count() == len(gardens.LOTS)
u.log_warning('TRAM verified %d gardens, %d breachable walls, %d plants' % (len(gardens.LOTS),len(walls),plants))

import ruin_decals
ruin_decals.verify(labels)

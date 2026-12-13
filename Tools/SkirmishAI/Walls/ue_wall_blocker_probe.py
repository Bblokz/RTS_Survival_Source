"""Reads SK_Domruine and reports what blocks (or should block) the Soviet AI's wall pieces (read-only, nothing saved).

Run headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi.

Lists, with class, components, static meshes, collision and world bounds:
- the map actors named in a showcase run's SKIRMISH_WALL_BLOCKED lines that carry no mesh name (Actor_17, Actor_92, ...);
- every crater, radixite pool and resource deposit within SEARCH_RADIUS of the AI start, so built wall pieces can be
  tested against them offline (walls must never clip into those).
Writes Saved/SkirmishAI/Walls/domruine_blockers.json.
"""
import json
import os

import unreal

MAP = '/Game/RTS_Survival/Maps/Skirmish/SK_Domruine'
NAMED = ['Actor_17', 'Actor_92', 'Actor_93', 'Actor_94', 'Actor_98', 'Actor_99', 'Actor_100', 'Actor_102', 'Actor_103',
         'Actor_134', 'Actor_137', 'Actor_71', 'Actor_73', 'Actor_68']
KEEP_OUT_WORDS = ['Crater', 'RadixitePool', 'Resource_']
# The AI start of the showcase runs (P2) and how far around it to look (cm).
AI_START = unreal.Vector(23565.0, -4095.0, 0.0)
SEARCH_RADIUS = 30000.0
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'SkirmishAI', 'Walls',
                   'domruine_blockers.json')


def box_of(comp):
    origin, extent, _ = unreal.SystemLibrary.get_component_bounds(comp)
    return [[origin.x - extent.x, origin.y - extent.y, origin.z - extent.z],
            [origin.x + extent.x, origin.y + extent.y, origin.z + extent.z]]


def describe(actor):
    comps = []
    for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
        entry = {'name': comp.get_name(), 'class': comp.get_class().get_name(), 'bounds': box_of(comp),
                 'collision': str(comp.get_collision_enabled()), 'object_type': str(comp.get_collision_object_type())}
        if isinstance(comp, unreal.StaticMeshComponent):
            mesh = comp.get_editor_property('static_mesh')
            entry['mesh'] = mesh.get_name() if mesh else None
            if isinstance(comp, unreal.InstancedStaticMeshComponent):
                entry['instances'] = comp.get_instance_count()
        comps.append(entry)
    origin, extent = actor.get_actor_bounds(False)
    return {'label': actor.get_actor_label(), 'name': actor.get_name(), 'class': actor.get_class().get_name(),
            'location': [actor.get_actor_location().x, actor.get_actor_location().y, actor.get_actor_location().z],
            'bounds': [[origin.x - extent.x, origin.y - extent.y, origin.z - extent.z],
                       [origin.x + extent.x, origin.y + extent.y, origin.z + extent.z]],
            'components': comps}


def main():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    named, keep_out = [], []
    for actor in actors:
        name = actor.get_name()
        cls = actor.get_class().get_name()
        if name in NAMED:
            named.append(describe(actor))
            continue
        near = (actor.get_actor_location() - AI_START).length() <= SEARCH_RADIUS
        if near and any(word in cls or word in name for word in KEEP_OUT_WORDS):
            keep_out.append(describe(actor))
    with open(OUT, 'w') as handle:
        json.dump({'named': named, 'keep_out': keep_out}, handle, indent=1)
    unreal.log('RTS_WALL_BLOCKER_PROBE named=%d keep_out=%d out=%s' % (len(named), len(keep_out), OUT))


main()

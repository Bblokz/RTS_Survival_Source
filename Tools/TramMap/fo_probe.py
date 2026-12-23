"""Read-only probe for round 11 (fo_run.sh with FO_NULLRHI=1): bounds of candidate pieces and the parameters of the
ground materials. Writes Saved/TramMap/r11/probe.json. Never saves anything."""
import json
import traceback
from pathlib import Path

import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
ENV = '/Game/RTS_Survival/Blueprints/Environment/'
RUIN = ENV + 'Berlin/RuinKit/Blueprints/BP_BerlinRuin_'
BPS = [RUIN + k for k in ('E1_CornerTower', 'E2_Courtyard', 'E3_CoreRow', 'E5_Shell1St_A', 'E7_HalfHouse_A', 'B5_CornerL',
                          'B4_Firewall', 'B3_Facade4St', 'B8_DebrisBed')]
BPS += [ENV + 'Berlin/Cemetery/BP_CMT_' + k for k in ('04_WalledPlot', '08_MausoleumFlat', '10_Chapel', '11_GraveWall_A',
                                                      '12_GraveWall_B', '13_GatePost')]
BPS += [ENV + 'Berlin/RuinKit/Cover/BP_BerlinCover_' + k for k in (
    '01_WallRun', '02_CornerL', '03_HeapChunk', '04_ToppledSlab', '05_FallenChimney', '06_Breastwork', '07_Doorway',
    '08_FacadePanels', '09_CellarLip', '10_MasonryBlock')]
BPS += [ENV + 'Props/OldCars/Cover/BP_Cover_OldCar_' + k for k in ('Sedan', 'PanelVan', 'Pickup')]
BPS += [ENV + 'CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence',
        ENV + 'DestructableEnvActor/Civilian/BP_Civilian_Dest_Bus',
        ENV + 'DestructableEnvActor/Civilian/Poles/BP_Civilian_Dest_CrushablePoleLight',
        ENV + 'DestructableEnvActor/Industrial/BP_Industrial_Dest_Container',
        ENV + 'DestructableEnvActor/Military/Barricades/BP_Military_Dest_ConcreteBarrier',
        ENV + 'DestructableEnvActor/Military/DestTanks/BP_Env_DestroyedT34',
        ENV + 'DestructableEnvActor/Military/DestTanks/BP_Env_DestroyedPzIII',
        ENV + 'CrushableInstancedActor/DryScrub/BP_CrushableScrub_DeadBrush',
        ENV + 'CrushableInstancedActor/DryScrub/BP_CrushableScrub_DryGrass',
        ENV + 'Berlin/Furniture/Blueprints/BP_BerlinFurn_09_Piano']
LS = '/Game/RTS_Survival/Materials/ground/Landscape/Berlin/'
MIS = [LS + 'MI_RTS_Landscape_Berlin', LS + 'MI_RTS_Landscape_Berlin_Film', LS + 'MI_Berlin_HorizonSkirt',
       LS + 'MI_Berlin_HorizonSkirt_Film', ENV + 'Frankfurt/MI_FO_HorizonSkirt', ENV + 'Frankfurt/Junction/MI_FO_SettJunction',
       ENV + 'Splines/GroundPath/BerlinLane/MI_GroundPath_BerlinSett', ENV + 'Splines/GroundPath/BerlinLane/MI_GroundPath_BerlinTrack',
       ENV + 'Berlin/RubbleDecals/MI_BerlinRubbleDecal_12_PavingSlabs',
       ENV + 'Berlin/RubbleDecals/MI_BerlinRubbleDecal_00_BrickSpillFan',
       '/Game/RTS_Survival/Materials/Decals/Footprint/MI_RTS_FootprintDecal_A0_FoundationSlab',
       '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin/Footprint/MI_BER_Foot_A0_FoundationSlab',
       '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin/Footprint/MI_BER_Foot_B0_WallBaseSoot',
       ENV + 'Berlin/RuinKit/Materials/MI_BerlinRuin_Rubble_Foot',
       '/Game/RTS_Survival/Materials/Decals/CraterDirt/MI_Decal_Crater_Dirt_01', ENV + 'Berlin/Roads/MI_BerlinRoad_S_A']
out = {'bp': {}, 'mi': {}, 'lane': {}, 'missing': []}
STATE = {'n': 0}


def tick(dt):
    # -nullrhi: EditorActorSubsystem.spawn_* divides by zero in FSceneViewport, so run() uses map_test_spawn_actor
    STATE['n'] += 1
    if STATE['n'] != 90:
        return
    u.unregister_slate_post_tick_callback(STATE['handle'])
    run()


def run():
    try:
        sub = u.get_editor_subsystem(u.EditorActorSubsystem)
        mel = u.MaterialEditingLibrary
        world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
        for p in BPS:
            cls = u.EditorAssetLibrary.load_blueprint_class(p)
            if cls is None:
                out['missing'].append(p)
                continue
            a = u.MissionMapTestLibrary.map_test_spawn_actor(world, cls, u.Vector(0, 0, 0), u.Rotator())
            comps = []
            for c in a.get_components_by_class(u.PrimitiveComponent):
                o, e, r = u.SystemLibrary.get_component_bounds(c)
                comps.append([c.get_name(), c.get_class().get_name(), [round(o.x), round(o.y), round(o.z)],
                              [round(e.x), round(e.y), round(e.z)], str(c.get_collision_profile_name())])
            out['bp'][p.split('/')[-1]] = comps
            sub.destroy_actor(a)
        for p in MIS:
            m = u.load_asset(p)
            if m is None:
                out['missing'].append(p)
                continue
            out['mi'][p.split('/')[-1]] = dict(
                parent=m.get_editor_property('parent').get_path_name(),
                s={str(n): round(mel.get_material_instance_scalar_parameter_value(m, n), 4) for n in mel.get_scalar_parameter_names(m)},
                v={str(n): [round(getattr(mel.get_material_instance_vector_parameter_value(m, n), k), 3) for k in 'rgb']
                   for n in mel.get_vector_parameter_names(m)},
                sw=[str(n) for n in mel.get_static_switch_parameter_names(m)])
    except Exception:
        out['error'] = traceback.format_exc()
    (ROOT / 'Saved/TramMap/r11/probe.json').write_text(json.dumps(out, indent=1))
    u.log_warning('FO_PROBE done missing %s %s' % (out['missing'], out.get('error', '')))
    u.EditorPythonScripting.set_keep_python_script_alive(False)
    u.SystemLibrary.quit_editor()


STATE['handle'] = u.register_slate_post_tick_callback(tick)
u.EditorPythonScripting.set_keep_python_script_alive(True)

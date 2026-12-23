"""Reads or changes the crews of the gun pit turrets (UGunPitCrewComponent): places, idles, montages, rounds, props.

Commandlet: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
Environment:
  TWCREW_PITS_DUMP = <out.json>   writes the state of every Blueprint that uses the pit crew anim Blueprint
  TWCREW_PITS_PLAN = <plan.json>  applies a plan, compiles and saves; nothing is saved when one entry does not fit
Plan (Unreal space of the pit socket, cm and degrees; every key except "blueprint" is optional):
  {"pits": [{"blueprint": "/Game/.../RTS_BP_EmbTurret_GerPit_Flak37",
             "crew": {"Crew1": {"location": [84, -120, 0], "yaw": 42, "idle": "/Game/...", "reload": "/Game/...", "fire": "/Game/..."}},
             "carry": {"handover": 0.2, "ram": 0.6, "pick": 0.5, "crate_round": {"location": [], "axis": []}, "idle_round": {}},
             "loading_pitch": 42,          barrel elevation held while the round goes in (ReloadSettings.bHoldLoadingPitch)
             "props": {"ReadyCrate": {"location": [], "yaw": 0, "scale": 1.0, "mesh": "/Game/..."}},
             "new_props": [{"name": "CratePack1", "mesh": "/Game/...", "location": [], "axis": [], "scale": 1.0}]}]}
Crew animations are matched by component order (Crew1 = entry 0) within the crew component whose CrewTag the mesh carries:
a turret can have two (gunner on the gun, runner beside it). "carry" goes to the component that carries rounds, or to the
one named by "carry_component". A new prop copies the tags of ReadyCrate and has no collision.
"""
import json
import math
import os
import unreal as u

CREW_ANIM_BP = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/AnimBp_B4Pit_Crew'
SYSTEM = u.get_engine_subsystem(u.SubobjectDataSubsystem)
LIB = u.SubobjectDataBlueprintFunctionLibrary
ANIMATION_KEYS = {'idle': 'idle_animation', 'reload': 'reload_montage', 'fire': 'fire_montage'}


def log(text):
    u.log_warning('TWCREW_PITS ' + text)


def components(blueprint):
    """name -> component template of this Blueprint (inherited ones included)."""
    found = {}
    for handle in SYSTEM.k2_gather_subobject_data_for_blueprint(blueprint):
        template = LIB.get_object_for_blueprint(LIB.get_data(handle), blueprint)
        if isinstance(template, u.ActorComponent):
            found[template.get_name().replace('_GEN_VARIABLE', '')] = template
    return found


def crew_components(found):
    """name -> UGunPitCrewComponent, in name order."""
    return {n: c for n, c in sorted(found.items()) if c.get_class().get_name() == 'GunPitCrewComponent'}


def crew_meshes(found, crew):
    """Names of the soldiers of this crew component, in the order of its CrewAnimations."""
    tag = str(crew.get_editor_property('crew_tag'))
    return sorted(n for n, c in found.items() if isinstance(c, u.SkeletalMeshComponent)
                  and tag in [str(t) for t in c.get_editor_property('component_tags')])


def vector(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def describe(blueprint):
    found = components(blueprint)
    crews = crew_components(found)
    if not crews:
        return None
    out = {'crews': {}, 'parts': {}}
    for crew_name, crew in crews.items():
        out['crews'][crew_name] = {'crew_tag': str(crew.get_editor_property('crew_tag')),
                                   'meshes': crew_meshes(found, crew),
                                   'reload': crew.get_editor_property('reload_settings').export_text(),
                                   'carry': crew.get_editor_property('shell_carry').export_text(),
                                   'keeps_offset': crew.get_editor_property('keep_crew_blueprint_offset')}
    for name, part in found.items():
        if not isinstance(part, u.SceneComponent):
            continue
        rotation = part.get_editor_property('relative_rotation')
        entry = {'class': part.get_class().get_name(), 'tags': [str(t) for t in part.get_editor_property('component_tags')],
                 'location': vector(part.get_editor_property('relative_location')),
                 'rotation_pyr': [round(rotation.pitch, 3), round(rotation.yaw, 3), round(rotation.roll, 3)],
                 'scale': vector(part.get_editor_property('relative_scale3d'))}
        mesh = None
        if isinstance(part, u.StaticMeshComponent):
            mesh = part.get_editor_property('static_mesh')
        elif isinstance(part, u.SkeletalMeshComponent):
            mesh = part.get_editor_property('skeletal_mesh_asset')
        if mesh:
            entry['mesh'] = mesh.get_path_name()
            if isinstance(mesh, u.StaticMesh):
                box = mesh.get_bounding_box()
                entry['mesh_box'] = [vector(box.min), vector(box.max)]
        out['parts'][name] = entry
    return out


def dump(path):
    registry = u.AssetRegistryHelpers.get_asset_registry()
    registry.search_all_assets(True)
    options = u.AssetRegistryDependencyOptions(True, True, True, True, True)
    state = {}
    for package in registry.get_referencers(CREW_ANIM_BP, options) or []:
        asset = u.load_asset(str(package))
        if isinstance(asset, u.Blueprint):
            entry = describe(asset)
            if entry:
                state[str(package)] = entry
    with open(path, 'w') as handle:
        json.dump(state, handle, indent=1)
    log('DUMP %d pits -> %s' % (len(state), path))


def asset(path):
    loaded = u.load_asset(path)
    if loaded is None:
        raise RuntimeError('missing asset ' + path)
    return loaded


def axis_rotation(axis):
    x, y, z = axis
    return u.Rotator(roll=0.0, pitch=math.degrees(math.atan2(z, math.hypot(x, y))), yaw=math.degrees(math.atan2(y, x)))


def place(part, entry):
    if 'location' in entry:
        part.set_editor_property('relative_location', u.Vector(*entry['location']))
    if 'axis' in entry:
        part.set_editor_property('relative_rotation', axis_rotation(entry['axis']))
    elif 'yaw' in entry:
        part.set_editor_property('relative_rotation', u.Rotator(roll=0.0, pitch=0.0, yaw=entry['yaw']))
    if 'scale' in entry:
        part.set_editor_property('relative_scale3d', u.Vector(entry['scale'], entry['scale'], entry['scale']))
    if 'mesh' in entry:
        part.set_editor_property('static_mesh', asset(entry['mesh']))


def reference(thing):
    return '"%s\'%s\'"' % (thing.get_class().get_path_name(), thing.get_path_name()) if thing else 'None'


def write_struct(owner, name, text):
    """Changes only the fields named in the text. The fields are EditDefaultsOnly, which set_editor_property refuses on a struct."""
    struct = owner.get_editor_property(name)
    if not struct.import_text(text):
        raise RuntimeError('cannot read %s' % text[:200])
    owner.set_editor_property(name, struct)


def apply_crew(found, crews, plan):
    done = set()
    for crew in crews.values():
        names = crew_meshes(found, crew)
        mine = {n: e for n, e in plan.items() if n in names}
        done.update(mine)
        members = [{prop: member.get_editor_property(prop) for prop in ANIMATION_KEYS.values()}
                   for member in crew.get_editor_property('reload_settings').get_editor_property('crew_animations')]
        for name, entry in mine.items():
            found[name].modify()
            place(found[name], {k: v for k, v in entry.items() if k in ('location', 'yaw')})
            keys = [k for k in ANIMATION_KEYS if k in entry]
            if keys and len(names) != len(members):
                raise RuntimeError('crew meshes %s, animations %d' % (names, len(members)))
            for key in keys:
                members[names.index(name)][ANIMATION_KEYS[key]] = asset(entry[key]) if entry[key] else None
        if mine:
            write_struct(crew, 'reload_settings', '(CrewAnimations=(%s))' % ','.join(
                '(IdleAnimation=%s,ReloadMontage=%s,FireMontage=%s)' % tuple(
                    reference(member[prop]) for prop in ('idle_animation', 'reload_montage', 'fire_montage'))
                for member in members))
            written = crew.get_editor_property('reload_settings').get_editor_property('crew_animations')
            if [{prop: m.get_editor_property(prop) for prop in ANIMATION_KEYS.values()} for m in written] != members:
                raise RuntimeError('crew animations were not written on ' + crew.get_name())
    if missing := set(plan) - done:
        raise RuntimeError('no crew component moves ' + ', '.join(sorted(missing)))


def carrier(crews, name=None):
    if name:
        return crews[name]
    carrying = [c for c in crews.values() if c.get_editor_property('shell_carry').get_editor_property('handler_crew_index') >= 0]
    if len(carrying) != 1:
        raise RuntimeError('%d crew components carry rounds; name one in carry_component' % len(carrying))
    return carrying[0]


def apply_carry(crew, plan):
    fields = ['%s=%f' % (field, plan[key]) for key, field in (
        ('handover', 'HandoverFraction'), ('ram', 'RamFraction'), ('pick', 'PickFraction')) if key in plan]
    vector_text = lambda v: '(X=%f,Y=%f,Z=%f)' % tuple(v)  # noqa: E731
    fields += ['%s=(Location=%s,Axis=%s)' % (field, vector_text(plan[key]['location']), vector_text(plan[key]['axis']))
               for key, field in (('crate_round', 'CrateRound'), ('idle_round', 'IdleRound')) if key in plan]
    if not fields:
        return
    write_struct(crew, 'shell_carry', '(%s)' % ','.join(fields))
    written = crew.get_editor_property('shell_carry')
    for key, prop in (('handover', 'handover_fraction'), ('ram', 'ram_fraction'), ('pick', 'pick_fraction')):
        if key in plan and abs(written.get_editor_property(prop) - plan[key]) > 1e-4:
            raise RuntimeError('%s was not written on %s' % (prop, crew.get_name()))


def apply_loading_pitch(crew, degrees):
    write_struct(crew, 'reload_settings', '(bHoldLoadingPitch=True,LoadingPitchDegrees=%f)' % degrees)
    if not crew.get_editor_property('reload_settings').get_editor_property('hold_loading_pitch'):
        raise RuntimeError('loading pitch was not written on ' + crew.get_name())


def add_prop(blueprint, found, entry):
    if entry['name'] not in found:
        root = SYSTEM.k2_gather_subobject_data_for_blueprint(blueprint)[0]
        params = u.AddNewSubobjectParams(parent_handle=root, new_class=u.StaticMeshComponent, blueprint_context=blueprint)
        handle, reason = SYSTEM.add_new_subobject(params)
        if not u.SubobjectDataBlueprintFunctionLibrary.is_handle_valid(handle):
            raise RuntimeError('cannot add %s: %s' % (entry['name'], reason))
        SYSTEM.rename_subobject(handle, u.Text(entry['name']))
        found.update(components(blueprint))
    part, model = found[entry['name']], found['ReadyCrate']
    part.modify()
    place(part, entry)
    part.set_editor_property('component_tags', model.get_editor_property('component_tags'))
    part.set_collision_profile_name('NoCollision')
    part.set_editor_property('can_ever_affect_navigation', False)


def apply(path):
    with open(path) as handle:
        plan = json.load(handle)
    changed = []
    for pit in plan['pits']:
        blueprint = asset(pit['blueprint'])
        found = components(blueprint)
        crews = crew_components(found)
        if not crews:
            raise RuntimeError('no pit crew on ' + pit['blueprint'])
        blueprint.modify()
        for crew in crews.values():
            crew.modify()
        apply_crew(found, crews, pit.get('crew', {}))
        if pit.get('carry'):
            apply_carry(carrier(crews, pit.get('carry_component')), pit['carry'])
        if 'loading_pitch' in pit:
            apply_loading_pitch(carrier(crews, pit.get('carry_component')), pit['loading_pitch'])
        for name, entry in pit.get('props', {}).items():
            found[name].modify()
            place(found[name], entry)
        for entry in pit.get('new_props', []):
            add_prop(blueprint, found, entry)
        u.BlueprintEditorLibrary.compile_blueprint(blueprint)
        changed.append(blueprint)
    report = {}
    for blueprint in changed:
        saved = u.EditorAssetLibrary.save_loaded_asset(blueprint, False)
        report[blueprint.get_path_name()] = {'saved': bool(saved), **(describe(blueprint) or {})}
        log('saved=%s %s' % (saved, blueprint.get_name()))
    with open(path.replace('.json', '_after.json'), 'w') as handle:
        json.dump(report, handle, indent=1)
    if not all(entry['saved'] for entry in report.values()):
        raise RuntimeError('a pit was not saved')
    log('DONE %d pits' % len(report))


if os.environ.get('TWCREW_PITS_PLAN'):
    apply(os.environ['TWCREW_PITS_PLAN'])
if os.environ.get('TWCREW_PITS_DUMP'):
    dump(os.environ['TWCREW_PITS_DUMP'])

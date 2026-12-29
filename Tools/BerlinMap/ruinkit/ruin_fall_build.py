"""Berlin ruins: parts of a wall that lose their hold fall as pieces of the wall, with their own dust, sounds and rubble.

    sh Source/Tools/BerlinMap/ruinkit/run_ruin_fall_build.sh        (DebugGame commandlet, needs RTS.WallHoles.SetSectionFall)

- Writes DA_BerlinWallFall (WallFallSettings): the dust effects and sound sets of the Paris ruins, Berlin's own stones,
  heaps and dust colour, and heavy dust at ground impacts. FALL_ONLY=look saves just this asset.
- Every kit piece gets it. B1-B6 (field holes) lose real pieces of wall; the other pieces only get the dust, sounds and rubble when
  they go down (FWallSectionFallSettings, Docs/Environment/WallChunkDamage.md "Sections that fall").
- Class defaults of the death graph: the top FALL_SHARE of a B wall topples, so it sinks that much less and its remnant stands as
  high as before; the old collapse sound is off because the falling pieces bring their own.
ruin_blueprints_build.run() calls configure_ruin_falls() at its end, so a kit rebuild keeps all of this. Idempotent, deletes nothing.
"""
import json
import os

import unreal

EAL = unreal.EditorAssetLibrary
KIT = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/'
PARIS = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections/'
NAME = 'DA_BerlinWallFall'
LOOK = KIT + 'Falls/' + NAME
# The heavy dust of the crushed garden and cemetery walls (truly translucent, no dither) in a warmer brown: Berlin's light turns
# the original olive. Same material and layers, made from the same recipe; FALL_ONLY=look builds it again.
SMOKE_NAME = 'NS_BerlinFallSmoke'
SMOKE_RECIPE = 'D:/UE5Projects/RTS_Survival/Source/Tools/NomadicDeploy/deploy_fx.json'
SMOKE_COLOURS = {'mass': (0.62, 0.385, 0.25), 'billow': (0.62, 0.385, 0.25), 'roll': (0.52, 0.32, 0.21)}
GROUND_SMOKE = dict(
    system=KIT + 'Falls/' + SMOKE_NAME,
    min_piece_area=0.7,
    area_per_cloud=4.0,
    min_scale=1.1,
    max_scale=2.4,
    full_scale_area=32.0,
    max_per_hit=3,
    max_per_fall=14,
    max_alive=28,
    alive_seconds=3.0,
    max_delay=0.25,
    spread=1.15,
    slam_share=0.75,
    slam_part=0.35,
    slow_share=0.7,
    full_speed=900.0,
    collapse_seconds=1.6,
    collapse_share=0.5,
    collapse_scale=0.7,
)
# The dust material is unlit, so its colour follows the light of the maps by hand.
DUST_COLOUR = (0.10, 0.089, 0.078, 1.0)
# Share of the height that topples when the wall dies; the DEATH table of ruin_blueprints_build.py keeps the total.
FALL_SHARE = {'B1': 0.22, 'B2': 0.27, 'B3': 0.45, 'B4': 0.45, 'B5': 0.42, 'B6': 0.25,
              'C1': 0.27, 'C2': 0.27, 'C3': 0.45, 'C4': 0.45, 'C5': 0.42, 'C6': 0.27}
# m2; a stub has little wall, so smaller parts count there.
MIN_AREA = {'B6': 0.8}
MIN_AREA_ELSE = 1.2
# m2 of wall over an opening that must have lost its hold before it goes: several hits add up to one large fall.
MIN_SPAN = {'B1': 2.4, 'B6': 1.0, 'B3': 5.0, 'B4': 5.0, 'C3': 5.0, 'C4': 5.0}
MIN_SPAN_ELSE = 3.6


def _load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing ' + path)
    return asset


def build_smoke():
    with open(SMOKE_RECIPE, encoding='utf-8') as handle:
        system, = [s for s in json.load(handle)['systems'] if s['target'].endswith('/NS_Deploy_HeavyDust')]
    system['target'] = KIT + 'Falls/' + SMOKE_NAME
    for layer in system['stateless']:
        light = SMOKE_COLOURS[layer['name']]
        low, high = [','.join(f'{c * share:.4f}' for c in light) for share in (0.85, 1.0)]
        named = [dict(zip('RGB', text.split(','))) for text in (low, high)]
        ends = ['(R=%(R)s,G=%(G)s,B=%(B)s,A=1)' % n for n in named]
        layer['modules']['InitializeParticle']['ColorDistribution'] = (
            f'(Mode=NonUniformRange,ChannelConstantsAndRanges=({low},1,{high},1),Min={ends[0]},Max={ends[1]})')
    recipe = 'D:/UE5Projects/RTS_Survival/Saved/Berlin/ruinfall/fall_smoke_recipe.json'
    with open(recipe, 'w', encoding='utf-8') as handle:
        json.dump({'systems': [system]}, handle, indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'RTS.ImpactVfx.BuildFromRecipe ' + recipe)
    _load(system['target'])


def _ground_smoke(save):
    values = GROUND_SMOKE.copy()
    overrides = os.environ.get('FALL_SMOKE') if not save else None
    if overrides:
        overrides = json.loads(overrides)
        if not isinstance(overrides, dict):
            raise ValueError('FALL_SMOKE must be a JSON object')
        unknown = overrides.keys() - values.keys()
        if unknown:
            raise ValueError('Unknown FALL_SMOKE fields: ' + ', '.join(sorted(unknown)))
        values.update(overrides)
    if values['system'] is not None:
        values['system'] = _load(values['system'])
    smoke = unreal.WallGroundSmoke()
    for name, value in values.items():
        smoke.set_editor_property(name, value)
    return smoke


def build_look(save=True):
    if save:
        build_smoke()
    smoke = _ground_smoke(save)
    paris = _load(PARIS + 'DA_ParisRuinFall')
    look = unreal.find_object(None, f'{LOOK}.{NAME}')
    if look is None and EAL.does_asset_exist(LOOK):
        look = _load(LOOK)
    if look is None:
        # CreateAsset registers the real package and object path in memory. LoadObject can find it before a save.
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.WallFallSettings)
        look = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, KIT + 'Falls', unreal.WallFallSettings, factory)
    if not isinstance(look, unreal.WallFallSettings):
        raise RuntimeError('Expected a WallFallSettings asset at ' + LOOK)
    for name in ('sounds', 'attenuation', 'crack_concurrency', 'impact_concurrency', 'trickle_concurrency', 'debris_system',
                 'crack_puff', 'fall_veil', 'impact_cloud'):
        look.set_editor_property(name, paris.get_editor_property(name))
    look.set_editor_property('rubble_meshes', [_load(KIT + 'Debris/SM_BerlinRuin_Debris_%d' % i) for i in range(6)])
    look.set_editor_property('heap_meshes', [_load(KIT + 'Footprints/SM_BerlinFoot_CollapseHeap_' + s) for s in 'SL'])
    look.set_editor_property('dust_colour', unreal.LinearColor(*DUST_COLOUR))
    look.set_editor_property('ground_smoke', smoke)
    if save and not EAL.save_loaded_asset(look, False):
        raise RuntimeError('not saved: ' + LOOK)
    status = 'saved' if save else 'in memory'
    unreal.log(f'BERLIN_FALL look {status}, {len(look.get_editor_property("sounds"))} sound sets')
    return look


def _death_table():
    library = {'__name__': 'berlin_ruin_library'}
    exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/ruin_blueprints_build.py').read(), library)
    return library


def configure_ruin_falls(only=None, save=True, shared=True):
    """save=False changes the look and Blueprints in memory and accepts FALL_SMOKE trial overrides.
    shared=False uses the look as it is on disk."""
    look = build_look(save=save) if shared else _load(LOOK)
    kit = _death_table()
    for mesh in kit['kit_meshes']():
        suffix = mesh.get_name()[len('SM_BerlinRuin_'):]
        path = KIT + 'Blueprints/BP_BerlinRuin_' + suffix
        if (only and suffix not in only) or not EAL.does_asset_exist(path):
            continue
        piece = suffix.split('_')[0]
        fall = FALL_SHARE.get(piece, 0.0)
        row = kit['death_row'](suffix)
        cdo = unreal.get_default_object(unreal.load_asset(path).generated_class())
        cdo.set_editor_property('SinkDeltaZ', float(round(mesh.get_bounding_box().max.z * (row['sink'] - fall))))
        cdo.set_editor_property('DeathSound', None)
        if fall:
            # One puff at the foot; the pieces make the rest of the dust.
            cdo.set_editor_property('DustPulseInterval', row['time'] * 3.0)
        # The command compiles the Blueprint and saves it only for a normal build.
        unreal.SystemLibrary.execute_console_command(None, (
            f'RTS.WallHoles.SetSectionFall Blueprint={path} Look={look.get_path_name()} DeathFall={fall} '
            f'MinArea={MIN_AREA.get(piece, MIN_AREA_ELSE)} '
            f'MinSpanArea={MIN_SPAN.get(piece, MIN_SPAN_ELSE)} '
            f'NoSave={0 if save else 1}'))
        cdo = unreal.get_default_object(unreal.load_asset(path).generated_class())
        unreal.log('BERLIN_FALL %s sink=%s sound=%s fall=%s' % (suffix, cdo.get_editor_property('SinkDeltaZ'),
                                                               cdo.get_editor_property('DeathSound'), fall))


if __name__ != 'berlin_fall_library':
    if os.environ.get('FALL_ONLY') == 'look':
        build_look()
    else:
        configure_ruin_falls()

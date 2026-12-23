"""Read-only probe for round 11: lane texture settings (shared vs map-local) and the dry scrub's materials."""
import json
from pathlib import Path

import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
E = '/Game/RTS_Survival/Blueprints/Environment/'
F = E + 'Frankfurt/Materials/'
mel = u.MaterialEditingLibrary
out = {}
for mi in (E + 'Splines/GroundPath/BerlinLane/MI_GroundPath_BerlinSett', E + 'Splines/GroundPath/BerlinLane/MI_GroundPath_BerlinTrack',
           F + 'MI_FO_LaneSett', F + 'MI_FO_LaneTrack', E + 'Frankfurt/Junction/MI_FO_SettJunction'):
    m = u.load_asset(mi)
    for p in ('RoadColor', 'RoadNormal', 'RoadMasks'):
        t = mel.get_material_instance_texture_parameter_value(m, p)
        out[mi.split('/')[-1] + '.' + p] = [t.get_path_name()] + ['%s=%s' % (k, t.get_editor_property(k)) for k in (
            'compression_settings', 'srgb', 'lod_group', 'never_stream', 'lod_bias', 'max_texture_size', 'mip_gen_settings',
            'compression_no_alpha', 'virtual_texture_streaming', 'filter')] + [t.blueprint_get_size_x(), t.blueprint_get_size_y()]
for n in ('DeadBrush', 'DryGrass'):
    cdo = u.get_default_object(u.EditorAssetLibrary.load_blueprint_class(E + 'CrushableInstancedActor/DryScrub/BP_CrushableScrub_' + n))
    out[n] = {k: str(cdo.get_editor_property(k))[:900] for k in dir(cdo) if any(s in k for s in ('mesh', 'material', 'plant', 'layout'))
              and not callable(getattr(cdo, k, None))}
reg = u.AssetRegistryHelpers.get_asset_registry()
for a in u.EditorAssetLibrary.list_assets(E + 'CrushableInstancedActor/DryScrub'):
    m = u.load_asset(a)
    if isinstance(m, u.MaterialInstance):
        out[a.split('.')[-1]] = [m.parent.get_name(), {str(k): str(mel.get_material_instance_vector_parameter_value(m, k)) for k in mel.get_vector_parameter_names(m)}, [str(k) for k in mel.get_scalar_parameter_names(m)]]
    else:
        out[a.split('.')[-1]] = type(m).__name__
(ROOT / 'Saved/TramMap/r11/probe2.json').write_text(json.dumps(out, indent=1))
u.SystemLibrary.quit_editor()

"""Exports the FG 42, StG 44 and Kar98 sniper meshes and their textures for the Zeiss optics concepts.

The scoped weapons are new meshes (FG 42 and StG 44 with a fixed Zeiss scope), modelled on top of these sources.
Run headless:
  UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -nullrhi -unattended
Writes FBX files and TGA textures to Saved/ClaudeExports/WeaponOptics/source.
"""
import json
import os

import unreal

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/WeaponOptics/source'
WEAPONS = '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/'
MESHES = [WEAPONS + 'STG44/Meshes/SM_Weapon_MP44', WEAPONS + 'FG42/Mesh/SM_Ger_InfWeapon_FG42',
          WEAPONS + 'Kar98/Mesh/SM_Ger_InfWeapon_KarSniper']


def run_export(asset, exporter, filename):
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = filename
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = exporter
    return unreal.Exporter.run_asset_export_task(task)


def export_material_textures(material, report):
    textures = {}
    base = material
    while isinstance(base, unreal.MaterialInstance):
        for value in base.get_editor_property('texture_parameter_values'):
            name = str(value.parameter_info.name)
            if name not in textures and value.parameter_value:
                textures[name] = value.parameter_value
        base = base.get_editor_property('parent')
    if isinstance(base, unreal.Material):
        # get_used_textures is empty without a renderer: read the package dependencies instead.
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                        include_hard_package_references=True)
        for package in registry.get_dependencies(base.get_outermost().get_name(), options) or []:
            asset = unreal.load_asset(str(package))
            if isinstance(asset, unreal.Texture2D):
                textures.setdefault(asset.get_name(), asset)
    for name, texture in textures.items():
        # The TGA exporter asserts on HDR and normal-map sources: only colour and mask textures are exported.
        source_format = ''
        settings = texture.get_editor_property('compression_settings').name
        exportable = settings in ('TC_DEFAULT', 'TC_MASKS', 'TC_GRAYSCALE')
        filename = '%s/%s.tga' % (OUT_DIR, texture.get_name())
        ok = exportable and (os.path.exists(filename) or run_export(texture, unreal.TextureExporterTGA(), filename))
        report.append({'material': material.get_name(), 'parameter': name, 'texture': texture.get_path_name(),
                       'format': source_format, 'compression': settings, 'file': filename, 'ok': bool(ok)})


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    report = {'meshes': [], 'textures': []}
    for path in MESHES:
        mesh = unreal.load_asset(path)
        if mesh is None:
            unreal.log_error('WEAPON_OPTICS_EXPORT missing %s' % path)
            continue
        filename = '%s/%s.fbx' % (OUT_DIR, mesh.get_name())
        ok = run_export(mesh, unreal.StaticMeshExporterFBX(), filename)
        bounds = mesh.get_bounding_box()
        slots = []
        for material in mesh.get_editor_property('static_materials'):
            interface = material.material_interface
            slots.append({'slot': str(material.material_slot_name),
                          'material': interface.get_path_name() if interface else None})
            if interface:
                export_material_textures(interface, report['textures'])
        report['meshes'].append({'path': path, 'file': filename, 'ok': bool(ok), 'slots': slots,
                                 'min': [bounds.min.x, bounds.min.y, bounds.min.z],
                                 'max': [bounds.max.x, bounds.max.y, bounds.max.z]})
    with open(OUT_DIR + '/export_report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    unreal.log_warning('WEAPON_OPTICS_EXPORT done meshes=%d textures=%d' % (len(report['meshes']),
                                                                           len(report['textures'])))


main()

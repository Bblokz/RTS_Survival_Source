"""Fresh load after round5_live.sh: compiles the Blueprints of the river set and the Invalides props in memory (nothing is saved) and names their meshes' materials."""
import unreal

HOME = '/Game/RTS_Survival/Blueprints/Environment/Paris/'
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous([HOME], True)
count, bad = 0, []
for path in (HOME + 'Seine', HOME + 'ArcInvalides'):
    for a in reg.get_assets_by_path(path, recursive=True):
        kind, name = str(a.asset_class_path.asset_name), str(a.package_name)
        o = a.get_asset()
        if o is None:
            bad.append('not loaded ' + name)
        elif kind == 'Blueprint':
            count += 1
            unreal.BlueprintEditorLibrary.compile_blueprint(o)
            if o.generated_class() is None:
                bad.append('no class ' + name)
        elif kind == 'StaticMesh':
            count += 1
            bad += ['%s slot %d empty' % (name, i) for i, s in enumerate(o.static_materials) if s.material_interface is None]
for k in 'ABC':
    m = unreal.load_asset(HOME + 'Terrain/Meshes/SM_Paris_RoofFall_' + k)
    bad += ['roof ' + k] if m is None or any(s.material_interface is None for s in m.static_materials) else []
unreal.log_warning('RUINLOOK LOAD %d assets, faults %d %s' % (count, len(bad), bad))

"""Sets the asset flags a packaged game complained about. The editor sets these in memory, so only a cooked build shows it:
 - a material without the usage flag its mesh needs is drawn as the grey default material;
 - a mesh bent along a spline at run time has no collision unless it allows CPU access.
Reads every *.log below RTS_FLAG_LOGS (';' separates folders). Run headless with -run=pythonscript; RTS_FLAG_DRY=1 only lists.
"""
import glob, os, re, unreal

USAGE = {'InstancedStaticMeshes': 'used_with_instanced_static_meshes', 'Nanite': 'used_with_nanite',
         'SplineMeshes': 'used_with_spline_meshes', 'NiagaraMeshParticles': 'used_with_niagara_mesh_particles',
         'NiagaraSprites': 'used_with_niagara_sprites', 'NiagaraRibbons': 'used_with_niagara_ribbons',
         'GeometryCollections': 'used_with_geometry_collections', 'StaticLighting': 'used_with_static_lighting',
         'SkeletalMesh': 'used_with_skeletal_mesh', 'MorphTargets': 'used_with_morph_targets'}
materials, meshes = set(), set()
for folder in os.environ['RTS_FLAG_LOGS'].split(';'):
    for path in glob.glob(folder + '/**/*.log', recursive=True):
        for line in open(path, encoding='utf-8', errors='ignore'):
            if 'bUsedWith' in line:
                hit = re.search(r'Material (/Game/\S+) missing bUsedWith(\w+?)=', line) 
                if hit:
                    materials.add((hit.group(1), hit.group(2)))
                hit = re.search(r'usage flag bUsedWith(\w+) on (/Game/\S+)', line)
                if hit:
                    materials.add((hit.group(2), hit.group(1)))
            elif 'GetPhysicsTriMeshData' in line:
                hit = re.search(r"'StaticMesh (/Game/[^']+)'", line)
                if hit:
                    meshes.add(hit.group(1))
dry = os.environ.get('RTS_FLAG_DRY') == '1'


def say(text):
    unreal.log_warning('RTS_FLAGS ' + text)


def save(asset, what):
    ok = dry or unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    say(('DRY ' if dry else 'saved ' if ok else 'SAVE FAILED ') + what + ' ' + asset.get_path_name())


todo = {}
for path, usage in sorted(materials):
    asset = unreal.load_asset(path.rstrip('.'))
    if not asset or usage not in USAGE:
        say(f'SKIPPED {path} {usage}')
        continue
    base = asset.get_base_material()
    if base.get_path_name().startswith('/Engine/'):
        say(f'SKIPPED engine material {base.get_path_name()} used by {path}')
        continue
    # The flag may read true already: the editor sets it on load without saving the package. Save it either way.
    todo.setdefault(base, set()).add(USAGE[usage])
    if usage == 'SkeletalMesh':
        say(f'CHECK {base.get_path_name()}: a skeletal flag allows only 4 texture coordinates')
        todo[base].discard(USAGE[usage])
for base, flags in todo.items():
    if flags:
        base.modify()
        for flag in flags:
            base.set_editor_property(flag, True)
        unreal.MaterialEditingLibrary.recompile_material(base)
        save(base, ','.join(sorted(flags)) + f' blend={base.get_editor_property("blend_mode").name}')
for path in sorted(meshes):
    mesh = unreal.load_asset(path)
    if mesh and not mesh.get_editor_property('allow_cpu_access'):
        mesh.modify()
        mesh.set_editor_property('allow_cpu_access', True)
        save(mesh, 'allow_cpu_access')
say(f'DONE materials={len(todo)} meshes={len(meshes)}')

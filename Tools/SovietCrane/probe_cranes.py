"""Probe the existing Soviet crane skeletal meshes: bounds, materials, animations (lengths), anim BP."""
import unreal
OUT = open('D:/UE5Projects/RTS_Survival/Saved/SovietCrane/probe.txt', 'w', encoding='utf-8')
def log(s):
    OUT.write(s + '\n'); OUT.flush()
ROOT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Cranes'
for path in unreal.EditorAssetLibrary.list_assets(ROOT, recursive=True):
    a = unreal.EditorAssetLibrary.load_asset(path)
    if a is None:
        continue
    c = a.get_class().get_name()
    line = f'{path} [{c}]'
    if isinstance(a, unreal.SkeletalMesh):
        b = a.get_bounds()
        line += f' origin={b.origin} extent={b.box_extent} mats={[m.material_interface.get_path_name() if m.material_interface else None for m in a.materials]}'
    if isinstance(a, unreal.AnimSequence):
        line += f' len={a.sequence_length:.2f}'
    log(line)
    if isinstance(a, unreal.SkeletalMesh) or isinstance(a, unreal.AnimSequence):
        refs = unreal.EditorAssetLibrary.find_package_referencers_for_asset(path, False)
        log('   referencers: ' + ', '.join(str(r) for r in refs[:12]))
for p in ['/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Rus_Bxp_ContainerHut',
          '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Rus_BXP_DShKPit']:
    bp = unreal.EditorAssetLibrary.load_asset(p)
    gc = unreal.EditorAssetLibrary.load_blueprint_class(p)
    log(f'{p} parent={unreal.BlueprintEditorLibrary.get_parent_class(bp).get_name() if bp else None}')
    cdo = unreal.get_default_object(gc)
    for comp in cdo.get_components_by_class(unreal.ActorComponent):
        log(f'   comp {comp.get_name()} [{comp.get_class().get_name()}]')
log('DONE')

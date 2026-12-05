"""Read-only: class chain of the candidate soundscape hosts (is a host destructible?) and the crow flock's components."""
import unreal

LABELS = ['POI_FlakTower_Friedrichshain', 'POI_ReichstagRuin', 'CHU_Tower', 'POI_ZooRadioBunker', 'GZC_Glasherz_Crystal',
          'HBR_Barge_Moored', 'HBR_Basin_Water', 'BER_Power_Bay_1', 'BER_Power_SwitchHall', 'ATM_Fire_1', 'BER_AlexBus',
          'FORGE_Target_CryoBlock', 'SPOI_Ju52_Hull', 'AMB_CrowFlock_0', 'AMB_CrowFlock_1', 'RUIN_E1_CornerTower_0067',
          'CMT_Chapel', 'LTR_Generator']
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
by_label = {a.get_actor_label(): a for a in sub.get_all_level_actors()}
for label in LABELS:
    actor = by_label.get(label)
    if actor is None:
        print(label, 'MISSING')
        continue
    chain = []
    cls = actor.get_class()
    while cls is not None and len(chain) < 8:
        chain.append(cls.get_name())
        try:
            cls = unreal.SystemLibrary.get_super_class(cls) if hasattr(unreal.SystemLibrary, 'get_super_class') else cls.get_super_class()
        except Exception:  # noqa: BLE001
            break
    comps = sorted({c.get_class().get_name() for c in actor.get_components_by_class(unreal.ActorComponent)})
    print(label, ' < '.join(chain))
    print('    comps:', ', '.join(comps)[:400])
    if label.startswith('ATM_Fire'):
        print('    system:', actor.niagara_component.get_asset().get_path_name() if actor.niagara_component.get_asset() else None,
              'tags', [str(t) for t in actor.tags])

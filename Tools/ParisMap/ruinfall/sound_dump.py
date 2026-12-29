"""Prints every value of DA_ParisRuinFall and of the fall sounds (read only): compare before and after a change."""
import unreal
D = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections/'
s = unreal.load_asset(D + 'DA_ParisRuinFall')
for n in sorted(x for x in dir(type(s)) if not x.startswith('_')):
    try:
        v = s.get_editor_property(n)
    except Exception:  # noqa: BLE001
        continue
    t = [i.export_text() if hasattr(i, 'export_text') else str(i) for i in v] if isinstance(v, unreal.Array) else v.export_text() if hasattr(v, 'export_text') else str(v)
    unreal.log_warning('RUINFALL DUMP %s = %s' % (n, t))
for a in sorted(unreal.EditorAssetLibrary.list_assets(D, recursive=False)):
    x = unreal.load_asset(a) if '/SC_RuinFall' in a or 'RuinFall_' in a else None
    if isinstance(x, unreal.SoundConcurrency):
        unreal.log_warning('RUINFALL DUMP %s %s' % (x.get_name(), x.get_editor_property('concurrency').export_text()))
    elif isinstance(x, unreal.SoundBase):
        w = isinstance(x, unreal.SoundWave)
        unreal.log_warning('RUINFALL DUMP %s volume %.3f pitch %.3f class %s' % (x.get_name(), x.get_editor_property('volume' if w else 'volume_multiplier'), x.get_editor_property('pitch' if w else 'pitch_multiplier'), x.get_editor_property('sound_class_object').get_name()))

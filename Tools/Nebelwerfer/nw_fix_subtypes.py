"""Replaces every other squad's subtype literal left in the copied gun and wreck graphs (construction script and events)."""
import re
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403

for path in (GUN, WRECK, SQUAD):
    changed = 0
    for name in ('UserConstructionScript', 'EventGraph'):
        for node in graph(path, name):
            for pin in node['pins']:
                value = str(pin.get('default') or '')
                if re.match(r'Squad_(Rus|Ger)_', value) and value != SUBTYPE:
                    wired = bool(pin.get('connected_to'))
                    log(path.split('/')[-1], name, node['title'], pin['name'], value, 'wired' if wired else 'literal')
                    if not wired and pin['direction'] == 'input':
                        uecp('blueprint', 'set_pin_default', blueprint_path=path, graph_name=name, node_id=node['id'], pin_name=pin['name'], value=SUBTYPE)
                        changed += 1
    cdo = cdo_of(unreal.load_asset(path))
    for prop in dir(cdo):
        if 'subtype' in prop.lower() and not prop.startswith('get'):
            try:
                log(path.split('/')[-1], 'default', prop, cdo.get_editor_property(prop))
            except Exception:
                pass
    for part, obj in components(unreal.load_asset(path)).items():
        text = ''
        for prop in dir(obj):
            if 'subtype' in prop.lower():
                try:
                    text += ' %s=%s' % (prop, obj.get_editor_property(prop))
                except Exception:
                    pass
        if text:
            log(path.split('/')[-1], 'component', part, text)
    if changed:
        compile_bp(path)
        save(path)
    left = sorted(set(re.findall(rb'Squad_(?:Rus|Ger)_\w+', open(disk_path(path), 'rb').read())))
    log(path.split('/')[-1], 'changed', changed, 'subtypes in file', left)
    if [x for x in left if x != SUBTYPE.encode()]:
        fail('left', path, left)
finish('SUBTYPES')

"""Long-range IMPACT rollout, step 1 (read-only for Content): inventory every weapon impact sound + export its waves.

Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_imp_inventory.py -unattended -nullrhi -DisablePlugins=Fab
Weapon Blueprints: every "Make Weapon VFX" node; walks its inputs upstream (Make Map -> Make RTSSurfaceImpactData,
Make ShellVfxOverwrites ...) and records each impact cue with its role (impact / he_impact / bounce / he_bounce), the
surface and the node's ImpactAttenuation + ImpactConcurrency. Other owners (behaviour overrides, bombs, ICBMs, lasers,
aircraft gun audio data): their sound cue dependencies whose name reads like an impact. Then walks each distinct cue's
graph (same walker as the launch inventory) and exports every wave to Saved/LongRangeAudio/rollout_impacts/src.
Result: Saved/LongRangeAudio/rollout_impacts/inventory.json
"""
import json
import os
import re
import sys
import time

os.environ['LR_INV_NO_MAIN'] = '1'
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio')
import lr_inventory as L  # noqa: E402
import unreal  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'
L.SRC = ROOT + 'src/'
CONTENT = L.CONTENT
SKIP_PREFIX = ('/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/', '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/')
R = {'errors': [], 'uses': [], 'cues': {}, 'waves': {}, 't0': time.time()}
CUE_RE = re.compile(r"(/Game/[A-Za-z0-9_/\-\.]+)")
IMPACT_NAME = re.compile(r'(impact|explo|bounce|hit|ricochet|blast|detonat|boom)', re.I)


def bridge(action, **p):
    return json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(p)), strict=False)


def candidates():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint')],
                          package_paths=['/Game'], recursive_paths=True)
    out = []
    for a in reg.get_assets(flt):
        pkg = str(a.package_name)
        if pkg.startswith(SKIP_PREFIX):
            continue
        try:
            with open(L.package_file(pkg), 'rb') as fh:
                data = fh.read()
        except OSError:
            continue
        if b'SurfaceImpactEffects' in data or b'ImpactSound' in data or b'BounceSound' in data \
                or b'M_ImpactVfx' in data:
            out.append(pkg)
    return sorted(out)


def upstream_sounds(nodes, start):
    """BFS up the inputs of the Make Weapon VFX node. Returns [(role, surface, cue)]."""
    found = []
    stack = []
    for p in start.get('pins', []):
        if p.get('direction') != 'input':
            continue
        role = {'SurfaceImpactEffects': 'impact', 'ShellSpecificVfxOverwrites': 'he', 'BounceSound': 'bounce'}.get(
            p['name'])
        if role is None:
            continue
        if p['name'] == 'BounceSound' and p.get('default') not in (None, '', 'None'):
            found.append(('bounce', None, p['default']))
        if p['name'] == 'ShellSpecificVfxOverwrites' and p.get('default'):
            d = p['default']
            cut = d.find('M_Cached')
            d = d[:cut] if cut >= 0 else d
            b = d.find('HeAndHeat_BounceOverWriteData')
            for seg, rl in ((d[:b] if b >= 0 else d, 'he_impact'), (d[b:] if b >= 0 else '', 'he_bounce')):
                for mm in re.finditer(r'ImpactSound=([^,\)]+)', seg):
                    v = mm.group(1).strip('"\'')
                    if v not in ('None', ''):
                        found.append((rl, None, v))
        for c in p.get('connected_to', []) or []:
            stack.append((c['node_id'], role, None, 0))
    seen = set()
    while stack:
        nid, role, surface, depth = stack.pop()
        if (nid, role, surface) in seen or depth > 12:
            continue
        seen.add((nid, role, surface))
        n = nodes.get(nid)
        if n is None:
            continue
        pins = n.get('pins', [])
        keys = {p['name']: p.get('default') for p in pins}
        for p in pins:
            if p.get('direction') != 'input':
                continue
            nm = p['name']
            sub_role, sub_surface = role, surface
            if role == 'he':
                if nm.startswith('HeAndHeat_Impact'):
                    sub_role = 'he_impact'
                elif nm.startswith('HeAndHeat_Bounce'):
                    sub_role = 'he_bounce'
                elif nm.startswith('M_Cached'):
                    continue
            m = re.match(r'Value (\d+)$', nm)
            if m:
                sub_surface = keys.get('Key ' + m.group(1))
            if nm == 'ImpactSound' and p.get('default') not in (None, '', 'None') and not p.get('connected_to'):
                found.append((sub_role, sub_surface, p['default']))
            elif p.get('type') == 'struct:RTSSurfaceImpactData' and p.get('default') and not p.get('connected_to'):
                mm = re.search(r'ImpactSound=([^,\)]+)', p['default'])
                if mm and mm.group(1) not in ('None', ''):
                    found.append((sub_role, sub_surface, mm.group(1).strip('"\'')))
            for c in p.get('connected_to', []) or []:
                stack.append((c['node_id'], sub_role, sub_surface, depth + 1))
    return found


def scan_graphs(pkg):
    skel = bridge('get_blueprint_skeleton', blueprint_path=pkg)
    graphs = [g['name'] for g in skel.get('graphs', []) if g.get('type') in ('function', 'event_graph')]
    hits = 0
    for gname in graphs:
        g = bridge('get_blueprint_graph', blueprint_path=pkg, graph_name=gname, detail='full',
                   include_unconnected_pins=True)
        nodes = {n['id']: n for n in g.get('nodes', []) or []}
        for n in nodes.values():
            if n.get('title') != 'Make Weapon VFX':
                continue
            pins = {p['name']: p for p in n.get('pins', [])}
            att = pins.get('ImpactAttenuation', {}).get('default')
            conc = pins.get('ImpactConcurrency', {}).get('default')
            for role, surface, cue in upstream_sounds(nodes, n):
                R['uses'].append(dict(bp=pkg, parent=skel.get('parent_class'), graph=gname, node=n['id'],
                                      kind='make_weapon_vfx', role=role, surface=surface, sound=cue,
                                      attenuation=att, concurrency=conc, att_wired=bool(
                                          pins.get('ImpactAttenuation', {}).get('connected_to'))))
            hits += 1
    return hits


def scan_deps(pkg, kind):
    """Owners without a Make Weapon VFX node: impact-like sound cue dependencies + attenuation dependencies."""
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                include_hard_package_references=True, include_searchable_names=False,
                                                include_soft_management_references=False,
                                                include_hard_management_references=False)
    deps = [str(d) for d in (reg.get_dependencies(pkg, opt) or [])]
    atts = []
    for d in deps:
        ad = reg.get_assets_by_package_name(d)
        if not ad:
            continue
        c = str(ad[0].asset_class_path.asset_name)
        nm = str(ad[0].asset_name)
        if c == 'SoundAttenuation':
            atts.append(d + '.' + nm)
    for d in deps:
        ad = reg.get_assets_by_package_name(d)
        if not ad:
            continue
        c = str(ad[0].asset_class_path.asset_name)
        nm = str(ad[0].asset_name)
        if c == 'SoundCue' and IMPACT_NAME.search(nm):
            R['uses'].append(dict(bp=pkg, kind=kind, role='dep', surface=None, sound=d + '.' + nm,
                                  attenuation=[a for a in atts if 'Impact' in a or 'Explos' in a] or atts))


def main():
    os.makedirs(L.SRC, exist_ok=True)
    cands = candidates()
    R['candidates'] = len(cands)
    for i, pkg in enumerate(cands):
        try:
            if not scan_graphs(pkg):
                scan_deps(pkg, 'deps')
        except Exception as e:  # noqa: BLE001
            R['errors'].append('scan %s %s' % (pkg, e))
        if i % 25 == 0:
            unreal.log_warning('LR_IMPINV scanned %d/%d' % (i, len(cands)))
    # data assets that hold impact sounds (aircraft gun audio, bomb/ICBM data) - by class name
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    for cls_name in ('AircraftGunAudioDataAsset',):
        flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/RTS_Survival', cls_name)],
                              package_paths=['/Game'], recursive_paths=True)
        for a in reg.get_assets(flt):
            scan_deps(str(a.package_name), 'data:' + cls_name)

    for u in R['uses']:
        s = u.get('sound')
        if not s or s == 'None' or s in R['cues']:
            continue
        try:
            R['cues'][s] = L.describe_cue(s.split('.')[0])
        except Exception as e:  # noqa: BLE001
            R['cues'][s] = dict(error=str(e))

    names = {}
    for cue, d in R['cues'].items():
        for p in d.get('players', []):
            wp = p['wave']
            if wp in R['waves']:
                continue
            nm = p['name']
            if nm in names and names[nm] != wp:
                nm = nm + '__' + str(abs(hash(wp)) % 10000)
            names[nm] = wp
            try:
                f = L.export_wave(wp, nm)
                w = unreal.load_asset(wp)
                R['waves'][wp] = dict(file=nm + '.wav' if f else None, duration=L.prop(w, 'duration'),
                                      channels=L.prop(w, 'num_channels'), rate=L.prop(w, 'sample_rate'))
            except Exception as e:  # noqa: BLE001
                R['waves'][wp] = dict(error=str(e))
    R['seconds'] = round(time.time() - R.pop('t0'))
    json.dump(R, open(ROOT + 'inventory.json', 'w'), indent=1, default=str)
    unreal.log_warning('LR_IMPINV done uses=%d cues=%d waves=%d errors=%d' % (
        len(R['uses']), len(R['cues']), len(R['waves']), len(R['errors'])))


try:
    main()
except Exception as e:  # noqa: BLE001
    R['errors'].append('fatal %s' % e)
    R.pop('t0', None)
    json.dump(R, open(ROOT + 'inventory.json', 'w'), indent=1, default=str)

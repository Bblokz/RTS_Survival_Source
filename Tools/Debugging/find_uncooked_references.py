"""Finds assets the game reaches by text that a cook left out. Run it after every cook, before testing the package.

The cooker follows hard references and soft-object properties of cooked assets. It does not see paths written in C++,
project settings, or FString fields. This compares those with Saved/Cooked/Windows and lists what exists but is missing.
  python find_uncooked_references.py          exit 1 when something is missing
Known harmless hits (test-only or editor-only) are in IGNORED, each with its reason.
"""
import os, re, sys
from concurrent.futures import ProcessPoolExecutor

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../..')).replace('\\', '/') + '/'
CONTENT = ROOT + 'Content/'
COOKED = ROOT + 'Saved/Cooked/Windows/RTS_Survival/Content/'
SKIP_CODE = re.compile(r'Test|Smoke|/Shorts/|/Editor/|Commandlet|Repair/|Capture|Migration|Validat|NetSpike', re.I)
PATH = re.compile(rb'/Game/[A-Za-z0-9_/\-]+')
WIDE = re.compile(rb'/\0G\0a\0m\0e\0/\0(?:[A-Za-z0-9_/\-]\0)+')
IGNORED = {
    'BP_FBXP_OptionSlateBrushes': 'editor-only (UnrealEd) function library; the cooked widget does not reference it',
    'BP_RadixitePool_Siedetopf': 'only with -NetSmokeDrivePools',
    'BP_ApartmentDestructibleBase': 'class filter; no map places one',
    'SM_Muzzle_1': 'Niagara authoring only',
    'M_Tank': 'C++ member name in SpikedHullComponent error texts; the material of that name is not meant',
    'Squad_Ger_Mauser': 'class name compared as text; the class itself is hard referenced where used',
}


def packages(root):
    found = {}
    for folder, _, files in os.walk(root):
        for name in files:
            if name.endswith(('.uasset', '.umap')):
                rel = os.path.relpath(os.path.join(folder, name), root).replace('\\', '/').rsplit('.', 1)[0]
                found[('/Game/' + rel).lower()] = '/Game/' + rel
    return found


def asset_paths(files):
    out = []
    for path in files:
        data = open(path, 'rb').read()
        for hit in set(PATH.findall(data)) | {w.replace(b'\0', b'') for w in WIDE.findall(data)}:
            out.append((hit.decode(), path))
    return out


def main():
    source, cooked = packages(CONTENT), packages(COOKED)
    missing = {k: v for k, v in source.items() if k not in cooked}
    cooked_names = {k.rsplit('/', 1)[1] for k in cooked}
    by_name = {}
    for key, path in missing.items():
        # A plain word is not an asset name, and a cooked asset with the same name is the one the code means.
        name = path.rsplit('/', 1)[1]
        if key.startswith('/game/rts_survival/') and '/maps/' not in key and '_' in name and name.lower() not in cooked_names:
            by_name.setdefault(name, []).append(path)
    hits = {}
    code = []
    for folder, _, files in os.walk(ROOT + 'Source/RTS_Survival'):
        for name in files:
            path = os.path.join(folder, name).replace('\\', '/')
            if name.endswith(('.cpp', '.h', '.inl')) and not SKIP_CODE.search(path[len(ROOT):]):
                code.append(path)
    code += [ROOT + 'Config/DefaultGame.ini', ROOT + 'Config/DefaultEngine.ini']
    for path in code:
        text = open(path, encoding='utf-8', errors='ignore').read()
        if path.endswith('.ini'):
            text = '\n'.join(l for l in text.splitlines() if 'AlwaysCook' not in l and not l.startswith(';'))
            literals = [text]
        else:
            literals = re.findall(r'"([^"\n]*)"', re.sub(r'//[^\n]*', '', text))
        for literal in literals:
            for full in re.findall(r'/Game/[A-Za-z0-9_/\-]+', literal):
                if full.lower() in missing:
                    hits.setdefault(full, set()).add(path)
            if not path.endswith('.ini'):
                # Code often joins a folder and a name, so a bare asset name counts as well.
                for word in re.findall(r'[A-Za-z_][A-Za-z0-9_]{5,}', literal):
                    for full in by_name.get(word, []):
                        hits.setdefault(full, set()).add(path)
    # Text paths inside cooked data assets and tables. Mesh/texture sources that only the editor reads are left out.
    data_files = [CONTENT + source[k][6:] + '.uasset' for k in cooked if k.startswith('/game/rts_survival/') and k in source
                  and re.match(r'(da|dt|wbp|w|bp_w|mission|bpml)_', k.rsplit('/', 1)[1])]
    data_files = [f for f in data_files if os.path.exists(f)]
    with ProcessPoolExecutor(8) as pool:
        for part in pool.map(asset_paths, [data_files[i::32] for i in range(32)]):
            for full, path in part:
                if full.lower() in missing and not full.startswith('/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/BPML_'):
                    hits.setdefault(missing[full.lower()], set()).add(path)
    bad = {p: f for p, f in hits.items() if p.rsplit('/', 1)[1] not in IGNORED}
    for path in sorted(bad):
        print('MISSING', path, '<-', ', '.join(sorted(f[len(ROOT):] for f in bad[path])[:3]))
    print(f'{len(source)} source packages, {len(cooked)} cooked, {len(bad)} missing references, {len(hits) - len(bad)} ignored')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())

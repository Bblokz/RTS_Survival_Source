"""Validate (and later rebuild) UnrealEditor.modules manifests from the DLLs beside them.

usage: python manifests.py check            -> compare predictions with every surviving engine plugin manifest
       python manifests.py build            -> write predicted manifests for the deleted paths into OUT (scratchpad)
"""
import json
import os
import re
import sys

ENGINE = r'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine'
SCRATCH = r'C:\Users\basbl\AppData\Local\Temp\claude\s\935309691827\scratchpad'
OUT = os.path.join(SCRATCH, 'manifests_out')
DELETED = os.path.join(SCRATCH, 'ubtlogs', 'deleted.txt')
DLL = re.compile(r'^UnrealEditor-(.+)\.dll$', re.I)
SKIP = re.compile(r'(-\d{4}$)|(-Win64-(Debug|DebugGame|Test|Shipping)$)', re.I)


def predict(directory):
    mods = {}
    for name in os.listdir(directory):
        match = DLL.match(name)
        if match and not SKIP.search(match.group(1)):
            mods[match.group(1)] = name
    return mods


def load(path):
    with open(path, encoding='utf-8-sig') as handle:
        return json.load(handle)


def is_win64_binaries(root):
    parts = os.path.normpath(root).lower().split(os.sep)
    return len(parts) >= 2 and parts[-2:] == ['binaries', 'win64']


def check():
    survivors, build_ids, bad = 0, {}, []
    for root, _dirs, files in os.walk(os.path.join(ENGINE, 'Plugins')):
        if not is_win64_binaries(root) or 'UnrealEditor.modules' not in files:
            continue
        survivors += 1
        data = load(os.path.join(root, 'UnrealEditor.modules'))
        build_ids[data.get('BuildId')] = build_ids.get(data.get('BuildId'), 0) + 1
        predicted = predict(root)
        if predicted != data.get('Modules'):
            diff = sorted(set(predicted.items()) ^ set(data.get('Modules', {}).items()))
            bad.append((root, diff[:4]))
    print('survivors', survivors, 'buildIds', build_ids)
    print('mismatches', len(bad))
    for entry in bad[:20]:
        print(' ', entry)
    proj = load(r'D:\UE5Projects\RTS_Survival\Binaries\Win64\UnrealEditor.modules')
    print('project dev BuildId', proj.get('BuildId'))
    sample = load(r'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-Debug.modules')
    print('engine Debug manifest BuildId', sample.get('BuildId'), 'keys', list(sample.keys()))


def build(build_id):
    os.makedirs(OUT, exist_ok=True)
    written = []
    with open(DELETED, encoding='utf-8') as handle:
        paths = [line.strip() for line in handle if line.strip().endswith('UnrealEditor.modules')]
    for path in paths:
        directory = os.path.dirname(path)
        if not path.lower().startswith(ENGINE.lower()) or os.path.exists(path):
            continue
        modules = predict(directory)
        if not modules:
            print('no dlls, skipped', path)
            continue
        target = os.path.join(OUT, os.path.relpath(path, ENGINE))
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, 'w', encoding='utf-8', newline='\r\n') as handle:
            json.dump({'BuildId': build_id, 'Modules': dict(sorted(modules.items()))}, handle, indent='\t')
            handle.write('\n')
        written.append((path, len(modules)))
    print('written', len(written))
    for path, count in written[:5]:
        print(' ', count, path)


if __name__ == '__main__':
    if sys.argv[1] == 'check':
        check()
    else:
        build(sys.argv[2])

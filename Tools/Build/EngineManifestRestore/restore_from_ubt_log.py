"""Put back the manifests a normal UBT build deleted as "hot-reload files" (see engine-manifest-wipe-hot-reload).

usage: python restore_from_ubt_log.py <UBT Log.txt> [--write]

Reads every "Deleted hot-reload file:" line of the log and, for each file that is still missing:
  - UnrealEditor.modules / UnrealEditor-Win64-<Config>.modules: rebuilt from the DLLs beside it
    ({"BuildId": <project Development manifest's BuildId>, "Modules": {Name: dll}}), the way restore_engine_manifests.py
    does; DebugGame manifests list only the -Win64-DebugGame DLLs.
  - Engine/Binaries/Win64/UnrealEditor.version: ShaderCompileWorker.version with the same BuildId.
Hot-reload DLLs (-0001) and .target receipts are not restored (a later build writes the receipt).
Without --write it only reports.
"""
import json
import os
import re
import sys

ENGINE = r'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine'
PROJECT_MANIFEST = r'D:\UE5Projects\RTS_Survival\Binaries\Win64\UnrealEditor.modules'
DLL = re.compile(r'^UnrealEditor-(.+)\.dll$', re.I)
HOT_RELOAD = re.compile(r'-\d{4}$')
CONFIG_SUFFIX = re.compile(r'-Win64-(Debug|DebugGame|Test|Shipping)$', re.I)
MANIFEST_CONFIG = re.compile(r'^UnrealEditor(?:-Win64-(\w+))?\.modules$', re.I)


def predict(directory, config):
    modules = {}
    for name in os.listdir(directory):
        match = DLL.match(name)
        if not match or HOT_RELOAD.search(match.group(1)):
            continue
        suffix = CONFIG_SUFFIX.search(match.group(1))
        if config is None and suffix is None:
            modules[match.group(1)] = name
        elif config is not None and suffix is not None and suffix.group(1).lower() == config.lower():
            modules[match.group(1)[:suffix.start()]] = name
    return dict(sorted(modules.items()))


def write_json(path, data):
    with open(path, 'w', encoding='utf-8', newline='\r\n') as handle:
        json.dump(data, handle, indent='\t')
        handle.write('\n')


def main(log_path, do_write):
    with open(PROJECT_MANIFEST, encoding='utf-8-sig') as handle:
        build_id = json.load(handle)['BuildId']
    with open(log_path, encoding='utf-8', errors='replace') as handle:
        paths = sorted({line.split('Deleted hot-reload file:', 1)[1].strip() for line in handle
                        if 'Deleted hot-reload file:' in line})
    restored, skipped = [], []
    for path in paths:
        name = os.path.basename(path)
        if os.path.exists(path):
            continue
        manifest = MANIFEST_CONFIG.match(name)
        if manifest:
            modules = predict(os.path.dirname(path), manifest.group(1))
            if not modules:
                skipped.append(path + ' (no dlls)')
                continue
            if do_write:
                write_json(path, {'BuildId': build_id, 'Modules': modules})
            restored.append('%s (%d modules)' % (path, len(modules)))
        elif name == 'UnrealEditor.version' and path.lower().startswith(ENGINE.lower()):
            with open(os.path.join(os.path.dirname(path), 'ShaderCompileWorker.version'), encoding='utf-8-sig') as handle:
                version = json.load(handle)
            version['BuildId'] = build_id
            if do_write:
                write_json(path, version)
            restored.append(path)
        else:
            skipped.append(path)
    print('BuildId', build_id, 'deleted', len(paths), 'restored', len(restored), 'skipped', len(skipped),
          'written' if do_write else 'dry run')
    for line in restored[:8]:
        print('  restored', line)
    for line in skipped:
        if '-0001' not in line:
            print('  skipped', line)


if __name__ == '__main__':
    main(sys.argv[1], '--write' in sys.argv[2:])

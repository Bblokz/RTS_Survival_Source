"""Read-only: which Blueprints placed by round 11 can be crushed (parent classes and crush settings)."""
import json
from pathlib import Path

import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
D = json.loads((ROOT / 'Saved/TramMap/r11/dress.json').read_text())
paths = sorted({e['bp'] for e in D['bps'] if '/Detail' in '/' + e['group'] or 'r11' in e['group']} | {e['bp'] for e in D['scrub']})
paths.append('/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/DryScrub/BP_CrushableScrub_DeadBrush')
out = {}
for p in paths:
    c = u.EditorAssetLibrary.load_blueprint_class(p)
    if c is None:
        out[p.split('/')[-1]] = None
        continue
    o = u.get_default_object(c)
    chain, t = [], type(o)
    chain = [k.__name__ for k in t.__mro__ if k.__name__ not in ('object', '_WrapperBase', '_ObjectBase', 'Object', 'Actor')]
    props = {k: str(getattr(o, k, None))[:60] for k in dir(o) if 'crush' in k.lower() or 'overlap' in k.lower() and not callable(getattr(o, k, None))}
    out[p.split('/')[-1]] = [chain, {k: v for k, v in props.items() if 'method' not in v}]
(ROOT / 'Saved/TramMap/r11/probe3.json').write_text(json.dumps(out, indent=1))
u.SystemLibrary.quit_editor()

"""Brummbar sounds: the random-pick variations of a picked recipe (called through bb_lab.py).

  python bb_lab.py impact D 6   -> BB_Impact_D_var1..6.wav + report.json["impact_variations"]
Variation 1 is exactly the auditioned take. Every further variation steps each layer one wave on in its pool and
re-rolls pitch, delay and the debris scatter, so no two share a blast + rubble pairing. All are matched to the
loudness of the audition.
"""
import json

import numpy as np

import bb_lab as B


def main(args):
    kind, key, count = args[0].lower(), args[1].upper(), int(args[2]) if len(args) > 2 else 4
    recipe = B.KINDS[kind][key]
    with open(B.OUT + 'report.json') as handle:
        report = json.load(handle)
    block = report[kind]
    first = block['candidates'][key]
    base = {pick['layer']: pick['wave'] for pick in first['picks']}
    entries = {}
    for v in range(count):
        if v == 0:
            data, picks, shelf_db = B.render(recipe, np.random.default_rng(B.SEEDS[kind]))
        else:
            choose = {index: layer['waves'].index(base[layer['name']]) + v
                      for index, layer in enumerate(recipe['layers']) if 'waves' in layer}
            data, picks, shelf_db = B.render(recipe, np.random.default_rng(B.SEEDS[kind] + 1000 + v), choose)
        reduction = B.E.gain_reduction_db(data, block['target_lufs'])
        data = B.E.match(data, block['target_lufs'])
        name = 'BB_%s_%s_var%d.wav' % (kind.capitalize(), key, v + 1)
        B.write(name, data)
        label = '%s %d' % (recipe['name'], v + 1)
        blurb = ', '.join('%s %s' % (p['layer'], p['wave'].replace('S_SuperHeavySandImpact_', 'sand blast ')
                                     .replace('S_SmallStoneObj_Collapse_', 'stones ')
                                     .replace('MediumConcreteBuildingCollapse_', 'crumble ')
                                     .replace('explosion_large_no_tail_0', 'crack '))
                          for p in picks if p['wave'] != 'scatter')
        entries[str(v + 1)] = dict(B.metrics(data), file=name, name=label, blurb=blurb, limiter_gr_db=reduction,
                                   low_shelf_db=shelf_db, picks=picks, envelope=B.envelope_points(data))
    out = dict(target_lufs=block['target_lufs'], candidates=entries, references=block['references'], recipe=key)
    report['%s_variations' % kind] = out
    with open(B.OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    B.print_report({'%s_variations' % kind: out})

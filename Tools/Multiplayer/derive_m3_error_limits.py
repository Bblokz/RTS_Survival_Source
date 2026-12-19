"""Recompute counts for reviewed signatures only. Supply Saved/Multiplayer as the argument."""
import json
from collections import Counter, defaultdict
from pathlib import Path
import re
import sys

from compare_net_smoke_m3 import limits, normalize


def bound(signature, scenario, peak):
    combat = ('voice', 'spatial audio', 'montage', 'm_infantryweapon', 'm_squadcontroller',
              'ammocook', 'beh_armor', 'laser beam', 'niagara component', 'm_stochasticdecisiontree')
    if scenario in ('fight', 'combined', 'Slots', 'OrdersLive', 'OwnerLive', 'VisionLive', 'ResumeProcess', 'ResumeTakeover') and any(part in signature.lower() for part in combat):
        return peak + max(2, (peak + 1) // 2)
    return peak


def derive(root, signatures):
    peaks = defaultdict(Counter)
    logs = 0
    for folder in sorted(root.iterdir()):
        if not folder.is_dir() or not re.fullmatch(r'm(?:2r16|3r[2-5])_.+', folder.name):
            continue
        label = folder.name.split('_', 1)[1]
        scenario = 'fight' if label.startswith('fight') else 'combined' if label.startswith('all') else label
        if label.startswith('StartBad'):
            scenario = 'refusal'
        for side in ('host', 'client'):
            path = folder / (side + '.log')
            text = path.read_text(encoding='utf-8-sig', errors='replace')
            logs += 1
            # A failed lobby travel returned to the menu and then another world in round 3.
            # Its post-failure actors do not belong to the lobby fixture.
            if folder.name == 'm3r3_Lobby':
                text = text.split('UEngine::BroadcastNetworkFailure', 1)[0]
            errors = re.findall(r'(?m)\](Log\w+: Error: .*?(?:\n(?!\[\d{4}\.).*)*)$', text)
            counts = Counter(normalize(block) for block in errors)
            peaks[scenario, side] |= counts
            if scenario in ('Start', 'StartHost'):
                peaks['match', side] |= counts
    # Reviewed older fight provides one additional signature, never import its other errors.
    older = root / 'm2r12_fightB_loss' / 'host.log'
    if older.exists():
        text = older.read_text(encoding="utf-8-sig", errors="replace")
        for key in signatures:
            if "ERTSVoiceLine::UnitPromoted'" in key and key.endswith('::LightTank'):
                peaks['fight', 'host'][key] = max(peaks['fight', 'host'][key], text.count(key))
    # Only this six-second timer on the small map is reviewed for the new durations.
    for case in ('OrdersLive', 'OwnerLive', 'VisionLive', 'ResumeProcess', 'ResumeTakeover'):
        for suffix in ('', 'Loss'):
            path = root / ('m3r8_'+case.removesuffix('Live')+suffix) / 'host.log'
            text = path.read_text(encoding="utf-8-sig", errors="replace")
            for key in signatures:
                if 'Variable Name: M_StochasticDecisionTree' in key:
                    peak = peaks[case, 'host']
                    peak[key] = max(peak[key], text.count(key))
    print(f'{logs} logs', file=sys.stderr)
    for key in sorted(signatures):
        values = {case+'.'+side: bound(key, case, counts[key])
                  for (case, side), counts in peaks.items() if counts[key]}
        if "ERTSVoiceLineUnitType::Harvester'" in key and "ERTSVoiceLine::OnUnitTrained'" in key:
            values.update({'OrdersLive.client': 1, 'OwnerLive.client': 1})
        if not values:
            raise ValueError('missing reviewed signature ' + key)
        yield json.dumps([key, values], sort_keys=True)


if __name__ == '__main__':
    catalogue = limits()
    if len(sys.argv) > 2:
        keys = Path(__file__).with_name(sys.argv[2]).read_text(encoding='utf8').splitlines()
        catalogue = {json.loads(line)[0] for line in keys}
    print('\n'.join(derive(Path(sys.argv[1]), catalogue)))

"""Cross-process delivery checks for -NetSmokeDriveEvDeathsStates. Read raw logs."""
import argparse
from collections import defaultdict
from pathlib import Path

from compare_net_smoke_fight import health


def parse(lines):
    fixtures, states = {}, defaultdict(list)
    for line in lines:
        _, marker, body = line.partition('RTS_NET_SMOKE EV_')
        if not marker:
            continue
        tag, *parts = body.split()
        row = dict(part.split('=', 1) for part in parts if '=' in part)
        if tag == 'MISSING':
            raise ValueError(f"missing fixture {row['name']}")
        if tag == 'FIXTURE':
            fixtures[row['name']] = int(row['key'])
        if tag == 'STATE':
            field = int(row['field'])
            data = bytes.fromhex(row['data'])
            prefix = 0 if field == -1 else 1 + (field >= 7)
            states[int(row['key']), field].append(data[prefix:])
    return fixtures, states


def compare(host, client):
    fixtures, sent = parse(host)
    _, played = parse(client)

    def series(name, field):
        key = fixtures.get(name)
        source, copy = sent[key, field], played[key, field]
        if not key or not source or not copy or not copy[-1] or copy[-1] != source[-1]:
            raise ValueError(f'{name} field {field} missing or divergent')
        if not set(copy).issubset(source):
            raise ValueError(f'{name} field {field} has an unknown payload')
        return copy

    for name in ('cookoff', 'engine', 'plain', 'aircraft', 'expansion', 'infantry', 'mine'):
        deaths = series(name, -1)
        if len(deaths) != 1 or len(sent[fixtures[name], -1]) != 1:
            raise ValueError(f'{name} duplicate death')
    points, maximum = (health(series('damage', bit)[-1].hex()) for bit in (0, 1))
    if maximum <= 0 or abs(points - .30 * maximum) > 1:
        raise ValueError('tank health')
    for field in (3, 5, 6):
        if len(set(series('damage', field))) < 2:
            raise ValueError(f'tank field {field} did not change')
    if not any(len(data) == 5 and data[1] and any(data[3:]) for data in series('capture', 8)):
        raise ValueError('capture never advanced')
    def carrier(data):
        return sum((byte & 127) << (7 * index) for index, byte in enumerate(data))

    if not any(carrier(data) == fixtures.get('building') for data in series('garrison', 7)):
        raise ValueError('no garrison carrier')
    if not {4, 6}.issubset(data[0] & 15 for data in series('team', 6)):
        raise ValueError('team did not move and deploy')
    if not {0, 1}.issubset(data[0] & 127 for data in series('truck', 6)):
        raise ValueError('truck did not deploy')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    folder = parser.parse_args().run
    with (folder / 'host.log').open(encoding='utf-8-sig', errors='replace') as host_log, \
            (folder / 'client.log').open(encoding='utf-8-sig', errors='replace') as client_log:
        compare(host_log, client_log)
    print('ev_deaths / ev_states delivery checks passed')

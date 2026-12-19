"""Check S5 observations after the S1 identity, release and terminal checks."""
import math
import re


def expected(side):
    host = side == 'host'
    return dict(Controllers=2 if host else 1, Local=1, PoolRequests=1, PoolExcess=0,
                RemotePools=0, RemoteUI=0, RemoteInput=0, Voice=0 if host else 5,
                Distinct=int(host), DuplicateListener=0, GuestSimulation=0, Seat=1 if host else 2, P1Leaks=0, Repairs=1,
                Deliveries=2 if host else 0, Jobs=2 if host else 0, Research=int(host),
                Reopen=0 if host else 10, Accepted=0 if host else 10, Pending=0,
                Camera=1, Selection=1)


def require(ok, message):
    if not ok:
        raise ValueError('owner_'+message)


def compare_owner(rows, side):
    counts = {'Owner'+k: str(v) for k, v in expected(side).items()}
    wanted = set(counts) | {f'OwnerSnapshot_{i+1}' for i in range(20)} | {f'OwnerTimer_{i+1}' for i in range(30)}
    result = {}
    last = {'OwnerTimer': 0, 'OwnerSnapshot': 0}
    for row in rows:
        key = row['check']
        if not key.startswith('Owner'):
            continue
        require(key in wanted, side+'_'+key)
        wanted.remove(key)
        require(row['side'] == side and int(row['tick']) > 0, 'side')
        if key in counts:
            require(row['observed'] == row['expected'] == counts[key], key)
            continue
        group = key.split('_')[0]
        revision = int(row['revision'])
        require(revision > last[group], 'order')
        last[group] = revision
        require(math.isfinite(float(row['host_ms'])), 'timestamp')
        if group == 'OwnerTimer':
            elapsed = int(row['observed'])
            require(elapsed >= 0 and int(row['tech']) > 0 and int(row['stamp']) >= 0, 'timer')
            require(abs(elapsed-int(row['expected'])) <= 100, 'timer_error')
        else:
            require(row['observed'] == row['expected'] and re.fullmatch('[A-F0-9]{64}', row['observed']), 'digest')
        result[key] = row
    require(not wanted, side+'_missing_'+','.join(sorted(wanted)))
    return result


def compare_owner_pair(host, guest):
    require(len(host) == len(guest) == 50 and host.keys() == guest.keys(), 'pair')
    for key, left in host.items():
        right = guest[key]
        require(left['revision'] == right['revision'], 'revision')
        delay = float(right['host_ms'])-float(left['host_ms'])
        require(-50 <= delay <= 1000, 'delay')
        if key.startswith('OwnerTimer'):
            require(left['tech'] == right['tech'], 'technology')
            matched = int(left['observed'])+int(right['stamp'])-int(left['stamp'])
            require(abs(int(right['observed'])-matched) <= 100, 'timer_pair')
        else:
            require(left['observed'] == right['observed'], 'snapshot_pair')

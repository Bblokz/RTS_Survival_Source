"""Run the unchanged state clock checks independently across process restarts."""
from itertools import groupby


def judge_epochs(judge, host, client, max_skipped, emulation):
    if not host or not client:
        return judge(host, client, max_skipped, emulation)
    origins = [list(group) for _, group in groupby(host, lambda row: row['host_start'])]
    boundaries = [0] + [i for i, row in enumerate(client) if i and row.get('i') == '0'] + [len(client)]
    if len(origins) != len(boundaries) - 1:
        return False, f'clock epochs host={len(origins)} client={len(boundaries)-1}'
    results = [judge(lines, client[start:end], max_skipped, emulation)
               for lines, start, end in zip(origins, boundaries, boundaries[1:])]
    return all(ok for ok, _ in results), ' | '.join(details for _, details in results)

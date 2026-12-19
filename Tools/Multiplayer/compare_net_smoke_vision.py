"""Check Vision after S1 verifies envelope, run, summaries and process failures."""
import math

CASES = ('Vision',)


def expected_cells(step):
    # Independent of the native grid and reported source list.
    centres = [-12]
    if step == 0:
        centres.append(12)
    if step in (1, 3):
        centres.append(44)
    if step in (5, 6):
        centres.append(50)
    return ''.join(str(int(any(math.hypot(region + x + .5 - centre, y + .5) <= 18
                               for centre in centres)))
                   for region in (-22, 22, 0, 50)
                   for y in range(-2, 3) for x in range(-2, 3))


def criteria():
    result = {}
    for step in range(10):
        result[f'VisionCells{step}'] = expected_cells(step)
        result[f'VisionMines{step}'] = '1'
        result[f'VisionHistory{step}'] = '1'
    result.update(VisionLeaks='0', VisionDrive='1', VisionTrigger='1', VisionLate='0')
    return result


def compare_vision(rows, case, side, mode):
    if case not in CASES or side not in ('host', 'client') or str(mode) != '1':
        raise ValueError('Vision requires host and client with live events')
    expected = criteria()
    seen = []
    for row in rows:
        key = row['check']
        if not key.startswith('Vision'):
            continue
        if key not in expected or expected[key] != row['observed'] or expected[key] != row['expected']:
            raise ValueError(f'{side} unexpected {key} {row["observed"]}')
        seen.append(key)
    if seen != list(expected):
        raise ValueError(f'{side} missing, duplicate or reordered Vision checks')


def self_test():
    for side in ('host', 'client'):
        rows = [dict(check=key, expected=value, observed=value) for key, value in criteria().items()]
        compare_vision(rows, 'Vision', side, 1)
        for index, row in enumerate(rows):
            value = row['observed']
            wrong = str(1 - int(value[0])) + value[1:]
            for bad in (rows[:index] + rows[index + 1:], rows + [row],
                        rows[:index] + [dict(row, expected=wrong, observed=wrong)] + rows[index + 1:]):
                try:
                    compare_vision(bad, 'Vision', side, 1)
                except ValueError:
                    continue
                raise AssertionError(row['check'])
    print('Vision comparator passed both sides, all missing, duplicate and wrong-value fixtures')


if __name__ == '__main__':
    self_test()

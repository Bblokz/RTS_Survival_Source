"""Independent source audit. No Unreal executable or binary packages needed."""
from collections import Counter
import itertools
from pathlib import Path
import re
import unittest

from compare_p3 import roster


ROOT = Path(__file__).resolve().parents[4] / 'RTS_Survival'


def prices():
    source = (ROOT / 'Game/Coop/Data/Values/CoopPrices.cpp').read_text(encoding='utf-8-sig')
    entries = re.findall(r'Add\(TEXT\("([^"]+)"\), (\d+), (\d+), (\d+), (true|false), (true|false), (true|false)\)', source)
    return {name: (int(points), (int(points)*int(num)+int(den)//2)//int(den), estimate, comparison)
            for name, points, num, den, estimate, _, comparison in entries}


class Catalogue(unittest.TestCase):
    def test_native_coverage(self):
        source = (ROOT / 'Enemy/TrainingAndUnitCreation/EnemyTrainingHelpers/EnemyTrainingHelpers.cpp').read_text(
            encoding='utf-8-sig')
        native = {}
        for function in ('GetSquadTrainingPointCost', 'GetTankTrainingPointsCost'):
            body = source.split('int32 EnemyTrainingHelpers::' + function, 1)[1].split('default:', 1)[0]
            pending = []
            for name, points in re.findall(r'case E\w+::(\w+):|return (\d+);', body):
                if name:
                    pending.append(name)
                else:
                    native.update(dict.fromkeys(pending, int(points)))
                    pending.clear()
            self.assertFalse(pending)
        table = prices()
        self.assertEqual(len(table), 104)
        self.assertEqual(native, {name: cost for name, (cost, _, estimated, comparison) in table.items()
                                  if cost and estimated == comparison == 'false'})
        enums = (ROOT / 'Units/Enums/Enum_UnitType.h').read_text(encoding='utf-8-sig')
        for key in table:
            if key.startswith(('Tank_', 'Squad_', 'Aircraft_')) and key != 'Aircraft_PE8_Bombing':
                self.assertRegex(enums, r'\b' + key + r'\b')

    def test_golden_prices_and_best_split(self):
        table = prices()
        for index, expected in enumerate((112, 148, 192, 348, 348)):
            counts = Counter(roster(index).split(','))
            total = sum(table[key][1]*count for key, count in counts.items())
            self.assertEqual(total, expected)
            if index != 1:
                continue
            best = None
            for combination in itertools.product(*(range(n + 1) for n in counts.values())):
                taken = dict(zip(counts, combination))
                if any(not 0 < sum(taken[k] for k in counts if k.startswith(prefix)) <
                       sum(counts[k] for k in counts if k.startswith(prefix)) for prefix in ('Tank_', 'Squad_')):
                    continue
                value = sum(table[key][1]*count for key, count in taken.items())
                score = (abs(total - 2*value), abs(sum(counts.values()) - 2*sum(combination)),
                         sum(abs(counts[key] - 2*taken[key]) for key in counts))
                best = min(best, score) if best is not None else score
            self.assertEqual(best, (4, 1, 3))


if __name__ == '__main__':
    unittest.main()

import unittest
import compare_p3 as check


def logs(case, side):
    result = ['M3 check=Release']
    for index, name in enumerate(check.CASES[case]):
        epoch = 2 if case.startswith('CoopBerlin') and index >= 5 else 1
        result.append(f'CoopP3 run=r case={case} side={side} sequence={index+1} check={name} '
                      f'round={epoch} generation={epoch} tick={index+1} ms={480000+index} '
                      'pre=0 guest=0 errors=0 violations=0 unauthorized=0 rolls=0 '
                      f'scales={int(side=="host")} roster={check.roster(index) if case=="CoopData" else "-"} '
                      f'manifest={"a"*64} package={"b"*64} inventory={"c"*64} '
                      f'starts=2 homes=1 hqs=3 lanes=6 pads=4 revision={index+1} results={int(index==6)}')
    return result + [f'RESULT PASS side={side} run=r checks_failed=0 ensures=0']


class Berlin(unittest.TestCase):
    def test_success_and_missing(self):
        for case in check.CASES:
            host, client = logs(case, 'host'), logs(case, 'client')
            check.compare(host, client, case, 'r')
            for broken in ([], client[1:], client[:-1], client[:1]+client[2:], client+client):
                with self.assertRaises(ValueError):
                    check.compare(host, broken, case, 'r')

    def test_mutations(self):
        for case, before, after in [
            ('CoopData', 'run=r', 'run=s'), ('CoopData', 'Tank_BT7', 'Tank_T26'),
            ('CoopData', 'rolls=0', 'rolls=1'), ('CoopData', 'pre=0', 'pre=1'),
            ('CoopData', 'sequence=2', 'sequence=1'), ('CoopData', 'tick=3', 'tick=4'),
            ('CoopMap', 'pads=4', 'pads=3'), ('CoopMap', 'manifest=a', 'manifest=b'),
            ('CoopMap', 'lanes=6', 'lanes=0'), ('CoopBerlin', 'generation=2', 'generation=1'),
            ('CoopBerlin', 'results=1', 'results=0'), ('CoopBerlinLoss', 'violations=0', 'violations=1'),
            ('CoopBerlin', 'ms=480000', 'ms=479999'), ('CoopBerlinLoss', 'BothLost', 'RelayWin')]:
            client = [line.replace(before, after) for line in logs(case, 'client')]
            with self.subTest(case=case, before=before), self.assertRaises(ValueError):
                check.compare(logs(case, 'host'), client, case, 'r')

    def test_refusal(self):
        for case, reason in check.FAULTS.items():
            host, client = [[f'M3 check=Refusal case={case} run=r side={side} expected={reason} observed={reason}']
                            for side in ('host', 'client')]
            check.refusal(host, client, case, 'r')
            for bad in ([], client * 2, client + ['M3 check=Release'], client + ['CoopP3 check=Deployment'],
                        [client[0].replace('observed=', 'observed=wrong')]):
                with self.assertRaises(ValueError):
                    check.refusal(host, bad, case, 'r')

    def test_double_scale(self):
        host = [line.replace('scales=1', 'scales=2') for line in logs('CoopData', 'host')]
        with self.assertRaises(ValueError):
            check.compare(host, logs('CoopData', 'client'), 'CoopData', 'r')


if __name__ == '__main__':
    unittest.main()

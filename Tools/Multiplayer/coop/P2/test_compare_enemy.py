import unittest

from compare_enemy import AIR, CUTS, VARIANTS, compare_enemy


def fixture(case, side, variant="Default"):
    events = ["M3 check=Release"]
    for index, cut in enumerate(CUTS[case], 1):
        row = dict(run="proof", side=side, case=case, variant=variant, round=1, generation=1, tick=cut,
                   ms=cut, sequence=index, check="Enemy", phase=0, cause=0, alarm=0, transitions=0,
                   roster=123, controllers=int(side == "host"), gameplay=int(side == "host"),
                   early=0, errors=0, duplicate=0, late=0, attacks=0, overflow=0, after=0, freeze=0)
        if case == "CoopQuiet":
            row.update(trained=4, built=1, outbound=0, check1=index-1, check2=index-1, check_ms=480001)
        if case == "CoopPressure":
            row.update(phase=2, cause=3, alarm=10000, transitions=1, planes=60, wave=132 if index == 1 else 148,
                       first=88 if index == 1 else 0, second=104 if index == 1 else 0,
                       pending=16 if index == 1 else 0, followups=int(index > 1), leaks=0)
        if index == 2 and (case == "CoopTransfer" or variant in AIR + ("Arrival", "Survivor", "Boundary")):
            cause, stamp = {"Arrival": (1, 15000), "Survivor": (2, 160500)}.get(variant, (3, 10000))
            row.update(phase=2, cause=cause, alarm=stamp, transitions=1, survivors=8, adopted=8)
        events.append("P2 " + " ".join(f"{key}={value}" for key, value in row.items()))
    return events + [f"RESULT PASS run=proof side={side} ensures=0 checks_failed=0"]


class EnemyProof(unittest.TestCase):
    def test_all(self):
        for case in CUTS:
            for variant in VARIANTS if case == "CoopAlarm" else ("Default",):
                compare_enemy(fixture(case, "host", variant), fixture(case, "client", variant), case, "proof")

    def test_invalid(self):
        for case, before, after in (
            ("CoopQuiet", "check_ms=480001", "check_ms=479999"), ("CoopQuiet", "outbound=0", "outbound=1"),
            ("CoopQuiet", "trained=4", "trained=0"), ("CoopPressure", "wave=132", "wave=148"),
            ("CoopPressure", "after=0", "after=1"), ("CoopPressure", "leaks=0", "leaks=1"),
            ("CoopTransfer", "adopted=8", "adopted=7"), ("CoopTransfer", "freeze=0", "freeze=1"),
            ("CoopTransfer", "attacks=0", "attacks=1"), ("CoopTransfer", "late=0", "late=1"),
            ("CoopTransfer", "duplicate=0", "duplicate=1"), ("CoopQuiet", "run=proof", "run=old"),
            ("CoopQuiet", "early=0", "early=1"), ("CoopAlarm", "alarm=160500", "alarm=159000")):
            variant = "Survivor" if case == "CoopAlarm" else "Default"
            logs = [[line.replace(before, after) for line in fixture(case, side, variant)] for side in ("host", "client")]
            with self.assertRaises(ValueError, msg=before):
                compare_enemy(*logs, case, "proof")

    def test_process(self):
        case = "CoopQuiet"
        host, client = fixture(case, "host"), fixture(case, "client")
        for bad in ([], client[:-1], client[1:], client[:2]+client, client[:1]+client[2:],
                    client+["TIMEOUT"], client+["Ensure condition failed"], client+["Fatal error:"],
                    [line.replace("gameplay=0", "gameplay=1") for line in client],
                    [line.replace("roster=123", "roster=124") for line in client]):
            with self.assertRaises(ValueError):
                compare_enemy(host, bad, case, "proof")


if __name__ == "__main__":
    unittest.main()

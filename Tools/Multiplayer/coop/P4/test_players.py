import re
import unittest
from pathlib import Path

from compare_players import CASES, FACTS, compare


def fixture(case, side):
    rows = []
    stamp, generation = 0, 1
    for sequence, key in enumerate(CASES[case], 1):
        if key.startswith("Restore"):
            generation += 1
        else:
            stamp += 1000
        facts = [v if v is not None else 0 for v in FACTS[key]]
        if key in ("GuestCapture", "AlliedJoin", "AlliedReplace"):
            facts[2] = sequence * 100
        if key.startswith("Freeze") or key == "EndWait":
            facts[0] = 10000
        if key == "Timeout":
            facts[0] = 180000
        rows.append(f"COOP_P4 run=test case={case} side={side} round={generation} gen={generation} "
                    f"tick={stamp // 10} ms={stamp} seq={sequence} check={key} "
                    f"a={facts[0]} b={facts[1]} c={facts[2]} errors=0 early=0 guest=0")
    return "\n".join(rows)


class TestPlayers(unittest.TestCase):
    def test_native_sequence(self):
        source = Path(__file__).resolve().parents[4] / "RTS_Survival/Game/Net/Smoke/Coop/P4/CoopPlayersDrive.cpp"
        steps = re.findall(r'if \(Case == TEXT\("([^"]+)"\)\)\s*\{\s*Steps = TEXT\("([^"]+)"\)', source.read_text())
        self.assertEqual({name: keys.split() for name, keys in steps}, CASES)

    def test_matrix(self):
        for case in CASES:
            host, guest = fixture(case, "host"), fixture(case, "guest")
            compare(host, guest, case, "test")
            for bad in ("", guest + "\n" + guest, guest.rsplit("\n", 1)[0], guest + "\nFatal error",
                        guest + "\nEnsure condition failed", guest + "\nRTS_NET_SMOKE TIMEOUT",
                        guest.replace("run=test", "run=old"), guest.replace("early=0", "early=1"),
                        guest.replace("guest=0", "guest=1"), guest.replace("errors=0", "errors=1")):
                with self.assertRaises(ValueError):
                    compare(host, bad, case, "test")

    def test_facts(self):
        for case, before, after in (
            ("CoopFilms", "Duplicate1 a=1 b=1", "Duplicate1 a=1 b=3"),
            ("CoopSupply", "Load2 a=2", "Load2 a=1"),
            ("CoopSupply", "Stall a=8 b=0", "Stall a=8 b=1"),
            ("CoopPlayers", "Wallet a=600", "Wallet a=599"),
            ("CoopFilmResume", "RestoreSkip a=0", "RestoreSkip a=101"),
            ("CoopFilmResume", "FreezeBay a=10000", "FreezeBay a=9999"),
            ("CoopFilmEnd", "EndWait a=10000", "EndWait a=180000"),
            ("CoopFilmTimeout", "Timeout a=180000", "Timeout a=179999"),
        ):
            with self.assertRaises(ValueError):
                compare(fixture(case, "host"), fixture(case, "guest").replace(before, after), case, "test")

    def test_skew(self):
        case = "CoopFilms"
        host = fixture(case, "host")
        guest = fixture(case, "guest").replace("ms=2000 ", "ms=2051 ", 1)
        with self.assertRaises(ValueError):
            compare(host, guest, case, "test")
        compare(host, guest, case, "test", True)
        with self.assertRaises(ValueError):
            compare(host, guest.replace("ms=2051 ", "ms=2101 "), case, "test", True)


if __name__ == "__main__":
    unittest.main()

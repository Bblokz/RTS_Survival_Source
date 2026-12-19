import unittest

from compare_net_smoke_resume import CASES, compare_resume, criteria
from resume_model import check, digest


def fixture(case, side):
    lines = []
    for incident in range(1, 4 if case == "ResumeRepeat" else 2):
        def add(key, value, ms=0, extra=""):
            lines.append(f"M3 run=fixture case={case} side={side} sequence={len(lines)+1} "
                         f"incident={incident} round={incident+1} generation={incident+1} "
                         f"tick={1800*incident} host_ms={ms} check=Resume{key} "
                         f"expected={value} observed={value} {extra}")

        if side == "host":
            for i in range(100 if case == "ResumeEnd" else 200):
                add("Frozen", "A"*64, 100*i, f"commands=0 sim_ms={incident*30000} timers=56,78")
            add("TrainingError", -1)
            add("ResearchError", 1)
            if case in ("ResumeTimeout", "ResumeEnd"):
                add("TakeoverMs", 180000 if case == "ResumeTimeout" else 10000)
        for i in range(6):
            add("Section" + str(i), digest(bytes([i])), 21000, "rows=10 bytes=1000")
        add("Release", 22000000 if side == "host" else 22050000, 22000,
            "elapsed_ms=22000 target_us=22000000")
        for key, value in criteria(case, side).items():
            add(key, value, 23000)
    lines.append(f"RESULT PASS run=fixture side={side} checks_failed=0 ensures=0")
    return lines


class Resume(unittest.TestCase):
    def test_wire(self):
        check()

    def test_each_gate(self):
        for case in CASES:
            host, client = (fixture(case, side) for side in ("host", "client"))
            self.assertTrue(compare_resume(host, client, case, "fixture"))
            for lines in (host, client):
                seen = set()
                for index, original in enumerate(lines):
                    key = original.partition("check=")[2].split(" ")[0]
                    if key in seen:
                        continue
                    seen.add(key)
                    bad = original.replace("observed=", "observed=bad") if key else "RESULT FAIL"
                    with self.subTest(case=case, key=key), self.assertRaises((ValueError, KeyError)):
                        lines[index] = bad
                        compare_resume(host, client, case, "fixture")
                    lines[index] = original

    def test_consistent_lies_and_missing_rows(self):
        host, client = fixture("Resume", "host"), fixture("Resume", "client")
        self.assertTrue(compare_resume(host, client, "Resume", "fixture"))
        for bad in (host[:-1], host[1:], host + host, [],
                    [row.replace("commands=0", "commands=1") for row in host],
                    [row.replace("elapsed_ms=22000", "elapsed_ms=180001") for row in host],
                    [row.replace("bytes=1000", "bytes=8388608") for row in host],
                    [row.replace("22000000", "22000001") for row in host],
                    [row.replace("run=fixture", "run=wrong") for row in host]):
            with self.assertRaises((ValueError, KeyError)):
                compare_resume(bad, client, "Resume", "fixture")
        for case in CASES:
            logs = [fixture(case, side) for side in ("host", "client")]
            for index, side in enumerate(("host", "client")):
                for key in criteria(case, side):
                    bad = list(logs)
                    bad[index] = [row.split("expected=")[0] + "expected=999 observed=999"
                                  if f"check=Resume{key} " in row else row for row in logs[index]]
                    with self.assertRaises((ValueError, KeyError)):
                        compare_resume(*bad, case, "fixture")

    def test_loss(self):
        host, guest = (fixture("Resume", side) for side in ("host", "client"))
        guest = [row.replace("22050000", "22100000") for row in guest]
        self.assertTrue(compare_resume(host, guest, "Resume", "fixture", True))
        with self.assertRaises(ValueError):
            compare_resume(host, guest, "Resume", "fixture")


if __name__ == "__main__":
    unittest.main()

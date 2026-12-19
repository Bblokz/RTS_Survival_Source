import unittest

from compare_net_smoke_lobby import compare_lobby


def fixture(side, case):
    host = side == "host"
    rows = []
    digest = "A" * 64
    lines = ["LOBBY_READY run=test"] if host else []

    def add(key, expected, observed):
        rows.append(f"M3 stage=Lobby case={case} run=test side={side} round=1 generation=1 tick=0 host_ms=0 "
                    f"sequence={len(rows)+1} check={key} expected={expected} observed={observed}")

    if not host:
        add("Search1", 1, 1)
        add("Search2", 1, 1)
    guest = ["HostOnly", "HostOnly", "Colour", "Colour", "Stale"]
    for i in range(9):
        view = (2+i, 0, 3, 1+int(i >= 1), int(i >= 2), 3 if i == 3 else 0,
                1+int(i >= 5), 4 if i >= 6 else 2, 1+int(i >= 7), 19+int(i == 8), int(i == 8))
        add(f"View{i}", 0, "-".join(map(str, view)))
        if not i:
            if host:
                for index, reason in enumerate(["NotReady"] + guest, 1):
                    add(f"Reject{index}", "unchanged", reason)
            for index, reason in enumerate(["NotReady"] if host else guest, 1):
                add(f"Refusal{index}", 2, reason)
        elif host:
            add(f"Edit{i}", 3, "1-1-0" if i <= 4 else "2-0-0")
            add(f"Converge{i}", 2000, 2000)
        add(f"Both{i}", 3, 3)
    add("Channels", 0, 0)
    add("FrozenHash", digest, digest)
    if case == "LobbyBadHash":
        add("Refusal2" if host else "Refusal6", 11, "SetupHash")
        add("Unlocked", 0, 0)
    else:
        seat = 1 if host else 2
        add("Grant", seat, seat)
        if host:
            add("Travel", 1, 1)
        add("DestinationHash", digest, digest)
        rows.append(f"M3 side={side} check=Release")
    return lines + rows + [f"RESULT PASS run=test side={side} ensures=0 checks_failed=0"]


class LobbyTest(unittest.TestCase):
    def test_both_paths_and_every_missing_or_corrupt_sample(self):
        for case in ("Lobby", "LobbyBadHash"):
            pair = [fixture(side, case) for side in ("host", "client")]
            compare_lobby(*pair, case, "test")
            for side, lines in enumerate(pair):
                for index, row in enumerate(lines):
                    corrupt = row.split(" observed=")[0] + " observed=invalid"
                    variants = [[], [row, row]]
                    if " observed=" in row:
                        variants.append([corrupt])
                    for replacement in variants:
                        with self.subTest(case=case, side=side, row=row, replacement=replacement):
                            changed = pair.copy()
                            changed[side] = lines[:index] + replacement + lines[index+1:]
                            with self.assertRaises((ValueError, KeyError)):
                                compare_lobby(*changed, case, "test")

    def test_boundaries(self):
        pair = [fixture(side, "Lobby") for side in ("host", "client")]
        for old, new in (("observed=2000", "observed=2001"), ("run=test", "run=wrong"),
                         ("A"*64, "B"*64), ("generation=1", "generation=2"),
                         ("expected=unchanged", "expected=mutated"), ("ensures=0", "ensures=1")):
            with self.subTest(new=new), self.assertRaises(ValueError):
                compare_lobby([line.replace(old, new) for line in pair[0]], pair[1], "Lobby", "test")


if __name__ == "__main__":
    unittest.main()

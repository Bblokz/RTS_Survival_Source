"""Run with python -B -m unittest discover -s Tools/Multiplayer/coop/berlin/ledger."""
from copy import deepcopy
from pathlib import Path
import tempfile
import unittest

import make_ledger as ledger
from resolve import GOLDEN, LEVELS, PRICES, pressure, resolve, split, validate


class BerlinTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        review, posts, routes, cls.jobs = ledger.generate(ledger.INV, ledger.INV / "review.log")
        cls.review = review
        cls.posts = {p["key"]: p for p in posts}
        cls.routes = {r["id"]: r for r in routes}
        cls.rows = {(r["source"], r["difficulty"]): r for e in review["entries"] for r in e["rows"]}

    def test_inventory(self):
        revision, keys = ledger.inventory(ledger.INV / "review.log")
        self.assertEqual(self.review["inventory"], revision)
        self.assertEqual(len(self.rows), 65)
        self.assertGreater(self.jobs, 4000)
        entries = self.review["entries"]
        self.assertEqual(keys, [e["origin"] + ("#" + e["nodeId"] if e["nodeId"] else "") for e in entries])
        for entry in entries:
            self.assertEqual(entry["revision"], revision)
            self.assertTrue(entry["reason"])
            self.assertEqual(entry["disposition"] == "Exclude", not entry["rows"])
        for path in self.review["dependencies"]:
            self.assertFalse(any(forbidden in path for forbidden in ledger.FOREIGN))

    def test_new_log(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / "review.log"
            revision = "A" * 64
            log.write_text(f"BerlinInventory {revision}\nBerlinReview /Game/Example\n")
            self.assertEqual(ledger.inventory(log), (revision, ["/Game/Example"]))
            log.write_text(log.read_text() + "BerlinReview /Game/Example\n")
            with self.assertRaises(ValueError):
                ledger.inventory(log)

    def test_normal_air_payload(self):
        row = self.rows[ledger.AIR, "Normal"]
        self.assertEqual(row["points"], 4)
        self.assertEqual(row["schedule"]["firstMs"], 90000)
        self.assertEqual(sum(map(PRICES.get, resolve(row, 1, GOLDEN))), 82)
        payload = resolve(row, 1, GOLDEN, pad_fix=True)
        self.assertEqual(payload[-2:], ["Tank_T34_76", ledger.PTRS])
        self.assertEqual((len(payload), sum(map(PRICES.get, payload))), (8, 76))

    def test_attack(self):
        for level, cv in zip(LEVELS, [112, 148, 192, 348, 348]):
            row = self.rows[ledger.ATTACK, level]
            units = resolve(row, 1, GOLDEN)
            self.assertEqual(sum(map(PRICES.get, units)), cv)
            if level == "Normal":
                self.assertEqual(sum(PRICES[t] for t, side in zip(units, split(units)) if side == 1), 76)
        row = deepcopy(self.rows[ledger.ATTACK, "Hard"])
        row["slots"][0]["options"][0]["spawnIndex"] = row["points"]
        with self.assertRaisesRegex(ValueError, "spawn"):
            validate(row)

    def test_rail(self):
        for level, waves, boss in zip(LEVELS, (3, 4, 5, 6, 6), (None, None, "Tank_IS_1", "Tank_IS_2", "Tank_IS_2")):
            row = self.rows[ledger.RAIL, level]
            self.assertEqual(row["waves"], waves)
            for wave in range(1, waves + 1):
                units = resolve(row, wave, GOLDEN, occurrence=1)
                self.assertEqual([u for u in units if u.startswith("Tank_IS_")],
                                 [boss] if boss and wave == waves else [])
        normal = self.rows[ledger.RAIL, "Normal"]["slots"][0]
        self.assertEqual(sum(p["type"] == "Tank_SU_76" for p in normal["options"]), 2)

    def test_pressure(self):
        pair = [(1, 50), (2, 50)]
        self.assertEqual(pressure(pair * 2, 144, 20, 10), 2)
        with self.assertRaisesRegex(ValueError, "ImpossiblePair"):
            pressure(pair, 99, 20, 10)
        with self.assertRaisesRegex(ValueError, "ImpossiblePair"):
            pressure([(1, 87), (2, 4)], 144, 20, 10)

    def test_guard_links(self):
        used = set()
        for row in self.rows.values():
            if row["group"] != "Guard":
                continue
            for slot in row["slots"]:
                for pick in slot["options"]:
                    for key in [pick["post"], *pick["adjacent"]]:
                        self.assertEqual(self.posts[key]["source"], row["source"])
                        self.assertEqual(self.posts[key]["tags"], [key])
                        used.add(key)
        self.assertEqual(used, set(self.posts))
        self.assertAlmostEqual(self.posts["Arch"]["loc"][0], 1155.628, places=2)
        self.assertAlmostEqual(self.posts["Arch"]["yaw"], -30)
        row = deepcopy(self.rows[ledger.FORGE, "Normal"])
        for slot in row["slots"]:
            slot["options"][0]["adjacent"].clear()
        with self.assertRaisesRegex(ValueError, "NoAdjacentPost"):
            resolve(row, 1, GOLDEN)

    def test_paths(self):
        for prefix in ("Centre", "North", "South", "Rail", "Truck", "Muster", "Reichstag"):
            for seat in (1, 2):
                route = self.routes[prefix + str(seat)]
                self.assertTrue(route["endsAtSoloBase"])
                self.assertEqual(route["start"], seat)
                self.assertEqual(route["legs"][-1], ledger.HQ)
        self.assertEqual(self.routes["Spawn.BerlinPatrol_Central"]["legs"][0][:2], [11000, 30000])
        self.assertEqual(self.rows["BerlinPatrol_Central", "Normal"]["points"], 2)
        self.assertEqual(self.rows[ledger.ATTACK, "Normal"]["points"], 4)
        self.assertEqual(self.rows[ledger.MUSTER, "Normal"]["points"], 1)

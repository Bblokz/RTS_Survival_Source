"""Run with python -B Tools/Multiplayer/coop/berlin/story/test_story.py -v."""
import math
import unittest
from copy import deepcopy

import check_story as story
from runway import trajectory


class StoryTests(unittest.TestCase):
    def setUp(self):
        self.stages = story.read(story.HERE / "stages.json")
        self.cues = story.read(story.HERE / "cues.json")
        self.films = story.read(story.HERE / "films.json")
        self.source = self.films["source"]

    def test_import(self):
        story.check()
        self.assertFalse(self.stages["stages"][8]["extra"]["bCoopVictoryOnClear"])
        self.assertEqual(self.source["Trajectory"], trajectory(self.source["Runway"]))
        self.assertEqual(sum(row["DurationMs"] for row in self.source["Opening"]["Shots"]), 78127)

    def test_stage_requirements(self):
        for key, value in (("id", 1), ("parent", "MissionBase"), ("package", "Other"),
                           ("managerOwned", False), ("completionMs", -1), ("title", ""),
                           ("centre", [0, math.nan]), ("radius", 0), ("radius", math.inf)):
            data = deepcopy(self.stages)
            row = data["stages"][5]
            row[key] = value
            row["properties"] = story.stage_properties(row)
            with self.subTest(key=key), self.assertRaises(ValueError):
                story.validate_stages(data)
        self.stages["stages"].pop()
        with self.assertRaises(ValueError):
            story.validate_stages(self.stages)

    def test_placed_metadata(self):
        observed = deepcopy(self.stages["stages"])
        observed[1]["managerOwned"] = False
        with self.assertRaises(ValueError):
            story.validate_stages(self.stages, observed)

    def test_cue_keys(self):
        self.cues["entries"][-1]["id"] = 1
        self.cues["properties"] = story.cue_properties(self.cues["entries"])
        with self.assertRaises(ValueError):
            story.validate_cues(self.cues)

    def test_cut_boundaries(self):
        shot = self.source["Opening"]["Shots"][0]
        for shots in ([], [shot]*33, [dict(shot, DurationMs=300001)]):
            with self.assertRaises(ValueError):
                story.validate_cut(shots, None)
        for key, value in (("DurationMs", 0), ("LineMs", -1), ("LineMs", 7001),
                           ("Fov", 9), ("Fov", 121), ("RevealRadius", -1),
                           ("RevealRadius", math.nan)):
            with self.subTest(key=key), self.assertRaises(ValueError):
                story.validate_cut([dict(shot, **{key: value})], None)
        for fov in (10, 120):
            story.validate_cut([dict(shot, Fov=fov)], None)
        voiced = self.source["Opening"]["Shots"][1]
        with self.assertRaises(ValueError):
            story.validate_cut([dict(voiced, LineMs=0)], None)
        with self.assertRaises(ValueError):
            story.validate_cut([voiced], set())

    def test_bad_poses(self):
        for path in (("To", "Rotation"), ("From", "Scale3D"), ("To", "Translation"), ("RevealCentre",)):
            shot = deepcopy(self.source["Opening"]["Shots"][0])
            target = shot
            for key in path:
                target = target[key]
            target["X"] = math.inf
            with self.assertRaises(ValueError):
                story.validate_cut([shot], None)
        shot = deepcopy(self.source["Opening"]["Shots"][0])
        shot["From"]["Rotation"]["W"] = 4
        with self.assertRaises(ValueError):
            story.validate_cut([shot], None)

    def test_catalogue_requirements(self):
        for path, value in (
            (("Hold",), None), (("Overlay",), None), (("Camera", "Sequence"), None),
            (("Camera", "BackdropLocation", "X"), math.nan),
            (("Sturmovik", "Shots", 0, "DurationMs"), 8999),
            (("Sturmovik", "Shots"), self.source["Sturmovik"]["Shots"] * 2),
            (("Runway", "LiftOff"), self.source["Runway"]["RollStart"]),
            (("Runway", "RollStart", "Z"), math.nan), (("Runway", "LiftOff", "Z"), math.inf),
            (("Trajectory",), []), (("Trajectory", 90, "Z"), math.nan),
            (("Trajectory", 0, "Y"), -15000),
        ):
            data = deepcopy(self.films)
            target = data["source"]
            for key in path[:-1]:
                target = target[key]
            target[path[-1]] = value
            data["properties"] = story.properties(data["source"])
            with self.subTest(path=path), self.assertRaises(ValueError):
                story.validate_films(data)

    def test_changed_text(self):
        self.films["properties"]["Camera"] = "()"
        with self.assertRaises(ValueError):
            story.validate_films(self.films)


if __name__ == "__main__":
    unittest.main()

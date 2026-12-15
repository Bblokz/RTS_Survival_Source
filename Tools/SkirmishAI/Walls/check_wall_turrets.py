"""Verify mounted AI upgrades across two or more Showcase snapshots around a wall push."""
import argparse
import json
from pathlib import Path


def mounts(player, density):
    result = {}
    for ring in [player["keep"], player["walls"], *player["annexes"]]:
        eligible = [piece for piece in ring["pieces"] if piece["status"] == "standing"
                    and piece["kind"] in {"straight", "flag_straight", "corner"}]
        installed = [piece for piece in ring["pieces"] if "turret" in piece]
        assert len(installed) <= len(eligible) // density, ring["name"]
        for piece in installed:
            assert piece in eligible and piece["attached"], piece
            assert piece["turret_owner"] == player["player"], piece
            assert piece["actor"] not in result, piece
            top = piece["turret_transform"]["location"][2]
            assert 700 < top - piece["actor_transform"]["location"][2] < 760, piece
            result[piece["actor"]] = piece["turret"]
    assert result and len(set(result.values())) == len(result)
    stats = player["walls"]
    assert stats["turrets_installed"] <= stats["turrets_started"]
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--density", type=int, default=3, help="eligible sections per turret")
    args = parser.parse_args()
    files = sorted(args.folder.glob("*_t*.json"))
    assert len(files) >= 2, "take two checkpoints around the push"
    before, after = [json.loads(path.read_text(encoding="utf-8-sig"))["players"][0]
                     for path in (files[0], files[-1])]
    old, new = mounts(before, args.density), mounts(after, args.density)
    removed = old.keys() - new.keys()
    retained = old.keys() & new.keys()
    assert removed and retained and new.keys() - old.keys()
    assert all(old[wall] == new[wall] for wall in retained)
    assert not {old[wall] for wall in removed}.intersection(new.values())
    assert after["walls"]["turrets_sold"] - before["walls"]["turrets_sold"] >= len(removed)
    print(f"PASS {len(old)} before, {len(new)} after, {len(retained)} retained, {len(removed)} removed")


if __name__ == "__main__":
    main()

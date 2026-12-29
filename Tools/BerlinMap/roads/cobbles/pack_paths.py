"""Round 3 paths usable by standalone Python and Unreal Python."""

from pathlib import Path

HERE = Path(__file__).resolve().parent
PACKED = HERE / "out" / "r3"
REFERENCE = HERE / "keep_r2"

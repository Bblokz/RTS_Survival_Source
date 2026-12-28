"""Generate the early Kgs 64/660/150 shoe with smooth transverse bars."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from PantherG.make_link import write_link


if __name__ == "__main__":
    write_link("PantherD", chevrons=False)

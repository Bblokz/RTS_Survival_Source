"""E-100's wider interpretation of the Tiger II combat shoe."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from TigerII.make_link import save_links


if __name__ == "__main__":
    # Both tread lanes share the shoe. Put the horn pair on either side of
    # the complete staggered wheel set and the solid legacy end wheels.
    save_links(HERE, tread_width=100, guides=((-29.0, 3.6), (42.0, 3.6)))

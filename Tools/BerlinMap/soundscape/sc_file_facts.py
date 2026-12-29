"""What a saved Berlin map holds, read from the file alone (plain python, no Unreal): size, md5, navmesh tiles, host links.
    python sc_file_facts.py <umap> [<umap> ...]
A navmesh that was saved while it was being built has far fewer tiles and makes the file tens of MB smaller."""
import hashlib
import re
import struct
import sys

TILE_CM = 988.0
MOST_TILES = 1000000


def tiles(data):
    """Tile counts of every navmesh in the file: the tile size stands there twice as a double, the count 28 bytes before."""
    found, at, mark = [], 0, struct.pack("<dd", TILE_CM, TILE_CM)
    while (at := data.find(mark, at)) >= 0:
        count = struct.unpack_from("<i", data, at - 28)[0]
        if 0 < count < MOST_TILES:            # the same number stands in other places of the navmesh too
            found.append(count)
        at += len(mark)
    return found


for path in sys.argv[1:]:
    with open(path, "rb") as f:
        data = f.read()
    names = {side: set(re.findall(side + rb"([A-Za-z0-9_]+)\0", data)) for side in (b"SpotHost_", b"SpotOf_")}
    print("%s\n  %d bytes, md5 %s\n  navmesh tiles %s\n  hosts %d, spot keys %d, without partner %s" % (
        path, len(data), hashlib.md5(data).hexdigest(), tiles(data), len(names[b"SpotHost_"]), len(names[b"SpotOf_"]),
        sorted(k.decode() for k in names[b"SpotHost_"] ^ names[b"SpotOf_"])))

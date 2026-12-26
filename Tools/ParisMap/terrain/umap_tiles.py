"""umap_tiles.py [umap...]: navmesh tile counts read straight from saved maps (the tiles a packaged game gets)."""
import glob, struct, sys
D = "D:/UE5Projects/RTS_Survival/"
files = sys.argv[1:] or [D + "Content/RTS_Survival/Maps/COOP/Coop_Paris.umap"] + sorted(glob.glob(D + "Saved/Paris/map_backups/*.umap"))
for path in files:
    data, out = open(path, "rb").read(), []
    for tile in (988.0, 1500.0, 1000.0):
        key, at = struct.pack("<dd", tile, tile), 0
        while True:
            at = data.find(key, at)
            if at < 0:
                break
            count = struct.unpack_from("<i", data, at - 28)[0]
            if 0 <= count < 200000:
                out.append((tile, count))
            at += 16
    print(path.split("/")[-1], round(len(data) / 1e6, 1), "MB", out)

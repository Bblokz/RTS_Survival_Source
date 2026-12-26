# first request of a trial: puts the private copy of the map in place when the editor already runs, so it does not lie under Content while the run waits in the queue (a cook would take it along)
import os, shutil
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/req/setup.py").read())
assert os.environ.get("PARIS_MAP") and "/ParisTerrainTmp/TMP_Paris_terrain" in pc.MAP_PATH
os.makedirs(os.path.dirname(pc.UMAP), exist_ok=True)
shutil.copy2(pc.ROOT + "Content/RTS_Survival/Maps/COOP/Coop_Paris.umap", pc.UMAP)
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game/ParisTerrainTmp"], True)
print("private copy of the map, bytes", os.path.getsize(pc.UMAP))

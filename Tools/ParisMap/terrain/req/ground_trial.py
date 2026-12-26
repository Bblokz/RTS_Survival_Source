# Trial of paint and ground materials: landscape only, pictures to <tag>/, the map is never saved.
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/req/setup.py").read())
import paris_shots; importlib.reload(paris_shots)
pc.open_map()
pm.step_materials(); pm.step_landscape(); pm.step_skirt()
_defer = paris_shots.start(os.environ.get("PARIS_TAG", "trial"), only=("01_", "02_", "05_", "08_", "09_", "10_", "11_", "12_", "20_"))

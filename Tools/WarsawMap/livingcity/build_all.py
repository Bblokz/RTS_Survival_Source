"""Every asset of the living city in one editor run, in the right order: assets and sounds, smoke and fire, then the Blueprints that use both."""
import sys
HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity/"
for script, arg in (("build.py", "steps=docs,textures,materials,meshes,sounds"), ("atmo_build.py", "only=materials,systems,threads,reach,warm,blueprint"), ("build.py", "steps=blueprints,birds,air,crops")):
    sys.argv = [HERE + script, arg]; exec(compile(open(HERE + script, encoding="utf-8").read(), HERE + script, "exec"), {"__name__": "__main__", "__file__": HERE + script})

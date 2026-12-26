"""One slot: the Blueprints with the data asset, then the test map that uses them."""
import os
HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death/"
os.environ["DEA_STEPS"] = os.environ.get("DEA_STEPS", "blueprints")
for name in ("build_assets.py", "build_test_map.py"):
    exec(compile(open(HERE + name, encoding="utf-8").read(), name, "exec"), {"__name__": name})

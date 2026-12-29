"""The glass of the pod sac on the processor, through the picture maker of the glass test. python preview_pods.py [name=value ...]  -> Saved/PurpleFaction/units/models/Previews/PodGlass.png"""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
GLASS = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/glass/"
sys.path[:0] = [GLASS, HERE]
import glass_common
import pod_shader as S

inside = [(n, k, dict(HeadCentre=(0, 0, 195), HeadRadii=(60, 60, 60)).get(n, v)) for n, k, v in S.PODS_IN]
glass_common.NODES["Specimen"] = (glass_common.B.WET + S.PODS, inside, *glass_common.NODES["Specimen"][2:])
source = open(GLASS + "preview_glass.py", encoding="utf-8").read()
end = 'sheet.save(OUT + "preview_%s%s.png" % (SHAPE, SET.get("tag", "")))'
assert end in source
sys.argv = ["preview_glass.py", "head"] + sys.argv[1:]
exec(compile(source.replace(end, 'sheet.save("D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/models/Previews/PodGlass.png")'), GLASS + "preview_glass.py", "exec"))

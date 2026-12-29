"""build_wet_look.py without Unreal (through ../glass_common.py) and the vein as one HLSL function."""
import os, sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/glass_lines/shader/"
os.makedirs(OUT, exist_ok=True)
sys.path[:0] = [HERE, os.path.dirname(HERE)]
import glass_common as C
import vein_shader as S
C.NODES["Vein"] = (C.B.WET + S.VEIN, S.VEIN_IN, S.VEIN_OUT)

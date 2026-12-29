"""Unreal commandlet, changes nothing: loads MF_PD_SpinePose in a fresh process and exports it as text. Every pin of its pose node must have a wire."""
import re

import unreal

FUNCTION = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Functions/MF_PD_SpinePose"
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/spines/MF_PD_SpinePose.t3d"
task = unreal.AssetExportTask()
for key, value in dict(object=unreal.load_asset(FUNCTION), filename=OUT, automated=True, prompt=False, replace_identical=True, exporter=unreal.ObjectExporterT3D()).items():
    task.set_editor_property(key, value)
unreal.Exporter.run_asset_export_task(task)
text = open(OUT, encoding="utf-8-sig", errors="replace").read() if open(OUT, "rb").read(2) != b"\xff\xfe" else open(OUT, encoding="utf-16").read()
pins = re.findall(r'Inputs\((\d+)\)=\(InputName="(\w+)"(,Input=\(Expression=[^)]*)?', text)
for n, name, wire in pins:
    print("SPM pin", n, name, "wired" if wire else "OPEN")
bad = [name for _, name, wire in pins if not wire]
print("SPM_DONE fails=%d pins=%d" % (len(bad) + (len(pins) < 11), len(pins)))

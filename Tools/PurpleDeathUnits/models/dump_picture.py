"""One picture of the game as a file, for the previews and as the base of the husks' stained uniform. Run by run_ue.sh; the exporter ends the run on some pictures, so it stands alone."""
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models")
from unit_common import ROOT

path = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/Atlas/T_RussianSoldierAtlas_Diffuse"
t = unreal.load_asset(path)
print("PDU size", t.blueprint_get_size_x(), t.blueprint_get_size_y())
m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/Atlas/M_RusSoldier")
mel = unreal.MaterialEditingLibrary
print("PDU material", m.get_class().get_name(), [str(n) for n in mel.get_texture_parameter_names(m)], [str(n) for n in mel.get_scalar_parameter_names(m)], [str(n) for n in mel.get_vector_parameter_names(m)], [x.get_path_name() for x in mel.get_used_textures(m)])
task = unreal.AssetExportTask()
for key, value in dict(object=t, filename=ROOT + "Hosts/T_RussianSoldierAtlas_Diffuse.png", automated=True, prompt=False, replace_identical=True, exporter=unreal.TextureExporterPNG()).items():
    task.set_editor_property(key, value)
ok = unreal.Exporter.run_asset_export_task(task)
print("PDU_DONE bad=%d" % (not ok))

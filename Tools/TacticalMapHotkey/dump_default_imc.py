import unreal
OUT = r"D:/UE5Projects/RTS_Survival/Saved/TacticalMapHotkey_imc_dump.txt"
lines = []
for path in ["/Game/RTS_Survival/Blueprints/Player/Input/IMC_RTSDefault",
             "/Game/RTS_Survival/Blueprints/Player/Input/ChordedActions/RTS_IMC_ChordedActions"]:
    imc = unreal.load_asset(path)
    lines.append("== " + path)
    for m in imc.get_editor_property("mappings"):
        a = m.get_editor_property("action")
        k = m.get_editor_property("key")
        lines.append("%s | %s | %s" % (a.get_path_name() if a else None, k.get_editor_property("key_name"), [t.get_class().get_name() for t in m.get_editor_property("triggers")]))
ia = unreal.load_asset("/Game/RTS_Survival/Blueprints/Player/Input/Actions/IA_PrimaryTab")
lines.append("IA_PrimaryTab value_type=%s consume=%s" % (ia.get_editor_property("value_type"), ia.get_editor_property("consume_input")))
open(OUT, "w").write("\n".join(lines))
unreal.SystemLibrary.quit_editor()

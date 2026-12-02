import unreal, json
B = "/Game/RTS_Survival/Blueprints/Behaviours/VeterancyAndExperience/Tanks/RegularTank/"
out = {}
for lvl in range(1, 6):
    n = "BP_Beh_RegularTankExpLvl%d" % lvl
    cdo = unreal.get_default_object(unreal.load_object(None, B + n + "." + n + "_C"))
    row = {}
    for f in ["behaviour_icon", "m_title_text", "m_display_text", "m_buff_type", "behaviour_life_time", "behaviour_stack_rule", "m_max_stack_count", "animated_text_settings", "animated_icon_settings"]:
        try:
            v = cdo.get_editor_property(f)
            row[f] = v.export_text() if hasattr(v, "export_text") else str(v)
        except Exception as e:
            row[f] = "ERR " + str(e)
    out[n] = row
open("D:/UE5Projects/RTS_Survival/Saved/VeterancyUiDump.json", "w", encoding="utf-8").write(json.dumps(out, indent=1))

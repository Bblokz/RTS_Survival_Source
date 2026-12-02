# Read-only dump of the tank experience behaviour CDO values (and the squad controller's experience component).
import unreal, json

OUT = "D:/UE5Projects/RTS_Survival/Saved/VeterancyDump.json"
BASE = "/Game/RTS_Survival/Blueprints/Behaviours/VeterancyAndExperience/Tanks"
FIELDS = ["health_multiplier", "vision_radius_multiplier", "tank_speed_multiplier",
          "turret_rotation_speed_multiplier", "minimal_weapon_calibre_to_apply_to"]
MLT = ["damage_mlt", "range_mlt", "weapon_calibre_mlt", "base_cooldown_mlt", "reload_speed_mlt", "accuracy_mlt",
       "mag_size_mlt", "armor_penetration_mlt", "tn_t_grams_mlt", "shrapnel_range_mlt", "shrapnel_damage_mlt",
       "shrapnel_particles_mlt", "shrapnel_pen_mlt", "flame_angle_mlt", "damage_ticks_mlt"]
out = {}
try:
    for kind in ["ArmoredCar", "RegularTank", "TankDestroyer"]:
        for lvl in range(1, 6):
            name = "BP_Beh_%sExpLvl%d" % (kind, lvl)
            cls = unreal.load_object(None, "%s/%s/%s.%s_C" % (BASE, kind, name, name))
            cdo = unreal.get_default_object(cls)
            row = {}
            for f in FIELDS:
                try:
                    row[f] = cdo.get_editor_property(f)
                except Exception as e:
                    row[f] = "ERR " + str(e)
            try:
                m = cdo.get_editor_property("behaviour_weapon_multipliers")
                for f in MLT:
                    try:
                        v = m.get_editor_property(f)
                        if abs(v) > 1e-6:
                            row[f] = v
                    except Exception as e:
                        row[f] = "ERR " + str(e)
            except Exception as e:
                row["mlt"] = "ERR " + str(e)
            try:
                a = cdo.get_editor_property("behaviour_weapon_attributes")
                row["attributes"] = str(a.export_text()) if hasattr(a, "export_text") else str(a)
            except Exception as e:
                row["attributes"] = "ERR " + str(e)
            out[name] = row
    # Tank master experience component level-up list for the index convention.
    for path in ["/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/RTS_BP_TrackedTankMaster",
                 "/Game/RTS_Survival/Blueprints/Squads/BP_SquadController"]:
        bp = unreal.load_asset(path)
        gen = unreal.load_object(None, path + "." + path.split("/")[-1] + "_C")
        cdo = unreal.get_default_object(gen)
        comps = []
        try:
            sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
            handles = sds.k2_gather_subobject_data_for_blueprint(bp)
            for h in handles:
                d = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
                obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(d)
                if obj and "Experience" in obj.get_class().get_name():
                    lst = obj.get_editor_property("level_up_behaviour_per_level")
                    comps.append({"name": obj.get_name(), "levels": [str(c.get_name()) if c else None for c in lst]})
                if obj and "HealthComponent" in obj.get_class().get_name():
                    wc = obj.get_editor_property("health_bar_widget_class")
                    comps.append({"name": obj.get_name(), "widget": str(wc.get_name()) if wc else None})
        except Exception as e:
            comps.append("ERR " + str(e))
        out[path] = comps
except Exception as e:
    out["FATAL"] = str(e)
with open(OUT, "w") as fh:
    json.dump(out, fh, indent=1, default=str)
unreal.SystemLibrary.quit_editor()

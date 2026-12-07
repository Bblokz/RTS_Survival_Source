# Headless: the MS-1 BPs carry tank subtype Tank_BT7 (borrowed stats), so their crew escape would roll as a Light
# tank. Sets ATankMaster's crew escape size override to VerySmall on both MS-1 BPs and saves them.
# Output lines start with "CEW_MS1".
import unreal

BPS = [
    "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Light/MS1/Rus_Vehicle_MS1",
    "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Light/MS1/Rus_Vehicle_MS1_Soviet",
]


def set_first(cdo, names, value):
    for name in names:
        try:
            cdo.set_editor_property(name, value)
            return name
        except Exception:  # noqa: try the next spelling of the property name
            continue
    return None


for path in BPS:
    bp = unreal.load_asset(path)
    if bp is None:
        unreal.log("CEW_MS1 missing " + path)
        continue
    cdo = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(path))
    flag = set_first(cdo, ["bM_OverrideCrewEscapeSizeClass", "m_override_crew_escape_size_class",
                           "b_m_override_crew_escape_size_class"], True)
    size = set_first(cdo, ["M_CrewEscapeSizeClassOverride", "m_crew_escape_size_class_override"],
                     unreal.CrewEscapeSizeClass.VERY_SMALL)
    if flag is None or size is None:
        unreal.log("CEW_MS1 property_not_found " + path)
        continue
    saved = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    unreal.log("CEW_MS1 set %s flag=%s size=%s saved=%s" % (path.split("/")[-1], flag, size, saved))

# Verify from a fresh read of the class defaults.
for path in BPS:
    cdo = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(path))
    for name in ["bM_OverrideCrewEscapeSizeClass", "m_override_crew_escape_size_class"]:
        try:
            unreal.log("CEW_MS1 verify %s %s=%s size=%s" % (path.split("/")[-1], name, cdo.get_editor_property(name),
                       cdo.get_editor_property("M_CrewEscapeSizeClassOverride")))
            break
        except Exception:  # noqa: try the other spelling
            continue
unreal.log("CEW_MS1 done")

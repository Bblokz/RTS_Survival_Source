"""Sets DropLandingHeight on the Pe-8 transport so a drop landing puts it on its wheels (91 cm below its origin).

Run headless with the built editor: run_vtol_py.sh pe8_landing_height.py
"""
import unreal

BP_PATH = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE8Bomber/Rus_PE8_Aircraft_Transport'
# SM_PE8_Bomber_Frame's wheels: 90.7 cm below the origin.
WHEEL_DEPTH_CM = 91.0

bp = unreal.load_asset(BP_PATH)
cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(bp))
settings = cdo.get_editor_property('M_AircraftMovementSettings')
before = settings.get_editor_property('DropLandingHeight')
settings.set_editor_property('DropLandingHeight', WHEEL_DEPTH_CM)
cdo.set_editor_property('M_AircraftMovementSettings', settings)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
saved = unreal.EditorAssetLibrary.save_asset(BP_PATH, only_if_is_dirty=False)
bp = unreal.load_asset(BP_PATH)
cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(bp))
after = cdo.get_editor_property('M_AircraftMovementSettings').get_editor_property('DropLandingHeight')
unreal.log('RTS_VTOL Pe-8 DropLandingHeight %s -> %s saved %s started_landed %s' % (
    before, after, saved, cdo.get_editor_property('M_AircraftMovementSettings').get_editor_property('bM_StartedAsLanded')))

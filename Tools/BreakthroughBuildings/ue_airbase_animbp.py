"""ABP_BF_AirbaseDome: the Strike roof's AnimBP copied onto the dome's skeleton (headless: ue_locked.sh), 2026-12-23.

The Strike AnimBp_GerAirbaseRoof (parent UAirBaseAnimInstance) is a sequence player on CurrentAnimSequencesForSockets behind DefaultSlot. This copies it,
moves the copy to SK_BF_Airbase_Dome_Skeleton and fills the arrays for the one bay. The original is only read. If the copy does not compile and
read back clean it is deleted again and the RESULT line says so: then the AnimBP is a hand step in the editor.
"""
import unreal

DOME = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughAirbase/Dome'
STRIKE = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT2/AircraftBuilding/AnimBp_GerAirbaseRoof'
PATH = DOME + '/ABP_BF_AirbaseDome'
EAL = unreal.EditorAssetLibrary
ARRAYS = dict(open_anim_sequence_for_sockets='A_AirbaseDome_Open', closed_anim_sequence_for_sockets='A_AirbaseDome_Closed',
              current_anim_sequences_for_sockets='A_AirbaseDome_Closed', closed_to_open_montages_for_sockets='AM_AirbaseDome_CloseToOpen',
              open_to_closed_montages_for_sockets='AM_AirbaseDome_OpenToClose')


def log(*parts):
    unreal.log('RESULT ' + ' '.join(str(p) for p in parts))


def fill(bp):
    cdo = unreal.get_default_object(bp.generated_class())
    for prop, name in ARRAYS.items():
        cdo.set_editor_property(prop, [unreal.load_asset(f'{DOME}/{name}')])


def read(bp):
    cdo = unreal.get_default_object(bp.generated_class())
    return {p: [x.get_name() if x else None for x in cdo.get_editor_property(p)] for p in ARRAYS}


def main():
    if EAL.does_asset_exist(PATH):
        EAL.delete_asset(PATH)
    skeleton = unreal.load_asset(DOME + '/SK_BF_Airbase_Dome_Skeleton')
    bp = EAL.duplicate_asset(STRIKE, PATH)
    try:
        bp.set_editor_property('target_skeleton', skeleton)
        fill(bp)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        fill(bp)                                # a compile rebuilds the defaults
        got = read(bp)
        cls = bp.generated_class()
        good = bp.get_editor_property('target_skeleton') == skeleton and all(v == [ARRAYS[k]] for k, v in got.items())
        log('ABP skeleton', bp.get_editor_property('target_skeleton').get_name(), 'status', bp.get_editor_property('status') if hasattr(bp, 'status') else '?', 'class', cls.get_name(), got)
        if not good:
            raise RuntimeError('read-back differs')
        bp.modify()
        if not unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False):
            raise RuntimeError('save failed')
        log('ANIMBP_DONE')
    except Exception as e:
        log('ANIMBP_FAILED', str(e)[:300])
        EAL.delete_asset(PATH)


main()

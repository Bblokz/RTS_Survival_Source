"""Warsaw house materials: instances of the Paris ruin master with our own three pictures. No new master, nothing of Paris is saved.

  python ../run_locked.py gpu tenements --debuggame -- sh ten_cmd.sh war_material_build.py mat        [MAT_MODE=textures]
.../Warsaw/Tenements/Materials: T_WAR_{Face,Core,Rubble}_D, MI_WAR_Wall_<colour> + _Holes (5 plaster colours), MI_WAR_Rubble, MI_WAR_Rubble_Foot.
"""
import os
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit')
import ruin_material_build as B  # noqa: E402

EAL, MEL, RP = B.EAL, B.MEL, B.RP
FOLDER = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/Materials'
PARIS = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Materials/'
B.FOLDER, B.TEX_DIR = FOLDER, 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/textures'
RP.TEXTURES = {n: {'srgb': True} for n in ('T_WAR_Face_D', 'T_WAR_Core_D', 'T_WAR_Rubble_D')}
PARAMETER = {'RuinFaceTexture': 'T_WAR_Face_D', 'RuinCoreTexture': 'T_WAR_Core_D', 'RuinRubbleTexture': 'T_WAR_Rubble_D'}
# A little warm on purpose: the sky fill of Ger_Warschau is cool (about 0.65 : 0.9 : 1), and pale plaster turns teal in it.
COLOURS = {'Ochre': (1.0, .76, .47), 'PinkGrey': (.93, .68, .58), 'GreenGrey': (.70, .73, .55), 'Grey': (.85, .80, .69), 'Cream': (.98, .85, .65)}
WALL = dict(RuinWallTile=0.25)
DUST = {'RuinDustColor': (0.235, 0.205, 0.165)}


def instance(name, source, scalars, vectors, switches):
    path = FOLDER + '/' + name
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(PARIS + source, path)
    for parameter, picture in PARAMETER.items():
        MEL.set_material_instance_texture_parameter_value(mi, parameter, unreal.load_asset(FOLDER + '/' + picture))
    B._apply(mi, scalars, vectors, switches)
    B._save(mi)
    parent = mi.get_editor_property('parent').get_path_name()
    got = MEL.get_material_instance_texture_parameter_value(mi, 'RuinFaceTexture').get_name()
    unreal.log_warning('WAR_TEN MI %s parent %s face %s' % (name, parent.rsplit('.', 1)[1], got))
    if got != 'T_WAR_Face_D':
        raise RuntimeError(name + ' shows the wrong picture')


B.import_textures()
if os.environ.get('MAT_MODE') != 'textures':
    solid, rubble = {RP.STATIC_SWITCH: False, RP.CLOSE_UP_SWITCH: False}, {RP.STATIC_SWITCH: True, RP.CLOSE_UP_SWITCH: False}
    for key, colour in COLOURS.items():
        vectors = dict(DUST, RuinPlasterColor=colour)
        instance('MI_WAR_Wall_' + key, 'MI_ParisRuin_Wall', WALL, vectors, solid)
        instance('MI_WAR_Wall_%s_Holes' % key, 'MI_ParisRuin_Wall_Holes', WALL, vectors, solid)
    instance('MI_WAR_Rubble', 'MI_ParisRuin_Rubble', {}, DUST, rubble)
    # duplicated from the Paris foot instance its parent would stay a Paris rubble instance; ours hangs on the master like the others
    instance('MI_WAR_Rubble_Foot', 'MI_ParisRuin_Rubble', {'RuinDustOpacity': 0.6}, {'RuinDustColor': (0.135, 0.118, 0.092)}, rubble)
unreal.log_warning('WAR_TEN MATERIALS DONE')

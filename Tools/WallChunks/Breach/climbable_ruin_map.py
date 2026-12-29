"""Makes the test row of the climbable Berlin ruins (commandlet only): C1-C6, a player squad behind each, an enemy squad in front and a
Tiger where the test drives one through, at the ground heights of RTS_ToCopySmall. Saved as the small map UnitTests/UT_ClimbableRuins,
which climbable_ruin_test.py adds to RTS_ToCopySmall as a level: an editor without graphics can neither place actors nor save a
landscape. RTS_ToCopySmall is only read."""
import unreal

SOURCE_MAP = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall'
TEST_MAP = '/Game/RTS_Survival/Maps/UnitTests/UT_ClimbableRuins'
CODE = open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/Breach/climbable_ruin_test.py', encoding='utf-8').read()
TEST = {'__name__': 'climbable_ruin_library'}
exec(CODE.split('unreal.register_slate_post_tick_callback(tick)')[0], TEST)


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


if not unreal.EditorLoadingAndSavingUtils.load_map(SOURCE_MAP):
    raise RuntimeError('no map ' + SOURCE_MAP)
trace, world = TEST['ground_z'], editor_world()
heights = {(x, y): trace(world, x, y) for x in TEST['LANE_X'].values() for y in (1500, TEST['SQUAD_Y'], TEST['ENEMY_Y'], TEST['TANK_WAIT_Y'])}
unreal.log_warning('BERLIN_CLIMB ground %s' % sorted({round(z) for z in heights.values()}))
world = None
unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
TEST['ground_z'] = lambda _world, x, y: heights[(x, y)]
TEST['place_climbables']()
unreal.log_warning('BERLIN_CLIMB test map saved=%s' % unreal.EditorLoadingAndSavingUtils.save_map(editor_world(), TEST_MAP))

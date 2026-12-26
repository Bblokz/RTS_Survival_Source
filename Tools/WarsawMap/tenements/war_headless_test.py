"""Real tank fire, holes, death and navigation of the Warsaw houses, in a throwaway editor on RTS_ToCopySmall (never saved).

  python ../run_locked.py gpu tenements --debuggame -- sh ten_test.sh holes|death|death2|look
Runs the Berlin tests (ruin_holes_headless_test.py, ruin_death_headless_test.py; read, never changed) on this kit, the way
ParisMap/haussmann/haussmann_headless_test.py does: names and pieces are replaced, then the source is executed.
look: collapse pictures of a small, a tall and a roofless house (war_sheet.py puts them on one sheet).
Results: Saved/Warsaw/tenements/test/<set>/.
"""
import os

KIT = 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/'
SET = os.environ.get('TEN_TEST', 'holes')
SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/'
OUT = SAVED + 'test/' + SET + os.environ.get('TEN_SUFFIX', '') + '/'
os.makedirs(OUT, exist_ok=True)
text = open(KIT + ('ruin_holes_headless_test.py' if SET == 'holes' else 'ruin_death_headless_test.py'), encoding='utf8').read()
swaps = [('/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/', '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/'), ('BP_BerlinRuin_', 'BP_WAR_House_'),
         ("startswith('BP_BerlinCoverHeap_Collapse')", "startswith(('BP_WAR_Heap_', 'BP_WAR_Remnant_'))"), ('BP_BerlinCoverHeap_Collapse_S', 'BP_WAR_Heap_S'),
         ("not heap.get_class().get_name().endswith(f'Collapse_{expected[\"size\"]}_C')", "'Remnant' not in heap.get_class().get_name()"),
         ("if d['remnant'] and not d['plus10_done'] and t >= after_at + 10.0:", "if not d['plus10_done'] and t >= after_at + 6.0:"),       # 10 s after the house is under
         ("(13.5 if d['remnant'] else 4.0)", '9.0'), ("EFFECTS = (", "EFFECTS = ('NS_DestructionSmoke_Dusty', "),
         ('D:/UE5Projects/RTS_Survival/Saved/Berlin/ruinkit_test/', OUT), ('D:/UE5Projects/RTS_Survival/Saved/Berlin/ruin_death_test/', OUT),
         ('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/footprint_table.json', SAVED + 'dead_heaps.json')]
for old, new in swaps:
    text = text.replace(old, new)
if SET == 'holes':
    a = text.index('RUINS = {')
    text = text[:a] + '''RUINS = {
    'T16A': (-8000, (900, 3300, 1500), (0, 0, 900)),
    'TC12A': (-5000, (1500, 3300, 1700), (0, 0, 900)),
    'T12C': (-1500, (900, 2700, 1000), (0, 0, 450)),
    'O65A': (1500, (900, 2700, 1200), (0, 0, 700)),
    'P16A_Ochre': (4500, (900, 2300, 1300), (0, 0, 300)),
    'TM12B': (7500, (700, 2100, 900), (0, 0, 250)),
    'T16F': (-12500, (700, 2400, 1300), (0, 0, 150)),
}
''' + text[text.index('# B8 is rubble only'):]
    for old, new in (("NO_TANK = ('B8_DebrisBed',)", "NO_TANK = ('T16F',)"),
                     ("KILL = ['E3_CoreRow', 'E5_Shell1St_A', 'B7_WallCore', 'B8_DebrisBed']", "KILL = ['T12C', 'O65A']"),
                     ('E1_CornerTower', 'TC12A'), ('B3_Facade4St', 'T12C'), ('B7_WallCore', 'O65A')):
        assert old in text, old
        text = text.replace(old, new)
    i, j = text.index('def close_view(key):'), text.index('def queue_pictures(')        # the close-up camera stands 11 m in front of the street wall, never in it
    text = text[:i] + '''def close_view(key):
    ruin = S['ruins'][key]
    front = ruin.get_actor_location() + unreal.Vector(-200, mesh_of(ruin).static_mesh.get_bounding_box().max.x, 600)
    return front + unreal.Vector(420, 1000, 260), front


''' + text[j:]
    old = "        if phase == 'wait_load' and S['t'] > 15.0:\n"          # the Berlin test re-enters itself while it spawns
    assert old in text
    text = text.replace(old, old + "            S['phase'] = 'placing'\n")
    old = "    phase = S['phase']\n    try:\n"                              # a tank that dies on the test map must not stop the run
    assert old in text
    text = text.replace(old, old + "        S['tanks'] = {k: t for k, t in S['tanks'].items() if alive(t)}\n")
elif SET == 'look':
    import sys
    sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/tenements')
    import war_death as WD  # noqa: F401
    LOOK = ['O65A', 'T16A', 'T12C']                                         # small with a roof, tall with a roof, roofless
    rows = ', '.join("'%s': (%d, GAME_EYE, (0, 0, 200))" % (k, x) for k, x in zip(LOOK, (-7000, -1000, 5000)))
    a, b = text.index('RUINS = {'), text.index('CONTROL_HEAP_X')
    text = text[:a] + 'RUINS = {%s}\nKILL_ORDER = %r\nTANK_KILL = None\nDRESSED = None\n' % (rows, LOOK) + text[b:]
    for old, new in (('PICTURE_TIMES = [0.5, 2.0, 5.0]', 'PICTURE_TIMES = [0.5, 1.0, 1.7, 2.4, 3.4, 5.0]'),):
        assert text.count(old) == 1, (text.count(old), old)
        text = text.replace(old, new)
else:
    keys, shot = {'death': (['T16A', 'T12C', 'O65A', 'P16A', 'TC12A', 'TS5'], 5), 'death2': (['TW16', 'T10A', 'O45B', 'P12B', 'TM12B', 'TS8'], 5)}[SET]
    rows = ', '.join("'%s': (%d, GAME_EYE, (0, 0, 200))" % (k, x) for k, x in zip(keys, (-9000, -5500, -2000, 1500, 5000, 8500)))
    a, b = text.index('RUINS = {'), text.index('CONTROL_HEAP_X')
    text = text[:a] + 'RUINS = {%s}\nKILL_ORDER = %r\nTANK_KILL = %r\nDRESSED = None\n' % (rows, keys, keys[shot]) + text[b:]
if os.environ.get('TEN_SUFFIX'):                                            # -nullrhi: the editor's own spawn crashes without a viewport
    import sys
    sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain')
    import warsaw_common
    warsaw_common.without_graphics()
exec(compile(text, 'warsaw_' + SET, 'exec'), globals())

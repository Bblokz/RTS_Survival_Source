"""Real tank fire, holes, death and navigation of the Paris ruins, in a throwaway editor on RTS_ToCopySmall (never saved).

  python ../run_locked.py gpu paris-haussmann --debuggame -- sh haussmann_test.sh holes|death|death2|death3 <logname>
Runs the Berlin tests (ruin_holes_headless_test.py, ruin_death_headless_test.py; read, never changed) on this kit: the source is
loaded, the asset names and the set of pieces are replaced, then it is executed. Results: Saved/Paris/haussmann/test/<set>/.
"""
import os

KIT = 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/'
SET = os.environ.get('HAUS_TEST', 'holes')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Paris/haussmann/test/' + SET + '/'
os.makedirs(OUT, exist_ok=True)
PARIS = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/'
text = open(KIT + ('ruin_holes_headless_test.py' if SET == 'holes' else 'ruin_death_headless_test.py'), encoding='utf8').read()
swaps = [('/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/', PARIS), ('BP_BerlinRuin_', 'BP_ParisHaus_'),
         ('BP_BerlinCoverHeap_Collapse_S', 'BP_ParisHeap_S'), ("startswith('BP_BerlinCoverHeap_Collapse')", "startswith('BP_ParisHeap_')"),
         ("f'Collapse_{expected[\"size\"]}_C'", "f'Heap_{expected[\"size\"]}_C'"),
         ('D:/UE5Projects/RTS_Survival/Saved/Berlin/ruinkit_test/', OUT), ('D:/UE5Projects/RTS_Survival/Saved/Berlin/ruin_death_test/', OUT),
         ('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/footprint_table.json', 'D:/UE5Projects/RTS_Survival/Saved/Paris/haussmann/dead_heaps.json')]
for old, new in swaps:
    text = text.replace(old, new)
GAME = '(200, 1900, 2800)'
if SET == 'holes':
    a = text.index('RUINS = {')
    text = text[:a] + '''RUINS = {
    'F1_FacadeWhole16': (-8000, (900, 3300, 1500), (0, 0, 900)),
    'C1_CornerDome': (-5000, (1500, 3300, 1700), (0, 0, 900)),
    'F3_Facade20': (-1500, (900, 2700, 1000), (0, 0, 450)),
    'P1_PartyWall': (1500, (900, 2700, 1200), (0, 0, 700)),
    'C2_CornerLow': (4500, (900, 2300, 1300), (0, 0, 300)),
    'F5_FacadeLow12': (7500, (700, 2100, 900), (0, 0, 250)),
    'B2_CollapsedBlock': (-12500, (700, 2400, 1300), (0, 0, 150)),
}
''' + text[text.index('# B8 is rubble only'):]
    for old, new in (("NO_TANK = ('B8_DebrisBed',)", "NO_TANK = ('B2_CollapsedBlock',)"),
                     ("KILL = ['E3_CoreRow', 'E5_Shell1St_A', 'B7_WallCore', 'B8_DebrisBed']", "KILL = ['F3_Facade20', 'P1_PartyWall']"),
                     ('E1_CornerTower', 'C1_CornerDome'), ('B3_Facade4St', 'F3_Facade20'), ('B7_WallCore', 'P1_PartyWall')):
        assert old in text, old
        text = text.replace(old, new)
else:
    keys, shot = {'death': (['F4_Facade8', 'F6_Gateway16', 'P2_PartyWallLow', 'C1_CornerDome', 'F2_Facade12', 'F8_Stub14'], 5),
                  'death2': (['F5_FacadeLow12', 'B1_BurnedShell', 'F7_Stub8', 'Y1_CourtBack', 'B3_ShellLow', 'C2_CornerLow'], 2),
                  'death3': (['F1B_FacadeWhole16', 'F2B_Facade12', 'F2C_Facade12', 'F3B_Facade20', 'F3C_Facade20', 'F1_FacadeWhole16'], 2)}[SET]
    rows = ', '.join("'%s': (%d, GAME_EYE, (0, 0, 200))" % (k, x) for k, x in zip(keys, (-9000, -5500, -2000, 1500, 5000, 8500)))
    a, b = text.index('RUINS = {'), text.index('CONTROL_HEAP_X')
    text = text[:a] + 'RUINS = {%s}\nKILL_ORDER = %r\nTANK_KILL = %r\nDRESSED = None\n' % (rows, keys, keys[shot]) + text[b:]
# the Berlin holes test spawns inside its own tick and re-enters: leave the phase first, as its death test does
if SET == 'holes':
    old = "        if phase == 'wait_load' and S['t'] > 15.0:\n"
    assert old in text
    text = text.replace(old, old + "            S['phase'] = 'placing'\n")
    # a tank that dies on the test map must not stop the run
    old = "    phase = S['phase']\n    try:\n"
    assert old in text
    text = text.replace(old, old + "        S['tanks'] = {k: t for k, t in S['tanks'].items() if alive(t)}\n")
code = compile(text, 'paris_' + SET, 'exec')
exec(code, globals())

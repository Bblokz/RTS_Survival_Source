"""Writes Saved/Horten229Upgrade/jet_exhaust.json: the Ho 229's burning exhaust (NS_Ho229_JetExhaust).

Build it with: ENGINE_EXE=<DebugGame-Cmd.exe> Source/Tools/ImpactVfx/build_systems.sh <that file>
The layers blow along local Z (UAircraftJetExhaustComponent turns it backwards) and simulate in local space, so the
flame stays on the nozzle at any speed. Nozzle radius on the model: 20 cm.
"""
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ImpactVfx'))
import make_recipe as fx

TARGET = '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/HO229/JetExhaust/NS_Ho229_JetExhaust'
GLOW = '/Game/RTS_Survival/Blueprints/Aircraft/RadixiteVtolEngines/M_VTOL_Plasma.M_VTOL_Plasma'


def plume(name, rate, size, life, cone, speed, radius, tint, opacity, end_size):
    layer = fx.stateless_layer(name, GLOW, (1, 1), 1, [(0, 1, 1)], life, size, fx.scaled(tint, .8), fx.scaled(tint, 1),
                               ('cone', cone, *speed), .3, [(0, .8), (.15, 1), (1, end_size)],
                               [(0, 0), (.06, opacity), (.45, opacity * .6), (1, 0)], sphere=radius, shadows=False,
                               bounds_half_width=200, bounds_above=700)
    layer.pop('sprite_scale_parameter')
    layer['emitter_properties'].update(EmitterState='(LoopBehavior=Infinite)',
                                       SpawnInfos=f'((Type=Rate,Rate={fx.float_range(rate)},bEnabled=True))')
    layer['modules']['SubUVAnimation'] = {'bModuleEnabled': 'False'}
    layer['renderer']['bSubImageBlend'] = 'False'
    return layer


layers = [
    plume('HeatWake', 85, (56, 76), (.24, .34), 5, (1250, 1650), 9, (1, .17, .03), .16, .55),
    plume('Flame', 140, (42, 54), (.14, .19), 3.5, (1150, 1500), 8, (1, .44, .09), .42, .25),
    plume('HotCore', 120, (30, 38), (.07, .1), 2, (900, 1200), 5, (1, .9, .62), .8, .2),
    plume('Sparks', 24, (3, 6), (.2, .34), 7, (1500, 2200), 14, (1, .62, .22), .95, .4),
]
out = Path(__file__).resolve().parents[3] / 'Saved/Horten229Upgrade/jet_exhaust.json'
out.write_text(json.dumps(dict(systems=[dict(target=TARGET, base=fx.FOUNTAIN, add=[], disable=['Fountain'],
                                             stateless=layers)]), indent=2))
print(out)

"""Write Saved/RadixiteVTOL/jets.json for RTS.ImpactVfx.BuildFromRecipe."""
import json
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ImpactVfx'))
import make_recipe as fx

folder = '/Game/RTS_Survival/Blueprints/Aircraft/RadixiteVtolEngines'
material = folder + '/M_VTOL_Plasma.M_VTOL_Plasma'


def plume(name, rate, size, life, cone, speed, radius, tint, opacity):
    layer = fx.stateless_layer(name, material, (1, 1), 1, [(0, 1, 1)], life, size,
                               fx.scaled(tint, .78), fx.scaled(tint, 1), ('cone', cone, *speed), .35,
                               [(0, .8), (.2, 1), (1, .14)], [(0, 0), (.1, opacity), (.5, opacity*.52), (1, 0)],
                               sphere=radius, shadows=False, bounds_half_width=150, bounds_above=240)
    layer.pop('sprite_scale_parameter')
    layer['emitter_properties'].update(EmitterState='(LoopBehavior=Infinite)',
                                       SpawnInfos=f'((Type=Rate,Rate={fx.float_range(rate)},bEnabled=True))')
    layer['modules']['SubUVAnimation'] = {'bModuleEnabled': 'False'}
    layer['renderer']['bSubImageBlend'] = 'False'
    return layer


def system(plane, wide):
    radius = 30 if wide else 14
    layers = [
        plume('IonCore', 95, (50, 67) if wide else (38, 48), (.06, .095), 6, (380, 520),
              radius*.54, (.54, 1, .68), .42),
        plume('RadixiteWake', 82, (61, 83) if wide else (44, 58), (.14, .21), 9, (460, 690),
              radius, (.06, .92, .32), .21),
        plume('HotFlecks', 38, (3, 7), (.14, .24), 13, (610, 830),
              radius, (1, .54, .08) if wide else (.45, 1, .64), .95)]
    return dict(target=folder+'/NS_VTOL_'+plane, base=fx.FOUNTAIN, add=[], disable=['Fountain'], stateless=layers)


out = Path(__file__).resolve().parents[3] / 'Saved/RadixiteVTOL/jets.json'
out.write_text(json.dumps(dict(systems=[system('JU390', True), system('PE8', False)]), indent=2))

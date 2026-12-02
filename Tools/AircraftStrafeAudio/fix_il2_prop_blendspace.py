"""Headless one-shot fix (2026-12-01): the Il-2 Sturmovik propeller did not spin.

AO_Sturmovic sat on the default 0-100 axis with samples at 0 / 4.3 / 49.9 / 100, while the aircraft code feeds the
blend space PropSpeed = MaxSpeed / Speed (about 1 in flight), the 0-1 convention of AO_Me410_Prop and AO_BF109.
At ~1 the Il-2 blended ~77 % of the static base pose. This rescales the axis to 0-1 (samples x 0.01).

Launch (no GPU needed; the editor quits when done, results are IL2PROP lines in the log):
  UnrealEditor-Cmd.exe RTS_Survival.uproject -nullrhi -ExecutePythonScript=<this file>
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nosplash -nosound
"""
import unreal

ROOT = '/Game/RTS_Survival/Blueprints/Aircraft/'
IL2_AO = ROOT + 'RusAircraft/Sturmovic/Animations/AO_Sturmovic'
REFERENCE_AOS = [ROOT + 'GerAircraft/BF109/Meshes/PropAnims/AO_BF109',
                 ROOT + 'GerAircraft/ME410/Meshes/ManeuverAnims/AO_Me410_Prop']
AXIS_SCALE = 0.01


def log(text):
    unreal.log_warning('IL2PROP ' + str(text))


def describe(bs):
    params = bs.get_editor_property('blend_parameters')
    axis = params[0]
    samples = [(round(s.get_editor_property('sample_value').x, 4), s.get_editor_property('animation').get_name())
               for s in bs.get_editor_property('sample_data')]
    return 'axis min=%s max=%s grid=%s samples=%s' % (axis.get_editor_property('min'), axis.get_editor_property('max'),
                                                      axis.get_editor_property('grid_num'), samples)


def rescale(bs):
    params = bs.get_editor_property('blend_parameters')
    axis = params[0]
    axis.set_editor_property('min', 0.0)
    axis.set_editor_property('max', 1.0)
    params[0] = axis
    bs.set_editor_property('blend_parameters', params)
    rescale_samples(bs)


def rescale_samples(bs):
    # Each sample is copied out, edited and written back by index: editing the iterated struct alone does not stick.
    samples = bs.get_editor_property('sample_data')
    for index in range(len(samples)):
        sample = samples[index]
        value = sample.get_editor_property('sample_value')
        sample.set_editor_property('sample_value', unreal.Vector(value.x * AXIS_SCALE, value.y, value.z))
        samples[index] = sample
    bs.set_editor_property('sample_data', samples)


try:
    for path in REFERENCE_AOS:
        log('reference %s: %s' % (path.split('/')[-1], describe(unreal.load_asset(path))))
    il2 = unreal.load_asset(IL2_AO)
    before = describe(il2)
    log('Il-2 before: ' + before)
    il2_max_sample = max(s.get_editor_property('sample_value').x for s in il2.get_editor_property('sample_data'))
    if 'max=1.0' in before and il2_max_sample <= 1.0:
        log('already on the 0-1 axis, nothing to do')
    elif 'max=1.0' in before:
        # Axis already rescaled by an earlier run whose sample edit did not stick.
        rescale_samples(il2)
        log('Il-2 after (samples only): ' + describe(il2))
        log('saved=%s' % unreal.EditorAssetLibrary.save_loaded_asset(il2, False))
    else:
        rescale(il2)
        log('Il-2 after: ' + describe(il2))
        log('methods: %s' % [m for m in dir(il2) if 'sample' in m.lower()])
        log('saved=%s' % unreal.EditorAssetLibrary.save_loaded_asset(il2, False))
except Exception as error:
    log('ERROR %s' % error)
finally:
    log('DONE')
    unreal.SystemLibrary.quit_editor()

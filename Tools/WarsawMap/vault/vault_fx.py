"""The vault's own fire and dust, built with RTS.ImpactVfx.BuildFromRecipe (called by vault_build.effects).

NS_WAR_Vault_Fire{Low,Mid,High,Roof}  flames that stand upright on the silo's wall, eaves and roof: silo space, scale 1, fixed places
NS_WAR_Vault_FireEmber                small flames on the glowing grain of a burnt silo
NS_WAR_Vault_FireGround               flames in a wreck (dump, junction)
NS_WAR_Vault_RoofDust                 the roof falls: soot and dust that sinks and spreads, sparks, bits; no ground explosion in the air
NS_WAR_Vault_CollapseSmoke            soot and grain dust out of the open silo, over 13 s after the roof fell (played states only)
NS_WAR_Vault_FireWisp                 what stays: a thin dark thread, so that a burnt silo never hides a burning one
NS_WAR_Vault_GroundDust               dust that rolls out over the ground and clods, grey-brown
NS_WAR_Vault_Blast                    the pack's ammunition explosion without its khaki soil sheet, smoke dark grey
Smoke sprites are Living City's (M_WAR_ATM_*), flames the project's MI_RTS_BigFire2_DitherAA. No Berlin, Paris or pack asset is written."""
import json
import math
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/atmosphere')
import atmosphere_build as ab  # noqa: E402  (helpers only)

ATM = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/'
FLAME = '/Game/RTS_Survival/SpecialEffects/Dependencies/M5VFXVOL2/Materials/Fire_Inst/MI_RTS_BigFire2_DitherAA'
PACK = '/Game/MsvFx_Niagara_Explosion_Pack_01/'
AMMO = PACK + 'Prefabs/NS_AmmoExplosion_05'
PYRO = {n: PACK + 'Resources/Materials/InstanceMTL/MI_Pyro_Explosion_' + n for n in ('02', '04')}
R = 385.0                               # silo shell, cm
EAVES = 1360.0
n = ab.num


def size2(w, h):
    """Sprite sizes: width range, height range."""
    return '(Mode=NonUniformRange,ChannelConstantsAndRanges=(%s,%s,%s,%s),Min=(X=%s,Y=%s),Max=(X=%s,Y=%s))' % tuple(n(v) for v in (w[0], h[0], w[1], h[1]) * 2)


def at(p):
    return '(Mode=NonUniformConstant,ChannelConstantsAndRanges=(%s,%s,%s),Min=%s,Max=%s)' % (n(p[0]), n(p[1]), n(p[2]), ab.v3(p), ab.v3(p))


def flames(name, place, box, w, h, rate, life=(0.9, 1.5)):
    """Upright flames (aligned to their rise, so they stand on the wall instead of lying back into it), foot at the source."""
    e = ab.layer(name, FLAME, rate=rate, lifetime=life, size=(100, 100), color_low=(1, 1, 1, 1), color_high=(1, 1, 1, 1),
                 velocity=ab.v3range((0, 0, 14), (0, 0, 34)), box=box, centre_z=0, alpha_curve=[(0, 0.0), (0.08, 1.0), (0.75, 1.0), (1, 0.0)],
                 size_curve=[(0, 0.55), (0.25, 1.0), (1, 0.8)], bounds=((-600, -600, -100), (600, 600, 2200)), rotation_rate=(0, 0))
    m = e['modules']
    m['InitializeParticle'].update(SpriteSizeDistribution=size2(w, h), SpriteRotationDistribution=ab.frange(0), InitialPositionDistribution=at(place))
    m['SpriteRotationRate'] = {'bModuleEnabled': 'False'}
    m['SubUVAnimation'] = {'bModuleEnabled': 'True', 'NumFrames': '64', 'AnimationMode': 'Linear'}
    e['renderer'].update(SubImageSize='(X=8,Y=8)', bSubImageBlend='False', Alignment='VelocityAligned', PivotInUVSpace='(X=0.5,Y=0.97)')
    return e


def wall(name, deg, z, wide, w, h, rate):
    """Flames on the shell at an angle (0 = front) and height; the box is flat along the wall where the wall runs along an axis."""
    a, r = math.radians(deg), R + 14.0
    box = (6, wide, 24) if deg % 180 == 0 else (wide, 6, 24) if deg % 90 == 0 else (22, 22, 24)
    return flames(name, (math.cos(a) * r, math.sin(a) * r, z), box, w, h, rate)


def once(name, material, count, life, size, low, high, alpha, grow, start, speed, drag, box=None, place=(0, 0, 0), gravity=0.0, push=None, at_time=0.0, sub=2, spin=(-14, 14)):
    """One burst of sprites from a ball (start = radius) blown apart from its middle, or from a box with a push."""
    big = 900 + speed[1] / max(drag, 0.4)
    if not material.endswith('_Spark'):         # a range picks red, green and blue apart from each other: brown smoke would turn green and pink
        low = high = tuple((a + b) / 2 for a, b in zip(low, high))
    e = ab.layer(name, material, rate=1, lifetime=life, size=size, color_low=low + (1.0,), color_high=high + (1.0,), velocity=ab.v3range(*(push or ((0, 0, 0), (0, 0, 0)))),
                 box=box or (10, 10, 10), centre_z=0, alpha_curve=[(0, 0.0), (0.05, alpha), (0.4, alpha * 0.6), (1, 0.0)], size_curve=[(0, 0.55), (0.25, 0.55 + (grow - 0.55) * 0.55), (1, grow)],
                 bounds=((-big, -big, -1500), (big, big, big)), drag=drag, rotation_rate=spin)
    p, m = e['emitter_properties'], e['modules']
    p['EmitterState'] = '(LoopBehavior=Once,LoopDuration=%s)' % ab.frange(at_time + life[1] + 0.3)
    p['SpawnInfos'] = '((Type=Burst,SpawnTime=%s,Amount=(Mode=UniformRange,Min=%d,Max=%d),bEnabled=True))' % (n(at_time), count * 0.85, count)
    m['InitializeParticle']['InitialPositionDistribution'] = at(place)
    if not push:
        m['ShapeLocation'] = {'ShapePrimitive': 'Sphere', 'SphereMin': '0', 'SphereMax': n(start)}
        m['AddVelocity'] = {'VelocityType': 'FromPoint', 'PointOrigin': ab.v3((place[0], place[1], place[2] - start * 0.4)), 'PointVelocityDistribution': ab.frange(*speed), 'CoordinateSpace': 'Local'}
    if gravity:
        m['GravityForce'] = {'bModuleEnabled': 'True'}
        m['AccelerationForce'] = {'bModuleEnabled': 'False'}
    e['renderer']['SubImageSize'] = '(X=%d,Y=%d)' % (sub, sub)
    if sub == 1:
        m['SubUVAnimation'] = {'bModuleEnabled': 'False'}
    return e


def puffs(name, material, amounts, every, life, size, low, high, alpha, grow, box, place, push, start=0.0, drag=0.4):
    """Bursts one after the other (amounts = sprites of each): a cloud that thins out and ends by itself."""
    e = once(name, material, amounts[0], life, size, low, high, alpha, grow, 0, (0, 0), drag, box=box, place=place, push=push)
    p = e['emitter_properties']
    p['EmitterState'] = '(LoopBehavior=Once,LoopDuration=%s)' % ab.frange(start + every * (len(amounts) - 1) + life[1] + 0.3)
    p['SpawnInfos'] = '(' + ','.join('(Type=Burst,SpawnTime=%s,Amount=(Mode=UniformRange,Min=%d,Max=%d),bEnabled=True)' % (n(start + every * i), k, k) for i, k in enumerate(amounts)) + ')'
    return e


def wisp():
    e = ab.layer('Wisp', ATM + 'M_WAR_ATM_Smoulder', rate=2.6, lifetime=(3.0, 4.6), size=(55, 95), color_low=(0.26, 0.22, 0.18, 1.0), color_high=(0.26, 0.22, 0.18, 1.0),
                 velocity=ab.v3range((10, -14, 120), (50, 14, 190)), box=(150, 150, 20), centre_z=430, alpha_curve=[(0, 0.0), (0.12, 0.55), (0.5, 0.35), (1, 0.0)],
                 size_curve=[(0, 0.6), (1, 2.3)], bounds=((-500, -500, 0), (700, 500, 1700)), rotation_rate=(-12, 12))
    return e


def systems(home):
    smoke, black, spark = ATM + 'M_WAR_ATM_Smoulder', ATM + 'M_WAR_ATM_Column', ATM + 'M_WAR_ATM_Spark'
    dust, dark = ((0.54, 0.45, 0.35), (0.76, 0.64, 0.51)), ((0.33, 0.275, 0.215), (0.50, 0.42, 0.33))      # times Living City's ruin smoke grey: grain dust, soot
    base = ab.FOUNTAIN.split('.')[0]

    def system(name, *layers):
        return {'target': home + '/Effects/NS_WAR_Vault_' + name, 'base': base, 'disable': ['Fountain'], 'stateless': list(layers)}
    sparks = lambda name, count, box, up, place=(0, 0, 0): once(name, spark, count, (0.9, 2.4), (7, 15), (6.0, 1.7, 0.30), (9.0, 3.0, 0.60), 1.0, 0.5, 0, (0, 600), 0.6, box=box, place=place,
                                                         push=((-260, -260, up[0]), (260, 260, up[1])), gravity=1.0, sub=1, spin=(0, 0))
    clods = lambda name, count, box, up: once(name, black, count, (1.0, 1.9), (16, 46), (0.9, 0.85, 0.8), (3.0, 2.7, 2.4), 3.0, 0.9, 0, (0, 900), 0.25, box=box, push=((-430, -430, up[0]), (430, 430, up[1])), gravity=1.0)
    return [
        system('FireLow', wall('Front', 0, 215, 250, (120, 190), (210, 330), 7.0), wall('SideA', 50, 330, 0, (90, 140), (160, 260), 3.5), wall('SideB', -50, 300, 0, (90, 140), (160, 260), 3.5)),
        system('FireMid', wall('A', 35, 640, 0, (110, 170), (200, 320), 4.0), wall('B', -28, 560, 0, (110, 170), (200, 320), 4.0), wall('C', 90, 700, 170, (100, 160), (190, 300), 3.5)),
        system('FireHigh', wall('A', 0, 930, 230, (120, 190), (220, 350), 5.5), wall('B', -90, 1000, 190, (110, 170), (200, 320), 4.0), wall('C', -48, 1080, 0, (110, 170), (200, 320), 3.5)),
        system('FireRoof', wall('Front', 0, EAVES - 10, 330, (130, 210), (240, 380), 7.0), wall('SideA', 90, EAVES - 10, 300, (120, 190), (220, 350), 5.0), wall('SideB', -90, EAVES - 10, 300, (120, 190), (220, 350), 5.0),
               flames('Slope', (215, 40, EAVES + 82), (40, 260, 10), (120, 190), (220, 340), 5.0), flames('Top', (90, 0, EAVES + 150), (90, 160, 10), (130, 210), (260, 400), 5.0)),
        system('FireEmber', flames('Mouth', (395, 70, 318), (50, 190, 8), (80, 130), (130, 220), 4.5), flames('Inside', (250, -70, 385), (120, 160, 8), (90, 140), (140, 230), 4.0)),
        system('FireGround', flames('A', (0, 0, 0), (110, 110, 8), (110, 170), (180, 300), 5.0), flames('B', (120, -70, 0), (50, 50, 8), (70, 110), (110, 190), 3.0)),
        system('RoofDust', once('Sink', smoke, 16, (2.6, 4.2), (230, 380), *dark, 1.5, 2.1, 0, (0, 300), 0.5, box=(560, 560, 500), place=(0, 0, 950), push=((-120, -120, -260), (120, 120, -60))),
               once('Lift', smoke, 12, (3.0, 4.8), (240, 380), *dust, 1.3, 2.4, 210, (150, 380), 1.0, place=(60, 0, 1220)),
               once('Soot', black, 7, (2.0, 3.4), (200, 320), (1, 1, 1), (1.4, 1.3, 1.2), 1.4, 2.2, 0, (0, 400), 0.7, box=(300, 300, 150), place=(0, 0, 1250), push=((-60, -60, 180), (90, 90, 420))),
               sparks('Sparks', 90, (520, 520, 200), (120, 760), (0, 0, 1150)), clods('Bits', 34, (520, 520, 120), (-100, 420))),
        system('CollapseSmoke', puffs('Soot', smoke, (4, 5, 5, 4, 4, 3, 3, 2, 2, 1), 0.9, (2.4, 3.9), (110, 180), (0.24, 0.20, 0.155), (0.40, 0.33, 0.255), 1.25, 1.9,
                                      (260, 260, 60), (-30, 0, 430), ((-20, -30, 110), (70, 30, 210)), start=0.9),
               puffs('Black', black, (2, 2, 2, 1, 1), 1.3, (1.8, 3.0), (100, 160), (1, 1, 1), (1.4, 1.3, 1.2), 0.9, 1.8, (200, 200, 40), (-30, 0, 430), ((-20, -30, 150), (70, 30, 260)), start=0.9)),
        system('FireWisp', wisp()),
        system('GroundDust', once('Roll', smoke, 18, (2.4, 4.0), (210, 330), *dark, 1.6, 2.3, 160, (420, 760), 1.7, place=(0, 0, 40)),
               once('Rise', smoke, 12, (3.0, 5.0), (240, 390), *dust, 1.4, 2.4, 0, (0, 620), 1.0, box=(300, 300, 60), place=(0, 0, 80), push=((-110, -110, 160), (110, 110, 620))), clods('Clods', 40, (260, 260, 40), (350, 1050))),
        {'target': home + '/Effects/NS_WAR_Vault_Blast', 'base': AMMO, 'disable': ['Impact'], 'materials': {full(PYRO[k]): full(home + '/Materials/MI_WAR_Vault_Pyro_' + k) for k in PYRO},
         'stateless': [once('Soil', smoke, 9, (1.6, 2.8), (170, 280), *dark, 1.5, 2.2, 90, (260, 520), 1.6, place=(0, 0, 30))]}]


def full(path):
    return path + '.' + path.rsplit('/', 1)[1]


def build(home, out, log):
    lib = unreal.MaterialEditingLibrary
    for k, source in PYRO.items():
        path = home + '/Materials/MI_WAR_Vault_Pyro_' + k
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            assert unreal.EditorAssetLibrary.duplicate_asset(source, path), path
        mi = unreal.load_asset(path)
        assert lib.set_material_instance_vector_parameter_value(mi, 'Smoke Colour', unreal.LinearColor(0.075, 0.068, 0.062, 0.0)) or True
        unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    recipe, made = out + 'vault_fx.json', systems(home)
    json.dump({'systems': made}, open(recipe, 'w'), indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'RTS.ImpactVfx.BuildFromRecipe ' + recipe)
    kind = unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/NET_BerlinAtmosphere')     # pauses beyond 150 m; shared, read only
    for s in made:
        system = unreal.load_asset(s['target'])
        assert system, s['target']
        if '/NS_WAR_Vault_Fire' in s['target']:
            system.set_editor_property('effect_type', kind)
            unreal.EditorAssetLibrary.save_loaded_asset(system, False)
        log('effect', s['target'].rsplit('/', 1)[1], 'layers', len(s['stateless']))

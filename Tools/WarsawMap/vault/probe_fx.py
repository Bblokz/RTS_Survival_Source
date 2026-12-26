"""Read-only: user parameters and emitters of the effects that the vault copies. Writes probe_fx.json."""
import json
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/'
P = '/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/'
SYS = [P + n for n in ('NS_ParisAtmo_Flames', 'NS_ParisAtmo_Column_Big', 'NS_ParisAtmo_Column_Mid', 'NS_ParisAtmo_Column_Thin', 'NS_ParisAtmo_Smoulder_Heavy',
                       'NS_ParisAtmo_Smoulder_Wisp', 'NS_ParisAtmo_Smoulder_Shell')]
SYS += ['/Game/RTS_Survival/SpecialEffects/Fire/N_RTS_Fire05_DitherAA', '/Game/RTS_Survival/SpecialEffects/Fire/N_RTS_Fire08_DitherAA',
        '/Game/MsvFx_Niagara_Explosion_Pack_01/Prefabs/NS_AmmoExplosion_05', '/Game/BigExplosions/Niagara/NS_Ground_1',
        '/Game/RTS_Survival/ImpactSfxVfx/4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge', '/Game/RTS_Survival/ImpactSfxVfx/5Artillery/Stone/NS_Artillery_StoneImpact',
        '/Game/RTS_Survival/SpecialEffects/ArmyVFX/Niagara/Destroyed/NS_Tank_AmmoFire', '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Large']
R = {}
for p in SYS:
    s = unreal.load_asset(p)
    if not s:
        R[p] = None
        continue
    b = {}
    for k in ('fixed_bounds', 'effect_type', 'warmup_time', 'fixed_tick_delta'):
        try:
            b[k] = str(s.get_editor_property(k))[:200]
        except Exception as e:
            b[k] = 'n/a'
    R[p] = b
AR = unreal.AssetRegistryHelpers.get_asset_registry()
R['paris'] = [str(a.asset_class_path.asset_name) + ' ' + str(a.asset_name) for a in AR.get_assets_by_path(P[:-1], True)]
for folder in ('/Game/RTS_Survival/Sounds/Explosions', '/Game/RTS_Survival/Sounds/CookOff', '/Game/RTS_Survival/Sounds/Settings', '/Game/RTS_Survival/Sounds/Ambience/Berlin'):
    R[folder] = [str(a.asset_class_path.asset_name) + ' ' + str(a.package_name) for a in AR.get_assets_by_path(folder, True) if str(a.asset_class_path.asset_name) != 'SoundWave' or 'Fire' in str(a.asset_name)]
json.dump(R, open(OUT + 'probe_fx.json', 'w'), indent=1)
unreal.log_warning('VAULT_FX DONE')

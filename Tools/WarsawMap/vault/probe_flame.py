"""Read-only: flame and smoke sprite renderers of the effects the vault uses. Writes probe_flame.json."""
import json
import unreal
R = {}
for p in ('/Game/RTS_Survival/SpecialEffects/Fire/N_RTS_Fire05_DitherAA', '/Game/RTS_Survival/ImpactSfxVfx/4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge',
          '/Game/RTS_Survival/ImpactSfxVfx/5Artillery/Stone/NS_Artillery_StoneImpact', '/Game/BigExplosions/Niagara/NS_Ground_1', '/Game/MsvFx_Niagara_Explosion_Pack_01/Prefabs/NS_AmmoExplosion_05'):
    s = unreal.load_asset(p)
    rows = []
    for o in unreal.ObjectIterator(unreal.NiagaraSpriteRendererProperties):
        if o.get_path_name().startswith(p + '.'):
            m = o.get_editor_property('material')
            tex = {}
            if m:
                for n in unreal.MaterialEditingLibrary.get_texture_parameter_names(m) if isinstance(m, unreal.MaterialInterface) else []:
                    t = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(m, n) if isinstance(m, unreal.MaterialInstanceConstant) else None
                    tex[str(n)] = t.get_path_name() if t else None
            rows.append(dict(path=o.get_path_name().split(':')[-1], mat=m.get_path_name() if m else None, blend=str(m.get_base_material().get_editor_property('blend_mode')) if m else None,
                             sub=str(o.get_editor_property('sub_image_size')), pivot=str(o.get_editor_property('pivot_in_uv_space')), tex=tex))
    R[p] = rows
json.dump(R, open('D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/probe_flame.json', 'w'), indent=1)
unreal.log_warning('VAULT_FLAME DONE')

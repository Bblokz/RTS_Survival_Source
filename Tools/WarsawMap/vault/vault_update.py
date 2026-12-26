"""Updates part of the package: vault_update.py textures=Signs_D meshes=SM_WAR_VaultBase blueprints=BP_WAR_Silo,BP_WAR_AmmoDump cleanup
Everything not named stays untouched on disk. Run through update_when_free.sh, which waits until no other editor holds the files."""
import sys
import time

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/vault')
import vault_build as B

want = {a.split('=')[0]: a.split('=')[1].split(',') if '=' in a else [] for a in sys.argv[1:]}
files = (['Materials/MI_WAR_Vault_Earth', 'Materials/M_WAR_Vault', 'Materials/MI_WAR_Vault_Ember', 'Materials/M_WAR_VaultSpill'] if 'materials' in want else []) + ['Textures/T_WAR_Vault_' + n for n in want.get('textures', [])] + ['Meshes/' + n for n in want.get('meshes', [])] + want.get('blueprints', [])
if 'effects' in want:
    files += ['Effects/NS_WAR_Vault_' + n for n in ('FireLow', 'FireMid', 'FireHigh', 'FireRoof', 'FireEmber', 'FireGround', 'FireWisp', 'RoofDust', 'CollapseSmoke', 'GroundDust', 'Blast')]


def held():
    out = []
    for f in files:
        try:
            open('D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/Vault/%s.uasset' % f, 'r+b').close()
        except OSError:
            out.append(f)
    return out


for _ in range(48):                 # at most four minutes of the slot, then update_when_free.sh tries again later
    if not held():
        break
    time.sleep(5)
assert not held(), 'another editor holds %s' % held()
if 'textures' in want:
    B.TEX = {k: v for k, v in B.TEX.items() if k in want['textures']}
    B.textures()
if 'meshes' in want:
    B.meshes(want['meshes'])
if 'materials' in want:
    B.materials()
if 'effects' in want:
    B.effects()
if 'blueprints' in want:
    real = B.blueprint
    B.blueprint = lambda name, parent, values: real(name, parent, values) if name in want['blueprints'] else None
    B.decal_blueprint = lambda *a: None
    B.blueprints()
if 'cleanup' in want:
    B.drop_old_effects()
B.log('UPDATE DONE', want)

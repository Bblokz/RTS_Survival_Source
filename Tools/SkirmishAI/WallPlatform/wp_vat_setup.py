"""Creates the NomadicDeploy work dirs of the wall gun platforms (BXP mode): Saved/NomadicDeploy/BxpWallPlatform_<X>/
with config.json (guns from wp_bxp_mesh.py's json for the gun cover smoke) and a choreo.py that runs the shared
wp_choreo.py. After vat_animate.py: python wp_vat_setup.py bursts  -> merges choreo_bursts.json into extra_bursts.
   python wp_vat_setup.py [setup|bursts] [A,B,...]"""
import json
import os
import sys

SAVED = 'D:/UE5Projects/RTS_Survival/Saved'
BXP_JSON = SAVED + '/SkirmishAI/WallPlatform/bxp/SM_RusWallPlatform_%s.json'
ROOT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusWallPlatform'
CHOREO = 'D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishAI/WallPlatform/wp_choreo.py'


def work(d):
    return SAVED + '/NomadicDeploy/BxpWallPlatform_' + d


def setup(d):
    info = json.load(open(BXP_JSON % d))
    w = work(d)
    os.makedirs(w, exist_ok=True)
    cfg = {
        'mode': 'bxp',
        'building': 'BxpWallPlatform_' + d,
        'source_mesh': ROOT + '/Meshes/SM_RusWallPlatform_' + d,
        'bxp_bp': ROOT + '/Rus_BXP_WallPlatform_' + d,
        'host_socket': '',
        'construction_seconds': 30,
        'pack_up_seconds': 10.0,
        'truck_materials': [],
        'truck_box_lo': [0, 0, 0],
        'truck_box_hi': [0, 0, 0],
        'truck_centre': [0.0, 0.0, 0.0],
        'truck_bed': [0.0, 0.0, 0.0],
        'drop_extra_uvs': False,
        'extra_bursts': [],
        'smoke_screen': {'waves': [], 'min_size_factor': 0.25},
        'bounds_scale': 2.0,
        'wp_guns': info['guns'],
    }
    json.dump(cfg, open(w + '/config.json', 'w'), indent=1)
    open(w + '/choreo.py', 'w').write(
        '# Wall gun platform %s: the shared choreography (Source/Tools/SkirmishAI/WallPlatform/wp_choreo.py).\n'
        'exec(open(%r, encoding="utf-8").read(), globals())\n' % (d, CHOREO))
    print('setup', w)


def bursts(d):
    w = work(d)
    cfg = json.load(open(w + '/config.json'))
    cfg['extra_bursts'] = [{k: v for k, v in b.items() if k != 'frame'}
                           for b in json.load(open(w + '/choreo_bursts.json'))]
    json.dump(cfg, open(w + '/config.json', 'w'), indent=1)
    print('bursts', d, len(cfg['extra_bursts']))


if __name__ == '__main__':
    step = sys.argv[1] if len(sys.argv) > 1 else 'setup'
    ids = sys.argv[2].split(',') if len(sys.argv) > 2 else list('ABCDE')
    for d in ids:
        (setup if step == 'setup' else bursts)(d)

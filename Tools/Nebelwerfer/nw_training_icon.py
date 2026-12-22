"""Training menu entry of the Nebelwerfer: icon texture + brush (Saved/Nebelwerfer/icon/T_Ger_TeamWeapon_Nebelwerfer.png, from
UnitPortraits/run_capture.sh + crop_portraits.py) and the DT_TrainingOptions row. Reuses the table code of
UnitPortraits/import_training_icons_1222.py, which keeps every other row byte-equal and verifies before saving."""
import runpy
import sys
from pathlib import Path
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403

source = Path(PROJECT + 'Source/Tools/UnitPortraits/import_training_icons_1222.py').read_text(encoding='utf-8')
module = {'__name__': 'training_icons', '__file__': 'import_training_icons_1222.py'}
exec(compile(source, 'import_training_icons_1222.py', 'exec'), module)
module['ICON_DIR'] = Path(PROJECT + 'Saved/Nebelwerfer/icon')
module['ROWS'] = {
    'Train_Squad_Ger_Nebelwerfer': (
        'Squads', 'T_Ger_TeamWeapon_Nebelwerfer', 'Nebelwerfer 41',
        'A towed launcher that howls <Text_Armor>six 150mm rockets</> onto a wide area. '
        'Its two loaders need <Text_Bad>18 seconds</> to refill the tubes.')}
try:
    module['main']()
    table = unreal.load_asset(module['TABLE'])
    log('row', module['snapshot'](table)['train_squad_ger_nebelwerfer'])
except Exception as error:
    fail('training row', error)
finish('ICON')

"""Proposed crew-escape size class per ETankSubtype / nomadic truck (VehicleCrewEscape.md table) and enum parsing."""
import re

ENUM_HEADER = 'D:/UE5Projects/RTS_Survival/Source/RTS_Survival/Units/Enums/Enum_UnitType.h'

VERY_SMALL = {
    'Tank_Sdkfz251', 'Tank_Sdkfz250', 'Tank_Sdkfz250_37mm', 'Tank_Sdkfz251_PZIV', 'Tank_Sdkfz251_22',
    'Tank_Sdkfz251_Mortar', 'Tank_Sdkfz251_Transport', 'Tank_Puma', 'Tank_FlamePuma', 'Tank_Panzerwerfer',
    'Tank_Sdkfz_231', 'Tank_Sdkfz_232_3', 'Tank_Sdkfz9_37mm', 'Tank_Keubel', 'Tank_Kettenkrad', 'Tank_Ba12',
    'Tank_Ba14', 'Tank_ZilAmmo', 'Tank_ZilFuel', 'Tank_SovietTanker', 'Tank_MS1', 'Tank_Sdkfz_7_Flakvierling',
    'Tank_Sdkfz_221', 'Tank_BM13', 'Tank_BTR152A', 'Tank_GAZMM_72K', 'Tank_OpelSupplyTruck',
    'Tank_ZiS42', 'Tank_ZiS42_AA', 'Tank_M3_Halftrack', 'Tank_SU_57', 'Tank_M17',
}
LIGHT = {
    'Tank_PzJager', 'Tank_PzJagerLaser', 'Tank_PzI_Harvester', 'Tank_PzI_Scout', 'Tank_PzI_15cm', 'Tank_Pz38t',
    'Tank_Pz38t_R', 'Tank_Pz38t_RailGun', 'Tank_PzII_F', 'Tank_PZII_Flame', 'Tank_Sdkfz_140', 'Tank_BT7',
    'Tank_T26', 'Tank_BT7_4', 'Tank_T70', 'Tank_T70F', 'Tank_SU_76', 'Tank_PzII_Luchs', 'Tank_Wespe',
}
MEDIUM = {
    'Tank_PanzerIv', 'Tank_PzIII_J', 'Tank_PzIII_AA', 'Tank_PzIII_FLamm', 'Tank_PzIII_J_Commander', 'Tank_PzIII_M',
    'Tank_PzIV_F1', 'Tank_PzIV_F1_Commander', 'Tank_PzIV_G', 'Tank_PzIV_H', 'Tank_PZIV_Rockets', 'Tank_Stug',
    'Tank_Marder', 'Tank_PzIV_70', 'Tank_Brumbar', 'Tank_Hetzer', 'Tank_Jaguar', 'Tank_T34_85', 'Tank_T34_100',
    'Tank_T34_76', 'Tank_T34_AA', 'Tank_T34_76_L', 'Tank_T34E', 'Tank_SU_85', 'Tank_SU_85_L', 'Tank_SU_100',
    'Tank_SU_122', 'Tank_T44_100L', 'Tank_T34_Harvester', 'Tank_T44_155', 'Tank_PzIV_Harvester',
}
HEAVY = {
    'Tank_PantherD', 'Tank_PantherG', 'Tank_PanzerV_III', 'Tank_PanzerV_IV', 'Tank_PantherII', 'Tank_KeugelT38',
    'Tank_JagdPanther', 'Tank_Tiger', 'Tank_TigerH1', 'Tank_TigerRail', 'Tank_KingTiger', 'Tank_Tiger105',
    'Tank_E25', 'Tank_E50', 'Tank_KV_1', 'Tank_KV_1E', 'Tank_KV_1_Arc', 'Tank_IS_1', 'Tank_KV_IS', 'Tank_IS_2',
    'Tank_IS_3', 'Tank_IS_3_Flame', 'Tank_IS6',
}
SPECIAL_HEAVY = {
    'Tank_SturmTiger', 'Tank_JagdTiger', 'Tank_Maus', 'Tank_E100', 'Tank_E75', 'Tank_KV_2', 'Tank_KV3', 'Tank_KV_5',
    'Tank_T35', 'Tank_T28', 'Tank_T28F', 'Tank_SMK', 'Tank_SU_152', 'Tank_ISU_152', 'Tank_ISU_130',
}
NONE = {'Tank_FuelTrain', 'Tank_LightTrain', 'Tank_MediumTrain', 'Tank_HeavyTrain', 'Tank_None'}

# Judgement calls worth a second look (game category vs. the doc's examples).
NOTES = {
    'Tank_E25': 'small casemate TD; game lists it Heavy, kept Heavy (could be Medium)',
    'Tank_T28F': 'T-28 variant: Special heavy like the T-28 (doc lists T-28)',
    'Tank_Marder': 'open-top TD; game lists it Medium',
    'Tank_Panzerwerfer': 'half-track rocket launcher, Very small like the Sd.Kfz. 251 family',
    'Tank_Sdkfz_140': 'Flakpanzer 38(t), Light like the Pz 38(t)',
}


def size_class(subtype_name, kind='tank'):
    if kind == 'nomadic':
        return 'VerySmall'
    for name, members in (('VerySmall', VERY_SMALL), ('Light', LIGHT), ('Medium', MEDIUM), ('Heavy', HEAVY),
                          ('SpecialHeavy', SPECIAL_HEAVY), ('None', NONE)):
        if subtype_name in members:
            return name
    return 'UNCLASSIFIED'


def parse_enum(enum_name):
    text = open(ENUM_HEADER, encoding='utf-8-sig').read()
    body = re.search(r'enum class %s\s*:\s*uint8\s*\{(.*?)\};' % enum_name, text, re.S).group(1)
    body = re.sub(r'//[^\n]*', '', body)
    names = re.findall(r'^\s*(\w+)\s+UMETA', body, re.M)
    return names

"""Three placard icon options per German nomadic building, engraved on the deployed building portrait (not the
truck), for the owner to pick from. Same engraving as placard_portraits.py: left corner = what the building is
(category colour), right corner = what it makes or provides (signal / unit class colour).

Usage: python nomadic_icon_options.py [--out <folder>]
Writes <out>/<Building>_<A|B|C>.png and <out>/nomadic_icon_options_sheet.png (current truck portrait + A/B/C).
"""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import icon_backgrounds as ib  # noqa: E402
from placard_portraits import engrave  # noqa: E402

TRUCKS = Path("D:/UE_Assets/Icons/TrainingUI/GerTrucks")
BUILDINGS = TRUCKS / "WithoutIcon"
DEFAULT_OUT = Path("D:/UE_Assets/Icons/TrainingUI/Placard/NomadicOptions")

# Category colours of the left plate: command panzergrau, economy sand, tech olive; factories take the colour of
# the vehicle class they build (light sand, medium olive, heavy panzergrau), as on the unit portraits.
# (building, current truck portrait, building portrait, {option: (left spec, right spec, one-line reading)})
OPTIONS = [
    ("HQ", "T_Ger_HQTruck.png", "T_Ger_HQ.png", {
        "A": ("T_HQ_Icon@panzergrau", "-", "Headquarters"),
        "B": ("T_HQ_Icon@panzergrau", "T_EngineerClass_Icon_V2", "Headquarters | builds the base"),
        "C": ("T_HQ_Icon@panzergrau", "T_MetalStorageClass_Icon_V2", "Headquarters | resource drop-off"),
    }),
    ("Refinery", "T_Ger_RefineryTruck.png", "T_Ger_Refinery.png", {
        "A": ("T_RadixiteStorageClass_Icon_V2@sand", "-", "Radixite economy"),
        "B": ("T_RadixiteStorageClass_Icon_V2@sand", "T_RadiationClass_Icon", "Radixite | hazardous processing"),
        "C": ("T_RadixiteStorageClass_Icon_V2_CrystalsOnly@hazard yellow", "-", "Raw Radixite crystals"),
    }),
    ("MetalVault", "T_Ger_MetalDepot_Truck.png", "T_Ger_MetalDepot.png", {
        "A": ("T_MetalStorageClass_Icon_V2@sand", "-", "Metal storage"),
        "B": ("T_MetalStorageClass_Icon_V2@sand", "T_RepairAuraClass_V2", "Metal | vehicle parts"),
        "C": ("T_HQ_Icon@sand", "T_MetalStorageClass_Icon_V2", "Depot building | metal"),
    }),
    ("GammaFacility", "T_Ger_GammaTruck.png", "T_Ger_GammaBuilding.png", {
        "A": ("T_EnergyBuilidngClass_Icon_V2@sand", "-", "Energy supply"),
        "B": ("T_Solar_Icon_V2@sand", "-", "Power plant (panels)"),
        "C": ("T_EnergyBuilidngClass_Icon_V2@sand", "T_RadiationClass_Icon", "Energy | gamma radiation"),
    }),
    ("LightSteelForge", "T_Ger_ForgeTruck.png", "T_Ger_ForgeBuilding.png", {
        "A": ("T_LightFactory_Icon_V3@sand", "-", "Light vehicle factory"),
        "B": ("T_LightFactory_Icon_V3@sand", "T_LightTankClass_Icon_V2", "Factory | light tanks"),
        "C": ("T_LightFactory_Icon_V3@sand", "T_TankDestroyerClass_Icon", "Factory | tank hunters"),
    }),
    ("Barracks", "T_Ger_BarracksTruck.png", "T_Ger_BarracksBuilding.png", {
        "A": ("T_BarracksIcon@olive", "-", "Barracks"),
        "B": ("T_BarracksIcon@olive", "T_AssaultClass_Icon_V3", "Barracks | infantry"),
        "C": ("-", "T_BarracksIcon_NoHouse@amber", "Infantry (role only)"),
    }),
    ("MechanizedDepot", "T_Ger_MechanizedDepotTruck.png", "T_Ger_MechanizedDepotBuilding.png", {
        "A": ("T_ArmoredCar_Icon", "-", "Armoured cars"),
        "B": ("T_LightFactory_Icon_V3@sand", "T_ArmoredCar_Icon", "Factory | armoured cars"),
        "C": ("T_ArmoredCar_Icon", "T_TankDestroyerClass_Icon", "Armoured cars | anti-tank guns"),
    }),
    ("Armory", "T_Ger_ArmoryTruck.png", "T_Ger_ArmoryBuilding.png", {
        "A": ("T_ResearchBuilding@olive", "-", "Tech building"),
        "B": ("T_Tier2InfantryBuildingClass_Icon_V2@olive", "-", "Tier II infantry tech"),
        "C": ("T_ResearchBuilding@olive", "T_AutoCannon_Class_V2", "Tech | weapons and ammunition"),
    }),
    ("CommunicationCenter", "T_Ger_Tier2_Truck.png", "T_Ger_Tier2.png", {
        "A": ("T_RangeProviderClass_ICon_V2@olive", "-", "Spotting / intel"),
        "B": ("T_Tier2BuildingClass_Icon_V2@olive", "-", "Unlocks tier II"),
        "C": ("T_Tier2BuildingClass_Icon_V2@olive", "T_RangeProviderClass_ICon_V2", "Tier II | spotting"),
    }),
    ("MedTankFactory", "T_Ger_MediumFactory_Truck.png", "T_Ger_MediumFactory.png", {
        "A": ("T_MediumFactory_Icon_V3@olive", "-", "Medium tank factory"),
        "B": ("T_MediumFactory_Icon_V3@olive", "T_MediumTankClass_Icon_V2", "Factory | medium tanks"),
        "C": ("T_MediumTankClass_Icon_V2", "T_ArtilleryClass_Icon_V3", "Medium tanks | assault guns"),
    }),
    ("Airbase", "T_Ger_AircraftBuilding_Truck.png", "T_Ger_AircraftBuilding.png", {
        "A": ("T_AircraftBuilding_Icon@olive", "-", "Airfield"),
        "B": ("T_AircraftBuilding_Icon@olive", "T_CASAircraftClass_Icon_V3_Clean", "Airfield | ground attack"),
        "C": ("T_CASAircraftClass_Icon_V3_Clean@olive", "T_BombAircraftClass_Icon_V2", "Aircraft | bombers"),
    }),
    ("ExperimentalUnitsFactory", "T_Ger_ExperimentalTruck.png", "T_Ger_ExperimentalBuilding.png", {
        "A": ("T_HeavyFactory_Icon_V3@panzergrau", "-", "Heavy tank factory"),
        "B": ("T_HeavyFactory_Icon_V3@panzergrau", "T_SuperHeavyTankClass_Icon", "Factory | super heavies"),
        "C": ("T_Tier3BuildingClass_Icon_V2@panzergrau", "T_HeavyTankClass_Icon_V2", "Tier III | heavy tanks"),
    }),
]


def square(picture):
    """Two building renders are not square (HQ 256x226, depot 256x237): pad on top with the top row's colours."""
    if picture.height >= picture.width:
        return picture
    canvas = Image.new("RGBA", (picture.width, picture.width))
    top_row = picture.crop((0, 0, picture.width, 1)).resize((picture.width, picture.width - picture.height))
    canvas.paste(top_row, (0, 0))
    canvas.paste(picture, (0, picture.width - picture.height))
    return canvas


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    cell, label_h, name_w = 236, 40, 150
    sheet = Image.new("RGB", (name_w + 4 * (cell + 8), len(OPTIONS) * (cell + label_h) + 40), (22, 23, 25))
    draw = ImageDraw.Draw(sheet)
    for column, title in enumerate(("Now (truck)", "A", "B", "C")):
        draw.text((name_w + column * (cell + 8) + 6, 8), title, fill=(235, 232, 220), font=ib.font(22))
    for row, (building, truck, portrait, options) in enumerate(OPTIONS):
        y = 40 + row * (cell + label_h)
        draw.text((8, y + cell // 2 - 10), building, fill=(235, 232, 220), font=ib.font(15))
        clean = square(Image.open(BUILDINGS / portrait).convert("RGBA"))
        clean_path = args.out / f"_clean_{building}.png"
        clean.save(clean_path)
        pictures = [("current", Image.open(TRUCKS / truck).convert("RGB"), "")]
        for option, (left, right, reading) in options.items():
            picture = engrave(f"Nomadic_{building}_{option}", str(clean_path), left, right)
            picture.save(args.out / f"{building}_{option}.png")
            pictures.append((option, picture, reading))
        for column, (_, picture, reading) in enumerate(pictures):
            x = name_w + column * (cell + 8)
            sheet.paste(picture.resize((cell, cell), Image.LANCZOS), (x, y))
            draw.text((x + 2, y + cell + 4), reading, fill=(170, 168, 160), font=ib.font(13))
    sheet_path = args.out / "nomadic_icon_options_sheet.png"
    sheet.save(sheet_path)
    print(sheet_path)


if __name__ == "__main__":
    main()

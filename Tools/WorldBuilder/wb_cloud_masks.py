"""The cloud pictures of the light function with masks: six textures of the game made into even greyscale tiles.

Every grey value covers the same share of a tile, so a cover of 30 % shades 30 % of the ground with every mask. The game's
own textures stay as they are; these are copies in Content/RTS_Survival/WorldBuilder/Materials/Clouds.
  1 in the throwaway editor: python wb_cmd.py -c "<path> import wb_cloud_masks; wb_cloud_masks.export()"
  2 outside of it:           python wb_cloud_masks.py        (writes cloud_masks/*.png)
  3 in the editor again:     python wb_cmd.py -c "<path> import wb_cloud_masks; wb_cloud_masks.build()"
<path> = import sys; sys.path.insert(0, 'D:/UE5Projects/RTS_WorldBuilder/Source/Tools/WorldBuilder'); 
"""
import os

ROOT = "D:/UE5Projects/RTS_WorldBuilder/"
RAW = ROOT + "Saved/WorldBuilder/cloud_masks/"
PICTURES = ROOT + "Source/Tools/WorldBuilder/cloud_masks/"
FOLDER = "/Game/RTS_Survival/WorldBuilder/Materials/Clouds"
SIZE = 512
EFFECTS = "/Game/RTS_Survival/SpecialEffects/"
# Name in EWorldBuilderCloudMask: texture of the game, and how much of its fine grain is smoothed away (pixels of 512).
MASKS = {"Broad": (EFFECTS + "ArmyVFX/Textures/T_Cloud_1", 3.0),
         "Puffy": (EFFECTS + "AdvancedMagicFX13/Textures/T_ky_noise6", 3.0),
         "Patchy": ("/Game/RTS_Survival/Materials/RusRadixite/T_Noise56", 5.0),
         "Smoky": (EFFECTS + "sA_Megapack_v1/sA_PickupSet_1/Materials/Textures/T_NoiseFurry", 2.5),
         "Wispy": (EFFECTS + "Smoke/SmokeVol1/Textures/T_Noise1", 4.5),
         "Veined": ("/Game/RTS_Survival/Textures/Noise/T_RTS_PackedNoise", 3.5)}


def texture_name(mask):
    return "T_WB_CloudMask_" + mask


def export():
    import unreal
    os.makedirs(RAW, exist_ok=True)
    for mask, (path, _) in MASKS.items():
        task = unreal.AssetExportTask()
        task.object = unreal.load_asset(path)
        task.filename = RAW + mask + ".tga"
        task.automated = True
        task.prompt = False
        task.replace_identical = True
        print(mask, unreal.Exporter.run_asset_export_task(task))


def make_pictures():
    import numpy
    from PIL import Image
    for mask, (_, blur) in MASKS.items():
        source = numpy.asarray(Image.open(RAW + mask + ".tga").convert("RGB"), dtype=numpy.float64)[..., 0]
        scale = source.shape[0] // SIZE
        if scale > 1:
            source = source.reshape(SIZE, scale, SIZE, scale).mean(axis=(1, 3))
        elif source.shape[0] < SIZE:
            source = source.repeat(SIZE // source.shape[0], 0).repeat(SIZE // source.shape[0], 1)
        # Blurred in the frequencies, which goes on over the sides of the tile.
        waves = numpy.fft.fftfreq(SIZE)
        fall = numpy.exp(-2.0 * (numpy.pi * blur) ** 2 * (waves[:, None] ** 2 + waves[None, :] ** 2))
        smooth = numpy.real(numpy.fft.ifft2(numpy.fft.fft2(source) * fall))
        ranks = numpy.empty(SIZE * SIZE)
        ranks[numpy.argsort(smooth, axis=None)] = numpy.linspace(0.0, 255.0, SIZE * SIZE)
        Image.fromarray(ranks.reshape(SIZE, SIZE).round().astype(numpy.uint8), "L").convert("RGB").save(PICTURES + mask + ".png")
        print(mask, "written")


def build():
    import unreal
    for mask in MASKS:
        task = unreal.AssetImportTask()
        task.filename = PICTURES + mask + ".png"
        task.destination_path = FOLDER
        task.destination_name = texture_name(mask)
        task.automated = True
        task.replace_existing = True
        task.save = False
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = unreal.load_asset("%s/%s" % (FOLDER, texture_name(mask)))
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        # A texture that only a light function uses gets no share of the streaming pool.
        texture.set_editor_property("never_stream", True)
        print(mask, unreal.EditorAssetLibrary.save_loaded_asset(texture, False))


if __name__ == "__main__":
    make_pictures()

"""Creates the co-op lobby level /Game/RTS_Survival/Maps/COOP/Coop_Lobby (git-ignored folder): an empty level whose
game mode is RTSCoopLobbyGameMode, with two player starts. The lobby screen itself is UW_CoopLobby (C++).

  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/lobby/build_lobby_map.py -unattended -nullrhi
      -DisablePlugins=Fab,BpGeneratorUltimate
"""
import unreal

LEVEL = "/Game/RTS_Survival/Maps/COOP/Coop_Lobby"


def log(message):
    unreal.log_warning("RTS_COOP_LOBBY_MAP " + str(message))


def build():
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL):
        log("exists already; nothing to do")
        return
    mode = unreal.load_class(None, "/Script/RTS_Survival.RTSCoopLobbyGameMode")
    if mode is None:
        log("FAILED: no RTSCoopLobbyGameMode in this editor build")
        return
    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    world.get_world_settings().set_editor_property("default_game_mode", mode)
    for index, y in enumerate((-100.0, 100.0), 1):
        start = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0.0, y, 100.0))
        start.set_actor_label("CoopLobbyStart_%d" % index)
    log("saved=%s" % unreal.EditorLoadingAndSavingUtils.save_map(world, LEVEL))
    world = unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart)
    log("read back: mode=%s starts=%d" % (
        world.get_world_settings().get_editor_property("default_game_mode").get_name(), len(actors)))


build()

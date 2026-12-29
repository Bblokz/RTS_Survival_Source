import sys, traceback
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Saved/CobbleDepth")
try:
    import edge_check_main
except Exception:
    unreal.log_error("RENDER FAILED\n" + traceback.format_exc())
    unreal.SystemLibrary.quit_editor()

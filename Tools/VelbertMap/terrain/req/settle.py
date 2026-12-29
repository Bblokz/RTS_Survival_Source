# Meshes that are still compiling have no collision for the navmesh yet. Finish them; the ticks until the next request register them.
_m = unreal.SystemLibrary.execute_console_command(pc.world(), "Editor.AsyncAssetCompilationFinishAll")
print("asset compilation finished")

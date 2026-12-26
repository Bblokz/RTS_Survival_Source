# after load.py: the nav table, the steps and the grid of the saved map. Saves nothing.
pc.rebuild_navigation()
warsaw_nav_check.run(os.environ.get("WARSAW_TAG", "r2") if "os" in globals() else "r2")
warsaw_nav_check.grid("r2")

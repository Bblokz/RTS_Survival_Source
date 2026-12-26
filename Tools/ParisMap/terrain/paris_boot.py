"""Starts the command loop and runs the request file named in PARIS_BOOT at once, before the first viewport tick.
Without graphics, spawning an actor after that tick crashes (hit test of a viewport without a size)."""
import os
import shutil
exec(compile(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/paris_editor_server.py").read(), "paris_editor_server.py", "exec"))
shutil.copy(os.environ["PARIS_BOOT"], os.path.join(CMD_DIR, "req_00boot.py"))
_tick(0.0)

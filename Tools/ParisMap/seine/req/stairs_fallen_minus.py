# After open_saved.py: real squads that stand on the bed beside every stair must find the way up
import importlib, paris_play, stairs_play
importlib.reload(paris_play); importlib.reload(stairs_play)
_defer = stairs_play.start(turns="fallen minus")

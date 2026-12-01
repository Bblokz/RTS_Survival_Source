"""Runs Breach/fence_breach_setup.py for the four PostApo fences only (commandlet: no map loaded, so placed
instances keep following the Blueprint defaults)."""
ns = {'__name__': 'fence_breach_library'}
exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/Breach/fence_breach_setup.py').read(), ns)
ns['configure_fence'](only=['PostApo'])

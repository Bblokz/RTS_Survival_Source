"""Runs Breach/fence_breach_setup.py for the PostApo fences and the Military walls (commandlet, no map loaded)."""
ns = {'__name__': 'fence_breach_library'}
exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/Breach/fence_breach_setup.py').read(), ns)
ns['configure_fence'](only=['PostApo', 'Military_ConcreteFence'])

"""The clips of 26 Dec (spine_clips.py beside the models in Blender's folder), read without Blender: spine_lib wants its sculpting tools, the clips do not."""
import sys
import types

import numpy as np

SOURCE = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisDeathSpines/"


def _smoothstep(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class _Nothing:
    pass


if "organism_lib" not in sys.modules:
    _lib = types.ModuleType("organism_lib")
    _lib.smoothstep, _lib.Noise, _lib.Body = _smoothstep, _Nothing, _Nothing
    sys.modules["organism_lib"] = _lib
sys.dont_write_bytecode = True
sys.path.insert(0, SOURCE)
import spine_clips as clips  # noqa: E402
import spine_rig as rig  # noqa: E402

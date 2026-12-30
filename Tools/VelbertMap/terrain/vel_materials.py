"""Both material scripts in one commandlet (one queue slot): the ground, then haze and sky."""
import os
import sys
HERE = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/")
sys.path.insert(0, HERE)
import vel_ground_material  # noqa: E402
vel_ground_material.main()
import vel_scrap_material  # noqa: E402
vel_scrap_material.build()
import vel_plates_ue  # noqa: E402
vel_plates_ue.build()
if os.environ.get("VELBERT_HAZE"):                       # only when haze or sky change: other people's games hold these files
    exec(open(HERE + "/vel_haze_material.py", encoding="utf-8").read())

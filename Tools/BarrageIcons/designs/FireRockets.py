"""Fire rockets (T_AB_FireRockets / T_AB_CancelFireRockets): three big rockets with a red band in a stacked salvo
flying right, flame plumes behind. Layout in rocket_salvo.py."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rocket_salvo as RS
L = RS.L


def build():
    SR = RS.SR
    SR.mats()
    RS.salvo([(-0.25, 0.85, 1.0, 1.2), (0.05, -0.85, 1.05, 1.2), (0.25, 0.0, 1.6, 1.3)], band_mat=L.MATS["red"])
    return L.default_camera()


L.run("FireRockets", build)

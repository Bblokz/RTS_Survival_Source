"""Fire small rockets (T_AB_FireRockets_Small / T_ActionUI_CancelJagdpantherRockets): four smaller rockets with the
yellow HE band, staggered salvo flying right. Layout in rocket_salvo.py."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rocket_salvo as RS
L = RS.L


def build():
    RS.SR.mats()
    RS.salvo([(-0.3, 1.05, 0.9, 0.9), (0.2, 0.35, 1.1, 0.9), (-0.2, -0.35, 1.1, 0.9), (0.3, -1.05, 1.0, 0.9)])
    return L.default_camera()


L.run("FireRockets_Small", build)

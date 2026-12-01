"""Riskiest-first proof for the church POI (dry-run copy only, never saved): the Gruftweg infantry-only tunnel.

Sent through npoi_cmd.py into a freshly loaded Ger_Berlin with the Church kit imported. Does only the clearing, the
trench cut, and the church shell + tunnel roof + crypt (church_place steps 1-4), rebuilds nav, then runs the "tunnel"
and "nave" sections of church_check. The graveyard and the garrison are not spawned here.
"""
import importlib
import sys

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/church")
import church_lib as L  # noqa: E402
import church_place as P  # noqa: E402

importlib.reload(L)
importlib.reload(P)

_report = {"cleared_own": P.clear_own()}
P.clear(_report)
P.land(_report)
P.church(_report)
print({k: v for k, v in _report.items() if k != "cleared"}, {k: v for k, v in _report["cleared"].items()
                                                               if k != "actor_labels"})


def _then():
    import church_check as C
    importlib.reload(C)
    C.check(("tunnel", "nave"))


_defer = L.rebuild_nav_defer(_then)

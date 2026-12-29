"""Links the soundscape spots whose host can die to that host, for URTSHostBoundSpotSubsystem
(Source/RTS_Survival/Audio/Ambience/RTSHostBoundSpotSubsystem.h): the host gets the tag SpotHost_<host label>, every
actor of the spot gets SpotOf_<host label>. When the host dies the spot fades out and is removed.
Run in the throwaway editor's loop with Ger_Berlin or Coop_Berlin open, after sc_place.py (python sc_cmd.py sc_link_hosts.py).
Re-runnable: old SpotHost_ / SpotOf_ tags on these actors are replaced. The list is in sc_links.py.
Does NOT save; sc_save.py does, and only with all links in place."""
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape")
import sc_links

EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _retag(actor, prefix, tag):
    tags = [t for t in actor.tags if not str(t).startswith(prefix)]
    tags.append(unreal.Name(tag))
    actor.modify()
    actor.tags = tags


def link_hosts():
    by_label = {a.get_actor_label(): a for a in EAS.get_all_level_actors()}
    missing = [l for host, spots in sc_links.ROUND_1.items() for l in [host] + spots if l not in by_label]
    if missing:
        raise RuntimeError("not on this map: %s" % missing)
    for host, spots in sc_links.ROUND_1.items():
        _retag(by_label[host], sc_links.HOST, sc_links.HOST + host)
        for spot in spots:
            _retag(by_label[spot], sc_links.SPOT, sc_links.SPOT + host)
        print("%-16s %s  <- %s" % (host, [str(t) for t in by_label[host].tags], ", ".join(spots)))
    print("link problems left:", sc_links.problems(by_label.values()))


link_hosts()

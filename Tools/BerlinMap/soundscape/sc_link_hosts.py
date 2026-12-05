"""Links the soundscape spots whose host can die to that host, for URTSHostBoundSpotSubsystem
(Source/RTS_Survival/Audio/Ambience/RTSHostBoundSpotSubsystem.h): the host gets the tag SpotHost_<host label>, every
actor of the spot gets SpotOf_<host label>. When the host dies the spot fades out and is removed.
Run in the throwaway editor's loop with Ger_Berlin open, after sc_place.py (python sc_cmd.py sc_link_hosts.py).
Re-runnable: old SpotHost_ / SpotOf_ tags on these actors are replaced. Does NOT save; sc_save.py does."""
import unreal

# spot actor labels -> label of the host whose death ends them
DIES_WITH = {
    "BER_Power_Bay_1": ["SND_PowerArc", "SND_PowerArc_FX"],   # destructible transformer bay
    "CHU_Tower": ["SND_BellSway"],                            # church tower (wall holes, health)
    "BER_AlexBus": ["SND_BusFire"],                           # scavengeable bus under the atmosphere fire
}

EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _retag(actor, prefix, tag):
    tags = [t for t in actor.tags if not str(t).startswith(prefix)]
    tags.append(unreal.Name(tag))
    actor.tags = tags


def link_hosts():
    by_label = {a.get_actor_label(): a for a in EAS.get_all_level_actors()}
    linked = 0
    for host_label, spot_labels in DIES_WITH.items():
        host = by_label.get(host_label)
        if host is None:
            print("FAIL host %s missing" % host_label)
            continue
        host.modify()
        _retag(host, "SpotHost_", "SpotHost_" + host_label)
        for spot_label in spot_labels:
            spot = by_label.get(spot_label)
            if spot is None:
                print("FAIL spot %s missing" % spot_label)
                continue
            spot.modify()
            _retag(spot, "SpotOf_", "SpotOf_" + host_label)
            linked += 1
        print("OK   %-16s %s  <- %s" % (host_label, [str(t) for t in host.tags], ", ".join(spot_labels)))
    print("linked %d spot actors to %d hosts" % (linked, len(DIES_WITH)))


link_hosts()

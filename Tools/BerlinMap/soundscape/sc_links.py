"""Which Berlin soundscape spots end with which host, and what is wrong with the links of an open map.
Shared by sc_link_hosts.py, sc_check_links.py and sc_host_death_test.py. The game reads the tags (URTSHostBoundSpotSubsystem)."""
import re

HOST, SPOT = "SpotHost_", "SpotOf_"
MAPS = ("/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin", "/Game/RTS_Survival/Maps/COOP/Coop_Berlin")
# Round 1: label of the host whose death ends them -> spot actor labels
ROUND_1 = {
    "BER_Power_Bay_1": ["SND_PowerArc", "SND_PowerArc_FX"],   # destructible transformer bay
    "CHU_Tower": ["SND_BellSway"],                            # church tower (wall holes, health)
    "BER_AlexBus": ["SND_BusFire"],                           # scavengeable bus under the atmosphere fire
}
# Round 2 (sc2_place.py sets these)
ROUND_2 = {
    "RY_Target_SwitchTower": ["SND_SwitchTower"],
    "POI_BrandenburgGateRuin": ["SND_GateWind"],
    "ACT_Rus_Building_AirControlTower": ["SND_TowerChatter"],
}
TREES = 13
TREE_SPOT = re.compile(r"^SND_RadTree_\d+$")


def keys(actor, prefix):
    return [str(t)[len(prefix):] for t in actor.tags if str(t).startswith(prefix)]


def pairs(actors):
    """(host key -> labels of its hosts, host key -> labels of its spots)"""
    hosts, spots = {}, {}
    for actor in actors:
        for found, prefix in ((hosts, HOST), (spots, SPOT)):
            for key in keys(actor, prefix):
                found.setdefault(key, []).append(actor.get_actor_label())
    return hosts, spots


def problems(actors):
    """Every missing, double or loose link, as text. An empty list means that all links are there."""
    hosts, spots = pairs(actors)
    out = []
    for host, labels in {**ROUND_1, **ROUND_2}.items():
        if hosts.get(host) != [host]:
            out.append("%s%s stands on %s, not on its host alone" % (HOST, host, hosts.get(host)))
        if sorted(spots.get(host, [])) != sorted(labels):
            out.append("%s%s stands on %s, not on %s" % (SPOT, host, spots.get(host), labels))
    trees = [key for key, labels in spots.items() if any(TREE_SPOT.match(l) for l in labels)]
    if len(trees) != TREES:
        out.append("%d of %d trees have their whisper linked" % (len(trees), TREES))
    for key in sorted(set(hosts) ^ set(spots)):
        out.append("%s has only a %s tag" % (key, "host" if key in hosts else "spot"))
    return out

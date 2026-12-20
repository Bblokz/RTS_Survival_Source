"""Replaces the 13 lone Soviet soldiers of the solo map with three squads at the same posts: the network layer shares
soldiers through their squad, so a lone one would never reach the guest. Safe to run again; regenerate the definition after."""
import json
import os

PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "layout.json")
SQUADS = "/Game/RTS_Survival/Blueprints/Squads/Rus/"
POSTS = [("Coop.Post.West1", "Rus_Squad_PTRS_Soviet", -13430, 18050),
         ("Coop.Post.West2", "Rus_Squad_HazmatBazooka", -14000, 18800),
         ("Coop.Post.West3", "Rus_Squad_HazmatBazooka", -21930, 24870)]


def main():
    data = json.load(open(PATH))
    links = {k: v for k, v in data["links"].items() if not k.startswith("BP_Solo_Rus")}
    for key, kind, x, y in POSTS:
        links[key] = dict(name=key.replace(".", "_"), label=key.replace(".", "_"), cls="%s%s.%s_C" % (SQUADS, kind, kind),
                          create=True, copy=kind, xy=[x, y], tags=[key, "Coop.Post"], owner=3)
    data["links"] = links
    json.dump(data, open(PATH, "w"), indent=1)
    print(len(links), "links")


main()

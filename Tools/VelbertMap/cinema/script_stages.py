"""Titles, descriptions and live texts of the mission stages. Edit here, then run build_cinema.py.

{Names} are filled in by the mission; title None keeps the title. hidden = the plate shows only when the place is found or hinted at.
"""
HOME = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Velbert/Mission_Velbert_"


def tagged(tag):
    """{Name} in one colour of the plate; what follows the name (%, /4) stands outside the braces."""
    return lambda name, after="": f"<{tag}>{{{name}}}{after}</>"


SUB, HOT = tagged("Text_SubTitle"), tagged("Text_Accent")

# suffix, objective, title, description, centre, hidden, live texts (when, title, description)
STAGES = [
    ("DarkStart", "Major", "Take the switch room", "It is the old bunker on the first hill. From there you can light the false steelworks.", (-7600, -7200), False, [
        ("A plane is announced", None, "Spotter plane in " + SUB("Time") + ". He shoots at what glows."),
        ("The valley is dark", None, "The valley is dark. Nothing is built there until the lamps are on again.")]),
    ("Lie1", "Major", "Light the first lie", "Raise halls, switch on the ring, and let Shield destroy it.", (-400, -10800), False, [
        ("Lie dark", None, "Raise halls, then switch on the ring."),
        ("Lie lit", None, "Shield believes it: " + HOT("Conviction", "%") + "\nHalls standing: " + SUB("Halls", "/4") + "\nBurnt halls and wrecks convince him."),
        ("The valley glows more than the lie", None, "Your valley glows more than the lie. He will shoot at the valley.")]),
    ("Lie2", "Major", "Light the second lie", "The guns have moved. Give them something to shoot at.", (4200, 11200), False, [
        ("Lie dark", None, "Raise halls, then switch on the ring."),
        ("Lie lit", None, "Shield believes it: " + HOT("Conviction", "%") + "\nHalls standing: " + SUB("Halls", "/4"))]),
    ("Lie3", "Major", "Light the third lie", "The last one. It stands beside Shield's own road.", (11000, 32000), False, [
        ("Lie dark", None, "Raise halls, then switch on the ring."),
        ("Lie lit", None, "Shield believes it: " + HOT("Conviction", "%") + "\nHalls standing: " + SUB("Halls", "/4"))]),
    ("GoHome", "Major", "Let them go home", "Shield sends people to look at the ruins. They must get home alive.", (18600, 32200), False, [
        ("Column announced", None, "The column comes in " + SUB("Time") + ". Clear the marked road."),
        ("Column on the map", None, "Do not shoot. Stay away from the marked road. Keep the valley dark.\nClues: " + HOT("Clues", "/3"))]),
    ("HoldWorkshop", "Major", "Hold the workshop", "He knows. Keep Shield off the mills until the tanks drive out.", (-4400, -30000), False, [
        ("Always", None, "The tanks drive out in " + SUB("Time") + "\nMills standing: " + HOT("Mills", "/3"))]),
    ("KeepWorkshop", "Major", "Keep the HQ and the workshop", "The mission is lost without the HQ, or without the last of the three mills.", (-4400, -30000), False, [
        ("HQ or a mill under attack", None, "HQ: " + HOT("Health", "%") + "\nMills standing: " + SUB("Mills", "/3"))]),
    ("ObservationPost", "Bonus", "Take the observation post", "It shows every flight a minute earlier, and what the spotter would report.", (-19400, 30600), False, [
        ("Taken", "Observation post", "Next flight: " + SUB("Line") + ", in " + SUB("Time") + "\nHe would report: " + HOT("Place"))]),
    ("AmmoRoad", "Bonus", "Burn the ammunition trucks", "A burnt truck makes his next salvo smaller.", (23600, -34000), False, [
        ("A truck was destroyed", None, "Next salvo: " + SUB("Shells") + " shells")]),
    ("BrokenBridge", "Bonus", "Mend the broken bridge", "Until then only light vehicles can cross to the third hill.", (-7400, 21200), False, [
        ("Mended", "Bridge mended", "Tanks can cross.")]),
    ("FireBaskets", "Bonus", "The fire baskets", "Light a fire basket, and his guns dig up the Purple Death.", (22400, -12400), False, [
        ("A basket is lit", None, "The basket burns for " + SUB("Time") + ". Keep away from it."),
        ("A growth lives", None, "It dries out in " + SUB("Time") + ".")]),
    ("BombGraveyard", "Bonus", "The bomb graveyard", "Bombs of 1943 that never went off. They were meant for Essen.", (-25000, 34600), True, []),
]


def make():
    rows = [{"id": number, "suffix": suffix, "objective": objective, "title": title, "description": text, "hidden": hidden, "centre": list(centre),
             "package": HOME + suffix, "liveTexts": [{"when": when, "title": head, "description": body} for when, head, body in live]}
            for number, (suffix, objective, title, text, centre, hidden, live) in enumerate(STAGES, 1)]
    return {"about": "Stage texts of Ger_Velbert. Made by build_cinema.py from script_stages.py, do not edit. title and description go into "
                     "MissionWidgetState of the stage Blueprint (properties = import text); liveTexts are the texts the mission sets while the stage runs.",
            "stages": rows}

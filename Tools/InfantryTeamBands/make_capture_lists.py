"""Writes the in-game capture lists for run_captures.sh to Saved/InfantryTeamBands: all.txt = one soldier per material in
blue, five also in red, white, yellow and without colour, and the Soviet veteran paint; far.txt = game-size pictures."""
OUT = "D:/UE5Projects/RTS_Survival/Saved/InfantryTeamBands/"
Q = "/Game/RTS_Survival/Blueprints/Squads/"
U = {"Rifleman": "SquadUnits/Ger/Ger_Inf_STG", "Sniper": "SquadUnits/Ger/Ger_Inf_Sniper",
     "Scavenger": "Ger/Barracks_Infantry/Scavengers/Ger_Inf_ScavengerRifle",
     "FemaleSniper": "Ger/Barracks_Infantry/FemaleSniper/Ger_Inf_FemaleSniper", "Kumpel": "Ger/Burrowers/Ger_Inf_BurrowerKumpel",
     "Pioneer": "Ger/T2/SturmPioneer/Ger_Inf_SturmPioneer", "PzGrenadier": "Ger/T2/PanzerGrenadiers/Ger_Inf_PanzerGrenadierSTG",
     "RailTrooper": "Ger/EliteInfantry/RailTroopers/Ger_Inf_RailTrooper",
     "LightBringer": "Ger/EliteInfantry/LightBringers/Ger_Inf_LightBringer",
     "GerHazmat": "Ger/ArmoryUnlocked/GerHazmat/Ger_Inf_Hazmat_Vulture", "RedSpine": "Ger/Walkers/RedSpine/Ger_Inf_Walker_RedSpine",
     "FelsKrieger": "Ger/Walkers/FelsKrieger/Ger_Inf_Walker_FelsKrieger", "Dachs": "Ger/Walkers/KR12Dachs/Ger_Inf_Walker_KR12Dachs",
     "Mosin": "SquadUnits/Rus/RusBasic/Rus_Inf_Mosin_Soviet", "Assault": "SquadUnits/Rus/AssaultSquads/Rus_Inf_Korovin",
     "ArmoredMosin": "SquadUnits/Rus/RusBasic/Rus_Inf_ArmoredMosin", "Hazmat": "SquadUnits/Rus/RusHazmat/Rus_Inf_Hazmat_Rifle",
     "T2Hazmat": "SquadUnits/Rus/T2Hazmat/Rus_Inf_T2Hazmat_M1985",
     "T2HazmatArmored": "SquadUnits/Rus/T2Hazmat/Rus_Inf_T2HazmatArmored_PTRS",
     "RusCyborg": "SquadUnits/Rus/EliteCyborg/Rus_Inf_CyborgFedrov", "Cortex": "SquadUnits/Rus/CortexOfficer/Rus_Inf_Cortex_PPSH",
     "Projekt24": "SquadUnits/Rus/Project24/Rus_Inf_Project24"}
C = {"Blue": "0.02,0.1,0.85,1", "Red": "0.8,0.02,0.02,1", "White": "0.85,0.85,0.85,1", "Yellow": "0.85,0.6,0.02,1"}
FEW = ("Rifleman", "Mosin", "Pioneer", "Hazmat", "Scavenger")
VET = ("Mosin", "Hazmat", "T2Hazmat")


def line(name, unit, color=None, vet=False):
    path = Q + U[unit]
    return "%s=%s.%s_C%s%s\n" % (name, path, path.rsplit("/", 1)[1], "|Veterancy=2" if vet else "", "|TeamColor=" + C[color] if color else "")


rows = [line("Warmup_" + u, u, "Blue") for u in U] + [line("Warmup_Vet" + u, u, "Blue", True) for u in VET]
rows += [line(u + "_Blue", u, "Blue") for u in U]
rows += [line("%s_%s" % (u, c), u, c) for u in FEW for c in ("Red", "White", "Yellow")] + [line(u + "_None", u) for u in FEW]
rows += [line(u + "_VetBlue", u, "Blue", True) for u in VET]
open(OUT + "all.txt", "w").write("".join(rows))
far = [line("Warmup_" + u, u, "Blue") for u in FEW] + [line("%s_%s" % (u, c), u, c) for u in FEW for c in ("Blue", "Red")]
open(OUT + "far.txt", "w").write("".join(far))

"""Writes the in-game capture lists (run_captures.sh) to Saved/SovietGunTeamColor/: all.txt = every gun in blue, five
also in red and without colour, the veteran paint, the pits and bunkers with these guns, and a before/after pair (the committed
materials from before the band, copied by hand to _Prototypes/GunBandBefore, swapped in; a second shot of two guns gives the picture noise). far.txt = game-size pictures."""
S = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/"
X = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/"
BLUE, RED = "|TeamColor=0.02,0.1,0.85,1", "|TeamColor=0.8,0.02,0.02,1"
G = {"Zis3_Soviet": "Zis_76MM/Rus_TW_Zis3_76_Soviet", "Zis3": "Zis_76MM/Rus_TW_Zis3_76", "B4_Soviet": "B4_203MM/BP_TW_B4_Soviet",
     "B4": "B4_203MM/BP_TW_B4", "Bofors": "Bofors40MM/Rus_TW_Bofors", "Mortar120_Soviet": "120Mortar/BP_TW_Rus120MM_Mortar_Soviet",
     "Mortar120": "120Mortar/BP_TW_Rus120MM_Mortar", "Mortar80_Soviet": "80MMMortar/BP_TW_Rus80MM_Mortar_Soviet",
     "Mortar80": "80MMMortar/BP_TW_Rus80MM_Mortar",
     "Maxim_Soviet": "MaximMG/Rus_TW_Maxim_Soviet", "Maxim": "MaximMG/Rus_TW_Maxim", "K53_Soviet": "53K_45MM/Rus_TW_53K_45mm_Soviet",
     "K53": "53K_45MM/Rus_TW_53K_45mm", "BS3": "BS3_100MM/Rus_TW_BS3_100mm", "ML20": "ML20_152MM/BP_TW_ML20",
     "M1938_Soviet": "SovietHowitzer/BP_TW_M1938_Soviet", "M1938": "SovietHowitzer/BP_TW_M1938"}
P = {"Pit_53K": X + "Rus53KPit/Rus_BXP_53KPit", "Pit_BS3": X + "RusBS3Pit/Rus_BXP_BS3Pit", "Pit_Mortar": X + "RusMortarPit/Rus_BXP_120MortarPit",
     "Bunker_ZIS": X + "RusBunkers/Rus_BXP_Bunker02_ZIS", "BXP_Bofors": X + "RusBunkers/Rus_BXP_Bofors",
     "Pit_B4": S + "B4_203MM/Pit/Rus_BXP_B4HowitzerPit", "Pit_ML20": S + "ML20_152MM/Pit/Rus_BXP_ML20Pit"}
line = lambda n, p, e="": "%s=%s.%s_C%s\n" % (n, p, p.split("/")[-1], e)
warm = lambda d, e: "".join(line("Warmup_" + n, p, e) for n, p in d.items())
G = {n: S + p for n, p in G.items()}
FIVE = ("Zis3_Soviet", "B4_Soviet", "Bofors", "Mortar120_Soviet", "Maxim_Soviet")
vet = "|Veterancy=2"
VET = [n for n in G if n.endswith("_Soviet") and n != "Mortar80_Soviet"] + ["Bofors", "BS3", "ML20"]
OLD = "/Game/RTS_Survival/_Prototypes/GunBandBefore/"
OLD_MATERIALS = {"Maxim": S + "MaximMG/Mesh/M_Maxim", "BS3": S + "BS3_100MM/Materials/MI_BS3", "ML20": S + "ML20_152MM/Materials/MI_ML20_Gun",
                 "Zis3_Soviet": S + "Zis_76MM/Materials/M_ZIS_3_Soviet",
                 "Bofors": "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors/Materials/M_Bofors"}
obj = lambda p: p + "." + p.split("/")[-1]
L = [warm(G, BLUE), warm({n + "_Vet": G[n] for n in VET}, vet + BLUE), warm({n: P[n] for n in ("Pit_ML20", "Pit_B4")}, BLUE)]
L += [line(n + "_Blue", p, BLUE) + (line(n + "_Red", p, RED) + line(n + "_None", p) if n in FIVE else "") for n, p in G.items()]
L += [line(n + "_Before", G[n], "|Swap=%s>%s" % (obj(m), obj(OLD + m.split("/")[-1]))) + (line(n + "_None", G[n]) if n not in FIVE else "")
      for n, m in OLD_MATERIALS.items()] + [line("Bofors_None2", G["Bofors"]), line("BS3_None2", G["BS3"])]
L += [line(n + "_VetBlue", G[n], vet + BLUE) for n in VET] + [line(n + "_VetNone", G[n], vet) for n in ("Zis3_Soviet", "B4_Soviet")]
L += [line(n + "_Blue", p, BLUE) for n, p in P.items()]
open(OUT + "all.txt", "w").write("".join(L))
open(OUT + "vets.txt", "w").write(warm({"Vet": G["Zis3_Soviet"]}, vet + BLUE) + "".join(line(n + "_VetBlue", G[n], vet + BLUE) for n in VET) + line("Zis3_Soviet_VetRed", G["Zis3_Soviet"], vet + RED))
FAR = {**{n: G[n] for n in ("ML20", "B4_Soviet", "Zis3_Soviet", "Maxim_Soviet")}, "Pit_53K": P["Pit_53K"]}
open(OUT + "far.txt", "w").write(warm(FAR, BLUE) + "".join(line(n + "_Blue", p, BLUE) + line(n + "_Red", p, RED) for n, p in FAR.items()))

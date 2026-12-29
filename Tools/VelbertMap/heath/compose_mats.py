"""Round 6, step 2 (system python): the cells of gen_mat_cells.py -> tex6/T_VEL_Heath_Mats_{BC,N,ORM}.png and mats/plant_cells.json, by the code of compose_plants.py."""
import re
s = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/compose_plants.py', encoding='utf-8').read()
s = s.replace("OUT = 'V:/RR_Velbert/heath/'", "OUT = 'V:/RR_Velbert/heath/mats/'").replace("OUT + 'tex/T_VEL_Heath_Plants_%s.png'", "'V:/RR_Velbert/heath/tex6/T_VEL_Heath_Mats_%s.png'").replace("OUT + 'pics/plants_atlas.jpg'", "OUT + 'atlas.jpg'")
a, b = s.index('TONE = {'), s.index('info = []')
# 29 December, main on the Unreal pictures: violet belongs to the Purple Death alone. Winter heather: brown with a hint of mauve, no brighter than the grass beside it
# Calibrated on form_camp.png in the game: 0.66 instead of 1.0 turns pale straw (about 140) nearly black (about 40), the tone curve is that steep there
H, ST, F = (0.73, 0.20, (1.13, 1.02, 0.78)), (0.93, 0.50, (1.04, 1.0, 0.87)), (0.82, 0.70, (1.02, 1.0, 0.96))
tone = dict(HeathTopA=H, HeathTopB=H, HeathTopC=H, HeathTorn=H, HeathDead=(0.76, 0.28, (1.10, 1.0, 0.82)), HeathRow=(0.74, 0.20, (1.13, 1.02, 0.78)), HeathDeadRow=(0.78, 0.36, (1.12, 1.0, 0.82)), StrawTopA=ST, StrawTopB=ST, StrawMat=(0.90, 0.50, (1.04, 1.0, 0.87)), StrawLean=ST, FernTopA=F, FernTopB=F, FernMat=F, Fringe=(0.76, 0.75))
s = s[:a] + 'TONE = %r\n' % tone + s[b:]
s = s.replace("('Bracken', 'BrackenDead', 'Broom')", "('FernTopA', 'FernTopB', 'FernMat', 'StrawTopA', 'StrawTopB', 'StrawMat', 'HeathTopA', 'HeathTopB', 'HeathTopC', 'HeathTorn', 'HeathDead')").replace("0.5 if c['name'] == 'Broom' else 1.0", "1.0 if 'Fern' in c['name'] else 0.6")
exec(compile(s, 'compose_mats', 'exec'))

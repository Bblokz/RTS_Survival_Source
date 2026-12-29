import json
T="V:/RR_Velbert/decoy/textures/"
METAL={"Timber":True,"Cloth":False,"Tarp":False,"Felt":False,"Metal":True,"Char":False,"Paint":False,"Ground":False}
import os
json.dump([{"name":"VEL_Decoy_"+n,"base":T+"T_VEL_Decoy_%s_BC.png"%n,"normal":T+"T_VEL_Decoy_%s_N.png"%n,"orm":T+"T_VEL_Decoy_%s_ORM.png"%n,"has_metal":m} for n,m in METAL.items() if os.path.exists(T+"T_VEL_Decoy_%s_BC.png"%n)],open("V:/RR_Velbert/decoy/sets.json","w"),indent=1)

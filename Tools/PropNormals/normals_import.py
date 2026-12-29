"""Imports the new prop normal maps. ONLY env = comma list of groups (steel,atlas,none,stone,flip); Seine maps need SEINE=1."""
import unreal as X, json, os, traceback
O="D:/UE5Projects/RTS_Survival/Saved/PbrAudit/normals/"; M=X.MaterialEditingLibrary; P=X.MaterialProperty; E=X.EditorAssetLibrary; at=X.AssetToolsHelpers.get_asset_tools(); o=lambda s:X.log_warning("PBR "+str(s)); W=json.load(open(O+"work/all.json")); B="/Game/RTS_Survival/"; EN=B+"Blueprints/Environment/"
KEEP=["srgb","compression_settings","flip_green_channel","lod_group","lod_bias","max_texture_size","virtual_texture_streaming","mip_gen_settings","never_stream","filter","address_x","address_y"]
HOLD=[h for h in os.environ.get("HOLD","").split(",") if h]; SKIP=HOLD+["T_Pump_Station_N","T_FL_Fracture_NormalDX"]; FAILS=[]
def save(a):
    r=E.save_loaded_asset(a,False); o(("SAVED " if r else "SAVEFAIL ")+a.get_path_name().split(".")[0]); r or FAILS.append(a.get_name())
def imp(png,pkg,props):
    k=X.AssetImportTask(); k.filename=png; k.destination_path,k.destination_name=pkg.rsplit("/",1); k.automated=True; k.save=False; k.replace_existing=True; at.import_asset_tasks([k]); t=X.load_asset(pkg); assert isinstance(t,X.Texture2D),pkg
    for q,v in props.items(): t.set_editor_property(q,v)
    return t
NEW=dict(srgb=False,compression_settings=X.TextureCompressionSettings.TC_NORMALMAP,flip_green_channel=False,lod_group=X.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP,virtual_texture_streaming=False)
def reimport(a,i):
    t=X.load_asset(i["normal"]); n=t.get_name(); pr={q:t.get_editor_property(q) for q in KEEP}
    if "RoadBlock" in n: pr["max_texture_size"]=1024
    t=imp(O+"work/%s/out/%s.png"%(a,n),i["normal"],pr); bad=[q for q in pr if t.get_editor_property(q)!=pr[q]]; assert not bad,bad
    o("reimport %s %dx%d vt=%s flip=%s"%(n,t.blueprint_get_size_x(),t.blueprint_get_size_y(),pr["virtual_texture_streaming"],pr["flip_green_channel"])); save(t)
def wire(mp,t,like=None):
    m=X.load_asset(mp); assert isinstance(m,X.Material),mp
    if M.get_material_property_input_node(m,P.MP_NORMAL): o("already wired "+mp); return
    b=M.get_material_property_input_node(m,P.MP_BASE_COLOR); st=[b]; uv=None
    while st:   # same UVs as the colour texture
        n=st.pop()
        if isinstance(n,X.MaterialExpressionTextureSample): uv=n; break
        st+=[q for q in M.get_inputs_for_material_expression(m,n) if q]
    s=M.create_material_expression(m,X.MaterialExpressionTextureSample,-700,900); s.set_editor_property("texture",t); s.set_editor_property("sampler_type",X.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    src=[q for q in M.get_inputs_for_material_expression(m,uv) if q] if uv else []
    if src: assert M.connect_material_expressions(src[0],"",s,"UVs"); o("uv from "+src[0].get_name())
    assert M.connect_material_property(s,"RGB",P.MP_NORMAL); M.recompile_material(m); z=M.get_statistics(m); o("wired %s ps=%d samplers=%d"%(m.get_name(),z.num_pixel_shader_instructions,z.num_samplers)); save(m)
def none():
    D={"M_PostApoBridges":B+"Meshes/Civilian/PostApoBriges/Material/","M_BigGenerator":B+"Meshes/Props/Generators/biggen/","M_Land_rig":B+"Meshes/Industrial/LandRig/","M_Prypyat_RidgeConcrete":EN+"Prypyat/Airfield/Materials/"}
    for n,d in D.items():
        t=imp(O+"work/none/out/T_%s_N.png"%n[2:],d.replace("/Airfield/Materials/","/Airfield/Textures/")+"T_%s_N"%n[2:],NEW); save(t); wire(d+n,t)
        if n.endswith("RidgeConcrete"): wire(d+n+"_WallHoles",t)
    wire(EN+"Prypyat/Crossings/Materials/M_Prypyat_KitSteel",X.load_asset(EN+"Prypyat/Airfield/Textures/T_Prypyat_PropMetal_normal"))
def fracture():   # wreck materials only; the ice keeps the old map
    old=EN+"FrozenLake/ProductionMaterials/Textures/T_FL_Fracture_NormalDX"; t=imp(O+"work/stone/out/T_FL_Fracture_NormalDX.png",old.replace("_NormalDX","_Charred_NormalDX"),NEW); save(t)
    for p in json.load(open(O+"refs.json"))[old]["refs"]:
        n=p.split("/")[-1]
        if not n.startswith("M_FL_FL_") or not any(k in n for k in("Charred","Oxide","Peeled","SplitSteel")): o("fracture keeps old: "+n); continue
        m=X.load_asset(p); s=M.get_material_property_input_node(m,P.MP_NORMAL)
        if not isinstance(s,X.MaterialExpressionTextureSample) or s.get_editor_property("texture").get_path_name().split(".")[0]!=old: o("fracture not direct: "+n); continue
        s.set_editor_property("texture",t); M.recompile_material(m); o("fracture new on "+n); save(m)
def flip():
    for p in [q for q in open(O+"flip.txt").read().split() if q.split("/")[-1] not in HOLD]:
        t=X.load_asset(p); assert not t.get_editor_property("flip_green_channel"),p; t.set_editor_property("flip_green_channel",True); o("flip "+t.get_name()); save(t)
G=[g for g in os.environ.get("ONLY","").split(",") if g]; J=[]
for a in("steel","atlas","stone"):
    if a in G: J+=[(reimport,(a,i)) for i in W[a] if i["normal"].split("/")[-1] not in SKIP and (("PSeine" in i["normal"])==bool(os.environ.get("SEINE")))]
if "fracture" in G: J.append((fracture,()))
if "none" in G: J.append((none,()))
if "flip" in G: J.append((flip,()))
for f,a in J:
    try: f(*a)
    except Exception: o("JOBFAIL %s %s"%(f.__name__,traceback.format_exc().replace("\n"," | "))); FAILS.append(f.__name__)
o("IMPORT DONE fails=%s"%FAILS)

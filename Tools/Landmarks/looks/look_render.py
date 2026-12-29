# env LLA=asset,asset  LLV=A,B,C   LLW=views. Everything in memory, nothing saved.
import unreal as X, math, os, json, traceback, glob
R="D:/UE5Projects/RTS_Survival/Saved/LandmarkLooks/"; AS=os.environ["LLA"].split(","); VS=os.environ.get("LLV","A,B,C").split(","); VW=os.environ.get("LLW","game,low,near").split(","); OUT=R+"engine/shots"; os.makedirs(OUT,exist_ok=True)
V=X.Vector; log=lambda s:X.log_warning("RENDER "+str(s)); X.EditorLoadingAndSavingUtils.new_blank_map(False); W=X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world(); EA=X.get_editor_subsystem(X.EditorActorSubsystem); AT=X.AssetToolsHelpers.get_asset_tools(); E=X.MaterialEditingLibrary; Q=X.MaterialProperty; DIR="/Game/__LandmarkLooksTmp"
for s in("r.TextureStreaming 0","r.ForceLOD 0","r.ScreenPercentage 100"): X.SystemLibrary.execute_console_command(W,s)
sp=lambda c,l=V(0,0,0),r=X.Rotator(0,0,0):EA.spawn_actor_from_class(c,l,r)
sc=sp(X.DirectionalLight,V(0,0,3000),X.Rotator(0,-42,-8)).light_component; sc.set_mobility(X.ComponentMobility.MOVABLE); sc.set_intensity(5.2); sc.set_light_color(X.LinearColor(1,.93,.82,1)); sc.set_editor_property("atmosphere_sun_light",True); sc.set_editor_property("dynamic_shadow_distance_movable_light",40000)
kc=sp(X.SkyLight,V(0,0,500)).light_component; kc.set_mobility(X.ComponentMobility.MOVABLE); kc.set_editor_property("source_type",X.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP); kc.set_editor_property("cubemap",X.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap")); kc.set_intensity(1.0)
def imp(files,opt=None,fac=None):
    ts=[]
    for f in files:
        t=X.AssetImportTask(); t.filename=f; t.destination_path=DIR; t.destination_name=os.path.basename(f).rsplit(".",1)[0] if opt else os.path.basename(os.path.dirname(os.path.dirname(f)))+"_"+os.path.basename(f)[:-4]; t.automated=True; t.save=False; t.replace_existing=True
        if opt: t.options=opt
        if fac: t.factory=fac(f)
        ts.append(t)
    AT.import_asset_tasks(ts); return [X.load_asset(t.imported_object_paths[0]) if t.imported_object_paths else log("NOIMPORT "+t.filename) for t in ts]
def mfac(f):
    F=X.TextureFactory(); F.set_editor_property("compression_settings",X.TextureCompressionSettings.TC_NORMALMAP if f.endswith("_N.png") else X.TextureCompressionSettings.TC_MASKS if f.endswith("_RAOM.png") else X.TextureCompressionSettings.TC_DEFAULT); return F
def mopt():
    o=X.FbxImportUI(); o.import_mesh=True; o.import_as_skeletal=False; o.import_materials=False; o.import_textures=False; o.mesh_type_to_import=X.FBXImportType.FBXIT_STATIC_MESH; d=o.static_mesh_import_data
    for k,v in(("combine_meshes",True),("auto_generate_collision",False),("generate_lightmap_u_vs",False),("vertex_color_import_option",X.VertexColorImportOption.REPLACE),("normal_import_method",X.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)): d.set_editor_property(k,v)
    return o
def master(idx,DF):
    M=AT.create_asset("M_LL%d"%idx,DIR,X.Material,X.MaterialFactoryNew()); n=lambda c,x,y:E.create_material_expression(M,c,x,y); c=E.connect_material_expressions; M.set_editor_property("used_with_instanced_static_meshes",True)
    uv=n(X.MaterialExpressionTextureCoordinate,-1400,0); uv.set_editor_property("coordinate_index",idx); T={}
    for i,(k,st,df) in enumerate((("BC",X.MaterialSamplerType.SAMPLERTYPE_COLOR,DF[0]),("N",X.MaterialSamplerType.SAMPLERTYPE_NORMAL,DF[1]),("RAOM",X.MaterialSamplerType.SAMPLERTYPE_MASKS,DF[2]),("Grain",X.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,"/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Materials/T_ParisRelief_Grain_N"))):
        t=n(X.MaterialExpressionTextureSampleParameter2D,-1000,i*250); t.set_editor_property("parameter_name",k); t.texture=X.load_asset(df) if isinstance(df,str) else df; t.set_editor_property("sampler_type",st); T[k]=t
        if k!="Grain": c(uv,"",t,"UVs")
    s=n(X.MaterialExpressionScalarParameter,-1400,800); s.set_editor_property("parameter_name","GrainTile"); s.set_editor_property("default_value",60); m=n(X.MaterialExpressionMultiply,-1200,750); c(uv,"",m,"A"); c(s,"",m,"B"); c(m,"",T["Grain"],"UVs")
    h=n(X.MaterialExpressionCustom,-500,300); h.set_editor_property("code","return normalize(float3(N.xy+(G.xy*2-1)*0.55,N.z));"); h.set_editor_property("output_type",X.CustomMaterialOutputType.CMOT_FLOAT3); a=X.CustomInput(); a.set_editor_property("input_name","N"); b=X.CustomInput(); b.set_editor_property("input_name","G"); h.set_editor_property("inputs",[a,b]); c(T["N"],"",h,"N"); c(T["Grain"],"",h,"G"); E.connect_material_property(h,"",Q.MP_NORMAL)
    r=n(X.MaterialExpressionPerInstanceRandom,-800,1000); k=n(X.MaterialExpressionCustom,-500,0); k.set_editor_property("code","return C*lerp(0.62,1,A)*(1+(G.x+G.y-1)*0.44)*(0.88+0.24*R);"); k.set_editor_property("output_type",X.CustomMaterialOutputType.CMOT_FLOAT3); I=[]
    for q in("C","A","G","R"): a=X.CustomInput(); a.set_editor_property("input_name",q); I.append(a)
    k.set_editor_property("inputs",I); c(T["BC"],"",k,"C"); c(T["RAOM"],"G",k,"A"); c(T["Grain"],"",k,"G"); c(r,"",k,"R"); E.connect_material_property(k,"",Q.MP_BASE_COLOR); E.connect_material_property(T["RAOM"],"R",Q.MP_ROUGHNESS); E.connect_material_property(T["RAOM"],"G",Q.MP_AMBIENT_OCCLUSION); E.connect_material_property(T["RAOM"],"B",Q.MP_METALLIC); E.recompile_material(M)
    st=E.get_statistics(M); log("shader pixel %d vertex %d samplers %d"%(st.num_pixel_shader_instructions,st.num_vertex_shader_instructions,st.num_samplers)); return M
D={k.split("/")[-1]:k for k in json.load(open(R+"dump.json"))["mesh"]}; LAY=json.load(open(R+"work/reichstag/layout.json"))["pieces"]; MS={}; VIEWS=[]; ky=0
fm=AT.create_asset("M_Ground",DIR,X.Material,X.MaterialFactoryNew()); g_=E.create_material_expression(fm,X.MaterialExpressionConstant3Vector,-300,0); g_.set_editor_property("constant",X.LinearColor(.085,.075,.06,1)); E.connect_material_property(g_,"",Q.MP_BASE_COLOR); r_=E.create_material_expression(fm,X.MaterialExpressionConstant,-300,200); r_.set_editor_property("r",.95); E.connect_material_property(r_,"",Q.MP_ROUGHNESS); E.recompile_material(fm)
fm_=[0 and a.get_asset() for a in X.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game/Megascans/Surfaces/Stained_Concrete_Floor_vkmjddd",True) if str(a.asset_class_path.asset_name)=="MaterialInstanceConstant"]
for A in AS:
    fb=sorted(glob.glob(R+"ue/"+A+"/*.fbx")); new={}
    for f in fb: new[os.path.basename(f)[3:-4]]=imp([f],mopt())[0]
    info=json.load(open(R+"work/"+A+"/geo/info.json")); size=[None,None]
    for vi,v in enumerate(["old"]+VS):
        cx=ky*60000.0; ky+=1; mi=None
        f=sp(X.StaticMeshActor,V(cx,0,-1)); f.static_mesh_component.set_static_mesh(X.load_asset("/Engine/BasicShapes/Plane")); f.set_actor_scale3d(V(400,400,1)); f.static_mesh_component.set_material(0,fm)
        if v not in("old","holes"):
            ix=X.get_editor_subsystem(X.StaticMeshEditorSubsystem).get_num_uv_channels(list(new.values())[0],0)-1; fs=[R+"work/%s/out/%s_%s.png"%(A,v,k) for k in("BC","N","RAOM")]; t=imp(fs,None,mfac); [q.set_editor_property("never_stream",True) for q in t]; t[2].set_editor_property("compression_settings",X.TextureCompressionSettings.TC_MASKS); t[2].set_editor_property("srgb",False); log("tex %s %s"%(t[1].get_editor_property("compression_settings"),t[2].get_editor_property("compression_settings"))); M=MS.setdefault(ix,None) or master(ix,t); MS[ix]=M; mi=AT.create_asset("MI_%s_%s"%(A,v),DIR,X.MaterialInstanceConstant,X.MaterialInstanceConstantFactoryNew()); E.set_material_instance_parent(mi,M)
            for k,q in zip(("BC","N","RAOM"),t): E.set_material_instance_texture_parameter_value(mi,k,q)
            E.set_material_instance_scalar_parameter_value(mi,"GrainTile",info["size"]/info["px_per_m"]/1.6); E.update_material_instance(mi)
        groups={}
        if A=="reichstag":
            for p in LAY: groups.setdefault(p["piece"],[]).append(p)
        else: groups={n:[dict(location_cm=[0,0,0],yaw=0)] for n in new}
        lo=[1e9]*3; hi=[-1e9]*3
        for n,ps in groups.items():
            m=X.load_asset(D[n]) if v in("old","holes") else new[n]; b=m.get_bounding_box()
            if vi==1 and n==list(groups)[0]: o=X.load_asset(D[n]).get_bounding_box(); log("%s %s bounds new %s old %s uv %d"%(A,n,b,o,X.get_editor_subsystem(X.StaticMeshEditorSubsystem).get_num_uv_channels(m,0)))
            ac=sp(X.StaticMeshActor,V(cx,0,0)) if len(ps)==1 else None
            if ac: comps=[ac.static_mesh_component]; ac.static_mesh_component.set_mobility(X.ComponentMobility.MOVABLE); ac.static_mesh_component.set_static_mesh(m); p=ps[0]; ac.set_actor_location_and_rotation(V(cx+p["location_cm"][0],p["location_cm"][1],p["location_cm"][2]),X.Rotator(0,0,p["yaw"]),False,True)
            else:
                ac=sp(X.Actor,V(cx,0,0)); ss=X.get_engine_subsystem(X.SubobjectDataSubsystem); h=ss.k2_gather_subobject_data_for_instance(ac)[0]; pr=X.AddNewSubobjectParams(parent_handle=h,new_class=X.InstancedStaticMeshComponent); ss.add_new_subobject(pr); ic=ac.get_components_by_class(X.InstancedStaticMeshComponent)[0]; ic.set_static_mesh(m); comps=[ic]
                for p in ps: ic.add_instance(X.Transform(V(cx+p["location_cm"][0],p["location_cm"][1],p["location_cm"][2]),X.Rotator(0,0,p["yaw"]),V(1,1,1)),True)
            if mi:
                for q in comps:
                    for i in range(q.get_num_materials()): q.set_material(i,mi)
            if v in("old","holes"):
                for a_ in X.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game/RTS_Survival/Blueprints/Environment/Landmarks/Looks/Textures",True): a_.get_asset().set_editor_property("never_stream",True)
            if v=="holes":   # live asset with its shell-hole material and three open holes (custom primitive data 11.. = x,y,z,radius)
                name, slots, holes = {
                    "gate": ("BrandenburgGate", (0, 1), [(-696, 510, 1728, 200), (889, 600, 1680, 220), (-1478, 540, 501, 160)]),
                    "column": ("VictoryColumn", (0, 1), [(-300,300,2000,200),(-1000,1000,300,200),(-350,250,3000,160)]),
                    # Slot 0 wall samples from geo/pos, nor and slot, in Unreal local cm.
                    "hall": ("BreweryHall", (0, 2), [(-1078, 730, 562, 180), (-1077, -552, 887, 145), (-566, 1037, 441, 160)]),
                    "vaults": ("BreweryVaults", (0, 2), [(-1300, 1051, 151, 110), (-1300, 249, 210, 135), (-1300, -549, 159, 100)]),
                }[A]
                H=X.load_asset("/Game/RTS_Survival/Blueprints/Environment/Landmarks/Looks/Holes/MI_LL_%s_WallHoles"%name); q=comps[0]
                for i in slots: q.set_material(i,H)
                for j,h_ in enumerate(holes):
                    for c_ in range(4): q.set_default_custom_primitive_data_float(11+j*4+c_,float(h_[c_]))
            for p in ps:
                y=math.radians(p["yaw"])
                for x_ in(b.min.x,b.max.x):
                    for y_ in(b.min.y,b.max.y):
                        P=(p["location_cm"][0]+x_*math.cos(y)-y_*math.sin(y),p["location_cm"][1]+x_*math.sin(y)+y_*math.cos(y))
                        for i in(0,1): lo[i]=min(lo[i],P[i]); hi[i]=max(hi[i],P[i])
                hi[2]=max(hi[2],p["location_cm"][2]+b.max.z)
        r=max(hi[0]-lo[0],hi[1]-lo[1],hi[2]*1.25); C=V(cx+(lo[0]+hi[0])/2,(lo[1]+hi[1])/2,hi[2]*.42)
        for q in VW:   # same camera as lib/preview.py (blender y = -unreal y)
            e,z,d,t={"game":(48,-35,r*1.95,C),"low":(16,-55,r*1.85,C),"back":(40,145,r*1.7,C),"near":(28,-30,r*.62,V(C.x,C.y+(hi[1]-lo[1])*.18,hi[2]*.36))}[q]; e,z=math.radians(e),math.radians(z)
            c=V(t.x+math.cos(e)*math.sin(z)*d,t.y+math.cos(e)*math.cos(z)*d,t.z+math.sin(e)*d); VIEWS.append(("%s_%s_%s"%(A,q,v),c,X.MathLibrary.find_look_at_rotation(c,t)))
    log("%s built"%A)
cam=sp(X.SceneCapture2D); cc=cam.capture_component2d; rt=X.RenderingLibrary.create_render_target2d(W,1600,1000,X.TextureRenderTargetFormat.RTF_RGBA8); rt.set_editor_property("target_gamma",2.2)
for k_,v in(("texture_target",rt),("capture_source",X.SceneCaptureSource.SCS_FINAL_COLOR_LDR),("capture_every_frame",False),("capture_on_movement",False),("always_persist_rendering_state",True),("fov_angle",35.0)): cc.set_editor_property(k_,v)
pp=cc.get_editor_property("post_process_settings")
for k_,v in(("dynamic_global_illumination_method",X.DynamicGlobalIlluminationMethod.LUMEN),("reflection_method",X.ReflectionMethod.LUMEN),("auto_exposure_min_brightness",.7),("auto_exposure_max_brightness",1.0)): pp.set_editor_property("override_"+k_,True); pp.set_editor_property(k_,v)
cc.set_editor_property("post_process_settings",pp); S={"i":0,"f":0,"pass":0,"busy":0}
def tick(dt):
    if S["busy"]: return
    S["busy"]=1
    try:
        name,c,ro=VIEWS[S["i"]]
        if S["f"]==0:
            X.AutomationLibrary.finish_loading_before_screenshot()
            if S["i"]==0:
                for t_ in X.ObjectIterator(X.Texture2D):
                    if t_.get_path_name().startswith("/Game/"): t_.set_force_mip_levels_to_be_resident(300.0,0)
            cam.set_actor_location_and_rotation(c,ro,False,True)
        cc.capture_scene(); S["f"]+=1
        if S["f"]>=(4,24)[S["pass"]]:
            if S["pass"]: X.RenderingLibrary.export_render_target(W,rt,OUT,name+".png")
            S["f"]=0; S["i"]+=1
            if S["i"]>=len(VIEWS):
                S["i"]=0; S["pass"]+=1
                if S["pass"]>1: log("DONE %d"%len(VIEWS)); X.unregister_slate_post_tick_callback(H); X.SystemLibrary.quit_editor()
    except Exception: log(traceback.format_exc()); X.unregister_slate_post_tick_callback(H); X.SystemLibrary.quit_editor()
    S["busy"]=0
H=X.register_slate_post_tick_callback(tick); log("views %d"%len(VIEWS))

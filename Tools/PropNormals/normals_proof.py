import unreal as X, math
O="D:/UE5Projects/RTS_Survival/Saved/PbrAudit/normals/"; V=X.Vector; M=X.MaterialEditingLibrary; log=lambda s:X.log_warning("PBR "+str(s))
def go():
    X.EditorLoadingAndSavingUtils.new_blank_map(False); W=X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world(); EA=X.get_editor_subsystem(X.EditorActorSubsystem); at=X.AssetToolsHelpers.get_asset_tools(); T={}
    for n in("DX","GL"):
        k=X.AssetImportTask(); k.filename=O+"T_ProofDome_%s.png"%n; k.destination_path="/Game/_tmp_proof"; k.automated=True; k.save=False; k.replace_existing=True; at.import_asset_tasks([k]); t=X.load_asset("/Game/_tmp_proof/T_ProofDome_"+n)
        t.set_editor_property("srgb",False); t.set_editor_property("compression_settings",X.TextureCompressionSettings.TC_NORMALMAP); t.set_editor_property("flip_green_channel",False); t.set_editor_property("never_stream",True); T[n]=t
    for i,n in enumerate(("DX","GL")):
        m=at.create_asset("M_Proof_"+n,"/Game/_tmp_proof",X.Material,X.MaterialFactoryNew()); s=M.create_material_expression(m,X.MaterialExpressionTextureSample,-400,0); s.set_editor_property("texture",T[n]); s.set_editor_property("sampler_type",X.MaterialSamplerType.SAMPLERTYPE_NORMAL); M.connect_material_property(s,"RGB",X.MaterialProperty.MP_NORMAL)
        c=M.create_material_expression(m,X.MaterialExpressionConstant,-400,300); c.set_editor_property("r",.5); M.connect_material_property(c,"",X.MaterialProperty.MP_BASE_COLOR); e=M.create_material_expression(m,X.MaterialExpressionConstant,-400,400); e.set_editor_property("r",1.); M.connect_material_property(e,"",X.MaterialProperty.MP_ROUGHNESS); M.recompile_material(m)
        a=EA.spawn_actor_from_class(X.StaticMeshActor,V(0,i*220,0)); a.static_mesh_component.set_static_mesh(X.load_asset("/Engine/BasicShapes/Plane")); a.set_actor_scale3d(V(2,2,1)); a.static_mesh_component.set_material(0,m)
    # base colour gradient check of the plane's V axis: a third plane shows V as brightness
    m=at.create_asset("M_Proof_V","/Game/_tmp_proof",X.Material,X.MaterialFactoryNew()); m.set_editor_property("shading_model",X.MaterialShadingModel.MSM_UNLIT); u=M.create_material_expression(m,X.MaterialExpressionTextureCoordinate,-400,0); k=M.create_material_expression(m,X.MaterialExpressionComponentMask,-200,0); k.set_editor_property("r",False); k.set_editor_property("g",True); M.connect_material_expressions(u,"",k,""); M.connect_material_property(k,"",X.MaterialProperty.MP_EMISSIVE_COLOR); M.recompile_material(m)
    a=EA.spawn_actor_from_class(X.StaticMeshActor,V(0,440,0)); a.static_mesh_component.set_static_mesh(X.load_asset("/Engine/BasicShapes/Plane")); a.set_actor_scale3d(V(2,2,1)); a.static_mesh_component.set_material(0,m)
    l=EA.spawn_actor_from_class(X.DirectionalLight,V(0,0,500),X.Rotator(0,-35,-90)); l.light_component.set_mobility(X.ComponentMobility.MOVABLE); l.light_component.set_intensity(3.)   # light travels towards +X: comes from -X
    rt=X.RenderingLibrary.create_render_target2d(W,1500,500,X.TextureRenderTargetFormat.RTF_RGBA8_SRGB); c=EA.spawn_actor_from_class(X.SceneCapture2D,V(0,220,600),X.Rotator(0,-90,0)).capture_component2d; c.set_editor_property("texture_target",rt); c.set_editor_property("capture_source",X.SceneCaptureSource.SCS_FINAL_COLOR_LDR); c.set_editor_property("fov_angle",60.); return W,rt,c
S={"n":0}
def tick(dt):
    try:
        S["n"]+=1
        if S["n"]==1: S["s"]=go()
        if S["n"]>150:
            W,rt,c=S["s"]; c.capture_scene(); X.RenderingLibrary.export_render_target(W,rt,O,"proof.png"); log("PROOF DONE"); X.unregister_slate_post_tick_callback(H); X.SystemLibrary.quit_editor()
    except Exception as ex: log("PROOF FAIL %s"%ex); X.unregister_slate_post_tick_callback(H); X.SystemLibrary.quit_editor()
H=X.register_slate_post_tick_callback(tick)

"""Reproduce the two fitted meshes from approved Blender shapes and audit the packed UE WPO."""
from collections import Counter
import gzip
import importlib.util
import itertools
import json
import math
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p/"RTS_Survival.uproject").is_file())
MERGE = ROOT/"Saved/PurpleFaction/merge"
TOOLS = ROOT/"Source/Tools/PurpleDeathMerge/art"
sys.path.insert(0,str(HERE))
sys.path.insert(0,str(MERGE/"art"))
import paired_graft_contract as gf
import graft_r05_blender as walker

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree


def load_script(name, path):
    spec = importlib.util.spec_from_file_location(name,path)
    script = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(script)
    return script


old = load_script("proven_ram_export", TOOLS/"export_ram_crawler.py")
ram = old.load_approved()
base = walker.base
coord, reflected, ue_cm = old.coordinates, old.MIRROR, old.ue_cm
LEVELS = ("near","mid","far")
# 2048-square baked source charts. Narrow strips are inside the native Flesh or Bone islands.
CHARTS = {"Ram": {0:(904,1928,968,2024),2:(1128,824,1166,898)},
          "QuillWalker": {0:(984,1304,1048,1400),2:(8,40,46,114)}}


class RecordedMesh(base.Mesh):
    def __init__(self):
        super().__init__()
        self.additions = []

    def add(self, points, faces, slot, color=(1,1,1), part="",smooth=True):
        first = len(self.points)
        super().add(points,faces,slot,color,part,smooth)
        self.additions.append((first,len(self.points),part))


def stage_context(host, detail, source, donor, profiles, stage, pins, progress=1.0):
    if host=="Ram":
        quality = ram.QUALITY[detail]
        config = ram.PROFILE["Ram"]
        out = RecordedMesh()
        if stage:
            ram.root_surface(out, config, source["support"], stage,quality)
            ram.cage(out,donor,config,stage,quality)
            for pair in range(stage):
                for side in (-1,1):
                    ram.claw(out,config,source["support"],profiles[side][0],pair,side,quality)
        return out
    before = base.Mesh
    try:
        base.Mesh = RecordedMesh
        return walker.growth(donor,profiles,stage,walker.QUALITY[detail],progress,pins)
    finally:
        base.Mesh = before


def frame_proof(source, record, host):
    root, body = record["bones"][:2]
    assert root["name"]=="root" and root["parent"]=="" and root["at"]==[0,0,0]
    assert body["name"]=="body" and body["parent"]=="root" and body["at"]==gf.ORIGINS[host]
    assert "leader" not in record and not any("turn" in bone for bone in (root,body))
    tree = KDTree(len(record["lods"][0]["p"]))
    for i, p in enumerate(record["lods"][0]["p"]):
        tree.insert(Vector(p),i)
    tree.balance()
    errors, orphan_errors = [], []
    for obj in source.values():
        mesh = obj.data
        mesh.calc_loop_triangles()
        used = {i for face in mesh.loop_triangles for i in face.vertices}
        for v in mesh.vertices:
            found = tree.find(ue_cm(v.co))[2]
            (errors if v.index in used else orphan_errors).append(found)
    assert max(errors)<.02
    return dict(samples=len(errors), max_error_cm=round(max(errors),6), unused_vertices=len(orphan_errors),
                unused_max_error_cm=round(max(orphan_errors,default=0),6),axes="UE +X forward, +Y right, +Z up")


def tube_sides(host,detail,part):
    if part.startswith("pair"):
        return (ram.QUALITY[detail] if host=="Ram" else walker.QUALITY[detail])["claw"][1]
    if part.startswith("knuckle"):
        if host=="QuillWalker":
            return walker.QUALITY[detail]["limb"]
        return {"near":5,"mid":4,"far":3}[detail]
    return 0


def recess(host,detail,full):
    """Reduce and lower the basal mantle rings. Keep the horn and its receiving rim exact."""
    shifts = [Vector() for _ in full.points]
    for first,last,part in full.additions:
        if not part.startswith("knuckle"):
            continue
        sides = tube_sides(host,detail,part)
        assert (last-first)%sides==0
        rings = (last-first)//sides
        for i in range(rings-1):
            begin = first+i*sides
            center = sum(full.points[begin:begin+sides],Vector())/sides
            rest = 1-i/(rings-1)
            bulk = .22 if host=="Ram" else .13
            down = .046 if host=="Ram" else .013
            for j in range(begin,begin+sides):
                shifts[j] = (center-full.points[j])*(bulk*rest) + Vector(
                    (0,-math.copysign(.012,center.y)*rest,-down*rest))
    return shifts


def vertex_groups(host,detail,full):
    out = {}
    heel_index = 0
    for first,last,part in full.additions:
        slot = 1 if part=="glass" else 2 if part.startswith("pair") else 0
        group = gf.KEYS
        quarter = 0
        if part.startswith("knuckle"):
            quarter = heel_index//2
            heel_index += 1
        if host=="QuillWalker":
            if part.startswith("pair"):
                group,quarter = gf.HORN,int(part[-1])-1
            elif part.startswith("knuckle"):
                group = gf.HEEL
                assert quarter==int(part[-1])-1
            elif part=="shoulder":
                group = gf.SHOULDER
            elif part in ("glass","cage_frame","cup"):
                group = gf.JEWEL
        for i in range(first,last):
            out[i] = (part,slot,group,quarter,first,last,tube_sides(host,detail,part))
    assert heel_index==8
    return out


def make_keys(host,detail,stages,scene,donor,profiles,pins,groups,shifts):
    full = stages[-1]
    if host=="Ram":
        anchor, tone = old.embedded_points(ram,ram.PROFILE["Ram"],scene["support"],full,ram.QUALITY[detail])
        keys = old.key_positions(stages,anchor)
        return {v:[curve[v]+(shifts[v] if v<len(stages[i].points) else Vector())
                   for i,curve in enumerate(keys[:4])] for v in anchor},keys,tone
    baked = {}
    for v,(part,_,mode,quarter,*_) in groups.items():
        if part=="interior":
            continue
        if mode in gf.PATH_TIMES:
            times = gf.PATH_TIMES[mode]
            for t in times[:4]:
                key = (quarter+1,t)
                if key not in baked:
                    baked[key] = stage_context(host,detail,scene,donor,profiles,key[0],pins,t)
    result = {}
    for v,(part,_,mode,quarter,*_) in groups.items():
        if part=="interior":
            continue
        if mode in gf.PATH_TIMES:
            result[v] = [baked[quarter+1,t].points[v]+shifts[v]*gf.smooth(t/.60)
                         for t in gf.PATH_TIMES[mode][:4]]
        else:
            assert mode==gf.JEWEL
            result[v] = [walker.SEAT.copy()]+[stage.points[v] for stage in stages[1:4]]
    return result,None,None


def chart_coords(host,group,vertices,points,normal):
    _,slot,_,_,first,last,sides = group
    box = CHARTS[host][slot]
    pad = 4
    if sides:
        columns = [(v-first)%sides for v in vertices]
        if min(columns)==0 and max(columns)==sides-1:
            columns = [sides if j==0 else j for j in columns]
        section_count = (last-first)//sides
        cells = [(((v-first)//sides)/(section_count-1),j/sides) for v,j in zip(vertices,columns)]
        if len(set((v-first)//sides for v in vertices))==1:
            angle = [math.tau*j/sides for j in columns]
            cells = [(0.5+.45*math.cos(t),0.5+.45*math.sin(t)) for t in angle]
    else:
        axis = max(range(3),key=lambda i:abs(normal[i]))
        dims = [i for i in range(3) if i!=axis]
        space = [[points[v][i] for v in range(first,last)] for i in dims]
        ranges = [(min(a),max(a)) for a in space]
        cells = [tuple((points[v][i]-lo)/max(.002,hi-lo) for i,(lo,hi) in zip(dims,ranges)) for v in vertices]
    x0,y0,x1,y1 = box
    return [((x0+pad+u*(x1-x0-2*pad))/2048,(y0+pad+v*(y1-y0-2*pad))/2048) for u,v in cells]


def buffers(host,full,points,groups,packed_keys,body,donor):
    keep = [i for i,part in enumerate(full.parts) if part!="interior"]
    first_glass = min(v for i in keep if full.parts[i]=="glass" for v in full.faces[i])
    model = bpy.data.meshes.new("Paired graft offline triangulation")
    try:
        model.from_pydata(points,[],[full.faces[i] for i in keep])
        model.update()
        for polygon, index in zip(model.polygons,keep):
            polygon.use_smooth = full.slots[index][1]
        model.calc_normals_split()
        model.calc_loop_triangles()
        out = {k:[] for k in ("p","n","uv","c","t","s","vs")}
        tags,mapping = [],[]
        memo = {}
        for tri in model.loop_triangles:
            vertices = tuple(tri.vertices)
            group = groups[vertices[0]]
            part,slot,mode,quarter,*_ = group
            assert all(groups[v]==group for v in vertices)
            tex = chart_coords(host,group,vertices,points,tri.normal) if slot!=1 else [None]*3
            dst = []
            for v,loop,uv in zip(vertices,tri.loops,tex):
                normal = coord((reflected @ model.loops[loop].normal).normalized(),6)
                index = memo.setdefault((v,tuple(normal),uv),len(memo))
                dst.append(index)
                if index<len(out["p"]):
                    continue
                out["p"].append(coord(ue_cm(points[v])-body))
                out["n"].append(normal)
                offset = [q for p in packed_keys[v] for q in coord(ue_cm(p-points[v]))]
                out["uv"].append(offset+coord(donor[v-first_glass])+[0.]
                                 if slot==1 else [*coord(uv,7),*offset,float(mode),float(quarter)])
                # The wet master reads actual atlas color. Alpha only distinguishes the dark lattice.
                out["c"].append([1.,1.,1.,0. if part=="cage_frame" else 1.])
                out["vs"].append(slot)
                mapping.append(v)
            out["t"].append(dst)
            out["s"].append(slot)
            tags.append(f"knuckle{quarter+1}" if part=="knuckles" else part)
        return out,tags,mapping,first_glass
    finally:
        bpy.data.meshes.remove(model)


def round_trip(host,full,first,body,donor,head):
    if host=="Ram":
        config = ram.PROFILE["Ram"]
        matrix = reflected @ Matrix.Rotation(math.radians(config["tilt"]),3,"Y") @ (
            Matrix.Diagonal(Vector(config["cage_scale"])) @ reflected)
        seat, pole = ue_cm(Vector(config["cage"]))-body, Vector(head["centre_cm"])
    else:
        matrix = reflected @ Matrix((walker.RADIAL,walker.NORMAL,walker.AXIS)).transposed() @ reflected * walker.SCALE
        seat, pole = ue_cm(walker.SEAT)-body,min(donor,key=lambda v:v.z)
    delta = max((ue_cm(full.points[first+i])-body-(seat+matrix@(v-pole))).length for i,v in enumerate(donor))
    assert delta<.001,delta
    return matrix,round(delta,7)


def make_lod(host,detail,context,panes,profiles,pins,body,reference,baseline,head):
    stages = [stage_context(host,detail,context,panes,profiles,i,pins) for i in range(5)]
    full = stages[-1]
    assert [s.counts() for s in stages]==reference
    groups = vertex_groups(host,detail,full)
    shifts = recess(host,detail,full)
    keys,ram_keys,tone = make_keys(host,detail,stages,context,panes,profiles,pins,groups,shifts)
    if host=="Ram":
        original,*_ = old.buffers(ram,full,ram_keys,body,panes,tone)
        assert original==baseline, "Proven geometry no longer reproduces exactly"
    donor = [ue_cm(v.co) for v in panes.data.vertices]
    fitted = [p+shift for p,shift in zip(full.points,shifts)]
    lod,tags,map_index,first = buffers(host,full,fitted,groups,keys,body,donor)
    costs = [sum(n for part,n in key["parts"].items() if part!="interior") for key in reference]
    assert costs[-1]==len(lod["t"])
    matrix,delta = round_trip(host,full,first,body,donor,head)
    worst_key_error = 0.
    for i,stage in enumerate(stages):
        actual = gf.positions(lod,i/4,host)
        errors = [(Vector(p)-(ue_cm(stage.points[v]+shifts[v])-body)).length
                  for p,v in zip(actual,map_index) if v<len(stage.points)]
        worst_key_error = max([worst_key_error,*errors])
    assert worst_key_error<.001, (host,detail,worst_key_error)
    if host=="Ram":
        frozen_hard = [(i,v) for i,v in enumerate(map_index) if not groups[v][0].startswith("knuckle")]
        for step in range(49):
            now = step/48
            actual = gf.positions(lod,now,host)
            before = old.shape_at(ram_keys,now)
            assert max((Vector(actual[i])-(ue_cm(before[v])-body)).length for i,v in frozen_hard)<.001
    # Each WPO segment is a convex interpolation between packed positions, so its envelope is their union.
    key_envelope = [tuple(p) for p in lod["p"]]
    for i, pos in enumerate(lod["p"]):
        start = 0 if lod["vs"][i]==1 else 2
        for k in range(4):
            key_envelope.append(tuple(p+d for p,d in zip(pos,lod["uv"][i][start+3*k:start+3*k+3])))
    proof = dict(triangles=costs,sections=[lod["s"].count(i) for i in range(3)],
                 rest_bounds_cm=gf.bounds(lod["p"]),animated_bounds_cm=gf.bounds(key_envelope),
                 donor_round_trip_error_cm=delta,max_present_key_error_cm=round(worst_key_error,7),
                 max_hidden_knuckle_move_cm=round(100*max(v.length for v in shifts),3),
                 approved_untouched_geometry_cm=max((100*v.length for v,g in zip(shifts,groups.values())
                                                    if not g[0].startswith("knuckle")),default=0))
    return lod,proof,tags,matrix


def ram_poses(source, record):
    bones = {b["name"]:ram.ue_cm(b["at"]) for b in record["bones"]}
    for i in range(1,5):
        name = f"jaw_{i:02d}"
        origin = bones[name]
        hinge = Vector((1,0,0)).cross(Vector((0,origin.y,origin.z-bones["body"].z))).normalized()
        verts = [v for tri,_ in ram.model_faces(source,(2,),"w:"+name) for v in tri]
        faces = [(j,j+1,j+2) for j in range(0,len(verts),3)]
        for angle in (-.07,0,.21,.42,.62):
            rotation = Matrix.Rotation(angle,3,hinge)
            points = [origin+rotation@(p-origin) for p in verts]
            yield "jaw",name,(angle,),BVHTree.FromPolygons(points,faces,all_triangles=True),None


def rigid_joins(host,points,filled,stage):
    def tree(part, sign=0):
        faces = [f for f,tag in filled if tag==part and
                 (not sign or sum(points[v].y for v in f)*sign>0)]
        return BVHTree.FromPolygons(points,faces,all_triangles=True)

    checks = {}
    for pair in range(1,stage+1):
        for side in (-1,1):
            checks[f"heel{pair}/{side}"] = len(tree(f"knuckle{pair}",side).overlap(tree(f"pair{pair}",side)))
    if host=="QuillWalker":
        cup = tree("cup")
        checks["cup_to_shoulder"] = len(cup.overlap(tree("shoulder")))
        checks["cup_to_glass"] = len(cup.overlap(tree("glass")))
    return checks


def export_states(data,tags,body):
    host = data["host"]
    times = {i/48 for i in range(49)}
    if host=="QuillWalker":
        times |= {(q+t)/4 for q in range(4) for values in gf.PATH_TIMES.values() for t in values}
        times.add(.58/4)
    states = []
    for lod,proof,parts in zip(data["lods"],data["proof"],tags):
        row = []
        seen_stage_cost = {}
        joins = {}
        self_hits = Counter()
        for t in sorted(times):
            points = [ram.ue_cm(Vector(p)+body) for p in gf.positions(lod,t,host)]
            filled = [(face,tag) for face,tag in zip(lod["t"],parts)
                      if (points[face[1]]-points[face[0]]).cross(points[face[2]]-points[face[0]]).length_squared>1e-19]
            if t in (0,.25,.5,.75,1):
                seen_stage_cost[str(t)] = len(filled)
                if t:
                    joins[str(t)] = rigid_joins(host,points,filled,int(t*4))
            if not filled:
                continue
            faces,labels = zip(*filled)
            hard = [(f,p) for f,p in filled if p=="glass" or p=="cage_frame" or p.startswith("pair")]
            if hard:
                glass = BVHTree.FromPolygons(points,[f for f,p in hard if p=="glass"],all_triangles=True)
                frame = BVHTree.FromPolygons(points,[f for f,p in hard if p=="cage_frame"],all_triangles=True)
                bones = [BVHTree.FromPolygons(points,[f for f,p in hard if p==f"pair{i}"],all_triangles=True) for i in range(1,5)]
                self_hits["pane_horn"] += sum(len(glass.overlap(b)) for b in bones)
                self_hits["frame_horn"] += sum(len(frame.overlap(b)) for b in bones)
                self_hits["horn_horn"] += sum(len(a.overlap(b)) for a,b in itertools.combinations(bones,2))
            row.append((t,BVHTree.FromPolygons(points,faces,all_triangles=True),labels))
        proof["wpo_samples_including_zero"] = len(times)
        proof["nondegenerate_key_triangles"] = seen_stage_cost
        proof["key_join_face_pairs"] = joins
        assert list(seen_stage_cost.values())==proof["triangles"], (host,seen_stage_cost,proof["triangles"])
        assert all(n for phase in joins.values() for n in phase.values()), (host,joins)
        proof["hard_self_overlaps"] = dict(self_hits)
        # Check continuity at both sides of each authored quarter on the buffers actually imported.
        continuity = 0.
        for t in (.25,.5,.75):
            actual = gf.positions(lod,t,host)
            for endpoint in (t-1e-6,t+1e-6):
                continuity = max(continuity,max((Vector(a)-Vector(b)).length
                                 for a,b in zip(actual,gf.positions(lod,endpoint,host))))
        assert continuity<.002,continuity
        proof["quarter_boundary_jump_cm_at_1e_6"] = round(continuity,8)
        states.append(row)
    return states


def motion(data,tags,body,source,record,quill):
    host = data["host"]
    states = export_states(data,tags,body)
    poses = ram_poses(source,record) if host=="Ram" else itertools.chain(
        walker.rev.source_motion(source,quill),walker.tilt_sweep(source,quill))
    samples = Counter()
    conflicts = [dict() for _ in LEVELS]
    details = []
    for kind,bone,pose,tree,z in poses:
        samples[kind] += 1
        if kind.startswith("stationary"):
            continue
        for tier,row in enumerate(states):
            for t,test,labels in row:
                hits = test.overlap(tree)
                if hits:
                    groups = Counter(labels[i] for i,j in hits)
                    conflicts[tier].setdefault(kind,Counter()).update(groups)
                    if len(details)<24:
                        details.append([LEVELS[tier],round(t,5),kind,bone,pose,dict(groups)])
    for proof, overlap in zip(data["proof"],conflicts):
        proof["moving_overlap_pairs"] = overlap
    data["pose_counts"] = samples
    data["overlap_examples"] = details


def lunge_seam(source,body,host):
    p = Vector((-.81,.24,1.10)) if host=="Ram" else Vector((-.44,-.38,2.23))
    f = [tri for tri,_ in base.model_faces(source,(0,),"w:body")]
    verts = [v for tri in f for v in tri]
    bvh = BVHTree.FromPolygons(verts,[(i,i+1,i+2) for i in range(0,len(verts),3)],all_triangles=True)
    all_faces = [tri for tri,_ in base.model_faces(source, tuple(range(len(base.record(host)["slots"]))))]
    exterior = BVHTree.FromPolygons([v for t in all_faces for v in t],
                                  [(i,i+1,i+2) for i in range(0,3*len(all_faces),3)],all_triangles=True)
    # Find a fixed flesh point whose outward approach reaches flesh before any plate or limb.
    offsets = sorted((Vector(v) for v in itertools.product((0.,-.06,.06,-.12,.12,-.18,.18),repeat=3)),
                     key=lambda v:v.length_squared)
    for offset in offsets:
        q, normal,_,_ = bvh.find_nearest(p+offset)
        hit,_,_,length = exterior.ray_cast(q+.35*normal,-normal,.36)
        if hit is not None and abs(length-.35)<.003:
            break
    else:
        raise RuntimeError(f"No exposed fixed-flesh approach for {host}")
    return dict(surface_body_cm=coord(ue_cm(q)-body,2),target_body_cm=coord(ue_cm(q+.025*normal)-body,2),
                local_surface_normal=coord(reflected @ normal,4),requested_to_surface_cm=round(100*(q-p).length,2),
                first_surface_on_rest_approach_cm=round(100*length,3))


def sphere_radius(positions):
    center = Vector(tuple((lo+hi)*.5 for lo,hi in gf.bounds(positions)))
    return max((Vector(p)-center).length for p in positions)


def main():
    measured = {host:json.loads((MERGE/f"art/graft_{round_no}_measurements.json").read_text(encoding="utf-8"))
                for host,round_no in (("Ram","r03"),("QuillWalker","r05"))}
    measured["Ram"] = measured["Ram"]["hosts"]["Ram"]
    with gzip.open(TOOLS/"ram_crawler_geometry.json.gz","rt",encoding="utf-8") as file:
        baseline = json.load(file)
    donor = base.append_model("Crawler",lambda n:n.startswith("LOD0_") or n=="LOD3_glass3")
    panes = donor["LOD3_glass3"]
    donor_data = base.record("Crawler")
    donor_bones = {b["name"]:b["at"] for b in donor_data["bones"]}
    profiles = {s:base.bone_sections(donor,donor_bones,s) for s in (-1,1)}
    reference_radius = sphere_radius(baseline["lods"][0]["p"])
    complete = {}
    for host in gf.HOSTS:
        record = base.record(host)
        body = Vector(gf.ORIGINS[host])
        source = base.append_model(host,lambda n:n.startswith("LOD0_"))
        proof = frame_proof(source,record,host)
        quill = base.record("QuillWalker_Quill") if host=="QuillWalker" else None
        pins = None if quill is None else walker.embedded_pins(list(walker.rev.source_motion(source,quill)))[0]
        ctx = {"support": ram.support(host,source)} if host=="Ram" else {}
        output = dict(format=2,host=host,bone="body",origin_cm=gf.ORIGINS[host], slots=gf.SLOTS,
                      source_match=proof,donor_head=donor_data["head"],lunge_seam=lunge_seam(source,body,host),
                      atlas_chart_px=CHARTS[host],lods=[],proof=[])
        tags = []
        for i,detail in enumerate(LEVELS):
            lod,stats,parts,matrix = make_lod(host,detail,ctx,panes,profiles,pins,body,
                                              measured[host]["counts"][detail],baseline["lods"][i],donor_data["head"])
            output["lods"].append(lod)
            output["proof"].append(stats)
            tags.append(parts)
        output["direction_to_donor"] = [coord(row,8) for row in matrix.inverted()]
        output["normal_to_donor"] = [coord(row,8) for row in matrix.transposed()]
        sphere = sphere_radius(output["lods"][0]["p"])
        sf = sphere/reference_radius if host=="QuillWalker" else 1.0
        output["screen_sizes"] = [1.,round(.14*sf,4),round(.055*sf,4)]
        output["screen_reference_radius_cm"] = round(sphere,3)
        motion(output,tags,body,source,record,quill)
        assert len(output["lods"][-1]["t"])<400
        assert not any(row["moving_overlap_pairs"] for row in output["proof"]),output["overlap_examples"]
        packed = json.dumps(output,separators=(",",":"),allow_nan=False).encode("utf-8")
        complete[host] = gzip.compress(packed,mtime=0)
        print(host,output["lunge_seam"],output["screen_sizes"],output["source_match"],flush=True)
        print(host,"POSES",dict(output["pose_counts"]),"EXAMPLES",output["overlap_examples"][:8],flush=True)
        for detail, p in zip(LEVELS,output["proof"]):
            print(host,detail,json.dumps(p),flush=True)
    for host,payload in complete.items():
        path = HERE/gf.PAYLOADS[host]
        path.write_bytes(payload)
        gf.load_geometry(HERE,host)
        print(path.name,path.stat().st_size,flush=True)


if __name__=="__main__":
    main()

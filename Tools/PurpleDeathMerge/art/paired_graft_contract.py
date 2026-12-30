"""Shared offline decoder and UE WPO source for the fitted Purple Death grafts."""
import gzip
import json
import math
from pathlib import Path

UNIT = "/Game/RTS_Survival/Units/PurpleDeath"
ART = UNIT + "/Merge/Art"
SLOTS = ("CollarAndFrame", "Glass", "Bone")
HOSTS = {"Ram": "RamCrawlerIvory", "QuillWalker": "WalkerCrawler"}
ORIGINS = {"Ram": [0, 0, 72], "QuillWalker": [0, 0, 130]}
MASTERS = ("M_PDMerge_PairedWetCollar", "M_PDMerge_PairedWetIvory")
THREAD_COLOR = (.235, .008, .015)
THREAD_GLOWS = (.85, .12, 2.4)
THREAD_THICKNESS = .064


def names(host):
    tag = "PDMerge_" + HOSTS[host]
    return ("MI_" + tag + "_Collar", "M_" + tag + "_Glass", "MI_" + tag + "_Bone", "SM_" + tag)


DESTINATIONS = (*MASTERS, *(name for host in HOSTS for name in names(host)))
PAYLOADS = {host: "paired_" + tag.lower() + "_geometry.json.gz" for host, tag in HOSTS.items()}

# Opaque UV0 is the native atlas patch, UV1..6 store four WPO vectors, UV7 holds (mode, quarter).
# Glass uses the approved Ram UV0..5 and UV6..7 donor-coordinate layout.
KEYS = 0
HORN = 1
HEEL = 2
SHOULDER = 3
JEWEL = 4
PATH_TIMES = {HORN: (0, .48, .67, .84, 1),
              HEEL: (0, .15, .30, .45, .60),
              SHOULDER: (0, .17, .34, .51, .68)}


def smooth(value):
    value = min(1.0, max(0.0, value))
    return value * value * (3 - 2*value)


def weight(growth, mode, quarter):
    tick = min(4.0, max(0.0, 4*growth))
    if mode in PATH_TIMES:
        t = tick-quarter
        times = PATH_TIMES[mode]
        for i in range(4):
            if t < times[i+1]:
                return i, smooth((t-times[i])/(times[i+1]-times[i]))
        return 3, 1.0
    step = min(3,int(tick))
    t = tick-step
    if mode==JEWEL and step==0:
        return 0,smooth((t-.58)/.42)**1.35
    return step,smooth(t)


def shader(glass_mode=None):
    """Same schedule as weight(). None reads the opaque per-vertex mode and quarter."""
    header = """
float T = saturate(Growth) * 4.0;
float3 K0 = float3(U0,U1.x), K1 = float3(U1.y,U2);
float3 K2 = float3(U3,U4.x), K3 = float3(U4.y,U5);
"""
    if glass_mode is not None:
        header += f"float M = {float(glass_mode):.1f};\n"
    else:
        header += "float M = round(Meta.x);\n"
        for mode, times in PATH_TIMES.items():
            header += f"if (M == {mode}.0) {{\n    float Q = T - round(Meta.y);\n"
            for i, (start,end) in enumerate(zip(times,times[1:])):
                b = "float3(0,0,0)" if i==3 else f"K{i+1}"
                header += (f"    if (Q < {end:.6f}) return lerp(K{i}, {b}, "
                           f"smoothstep({start:.6f}, {end:.6f}, Q));\n")
            header += "    return float3(0,0,0);\n}\n"
    return header + """
if (T >= 4.0) return float3(0,0,0);
float A = smoothstep(0.0,1.0,frac(T));
if (T < 1.0) {
    if (M == 4.0) A = pow(smoothstep(0.58,1.0,T),1.35);
    return lerp(K0,K1,A);
}
if (T < 2.0) return lerp(K1,K2,A);
if (T < 3.0) return lerp(K2,K3,A);
return lerp(K3,float3(0,0,0),A);
"""


def positions(lod, growth, host):
    result = []
    for pos, uv, slot in zip(lod["p"],lod["uv"],lod["vs"]):
        if slot==1:
            data, mode, quarter = uv[:12], JEWEL if host=="QuillWalker" else KEYS, 0
        else:
            data, mode, quarter = uv[2:14], int(uv[14]), int(uv[15])
        i, blend = weight(growth,mode,quarter)
        a = data[3*i:3*i+3]
        b = data[3*i+3:3*i+6] if i<3 else (0,0,0)
        result.append(tuple(p+x+(y-x)*blend for p,x,y in zip(pos,a,b)))
    return result


def bounds(points):
    return [[round(min(axis),5),round(max(axis),5)] for axis in zip(*points)]


def require(condition, message):
    if not condition:
        raise RuntimeError("Paired graft import: " + message)
    return condition


def conflicts(content, exists):
    directory = Path(content)/ART.removeprefix("/Game/")
    companions = (".uasset", ".umap", ".uexp", ".ubulk", ".uptnl")
    disk = {item.name.casefold() for item in directory.iterdir()} if directory.is_dir() else set()
    return [name for name in DESTINATIONS if exists(ART+"/"+name) or
            any((name+suffix).casefold() in disk for suffix in companions)]


def load_geometry(folder,host):
    with gzip.open(Path(folder)/PAYLOADS[host],"rt",encoding="utf-8") as file:
        data = json.load(file)
    require(data["format"]==2 and data["host"]==host and data["bone"]=="body"
            and data["origin_cm"]==ORIGINS[host],f"{host} body reference")
    require(tuple(data["slots"])==SLOTS,f"{host} slot contract")
    screens = data["screen_sizes"]
    require(len(data["lods"])==len(data["proof"])==len(screens)==3 and
            1.0==screens[0]>screens[1]>screens[2]>0,f"{host} LOD payload")
    for lod,proof in zip(data["lods"],data["proof"]):
        count = len(lod["p"])
        require(count==len(lod["n"])==len(lod["uv"])==len(lod["c"])==len(lod["vs"]),f"{host} vertex buffers")
        for key,width in (("p",3),("n",3),("uv",16),("c",4)):
            require(all(len(row)==width and all(math.isfinite(v) for v in row) for row in lod[key]),f"{host} {key}")
        require(len(lod["t"])==len(lod["s"])==proof["triangles"][-1] and set(lod["s"])=={0,1,2},f"{host} slots")
        require(all(len(set(row))==3 and all(isinstance(index,int) and 0<=index<count and lod["vs"][index]==slot
                    for index in row) for row,slot in zip(lod["t"],lod["s"])),f"{host} triangle indices")
        require([lod["s"].count(i) for i in range(3)]==proof["sections"],f"{host} section triangles")
        require(bounds(lod["p"])==proof["rest_bounds_cm"],f"{host} rest bounds")
        require(not proof["moving_overlap_pairs"] and proof["max_present_key_error_cm"]<.001 and
                proof["quarter_boundary_jump_cm_at_1e_6"]<.002,f"{host} failed offline motion audit")
        require(all(all(0<=c<=1 for c in row) for row in lod["c"]),f"{host} vertex color")
        for uv,slot in zip(lod["uv"],lod["vs"]):
            if slot!=1:
                require(0<=uv[0]<=1 and 0<=uv[1]<=1 and uv[14] in (0,1,2,3,4) and uv[15] in (0,1,2,3),
                        f"{host} opaque coordinates")
    require(len(data["lods"][-1]["t"])<400,f"{host} far LOD budget")
    for name in ("normal_to_donor","direction_to_donor"):
        require(len(data[name])==3 and all(len(row)==3 and all(math.isfinite(v) for v in row) for row in data[name]),
                f"{host} {name}")
    return data

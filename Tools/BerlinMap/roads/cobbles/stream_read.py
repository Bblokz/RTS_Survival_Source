import re,sys
cur=None; spot=[]; D={}; block={}
for l in open(sys.argv[1],errors="ignore"):
    m=re.search(r"Texture \[\d+\] : \S+ \S+/([^./]+)\.",l)
    if m: cur=m[1]; block[cur]=[]; continue
    m=re.search(r"RENDER PLAY (\S+) (far|near) ",l)
    if m: spot=m[1]+" "+m[2]; block={}; cur=None; continue
    if "LIST END" in l:
        print("==",spot)
        for k,v in block.items():
            if re.match(r"T_(BerlinRoad_[DMS]_A|BerlinRoad_Parts)",k): print("  ",k," | ".join(v)[:230])
        cur=None; continue
    if cur and "LogContentStreaming" in l: block[cur].append(l.split("LogContentStreaming:")[1].strip())

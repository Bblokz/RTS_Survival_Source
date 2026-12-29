"""Prints a Blueprint dumped by dump_bp.py in short form.  python view_t3d.py <file> comps|graph <GraphName>"""
import re
import sys

lines = open(sys.argv[1], encoding="utf-8", errors="replace").read().splitlines()


def comps():
    depth, inside = 0, None
    for line in lines:
        s = line.strip()
        if inside is None:
            m = re.match(r'Begin Object .*Name="([^"]*_GEN_VARIABLE|Default__[^"]*)"', s)
            if m:
                inside, depth = m.group(1), 1
                cls = re.search(r'Class=(\S+)', s)
                print("##", inside, cls.group(1) if cls else "")
            continue
        if s.startswith("Begin Object"):
            depth += 1
            m = re.search(r'Name="([^"]*)"', s)
            print("  " * depth + "[sub]", m.group(1) if m else s[:80])
        elif s.startswith("End Object"):
            depth -= 1
            inside = None if depth == 0 else inside
        elif s:
            print("  " * depth + s[:420])


def graph(name):
    start = [i for i, l in enumerate(lines) if re.match(r'   Begin Object (Class=\S+ )?Name="%s"' % name, l)]
    nodes, node = {}, None
    for i in start:
        for l in lines[i + 1:]:
            if l.startswith("   End Object"):
                break
            m = re.match(r'      Begin Object (?:Class=\S+ )?Name="([^"]+)"', l)
            if m:
                node = nodes.setdefault(m.group(1), [])
                continue
            if node is not None:
                node.append(l.strip())
    for n, body in nodes.items():
        what = " ".join(re.findall(r'(?:MemberName="[^"]+"|NodeComment="[^"]+"|StructType=\S+|TargetType=\S+|MacroGraph=\S+)', " ".join(body)))
        print("*", n, what[:200])
        for l in body:
            if not l.startswith("CustomProperties Pin"):
                continue
            pn = re.search(r'PinName="([^"]*)"', l).group(1)
            d = re.search(r'[, ]DefaultValue="([^"]*)"', l)
            o = re.search(r'DefaultObject="([^"]*)"', l)
            links = re.findall(r'(K2Node_\w+|EdGraphNode_\w+) [0-9A-F]+', (re.search(r'LinkedTo=\(([^)]*)\)', l) or [None, ""])[1])
            out = "Direction=\"EGPD_Output\"" in l
            val = (d.group(1) if d else "") + (o.group(1) if o else "")
            if val or links:
                print("    %s %s = %s %s" % (">" if out else "<", pn, val[:200], links))


comps() if sys.argv[2] == "comps" else graph(sys.argv[3])

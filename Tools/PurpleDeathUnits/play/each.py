"""Compiles each .cpp of the units alone, with the precompiled header every file of this module gets, to show a missing include that
grouping hides. Run by build.sh when PDP_EACH=1, after a good build: the generated headers must fit the sources. Writes only to a temporary folder."""
import concurrent.futures as cf, pathlib, re, subprocess, sys, tempfile
R = pathlib.Path("D:/UE5Projects/RTS_Survival")
OBJ = R / "Intermediate/Build/Win64/x64/UnrealEditor/DebugGame/RTS_Survival"
CL = "C:/IDEs/VisualStudio/VStudioProgram/VC/Tools/MSVC/14.38.33130/bin/Hostx64/x64/cl.exe"
base = [l for l in (OBJ / "Module.RTS_Survival.1.cpp.obj.rsp").read_text(encoding="utf-8-sig").splitlines()
        if not re.match(r'"|/Fo|/sourceDependencies|/experimental:log', l)]
files = sorted((R / "Source/RTS_Survival/Units/PurpleDeath/Play").rglob("*.cpp"))
with tempfile.TemporaryDirectory() as folder:
    def one(path):
        rsp = pathlib.Path(folder) / (path.name + ".rsp")
        rsp.write_text("\n".join(['"%s"' % path, '/Fo"%s.obj"' % (pathlib.Path(folder) / path.name)] + base), encoding="utf-8")
        run = subprocess.run([CL, "@" + str(rsp)], cwd="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Source", capture_output=True, text=True, errors="replace")
        return path.name, run.returncode, [l for l in run.stdout.splitlines() if re.search(r"error|fatal", l)]
    with cf.ThreadPoolExecutor(6) as pool:
        bad = 0
        for name, code, errors in pool.map(one, files):
            bad += code != 0
            print("%s %s" % ("ok  " if code == 0 else "FAIL", name), *errors[:6], sep="\n    " if errors else " ")
print("each: files=%d failed=%d" % (len(files), bad))
sys.exit(bad != 0)

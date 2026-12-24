"""Compiles single C++ files of the RTS_Survival module without a build: no UnrealBuildTool, no lock, no DLL touched.
Several can run side by side. Reuses the compiler arguments of the last DebugGame editor build.
Usage: python Source/Tools/CrashSuite/check_compile.py <file.cpp> [<file.cpp> ...]
Exit code 0 when every file compiles. Prints only errors (first 40 lines per file).
"""
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

PROJECT = r"D:\UE5Projects\RTS_Survival"
ENGINE_SOURCE = r"D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Source"
OBJECTS = PROJECT + r"\Intermediate\Build\Win64\x64\UnrealEditor\DebugGame\RTS_Survival"
MAX_LINES = 40


def find_compiler():
    # The shared PCH only loads in the compiler that made it, so take the toolchain the build itself used.
    with open(os.path.join(OBJECTS, "RTS_Survival.Shared.rsp"), encoding="utf-8-sig") as shared:
        toolchain = re.search(r'([A-Z]:[^"]*MSVC[\\/]\d+\.\d+\.\d+)', shared.read())
    compiler = os.path.join(toolchain.group(1), "bin", "Hostx64", "x64", "cl.exe") if toolchain else ""
    if not os.path.isfile(compiler):
        sys.exit("no cl.exe found for the last DebugGame build")
    return compiler


def compile_file(compiler, source, out_dir):
    source = os.path.abspath(source)
    template = os.path.join(OBJECTS, "Module.RTS_Survival.1.cpp.obj.rsp")
    with open(template, encoding="utf-8-sig") as file:
        lines = file.read().splitlines()
    name = re.sub(r"\W+", "_", os.path.relpath(source, PROJECT))
    kept = ['"%s"' % source, '/Fo"%s"' % os.path.join(out_dir, name + ".obj")]
    skipped = ("/Fo", "/experimental:log", "/sourceDependencies", "/Fd")
    kept += [line for line in lines[1:] if not line.startswith(skipped)]
    response = os.path.join(out_dir, name + ".rsp")
    with open(response, "w", encoding="utf-8-sig") as file:
        file.write("\n".join(kept))
    result = subprocess.run([compiler, "@" + response], cwd=ENGINE_SOURCE, capture_output=True, text=True, errors="replace")
    output = [line for line in (result.stdout + result.stderr).splitlines() if re.search(r"error|warning|note:", line)]
    return source, result.returncode, output


def main():
    files = sys.argv[1:]
    if not files:
        sys.exit(__doc__)
    compiler = find_compiler()
    failed = 0
    with tempfile.TemporaryDirectory(prefix="rts_check_") as out_dir:
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            for source, code, output in pool.map(lambda file: compile_file(compiler, file, out_dir), files):
                print("%s %s" % ("OK  " if code == 0 else "FAIL", source))
                if code != 0:
                    failed += 1
                    print("\n".join(output[:MAX_LINES]))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

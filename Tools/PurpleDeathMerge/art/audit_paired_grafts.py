"""Verify the import bundles on plain Python. The importer sees a fake Unreal API."""
import importlib.util
import json
import math
from pathlib import Path
import shutil
import sys
import tempfile
from types import SimpleNamespace

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p/"RTS_Survival.uproject").is_file())
WORK = ROOT/"Saved/PurpleFaction/merge/agents/graft/r06_work"
import paired_graft_contract as gf


def load_importer(folder,content):
    seen = []
    registry = set()
    def exists(path):
        seen.append(path)
        return path in registry
    unreal = SimpleNamespace(
        EditorAssetLibrary=SimpleNamespace(does_asset_exist=exists),
        MaterialEditingLibrary=SimpleNamespace(),MaterialProperty=SimpleNamespace(),
        Paths=SimpleNamespace(project_content_dir=lambda:str(content),convert_relative_path_to_full=str),
    )
    sys.modules["unreal"] = unreal
    sys.modules.pop("paired_graft_contract",None)
    spec = importlib.util.spec_from_file_location("offline_paired_graft_importer",folder/"import_paired_grafts.py")
    importer = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(importer)
    assert Path(importer.gf.__file__).resolve().parent==folder.resolve()
    return importer,registry,seen


def conflict_checks(folder,content):
    importer,registry,seen = load_importer(folder,content)
    root = content/gf.ART.removeprefix("/Game/")
    root.mkdir(parents=True)
    importer.preflight()
    assert len(seen)==len(gf.DESTINATIONS)
    for package in gf.DESTINATIONS:
        for conflict in ("registry","asset","companion"):
            marker = None
            if conflict=="registry":
                registry.add(gf.ART+"/"+package)
            else:
                marker = root/(package.upper()+(".uasset" if conflict=="asset" else ".ubulk"))
                marker.touch()
            try:
                importer.main()
            except RuntimeError as err:
                assert "existing destinations" in str(err) and package in str(err)
            else:
                raise AssertionError(f"Missing conflict for {package}")
            registry.clear()
            if marker:
                marker.unlink()
    importer.preflight()
    return len(gf.DESTINATIONS)*3


def triangle_area_squared(a,b,c):
    d,e = (tuple(q-p for q,p in zip(v,a)) for v in (b,c))
    cross = (d[1]*e[2]-d[2]*e[1],d[2]*e[0]-d[0]*e[2],d[0]*e[1]-d[1]*e[0])
    return sum(v*v for v in cross)


def audit_payload(folder,host):
    data = gf.load_geometry(folder,host)
    for lod,proof in zip(data["lods"],data["proof"]):
        assert not proof["moving_overlap_pairs"], proof["moving_overlap_pairs"]
        counts = []
        for t in (0,.25,.5,.75,1):
            p = gf.positions(lod,t,host)
            counts.append(sum(triangle_area_squared(p[a],p[b],p[c])>1e-11 for a,b,c in lod["t"]))
            if t==1:
                assert gf.bounds(p)==proof["rest_bounds_cm"]
        assert counts==proof["triangles"],counts
        assert len(proof["sections"])==3 and proof["quarter_boundary_jump_cm_at_1e_6"]<.002
        for row in lod["n"]:
            assert abs(math.sqrt(sum(x*x for x in row))-1)<.00001
    return [p["triangles"][-1] for p in data["proof"]]


def main():
    WORK.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        folder = Path(tmp)/"art"
        folder.mkdir()
        names = ["import_paired_grafts.py","paired_graft_contract.py",*gf.PAYLOADS.values()]
        for file in names:
            shutil.copyfile(HERE/file,folder/file)
        for src in HERE.glob("*.py"):
            compile(src.read_text(encoding="utf-8"),str(src),"exec")
        n = conflict_checks(folder,Path(tmp)/"Content")
        costs = {host:audit_payload(folder,host) for host in gf.HOSTS}
    print(json.dumps(dict(package_conflicts=n,relocated_bundle=names,triangle_counts=costs),indent=2))


if __name__=="__main__":
    main()

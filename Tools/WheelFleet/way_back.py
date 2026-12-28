"""Switch the WheelFleet chassis meshes and physics assets between old and new.

Run keep after a verified build to record the new files. Close all editors and
games of this project before swapping. check reads and compares the files.
"""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from build_fleet import BACKUP, ROOT, SAVED, asset_lock, atomic_write, editor_status, package_files

WAY_BACK = SAVED / "way_back"


def backed_up_packages():
    return sorted(path.relative_to(BACKUP).with_suffix("") for path in (BACKUP / "Content").rglob("*.uasset"))


def file_list(stems):
    trees = (BACKUP, WAY_BACK / "new", ROOT)
    return sorted({path for stem in stems for tree in trees for path in package_files(tree, stem)})


def sha(path):
    try:
        with path.open("rb") as handle:
            return hashlib.file_digest(handle, "sha256").hexdigest()
    except FileNotFoundError:
        return None


def state(files):
    found = {}
    for path in files:
        live = sha(ROOT / path)
        old = sha(BACKUP / path)
        new = sha(WAY_BACK / "new" / path)
        # A missing sidecar can be a valid state; an absent package cannot.
        primary = path if path.suffix == ".uasset" else path.with_name(path.name.split(".", 1)[0] + ".uasset")
        matches_old = live == old and (BACKUP / primary).is_file()
        matches_new = live == new and (WAY_BACK / "new" / primary).is_file()
        if matches_old and matches_new:
            found[path] = "same"
        elif matches_old:
            found[path] = "old"
        elif matches_new:
            found[path] = "new"
        else:
            found[path] = "other"
    return found


def keep(stems):
    new = WAY_BACK / "new"
    WAY_BACK.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix="keep_", dir=WAY_BACK) as temporary:
        stage = Path(temporary) / "new"
        for stem in stems:
            files = package_files(ROOT, stem)
            if stem.with_suffix(".uasset") not in files:
                raise RuntimeError(f"missing current package {stem}.uasset")
            for path in files:
                destination = stage / path
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(ROOT / path, destination)
            for path in package_files(BACKUP, stem):
                destination = WAY_BACK / "old" / path
                if not destination.exists():
                    atomic_write(destination, lambda copy: shutil.copy2(BACKUP / path, copy))
        previous = Path(temporary) / "previous"
        if new.exists():
            new.rename(previous)
        try:
            stage.rename(new)
        except OSError:
            if previous.exists():
                previous.rename(new)
            raise


def require_editors_closed():
    status, advice = editor_status()
    if status != "AWAY":
        raise RuntimeError(advice)
    # status.ps1 ignores unattended processes, which also need to release their packages.
    query = r"""
$ErrorActionPreference = 'Stop'
$project = Join-Path $PWD 'RTS_Survival.uproject'
Get-CimInstance Win32_Process | Where-Object {
    $_.Name -match '^(UnrealEditor(-Win64-DebugGame|-Cmd|-Win64-DebugGame-Cmd)?|RTS_Survival(-Win64-\w+)?)\.exe$' -and
    (([string]$_.CommandLine).Replace('/', '\').IndexOf($project, [StringComparison]::OrdinalIgnoreCase) -ge 0 -or
     $_.CommandLine -notmatch '\.uproject')
} | Select-Object -ExpandProperty ProcessId
"""
    result = subprocess.run(["powershell", "-NoProfile", "-Command", query], cwd=ROOT, check=True,
                            capture_output=True, text=True)
    if result.stdout.strip():
        pids = ", ".join(result.stdout.split())
        raise RuntimeError(f"close the project's editor and game processes before swapping (PIDs {pids})")


def swap(stems, target):
    source = BACKUP if target == "old" else WAY_BACK / "new"
    missing = [stem for stem in stems if not (source / stem).with_suffix(".uasset").is_file()]
    if missing:
        raise RuntimeError(f"snapshot {target!r} is incomplete. Run keep after a verified build.")
    current = state(file_list(stems))
    other = [str(path) for path, version in current.items() if version == "other"]
    if other:
        raise RuntimeError("files differ from both snapshots. No swap was made:\n" + "\n".join(other))
    changes = [path for path, version in current.items() if version not in (target, "same")]
    for path in changes:
        if (ROOT / path).exists():
            with (ROOT / path).open("r+b"):
                pass

    WAY_BACK.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix="swap_", dir=WAY_BACK) as temporary:
        stage = Path(temporary)
        for path in changes:
            if (source / path).is_file():
                (stage / path).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source / path, stage / path)
        replaced = []
        try:
            for path in changes:
                if (stage / path).is_file():
                    (stage / path).replace(ROOT / path)
                else:
                    (ROOT / path).unlink()
                replaced.append(path)
        except OSError:
            for path in reversed(replaced):
                prior = (BACKUP if current[path] == "old" else WAY_BACK / "new") / path
                if prior.is_file():
                    atomic_write(ROOT / path, lambda copy: shutil.copy2(prior, copy))
                else:
                    (ROOT / path).unlink()
            raise


def report(stems):
    if not stems:
        print("No WheelFleet assets have been backed up.")
        return 0
    current = state(file_list(stems))
    counts = ", ".join(f"{name} {list(current.values()).count(name)}" for name in ("old", "new", "same", "other"))
    print(f"{len(current)} files across {len(stems)} packages: {counts}")
    for path, version in current.items():
        if version == "other":
            print(f"  {path}")
    return int("other" in current.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("check", "old", "new", "keep"))
    action = parser.parse_args().action
    try:
        if action == "check":
            return report(backed_up_packages())
        with asset_lock():
            stems = backed_up_packages()
            if not stems:
                raise RuntimeError("no WheelFleet assets have been backed up")
            if action == "keep":
                keep(stems)
            else:
                require_editors_closed()
                swap(stems, action)
            return report(stems)
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

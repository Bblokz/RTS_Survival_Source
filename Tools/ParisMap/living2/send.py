"""send.py <script.py | -c code> [--timeout s]   like ../paris_cmd.py, but it tries again while the editor is still writing the answer file."""
import os, runpy, sys, builtins, time
_open = builtins.open
def patient(path, *a, **k):
    for _ in range(100):
        try: return _open(path, *a, **k)
        except PermissionError:
            if "res_" not in os.path.basename(str(path)): raise
            time.sleep(0.2)
    return _open(path, *a, **k)
_remove = os.remove
def patient_remove(path):
    for _ in range(100):
        try: return _remove(path)
        except PermissionError: time.sleep(0.2)
    print("(answer file left behind: %s)" % path)
builtins.open, os.remove = patient, patient_remove
sys.argv[0] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "paris_cmd.py")
runpy.run_path(sys.argv[0], run_name="__main__")

"""python limited.py SECONDS command...   Runs a command and ends that process (only its own) when the time is up."""
import subprocess
import sys

process = subprocess.Popen(sys.argv[2:])
try:
    sys.exit(process.wait(timeout=float(sys.argv[1])))
except subprocess.TimeoutExpired:
    print("limited: time is up, ending pid %d" % process.pid, flush=True)
    process.kill()
    sys.exit(124)

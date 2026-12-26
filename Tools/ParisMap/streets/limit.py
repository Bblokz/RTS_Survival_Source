"""limit.py SECONDS command...: runs one command and ends that same process (by id) when it takes too long."""
import subprocess
import sys

p = subprocess.Popen(sys.argv[2:])
try:
    sys.exit(p.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    subprocess.run(["taskkill", "/F", "/T", "/PID", str(p.pid)])
    sys.exit(76)

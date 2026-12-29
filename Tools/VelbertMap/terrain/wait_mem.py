"""python wait_mem.py <GB> <minutes>: ends when Windows can reserve that much memory again (exit 0) or the time is over (1)."""
import os, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from run_locked import commit_free_gb
end = time.time() + 60 * float(sys.argv[2])
while commit_free_gb() < float(sys.argv[1]):
    if time.time() > end:
        sys.exit(1)
    time.sleep(5)

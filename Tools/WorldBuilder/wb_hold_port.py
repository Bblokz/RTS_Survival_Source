"""Keeps UDP port 7777 busy until the host's lobby listens on another one, then lets go: the case that lost the guest."""
import socket, sys, time
log, end = sys.argv[1], time.time() + 420
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
try:
    s.bind(("0.0.0.0", 7777)); print("holding 7777")
except OSError as e:
    print("7777 is taken already:", e)
while time.time() < end:
    try:
        text = open(log, encoding="utf-8", errors="ignore").read()
    except OSError:
        text = ""
    if "listening on port 77" in text:
        break
    time.sleep(0.5)
s.close(); print("released 7777")

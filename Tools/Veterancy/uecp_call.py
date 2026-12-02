"""Minimal UECP bridge client (raw socket; the bridge's chunked replies break normal HTTP clients).
Usage: python uecp_call.py <tool_name> '<json args>'   |   python uecp_call.py --list
The token is read from %LOCALAPPDATA%/UECP/session_token.txt at call time and never printed."""
import json, os, socket, sys

HOST, PORT, PATH = "127.0.0.1", 9855, "/uecp/RTS_Survival/mcp"


def post(payload, timeout=180):
    token = open(os.path.join(os.environ["LOCALAPPDATA"], "UECP", "session_token.txt"), encoding="utf-8").read().strip()
    body = json.dumps(payload).encode("utf-8")
    head = (f"POST {PATH} HTTP/1.1\r\nHost: {HOST}:{PORT}\r\nAuthorization: Bearer {token}\r\n"
            f"Content-Type: application/json\r\nAccept: application/json, text/event-stream\r\n"
            f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n").encode("utf-8")
    s = socket.create_connection((HOST, PORT), timeout=timeout)
    s.sendall(head + body)
    chunks = []
    try:
        while True:
            data = s.recv(65536)
            if not data:
                break
            chunks.append(data)
    except socket.timeout:
        pass
    s.close()
    raw = b"".join(chunks).decode("utf-8", "replace")
    text = raw.split("\r\n\r\n", 1)[1] if "\r\n\r\n" in raw else raw
    found = None
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("data:"):
            try:
                msg = json.loads(line[5:].strip())
            except ValueError:
                continue
            if isinstance(msg, dict) and "id" in msg:
                return msg
            found = found or msg
    if found is not None and "{" not in text.replace("data:", "", 1)[:0]:
        pass
    start = text.find("{")
    return json.loads(text[start:text.rfind("}") + 1])


if __name__ == "__main__":
    if sys.argv[1] == "--list":
        r = post({"jsonrpc": "2.0", "id": 1, "method": "tools/list", "params": {}})
        for t in r.get("result", {}).get("tools", []):
            print(t["name"], "-", (t.get("description") or "")[:100].replace("\n", " "))
    else:
        args = json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}
        r = post({"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": sys.argv[1], "arguments": args}})
        res = r.get("result", r)
        for c in res.get("content", []) if isinstance(res, dict) else []:
            print(c.get("text", c))
        if not (isinstance(res, dict) and res.get("content")):
            print(json.dumps(res)[:4000])

"""Minimal UECP MCP client for the live editor (raw socket: the server's chunked replies break normal HTTP clients).

  python uecp_client.py list [query]           -> tool names
  python uecp_client.py call <tool> <json>     -> result text
Token: %LOCALAPPDATA%/UECP/session_token.txt (read per call, never printed).
"""
import json
import os
import socket
import sys

HOST, PORT, PATH = '127.0.0.1', 9855, '/uecp/RTS_Survival/mcp'


def _token():
    with open(os.path.join(os.environ['LOCALAPPDATA'], 'UECP', 'session_token.txt'), encoding='utf-8') as f:
        return f.read().strip()


def rpc(method, params=None, timeout=900):
    body = json.dumps(dict(jsonrpc='2.0', id=1, method=method, params=params or {})).encode('utf-8')
    head = ('POST %s HTTP/1.1\r\nHost: %s:%d\r\nAuthorization: Bearer %s\r\nContent-Type: application/json\r\n'
            'Accept: application/json, text/event-stream\r\nContent-Length: %d\r\nConnection: close\r\n\r\n'
            % (PATH, HOST, PORT, _token(), len(body))).encode('utf-8')
    s = socket.create_connection((HOST, PORT), timeout=timeout)
    s.sendall(head + body)
    chunks = []
    while True:
        try:
            c = s.recv(65536)
        except socket.timeout:
            break
        if not c:
            break
        chunks.append(c)
    s.close()
    raw = b''.join(chunks).decode('utf-8', 'replace')
    status = raw.split('\r\n', 1)[0]
    payload = raw.split('\r\n\r\n', 1)[1] if '\r\n\r\n' in raw else raw
    data = [ln[5:] for ln in payload.splitlines() if ln.startswith('data:')]
    if data:  # SSE: one JSON document spread over many data: lines
        try:
            return json.loads('\n'.join(data), strict=False)
        except ValueError:
            pass
    for line in payload.splitlines():
        line = line.strip()
        if line.startswith('data:'):
            line = line[5:].strip()
        if line.startswith('{'):
            try:
                return json.loads(line, strict=False)
            except ValueError:
                continue
    i = payload.find('{')
    if i >= 0:
        try:
            return json.loads(payload[i:payload.rfind('}') + 1], strict=False)
        except ValueError:
            pass
    raise RuntimeError('no JSON in reply: %s %s' % (status, payload[:300]))


def call(tool, args, timeout=900):
    r = rpc('tools/call', dict(name=tool, arguments=args), timeout)
    if 'error' in r:
        raise RuntimeError(json.dumps(r['error'])[:800])
    res = r.get('result', {})
    return '\n'.join(c.get('text', '') for c in res.get('content', []) if c.get('type') == 'text'), res.get('isError')


if __name__ == '__main__':
    if sys.argv[1] == 'list':
        q = sys.argv[2].lower() if len(sys.argv) > 2 else ''
        for t in rpc('tools/list')['result']['tools']:
            if q in (t['name'] + t.get('description', '')).lower():
                print(t['name'], '|', t.get('description', '')[:150].replace('\n', ' '))
    else:
        text, err = call(sys.argv[2], json.loads(sys.argv[3]))
        print(('ERROR ' if err else '') + text)

"""Bridge helpers for the MG tower tools: act(action, **params) -> parsed JSON (exits on failure), run_python(code)."""
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'NomadicDeploy'))
import uecp_call  # noqa: E402


def act(action, quiet=False, **params):
    text = uecp_call.call('call_action', {'action': action, 'params': params})
    try:
        data = json.loads(text, strict=False)
    except ValueError:
        print('FAILED (not JSON)', action, text[:900])
        sys.exit(1)
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False):
        print('FAILED', action, json.dumps(params)[:300], '->', text[:1500])
        sys.exit(1)
    return data


def run_python(code, description='mgtower'):
    text = uecp_call.call('call_action', {'action': 'execute_python', 'params': {'code': code, 'description': description}})
    out = uecp_call.unwrap(text)
    if 'Traceback' in out or 'ERROR' in out:
        print('FAILED python', description, out[:3000])
        sys.exit(1)
    return out


def nodes_summary(snapshot):
    lines = []
    for n in snapshot.get('nodes', []):
        det = n.get('detail', {})
        label = det.get('function') or det.get('struct') or det.get('var') or det.get('name') or det.get('summary')
        pins = []
        for p in n.get('pins', []):
            links = ['%s.%s' % (c['node_id'][:6], c['pin']) for c in p.get('connected_to', [])]
            if p.get('default_value') not in (None, '') or links:
                pins.append('%s=%s%s' % (p['name'], p.get('default_value', ''), ('->' + ','.join(links)) if links else ''))
        lines.append('%s %s %s | %s' % (n['id'][:6], n.get('op'), label, '; '.join(pins)))
    return '\n'.join(lines)


if __name__ == '__main__':
    bp, graph = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else 'EventGraph')
    print(nodes_summary(act('get_graph_snapshot', blueprint_path=bp, graph_name=graph, view='compact')))

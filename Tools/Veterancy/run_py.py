"""Send a local python file's code to the live editor through UECP execute_python (inline code, never `py file`)."""
import json, subprocess, sys
code = open(sys.argv[1], encoding='utf-8').read()
r = subprocess.run([sys.executable, __file__.replace('run_py.py', 'uecp_call.py'), 'call_action',
                    json.dumps({"action": "execute_python", "params": {"code": code, "description": sys.argv[1]}})],
                   capture_output=True, text=True, encoding='utf-8')
print(r.stdout[:3000], r.stderr[:2000])

"""Which files on disk name my old effect copies NS_WAR_Vault_*? Package names stand as plain text in every .uasset and .umap.
Searches all of Content (maps and external actors too), Config, the Warsaw C++, tools and saved lists. Writes old_effects_free.txt only when there is no user."""
import os

ROOT = 'D:/UE5Projects/RTS_Survival/'
PROOF = ROOT + 'Saved/Warsaw/vault/old_effects_free.txt'
KEY = 'NS_WAR_Vault_'
OWN = ('Effects/' + KEY,)
if os.path.exists(PROOF):
    os.remove(PROOF)
users, seen, size, unread = [], 0, 0, []
places = [('Content/RTS_Survival', ('.uasset', '.umap')), ('Content/__ExternalActors__', ('.uasset',)), ('Content/__ExternalObjects__', ('.uasset',)), ('Config', ('.ini',)),
          ('Source/RTS_Survival', ('.h', '.cpp')), ('Source/Tools/WarsawMap', ('.py', '.json')), ('Saved/Warsaw', ('.json', '.py'))]
a, w = KEY.encode(), KEY.encode('utf-16-le')
for top, kinds in places:
    for folder, _, names in os.walk(ROOT + top):
        for n in names:
            p = os.path.join(folder, n).replace('\\', '/')
            if not n.endswith(kinds) or (OWN[0] in p) or p.endswith(('old_effect_users.py', 'vault_build.py')):
                continue
            hit, tail = False, b''
            try:
                with open(p, 'rb') as f:
                    while chunk := f.read(1 << 24):
                        size += len(chunk)
                        hit = hit or a in tail + chunk or w in tail + chunk
                        tail = chunk[-64:]
            except OSError as e:
                unread.append('%s (%s)' % (p, e.strerror))
                continue
            seen += 1
            if hit:
                users.append(p[len(ROOT):])
print('%d files, %.1f GB searched, %d not readable' % (seen, size / 1e9, len(unread)))
for x in unread[:10]:
    print('NOT READ', x)
for x in users:
    print('USER', x)
if not users and not unread:
    open(PROOF, 'w').write('no user in %d files' % seen)
    print('FREE')

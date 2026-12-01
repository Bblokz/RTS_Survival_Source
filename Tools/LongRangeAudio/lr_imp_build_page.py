"""Long-range IMPACT rollout, step 4: local listen page  Saved/LongRangeAudio/rollout_impacts/listen.html

  python lr_imp_build_page.py

One row per impact cue: the original close-up impact, its 4 far variations (loudness-matched, so you judge character,
not level) and a "camera pulls away" walk (the in-game balance: close impact + far layer at 20/60/120/250/far m).
Cues that reuse another cue's far layer are listed under that cue. Rows can be flagged "needs work" with a note
(kept in the browser); "Copy flagged" puts them on the clipboard as JSON.
"""
import html
import json
import os

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'
ORDER = ['SmallCaliber', 'Medium', 'Heavy', 'SuperHeavy']
TITLES = {'SmallCaliber': 'Small calibre (20–37 mm autocannons)', 'Medium': 'Medium calibre (37–76 mm)',
          'Heavy': 'Heavy calibre (75–90 mm, rail guns)', 'SuperHeavy': 'Super heavy (100 mm+, howitzers, mortars, bombs)'}


def collect():
    cat = {e['id']: e for e in json.load(open(ROOT + 'catalog.json'))}
    classes = json.load(open(ROOT + 'classes.json'))['classes']
    rows, aliases = [], {}
    for cid in sorted(cat):
        spec = json.load(open(ROOT + 'specs/%s.json' % cid))
        if spec.get('same_as'):
            aliases.setdefault(spec['same_as'], []).append(cid)
            continue
        m = json.load(open(ROOT + 'out/%s/metrics.json' % cid))
        o = m['options']['A']
        rows.append(dict(id=cid, cls=cat[cid]['cls'], label=spec['label'], about=spec['about'],
                         family=spec.get('family', ''), blurb=spec['options'][0]['blurb'], n=o['variants'],
                         walk=o['walk_distances_m'], ring=o['ring_s'], gain=o['far_gain'],
                         users=cat[cid]['users'], small_arms=cat[cid]['small_arms_users'],
                         reach=int(classes[cat[cid]['cls']]['att'][-1][0])))
    for r in rows:
        r['aliases'] = aliases.get(r['id'], [])
    return rows


def row_html(r):
    b = lambda f, t, cls='': '<button class="p %s" data-src="web/%s/%s">%s</button>' % (cls, r['id'], f, t)  # noqa: E731
    vars_ = ''.join(b('A_v%d.mp3' % k, 'Far %d' % k) for k in range(1, r['n'] + 1))
    walk = ' → '.join('%d m' % d for d in r['walk'])
    users = ', '.join(r['users'][:8]) + (' +%d more' % (len(r['users']) - 8) if len(r['users']) > 8 else '')
    extra = ''
    if r['aliases']:
        extra += '<div class="note">Also used for: %s (same waves, same far layer)</div>' % ', '.join(r['aliases'])
    if r['small_arms']:
        extra += ('<div class="note">Small-arms users keep their old impact (no far layer): %s</div>'
                  % html.escape(', '.join(r['small_arms'][:6])))
    return '''<article class="card" data-id="{id}">
 <div class="head"><h3>{label}</h3><span class="chip">{family}</span><span class="chip">heard to {reach} m</span>
  <label class="flag"><input type="checkbox"> needs work</label></div>
 <p class="blurb">{blurb}. <span class="mute">Tail {ring:.1f} s.</span></p>
 <div class="btns">{near}{vars}{walkb}</div>
 <div class="walk mute">Walk: {walk}</div>
 <details><summary>Used by</summary><p class="mute">{users}</p></details>{extra}
 <textarea placeholder="Note (optional)" rows="1"></textarea>
</article>'''.format(id=r['id'], label=html.escape(r['label']), family=r['family'].replace('_', ' '), reach=r['reach'],
                     blurb=html.escape(r['blurb']), ring=r['ring'], near=b('near.mp3', 'Original', 'near'),
                     vars=vars_, walkb=b('A_walk.mp3', 'Camera pulls away', 'walkb'), walk=walk,
                     users=html.escape(users), extra=extra)


PAGE = r"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Distant Impact Sounds</title>
<style>
:root{--bg:#f4f1ea;--panel:#fffdf8;--ink:#23211c;--mute:#6b665a;--line:#d9d3c4;--acc:#8a5a14;--accbg:#f3e3c6;--chip:#ebe6da}
@media (prefers-color-scheme:dark){:root{--bg:#1b1a17;--panel:#24231f;--ink:#ece7dc;--mute:#a59f90;--line:#3a3831;
--acc:#e0a94f;--accbg:#3b2f1b;--chip:#2f2d27}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,Segoe UI,sans-serif}
header{position:sticky;top:0;z-index:5;background:var(--bg);border-bottom:1px solid var(--line);padding:12px 16px}
h1{font-size:19px;margin:0 0 4px}h2{font-size:16px;margin:22px 16px 8px}
main{max-width:1100px;margin:0 auto;padding-bottom:40px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:8px;margin:8px 16px;padding:10px 12px}
.head{display:flex;flex-wrap:wrap;gap:8px;align-items:center}.head h3{font-size:15px;margin:0;flex:1 1 auto}
.chip{background:var(--chip);border-radius:10px;padding:1px 8px;font-size:12px;color:var(--mute)}
.blurb{margin:4px 0}.mute{color:var(--mute)}.note{font-size:13px;color:var(--acc);margin-top:4px}
.btns{display:flex;flex-wrap:wrap;gap:6px;margin:6px 0}
button.p{border:1px solid var(--line);background:var(--chip);color:var(--ink);border-radius:6px;padding:5px 10px;
font:inherit;font-size:14px;cursor:pointer}button.p.near{border-color:var(--acc)}button.p.walkb{background:var(--accbg)}
button.p.on{outline:2px solid var(--acc)}.walk{font-size:13px}
details{font-size:13px;margin-top:4px}textarea{width:100%;margin-top:6px;background:var(--bg);color:var(--ink);
border:1px solid var(--line);border-radius:6px;font:inherit;font-size:13px;padding:4px 6px;display:none}
.card.flagged{border-color:var(--acc)}.card.flagged textarea{display:block}
.flag{font-size:13px;color:var(--mute)}.tools{display:flex;flex-wrap:wrap;gap:8px;align-items:center;font-size:13px}
.tools button{font:inherit;font-size:13px;padding:3px 10px;border-radius:6px;border:1px solid var(--line);
background:var(--chip);color:var(--ink);cursor:pointer}
</style></head><body>
<header><h1>Distant impact sounds</h1>
<div class="tools"><span class="mute">__COUNT__ impact sounds. "Original" = close up; "Far 1–4" = the distant layer
(level-matched); "Camera pulls away" = close impact + far layer as you zoom out.</span>
<button id="stop">Stop</button><button id="copy">Copy flagged</button><span id="msg" class="mute"></span></div>
</header><main>__BODY__</main>
<audio id="au" preload="none"></audio>
<script>
const au=document.getElementById('au');let cur=null;
document.querySelectorAll('button.p').forEach(b=>b.addEventListener('click',()=>{
 if(cur===b&&!au.paused){au.pause();b.classList.remove('on');cur=null;return}
 if(cur)cur.classList.remove('on');au.src=b.dataset.src;au.play();b.classList.add('on');cur=b}));
au.addEventListener('ended',()=>{if(cur)cur.classList.remove('on');cur=null});
document.getElementById('stop').onclick=()=>{au.pause();if(cur)cur.classList.remove('on');cur=null};
const KEY='rr_impact_far_flags';let st={};try{st=JSON.parse(localStorage.getItem(KEY)||'{}')}catch(e){}
function save(){try{localStorage.setItem(KEY,JSON.stringify(st))}catch(e){}}
document.querySelectorAll('.card').forEach(c=>{const id=c.dataset.id,cb=c.querySelector('input'),ta=c.querySelector('textarea');
 if(st[id]){cb.checked=true;c.classList.add('flagged');ta.value=st[id].note||''}
 cb.onchange=()=>{c.classList.toggle('flagged',cb.checked);if(cb.checked)st[id]={note:ta.value};else delete st[id];save()};
 ta.oninput=()=>{if(st[id]){st[id].note=ta.value;save()}}});
document.getElementById('copy').onclick=()=>{const t=JSON.stringify(st,null,1);
 (navigator.clipboard?navigator.clipboard.writeText(t):Promise.reject()).then(()=>msg('Copied '+Object.keys(st).length))
 .catch(()=>{prompt('Copy:',t)})};
function msg(t){const m=document.getElementById('msg');m.textContent=t;setTimeout(()=>m.textContent='',2500)}
</script></body></html>"""


def main():
    rows = collect()
    body = ''
    for cls in ORDER:
        rs = [r for r in rows if r['cls'] == cls]
        if rs:
            body += '<h2>%s</h2>' % TITLES[cls] + ''.join(row_html(r) for r in rs)
    out = ROOT + 'listen.html'
    open(out, 'w', encoding='utf-8').write(PAGE.replace('__BODY__', body).replace('__COUNT__', str(len(rows))))
    print('wrote', out, len(rows), 'rows')


if __name__ == '__main__':
    main()

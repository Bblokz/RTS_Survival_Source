"""Long-range rollout, step 4: build the local picker page  Saved/LongRangeAudio/rollout/picker.html

  python lr_build_picker.py

One card per launch cue: original close-up sound, 3 directions (A/B/C) with 4 loudness-matched variations each and a
"camera pulls away" walk (in-game balance). Picks + notes live in the browser (localStorage) and are exported as JSON
(copy to clipboard / download picks.json) for the implementation step.
"""
import json
import os

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/'
GROUP_TITLES = {
    'G1_infantry': 'Infantry weapons', 'G2_mgs': 'Machine guns', 'G3_autocannon_20_30': 'Autocannons 20–35 mm',
    'G4_37_50mm': 'Guns 37–50 mm', 'G5_medium_50_76': 'Medium guns 50–85 mm',
    'G6_heavy_75_88': 'Heavy guns 75–88 mm + rail/laser', 'G7_superheavy': 'Super-heavy guns + artillery',
    'G8_mortar_rocket': 'Mortars, launchers + rockets',
}
DEMO = {'Kar', 'MP40_Single', 'PumaMG', 'Flak88', 'MediumGeneral', '20MM_Auto'}
CLASS_RANGE = {'SmallArms': '260 m', 'SmallCaliber': '330 m', 'Medium': '480 m', 'Heavy': '620 m',
               'SuperHeavy': '800 m'}


def collect():
    catalog = {e['id']: e for e in json.load(open(ROOT + 'catalog.json'))}
    groups = json.load(open(ROOT + 'groups.json'))
    cards = []
    for g, ids in groups.items():
        for cid in ids:
            e = catalog[cid]
            spec, met = None, None
            if os.path.isfile(ROOT + 'specs/%s.json' % cid):
                spec = json.load(open(ROOT + 'specs/%s.json' % cid))
            if os.path.isfile(ROOT + 'out/%s/metrics.json' % cid):
                met = json.load(open(ROOT + 'out/%s/metrics.json' % cid))
            opts = []
            if spec and met:
                for o in spec['options']:
                    m = met['options'].get(o['key'], {})
                    n = m.get('variants', 0)
                    opts.append(dict(key=o['key'], name=o.get('name', o['key']), blurb=o.get('blurb', ''),
                                     ring=m.get('ring_s'), variants=n))
            cards.append(dict(id=cid, group=g, cls=e['cls'], label=(spec or {}).get('label') or e['cue_name'],
                              about=(spec or {}).get('about', ''), cue=e['cue_name'], users=e['users'],
                              user_count=e['user_count'], demo=cid in DEMO, ready=bool(opts), options=opts))
    return groups, cards


PAGE = r"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Distant Weapon Sounds</title>
<style>
:root{--bg:#f4f1ea;--panel:#fffdf8;--ink:#23211c;--mute:#6b665a;--line:#d9d3c4;--acc:#8a5a14;--accbg:#f3e3c6;
--pick:#2f6b3a;--pickbg:#dcefdc;--chip:#ebe6da}
@media (prefers-color-scheme:dark){:root{--bg:#1b1a17;--panel:#24231f;--ink:#ece7dc;--mute:#a59f90;--line:#3a3831;
--acc:#e0a94f;--accbg:#3b2f1b;--pick:#8fd19b;--pickbg:#1f3523;--chip:#2f2d27}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,Segoe UI,sans-serif}
header{position:sticky;top:0;z-index:5;background:var(--bg);border-bottom:1px solid var(--line);padding:12px 20px}
h1{font-size:19px;margin:0 0 6px}.row{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.prog{font-weight:600}.bar{flex:1;min-width:120px;height:8px;background:var(--chip);border-radius:4px;overflow:hidden}
.bar>i{display:block;height:100%;background:var(--pick);width:0}
button,select,input{font:inherit;color:var(--ink)}
.btn{background:var(--panel);border:1px solid var(--line);border-radius:6px;padding:5px 10px;cursor:pointer}
.btn:hover{border-color:var(--acc)}.btn.primary{background:var(--acc);color:#fff;border-color:var(--acc)}
select,input[type=search]{background:var(--panel);border:1px solid var(--line);border-radius:6px;padding:5px 8px}
main{max-width:1280px;margin:0 auto;padding:12px 20px 80px}
.intro{color:var(--mute);margin:8px 0 18px;max-width:900px}
h2{font-size:16px;margin:26px 0 10px;padding-bottom:4px;border-bottom:2px solid var(--line)}
.card{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:14px;margin:0 0 14px}
.card.picked{border-color:var(--pick)}
.head{display:flex;flex-wrap:wrap;gap:8px 14px;align-items:baseline}.head b{font-size:16px}
.chip{background:var(--chip);border-radius:20px;padding:1px 9px;font-size:12px;color:var(--mute)}
.chip.demo{background:var(--accbg);color:var(--acc)}
.about{color:var(--mute);font-size:13px;margin:4px 0 10px}
details{font-size:12px;color:var(--mute);margin:0 0 10px}summary{cursor:pointer}
.opts{display:grid;grid-template-columns:150px repeat(3,1fr);gap:10px}
@media (max-width:820px){.opts{grid-template-columns:1fr}}
.orig,.opt{border:1px solid var(--line);border-radius:8px;padding:10px}
.opt{cursor:pointer}.opt:hover{border-color:var(--acc)}
.opt.sel{border:2px solid var(--pick);background:var(--pickbg);padding:9px}
.k{display:inline-block;width:22px;height:22px;border-radius:50%;background:var(--chip);text-align:center;
font-weight:700;line-height:22px;margin-right:6px}.opt.sel .k{background:var(--pick);color:#fff}
.name{font-weight:600}.blurb{font-size:13px;color:var(--mute);margin:4px 0 8px;min-height:36px}
.play{display:flex;flex-wrap:wrap;gap:5px}.pb{border:1px solid var(--line);background:var(--bg);border-radius:5px;
padding:3px 8px;cursor:pointer;font-size:13px}.pb:hover{border-color:var(--acc)}.pb.on{background:var(--acc);color:#fff;border-color:var(--acc)}
.note{width:100%;margin-top:10px;background:var(--bg);border:1px solid var(--line);border-radius:6px;padding:6px 8px;font:inherit;font-size:13px;color:var(--ink)}
.missing{color:var(--mute);font-style:italic}
.toast{position:fixed;bottom:18px;left:50%;transform:translateX(-50%);background:var(--ink);color:var(--bg);
padding:8px 14px;border-radius:8px;opacity:0;transition:opacity .2s}.toast.show{opacity:1}
textarea.io{width:100%;height:120px;font:12px monospace;background:var(--panel);color:var(--ink);border:1px solid var(--line);border-radius:6px}
footer{color:var(--mute);font-size:13px;max-width:900px}
</style></head><body>
<header>
 <h1>Distant weapon sounds — pick one direction per weapon</h1>
 <div class="row">
  <span class="prog" id="prog"></span><span class="bar"><i id="bari"></i></span>
  <select id="fgroup"><option value="">All groups</option></select>
  <select id="fstate"><option value="">All</option><option value="open">Not picked yet</option><option value="done">Picked</option></select>
  <input type="search" id="q" placeholder="Search weapon / unit">
  <button class="btn" id="stop" title="Esc">■ Stop</button>
  <button class="btn primary" id="copy">Copy picks</button>
  <button class="btn" id="dl">Download picks.json</button>
  <button class="btn" id="imp">Import</button>
 </div>
</header>
<main>
<p class="intro">Each card is one weapon launch sound in the game. <b>Original</b> is today's close-up sound.
<b>A / B / C</b> are three directions for how it sounds far away. <b>1–4</b> play the variations of a direction
(volume-matched, so you judge character, not loudness); the game picks one at random per shot.
<b>Walk</b> plays the real cue as the camera pulls away: 20 m, 60 m, 120 m, 250 m, then near the edge of its range, at in-game balance.
Click a direction card to pick it; add a note if you want it tweaked (e.g. "B but shorter tail").
Picks are saved in this browser; when done press <b>Copy picks</b> and paste the result in the chat
(or <b>Download picks.json</b>). Keys: <b>Esc</b> stop.</p>
<div id="iobox" style="display:none"><p>Paste picks JSON and press Load:</p><textarea class="io" id="io"></textarea>
<button class="btn" id="load">Load</button></div>
<div id="list"></div>
<footer><h2>Things noticed along the way (not changed)</h2>
<p>These came up while designing. Nothing was changed for them; tell me which ones you want fixed.</p>
<ul>
<li><b>Size class looks off</b> (decides how far a gun is heard): 12.7 mm DShK-type MG and the 25 mm 72-K AA are "medium" (480 m);
20/30 mm salvo AA guns are "medium"; the 8 cm mortar grenade weapon is "super heavy" (800 m) while the 21 cm Mörser is "heavy";
PTRS 50 mm is "small arms"; the M20 152 mm howitzer is "heavy"; the IS-2 and IS-3 share a gun but differ (super heavy / heavy).</li>
<li><b>Cues shared by unlike weapons</b>: the Maxim and the MG 42 bunker play the DShK sound; rocket launchers (Sd.Kfz. rockets,
rocket shields, Pz 38(t) missile) use the Brummbär howitzer cue; Soviet B-4 / ML-20 pits use the German Mörser cue; the ISU-152 uses
the German 128 mm cue; Mauser / M1895 pistols use the StG 44 cue; the Kar98k sniper uses the Mosin sniper cue.</li>
<li><b>Close-up cue oddities</b>: the SU-85 plays the ZiS-3 waves pitched up ~2x (smaller than the ZiS-3 up close);
the NS-37 close-up rings ~5 s per round at 4 rounds/s, which stacks; the Vulture sniper cue mixes in bullet fly-by whooshes.</li>
<li><b>A few recordings were left out</b> of the distant versions because they differ too much from the rest of their set
(e.g. one Panzerfaust, one MP40, one Panther, one 128 mm take); the close-up cue still plays them.</li>
</ul>
<h2>Not in this list</h2>
<p>Bomb releases, flares, the ICBM, off-map barrage and world-map battery fire are not weapon launch cues on units;
their far sound is the explosion itself. They are left out on purpose.</p></footer>
</main>
<div class="toast" id="toast"></div>
<audio id="au" preload="none"></audio>
<script>
const DATA=__DATA__, GROUPS=__GROUPS__, RANGE=__RANGE__;
const KEY='rts_far_picks_v1';
let st={picks:{},notes:{}};
try{const s=JSON.parse(localStorage.getItem(KEY)||'null');if(s&&s.picks)st=s;}catch(e){}
function save(){try{localStorage.setItem(KEY,JSON.stringify(st));}catch(e){}prog();}
const au=document.getElementById('au');let onBtn=null;
function play(src,btn){if(onBtn)onBtn.classList.remove('on');if(onBtn===btn&&!au.paused){au.pause();onBtn=null;return;}
 au.src=src;au.currentTime=0;au.play().catch(()=>{});onBtn=btn;btn.classList.add('on');}
au.addEventListener('ended',()=>{if(onBtn)onBtn.classList.remove('on');onBtn=null;});
function stop(){au.pause();if(onBtn)onBtn.classList.remove('on');onBtn=null;}
document.getElementById('stop').onclick=stop;
document.addEventListener('keydown',e=>{if(e.key==='Escape')stop();});
function esc(s){return String(s??'').replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));}
function toast(t){const el=document.getElementById('toast');el.textContent=t;el.classList.add('show');setTimeout(()=>el.classList.remove('show'),1800);}
function pb(label,src,title){return `<button class="pb" data-src="${src}" title="${esc(title||'')}">${label}</button>`;}
function card(c){
 const p=st.picks[c.id];const users=c.users.join(', ');
 let h=`<div class="card ${p?'picked':''}" id="c_${c.id}" data-id="${c.id}"><div class="head"><b>${esc(c.label)}</b>
 <span class="chip">${esc(c.cls)} · heard to ${RANGE[c.cls]||''}</span><span class="chip">${c.user_count} unit${c.user_count==1?'':'s'}</span>
 ${c.demo?'<span class="chip demo">in the demo you heard — A is closest to it</span>':''}</div>
 <div class="about">${esc(c.about)} <span class="chip">${esc(c.cue)}</span></div>
 <details><summary>Used by</summary>${esc(users)}</details>`;
 if(!c.ready){return h+`<div class="missing">Still being designed.</div></div>`;}
 h+=`<div class="opts"><div class="orig"><div class="name">Original</div><div class="blurb">Today's close-up sound.</div>
 <div class="play">${pb('▶ Play',`web/${c.id}/near.mp3`)}</div></div>`;
 for(const o of c.options){
  let vs='';for(let i=1;i<=o.variants;i++)vs+=pb(i,`web/${c.id}/${o.key}_v${i}.mp3`,'variation '+i);
  h+=`<div class="opt ${p===o.key?'sel':''}" data-k="${o.key}"><div><span class="k">${o.key}</span><span class="name">${esc(o.name)}</span></div>
  <div class="blurb">${esc(o.blurb)}${o.ring?` <span class="chip">rings ~${o.ring}s</span>`:''}</div>
  <div class="play">${vs}${pb('Walk ▶',`web/${c.id}/${o.key}_walk.mp3`,'camera pulls away')}</div></div>`;}
 h+=`</div><input class="note" placeholder="Optional note for this weapon (e.g. 'B but less echo')" value="${esc(st.notes[c.id]||'')}"></div>`;
 return h;}
function render(){
 const g=document.getElementById('fgroup').value, s=document.getElementById('fstate').value, q=document.getElementById('q').value.toLowerCase();
 let h='';for(const [gk,title] of Object.entries(GROUPS)){
  const cs=DATA.filter(c=>c.group===gk&&(!g||g===gk)&&(!s||(s==='done')===!!st.picks[c.id])&&
   (!q||(c.label+' '+c.users.join(' ')+' '+c.cue+' '+c.about).toLowerCase().includes(q)));
  if(!cs.length)continue;const done=cs.filter(c=>st.picks[c.id]).length;
  h+=`<h2>${esc(title)} <span class="chip" data-g="${gk}" data-n="${cs.length}">${done}/${cs.length} picked</span></h2>`+cs.map(card).join('');}
 document.getElementById('list').innerHTML=h||'<p class="missing">Nothing matches.</p>';prog();}
function prog(){const n=DATA.filter(c=>st.picks[c.id]).length;document.getElementById('prog').textContent=`${n} / ${DATA.length} picked`;
 document.getElementById('bari').style.width=(100*n/DATA.length)+'%';}
const fg=document.getElementById('fgroup');for(const [k,t] of Object.entries(GROUPS)){const o=document.createElement('option');o.value=k;o.textContent=t;fg.appendChild(o);}
['fgroup','fstate'].forEach(i=>document.getElementById(i).onchange=render);document.getElementById('q').oninput=render;
document.getElementById('list').addEventListener('click',e=>{
 const b=e.target.closest('.pb');if(b){e.stopPropagation();play(b.dataset.src,b);return;}
 const o=e.target.closest('.opt');if(!o)return;const c=o.closest('.card');const id=c.dataset.id;
 st.picks[id]=st.picks[id]===o.dataset.k?undefined:o.dataset.k;if(!st.picks[id])delete st.picks[id];save();
 c.querySelectorAll('.opt').forEach(x=>x.classList.toggle('sel',x.dataset.k===st.picks[id]));c.classList.toggle('picked',!!st.picks[id]);groupCounts();});
function groupCounts(){document.querySelectorAll('h2 .chip[data-g]').forEach(ch=>{const ids=[...document.querySelectorAll('.card')].filter(c=>DATA.find(d=>d.id===c.dataset.id&&d.group===ch.dataset.g));
 ch.textContent=ids.filter(c=>st.picks[c.dataset.id]).length+'/'+ch.dataset.n+' picked';});}
document.getElementById('list').addEventListener('input',e=>{if(!e.target.classList.contains('note'))return;
 const id=e.target.closest('.card').dataset.id;const v=e.target.value.trim();if(v)st.notes[id]=v;else delete st.notes[id];save();});
function exportJson(){const out={picked:Object.keys(st.picks).length,total:DATA.length,picks:{}};
 for(const c of DATA){if(st.picks[c.id]||st.notes[c.id])out.picks[c.id]={pick:st.picks[c.id]||null,note:st.notes[c.id]||''};}
 return JSON.stringify(out,null,1);}
document.getElementById('copy').onclick=async()=>{const t=exportJson();try{await navigator.clipboard.writeText(t);toast('Picks copied — paste them in the chat');}
 catch(e){document.getElementById('iobox').style.display='block';document.getElementById('io').value=t;toast('Copy the text in the box');}};
document.getElementById('dl').onclick=()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([exportJson()],{type:'application/json'}));
 a.download='picks.json';a.click();};
document.getElementById('imp').onclick=()=>{const b=document.getElementById('iobox');b.style.display=b.style.display==='none'?'block':'none';};
document.getElementById('load').onclick=()=>{try{const j=JSON.parse(document.getElementById('io').value);
 for(const [id,v] of Object.entries(j.picks||{})){if(v.pick)st.picks[id]=v.pick;if(v.note)st.notes[id]=v.note;}save();render();toast('Loaded');}catch(e){toast('Not valid JSON');}};
render();
</script></body></html>"""


def main():
    groups, cards = collect()
    titles = {g: GROUP_TITLES.get(g, g) for g in groups}
    page = (PAGE.replace('__DATA__', json.dumps(cards)).replace('__GROUPS__', json.dumps(titles))
            .replace('__RANGE__', json.dumps(CLASS_RANGE)))
    with open(ROOT + 'picker.html', 'w', encoding='utf-8') as f:
        f.write(page)
    ready = sum(c['ready'] for c in cards)
    print('picker.html: %d cards, %d ready' % (len(cards), ready))


if __name__ == '__main__':
    main()

"""Writes Saved/ShellWhistle/index.html from report.json (run sw_build.py first). MP3 previews are embedded."""
import base64, html, json, os, subprocess

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUT = os.path.join(ROOT, "Saved", "ShellWhistle")

CSS = """
:root{--bg:#16181b;--card:#1f2226;--line:#30343a;--ink:#e6e3dc;--dim:#9a978f;--acc:#d9a441;--old:#7f8a96;--pick:#3f8f5a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,Segoe UI,Roboto,sans-serif}
main{max-width:1120px;margin:0 auto;padding:28px 20px 130px}
h1{font-size:24px;margin:0 0 6px}p.lede{color:var(--dim);margin:0 0 18px;max-width:820px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(520px,1fr));gap:16px}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px 16px 10px}
section.picked{border-color:var(--pick);background:#1d2a22}section.ref{border-style:dashed}
section h2{font-size:17px;margin:0;display:flex;gap:10px;align-items:center}
section h2 .k{font:600 13px ui-monospace,Consolas,monospace;background:#2b3138;border-radius:4px;padding:1px 7px;color:var(--acc)}
section h2 label{margin-left:auto;font-size:13px;font-weight:400;color:var(--dim);display:flex;gap:6px;align-items:center;cursor:pointer}
section h2 input{width:17px;height:17px;accent-color:var(--pick)}
.kind{font-size:12px;color:var(--acc);margin:2px 0 4px}.note{color:var(--dim);font-size:13px;margin:0 0 8px}
.row{display:grid;grid-template-columns:120px 1fr 50px;gap:8px;align-items:center;padding:3px 0}
.lab{font-size:13px}.lab small{color:var(--dim)}
button.play{background:none;border:1px solid var(--line);color:var(--ink);border-radius:6px;padding:5px 9px;cursor:pointer;width:100%;font:inherit;display:flex;align-items:center;gap:10px}
button.play:hover{border-color:var(--acc)}button.play.on{border-color:var(--acc);color:var(--acc)}
.bar{flex:1;height:6px;background:#2b2f34;border-radius:3px;overflow:hidden}.bar i{display:block;height:100%;width:0;background:var(--acc)}
.dur{color:var(--dim);font-size:12px;text-align:right}
.top{display:flex;gap:16px;align-items:center;flex-wrap:wrap;margin:0 0 18px;color:var(--dim);font-size:13px}
.top button{background:#2a2e33;border:1px solid var(--line);color:var(--ink);border-radius:6px;padding:5px 10px;cursor:pointer;font:inherit;font-size:13px}
#picks{position:fixed;left:0;right:0;bottom:0;background:#101214ee;border-top:1px solid var(--line);padding:10px 20px}
#picks .in{max-width:1120px;margin:0 auto;display:flex;gap:12px;align-items:center}
#picks textarea{flex:1;height:58px;background:#1a1c1f;color:var(--ink);border:1px solid var(--line);border-radius:6px;font:12px ui-monospace,Consolas,monospace;padding:6px;resize:none}
#picks button{background:var(--pick);color:#fff;border:0;border-radius:6px;padding:10px 14px;cursor:pointer;font:inherit;font-weight:600}
"""

JS = """
let cur=null,curBtn=null,raf=0,queue=[];
function stop(){if(cur){cur.pause();cur.currentTime=0}if(curBtn){curBtn.classList.remove('on');curBtn.querySelector('i').style.width='0'}cur=null;curBtn=null;cancelAnimationFrame(raf)}
function play(btn){const a=btn.parentElement.querySelector('audio');if(cur===a){stop();queue=[];return}stop();cur=a;curBtn=btn;
 a.volume=+document.getElementById('vol').value;btn.classList.add('on');a.play();
 const tick=()=>{if(cur!==a)return;btn.querySelector('i').style.width=(100*a.currentTime/(a.duration||1))+'%';raf=requestAnimationFrame(tick)};tick();
 a.onended=()=>{if(cur===a){const n=queue.shift();stop();if(n)setTimeout(()=>play(n),400)}}}
function playKind(c){stop();queue=[...document.querySelectorAll('button.play.'+c)];const f=queue.shift();if(f)play(f)}
function upd(){const p=[...document.querySelectorAll('section input:checked')].map(i=>i.value);
 document.querySelectorAll('section').forEach(s=>{const i=s.querySelector('h2 input');s.classList.toggle('picked',!!(i&&i.checked))});
 document.getElementById('out').value='Shell descent direction pick: '+(p.length?p.join(', '):'(none yet)')+'\\nNotes: '+document.getElementById('notes').value;
 localStorage.setItem('swPicks',JSON.stringify([...document.querySelectorAll('section input:checked')].map(i=>i.id)))}
function copyPicks(){const t=document.getElementById('out');t.select();navigator.clipboard.writeText(t.value).catch(()=>document.execCommand('copy'))}
addEventListener('DOMContentLoaded',()=>{try{JSON.parse(localStorage.getItem('swPicks')||'[]').forEach(id=>{const e=document.getElementById(id);if(e)e.checked=true})}catch(e){}
 document.querySelectorAll('section input').forEach(i=>i.addEventListener('change',upd));document.getElementById('notes').addEventListener('input',upd);upd()});
"""


def data_uri(rel):
    wav = os.path.join(OUT, rel)
    mp3 = os.path.join(OUT, "preview", rel.replace("/", "_")[:-4] + ".mp3")
    os.makedirs(os.path.dirname(mp3), exist_ok=True)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav, "-b:a", "160k", mp3], check=True)
    return "data:audio/mpeg;base64," + base64.b64encode(open(mp3, "rb").read()).decode()


def dur(rel):
    import soundfile as sf
    return sf.info(os.path.join(OUT, rel)).duration


def row(label, sub, rel, cls):
    return ('<div class="row"><div class="lab">%s <small>%s</small></div><div><button class="play %s" onclick="play(this)">'
            '&#9654;<span class="bar"><i></i></span></button><audio preload="auto" src="%s"></audio></div>'
            '<div class="dur">%.1f s</div></div>' % (html.escape(label), html.escape(sub), cls, data_uri(rel), dur(rel)))


def main():
    rep = json.load(open(os.path.join(OUT, "report.json")))
    ref = ('<section class="ref"><h2><span class="k">now</span>Current whistles (in game)</h2>'
           '<div class="kind">S_Artillery_Descent_1..3 &middot; LeFH 18, sFH 18, ML-20, B-4 pits</div>'
           '<p class="note">Clean tones gliding about 1.8 to 1.2 kHz over 0.4 to 0.8 s. Shown here for comparison.</p>'
           + "".join(row(o["name"][-1:] and "Wave %s" % o["name"][-1], "", o["file"], "dry") for o in rep["orig"])
           + row("+ impact", "", rep["orig_impact"], "imp") + row("Salvo of 5", "", rep["orig_salvo"], "salvo")
           + "</section>")
    secs = []
    for d in rep["dirs"]:
        k = d["key"]
        rows = "".join(row("Variant %d" % (i + 1), "", v["file"], "dry") for i, v in enumerate(d["vars"]))
        rows += row("+ impact", "variant 2", d["impact"], "imp") + row("Salvo of 5", "with impacts", d["salvo"], "salvo")
        secs.append('<section><h2><span class="k">%s</span>%s<label><input type="checkbox" id="p_%s" value="%s %s">Pick</label></h2>'
                    '<div class="kind">%s</div><p class="note">%s</p>%s</section>'
                    % (k, html.escape(d["title"]), k, k, html.escape(d["title"]), html.escape(d["kind"]),
                       html.escape(d["note"]), rows))
    doc = ("<!DOCTYPE html><html lang=en><head><meta charset=utf-8><title>Incoming shell sound directions</title>"
           "<meta name=viewport content='width=device-width,initial-scale=1'><style>%s</style></head><body><main>"
           "<h1>Incoming artillery shell: 12 sound directions</h1>"
           "<p class=lede>Replacements for the descent whistle that plays as a howitzer shell comes down. Every sample ends "
           "on the exact moment of impact, as the game plays it. Each direction has three variants (about 1.6, 2.1 and 2.6 s, recorded ones vary; "
           "the cue would pick one at random), the middle one with an impact butted on, and a salvo of five shells with "
           "impacts, which is where the current whistles sound most arcade. All are level matched to the current waves. "
           "These are medium calibre (the current shared set); light and heaviest versions follow from the picked "
           "direction. Tick one, or a few if you want to hear a blend, add notes and copy the summary.</p>"
           "<div class=top><label>Volume <input id=vol type=range min=0 max=1 step=0.05 value=0.8></label>"
           "<button onclick=\"playKind('salvo')\">&#9654; Play every salvo</button>"
           "<button onclick=\"playKind('imp')\">&#9654; Play every + impact</button>"
           "<button onclick=\"stop();queue=[]\">&#9632; Stop</button></div>"
           "<div class=grid>%s%s</div></main><div id=picks><div class=in><textarea id=out readonly></textarea>"
           "<textarea id=notes placeholder='Notes (optional)' style='flex:.7'></textarea>"
           "<button onclick='copyPicks()'>Copy pick</button></div></div><script>%s</script></body></html>"
           % (CSS, ref, "".join(secs), JS))
    open(os.path.join(OUT, "index.html"), "w", encoding="utf-8").write(doc)
    print(os.path.join(OUT, "index.html"))


if __name__ == "__main__":
    main()

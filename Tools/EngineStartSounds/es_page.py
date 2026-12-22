"""Writes Saved/EngineStartSounds/index.html from report.json (run es_build.py first)."""
import base64, html, json, os, subprocess

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUT = os.path.join(ROOT, "Saved", "EngineStartSounds")

CSS = """
:root{--bg:#16181b;--card:#1f2226;--line:#30343a;--ink:#e6e3dc;--dim:#9a978f;--acc:#d9a441;--old:#7f8a96;--pick:#3f8f5a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,Segoe UI,Roboto,sans-serif}
main{max-width:1080px;margin:0 auto;padding:28px 20px 120px}
h1{font-size:24px;margin:0 0 6px}p.lede{color:var(--dim);margin:0 0 22px;max-width:760px}
.legend{display:flex;gap:18px;flex-wrap:wrap;margin:0 0 26px;color:var(--dim);font-size:13px}
.legend b{color:var(--ink)}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:18px 18px 8px;margin:0 0 22px}
section h2{font-size:18px;margin:0}section .cue{font:12px ui-monospace,Consolas,monospace;color:var(--dim)}
section .used{color:var(--dim);font-size:13px;margin:6px 0 14px}
.group{font-size:12px;letter-spacing:.08em;text-transform:uppercase;color:var(--dim);margin:12px 0 6px}
.row{display:grid;grid-template-columns:28px 230px 1fr 64px;gap:10px;align-items:center;padding:7px 8px;border-radius:7px;border:1px solid transparent}
.row:hover{background:#262a2f}.row.picked{border-color:var(--pick);background:#1d2a22}
.row input{width:18px;height:18px;accent-color:var(--pick)}
.name{font-weight:600}.name small{display:block;font-weight:400;color:var(--dim);font-size:12px}
.tag{display:inline-block;font-size:11px;padding:1px 6px;border-radius:4px;margin-right:6px;vertical-align:1px}
.tag.old{background:#2b3138;color:var(--old)}.tag.new{background:#3a2f18;color:var(--acc)}
button.play{background:none;border:1px solid var(--line);color:var(--ink);border-radius:6px;padding:6px 10px;cursor:pointer;width:100%;text-align:left;font:inherit;display:flex;align-items:center;gap:10px}
button.play:hover{border-color:var(--acc)}button.play.on{border-color:var(--acc);color:var(--acc)}
.bar{flex:1;height:6px;background:#2b2f34;border-radius:3px;overflow:hidden}.bar i{display:block;height:100%;width:0;background:var(--acc)}
.dur{color:var(--dim);font-size:12px;text-align:right}
.ab{display:flex;gap:8px;margin:10px 0 8px;flex-wrap:wrap}
.ab button{background:#2a2e33;border:1px solid var(--line);color:var(--ink);border-radius:6px;padding:5px 10px;cursor:pointer;font:inherit;font-size:13px}
.ab button:hover{border-color:var(--acc)}
#picks{position:fixed;left:0;right:0;bottom:0;background:#101214ee;border-top:1px solid var(--line);padding:10px 20px}
#picks .in{max-width:1080px;margin:0 auto;display:flex;gap:12px;align-items:center}
#picks textarea{flex:1;height:58px;background:#1a1c1f;color:var(--ink);border:1px solid var(--line);border-radius:6px;font:12px ui-monospace,Consolas,monospace;padding:6px;resize:none}
#picks button{background:var(--pick);color:#fff;border:0;border-radius:6px;padding:10px 14px;cursor:pointer;font:inherit;font-weight:600}
label.vol{color:var(--dim);font-size:13px;display:flex;gap:8px;align-items:center}
"""

JS = """
let cur=null,curBtn=null,raf=0;
function stop(){if(cur){cur.pause();cur.currentTime=0}if(curBtn){curBtn.classList.remove('on');curBtn.querySelector('i').style.width='0'}cur=null;curBtn=null;cancelAnimationFrame(raf)}
function play(btn){const a=btn.parentElement.querySelector('audio');if(cur===a){stop();return}stop();cur=a;curBtn=btn;
 a.volume=+document.getElementById('vol').value;btn.classList.add('on');a.play();
 const tick=()=>{if(cur!==a)return;btn.querySelector('i').style.width=(100*a.currentTime/(a.duration||1))+'%';raf=requestAnimationFrame(tick)};tick();
 a.onended=()=>{if(cur===a){const n=queue.shift();stop();if(n)setTimeout(()=>play(n),250)}}}
let queue=[];
function playAll(sec,sel){stop();queue=[...document.querySelectorAll('#'+sec+' '+sel+' button.play')];const f=queue.shift();if(f)play(f)}
function upd(){const out=[];document.querySelectorAll('section').forEach(s=>{const p=[...s.querySelectorAll('input:checked')].map(i=>i.value);
 s.querySelectorAll('.row').forEach(r=>r.classList.toggle('picked',r.querySelector('input').checked));
 out.push(s.dataset.cue+': '+(p.length?p.join(', '):'(no pick yet)'))});document.getElementById('out').value=out.join('\\n');
 localStorage.setItem('esPicks',JSON.stringify([...document.querySelectorAll('input:checked')].map(i=>i.id)))}
function copyPicks(){const t=document.getElementById('out');t.select();navigator.clipboard.writeText(t.value).catch(()=>document.execCommand('copy'))}
addEventListener('DOMContentLoaded',()=>{try{JSON.parse(localStorage.getItem('esPicks')||'[]').forEach(id=>{const e=document.getElementById(id);if(e)e.checked=true})}catch(e){}
 document.querySelectorAll('input[type=checkbox]').forEach(i=>i.addEventListener('change',upd));upd()});
"""


def data_uri(rel):
    """Embed a 192 kbps MP3 preview so the page works on its own (the WAVs next to it are the import files)."""
    wav = os.path.join(OUT, rel)
    mp3 = os.path.join(OUT, "preview", rel.replace("/", "_")[:-4] + ".mp3")
    os.makedirs(os.path.dirname(mp3), exist_ok=True)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav, "-b:a", "192k", mp3], check=True)
    return "data:audio/mpeg;base64," + base64.b64encode(open(mp3, "rb").read()).decode()


def row(sid, kind, name, file, title, sub, dur):
    tag = '<span class="tag old">in game</span>' if kind == "old" else '<span class="tag new">new</span>'
    cid = "%s__%s" % (sid, name)
    return ('<div class="row %s"><input type="checkbox" id="%s" value="%s" title="Pick">'
            '<div class="name">%s%s<small>%s</small></div>'
            '<div><button class="play" onclick="play(this)">&#9654;<span class="bar"><i></i></span></button>'
            '<audio preload="auto" src="%s"></audio></div><div class="dur">%.1f s</div></div>'
            % (kind, cid, html.escape(name), tag, html.escape(title), html.escape(sub), data_uri(file), dur))


def main():
    rep = json.load(open(os.path.join(OUT, "report.json")))
    parts = []
    for c in rep:
        sid = c["id"]
        rows_old = "".join(row(sid, "old", o["name"], o["file"], o["name"], "current wave in the cue", o["dur"])
                           for o in c["orig"])
        rows_new = "".join(row(sid, "new", n["name"], n["file"], "%s. %s" % (n["key"], n["title"]), n["note"], n["dur"])
                           for n in c["new"])
        parts.append(
            '<section id="s_%s" data-cue="%s"><h2>%s</h2><div class="cue">%s</div><div class="used">Used by: %s</div>'
            '<div class="ab"><button onclick="playAll(\'s_%s\',\'.olds\')">&#9654; Play all current</button>'
            '<button onclick="playAll(\'s_%s\',\'.news\')">&#9654; Play all new</button>'
            '<button onclick="playAll(\'s_%s\',\'\')">&#9654; Play everything</button></div>'
            '<div class="group">Current (the cue picks one of these at random)</div><div class="olds">%s</div>'
            '<div class="group">New versions</div><div class="news">%s</div></section>'
            % (sid, html.escape(c["cue"]), html.escape(c["label"]), html.escape(c["cue"]), html.escape(c["used"]),
               sid, sid, sid, rows_old, rows_new))
    doc = ("<!DOCTYPE html><html lang=en><head><meta charset=utf-8><title>Engine move-start sounds: old vs new</title>"
           "<meta name=viewport content='width=device-width,initial-scale=1'><style>%s</style></head><body><main>"
           "<h1>Engine move-start sounds</h1>"
           "<p class=lede>The one-shot that plays when a stationary vehicle gets a move order. Each section is one in-game "
           "cue; it picks one of the current waves at random. Tick everything you want to keep, old or new. You can tick "
           "several per cue (the cue randomises between them), then copy the summary at the bottom.</p>"
           "<div class=legend><span><b>A. Real pull-away</b>: cut from a real vehicle recording</span>"
           "<span><b>B. Own-loop rev</b>: the class's engine loops, idle gliding up into the drive loop</span>"
           "<span><b>C. New ElevenLabs</b>: new prompt, cleaned up</span>"
           "<label class=vol>Volume <input id=vol type=range min=0 max=1 step=0.05 value=0.8></label></div>"
           "<p class=lede style='font-size:13px'>All new versions are level matched to the current waves of the same cue "
           "and start with no lead-in silence. The Panther/Tiger cue (S_PantherG_Gas) is a real recording and is left out.</p>"
           "%s</main><div id=picks><div class=in><textarea id=out readonly></textarea>"
           "<button onclick='copyPicks()'>Copy picks</button></div></div><script>%s</script></body></html>"
           % (CSS, "".join(parts), JS))
    open(os.path.join(OUT, "index.html"), "w", encoding="utf-8").write(doc)
    print(os.path.join(OUT, "index.html"))


if __name__ == "__main__":
    main()

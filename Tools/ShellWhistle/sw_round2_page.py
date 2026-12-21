"""Writes Saved/ShellWhistle/round2/index.html (multi-pick per calibre) from round2/report2.json."""
import html, json, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import sw_page as P

OUT = P.OUT
JS = P.JS.replace("'swPicks'", "'sw2Picks'").replace(
    """function upd(){const p=[...document.querySelectorAll('section input:checked')].map(i=>i.value);
 document.querySelectorAll('section').forEach(s=>{const i=s.querySelector('h2 input');s.classList.toggle('picked',!!(i&&i.checked))});
 document.getElementById('out').value='Shell descent direction pick: '+(p.length?p.join(', '):'(none yet)')+'\\nNotes: '+document.getElementById('notes').value;""",
    """function upd(){const out=[];document.querySelectorAll('section[data-cal]').forEach(s=>{const p=[...s.querySelectorAll('input:checked')].map(i=>i.value);
 s.querySelectorAll('.row').forEach(r=>{const i=r.querySelector('input');if(i)r.classList.toggle('pk',i.checked)});
 out.push(s.dataset.cal+': '+(p.length?p.join(', '):'(none)'))});
 document.getElementById('out').value=out.join('\\n')+'\\nNotes: '+document.getElementById('notes').value;""")
CSS = P.CSS + """
.grid{grid-template-columns:1fr}.row{grid-template-columns:26px 150px 1fr 150px 50px}.row.pk{background:#1d2a22;border-radius:6px}
.row input{width:17px;height:17px;accent-color:var(--pick)}button.mini{padding:5px 8px}
"""


def btn(rel, cls):
    return ('<div><button class="play %s" onclick="play(this)">&#9654;<span class="bar"><i></i></span></button>'
            '<audio preload="auto" src="%s"></audio></div>' % (cls, P.data_uri(rel)))


def main(rnd="round2", report="report2.json", title="Grounded whistle: 8 light, 8 medium, 8 heavy", extra=""):
    rep = json.load(open(os.path.join(OUT, rnd, report)))
    secs = ['<section class="ref" data-ref><h2><span class="k">F1</span>Your pick from round 1 (SW_F_1, medium)</h2>'
            '<div class="row"><span></span><div class="lab">Reference</div>%s<span></span><div class="dur">%.1f s</div></div></section>'
            % (btn(rep["ref"], "ref"), P.dur(rep["ref"]))]
    blurb = {"Light": "LeFH 105 class: higher, thinner song, a bit shorter, 3 dB quieter.",
             "Medium": "sFH 18 / ML-20 class: the voicing you picked.",
             "Heavy": "B-4 203 class: low moaning song, heavy body of torn air, slower shell, 1.5 dB louder."}
    for c in rep["cals"]:
        rows = ""
        for it in c["items"]:
            old = btn(it["old"], "old").replace('class="play old"', 'class="play old mini" title="previous round version"') if it.get("old") else ""
            rows += ('<div class="row"><input type="checkbox" id="p_%s" value="%s"><div class="lab">%s</div>%s'
                     '<div style="display:flex;gap:4px">%s%s</div><div class="dur">%.2f s</div></div>'
                     % (it["name"], it["name"][-2:], it["name"], btn(it["file"], "dry " + c["name"]),
                        btn(it["impact"], "imp").replace('class="play imp"', 'class="play imp mini" title="+ impact"'),
                        old, it["dur"]))
        rows += ('<div class="row"><span></span><div class="lab">Salvo of 8 <small>all with impacts</small></div>%s'
                 '<span></span><div class="dur">%.1f s</div></div>' % (btn(c["salvo"], "salvo"), P.dur(c["salvo"])))
        secs.append('<section data-cal="%s"><h2><span class="k">%s</span>%s calibre'
                    '<button class="mini" style="margin-left:auto" onclick="playKind(\'%s\')">&#9654; Play all 8</button></h2>'
                    '<p class="note">%s Small buttons: with impact, and the previous round version for comparison.</p>%s</section>'
                    % (c["name"], c["name"][0], c["name"], c["name"], blurb[c["name"]], rows))
    doc = ("<!DOCTYPE html><html lang=en><head><meta charset=utf-8><title>%s</title>"
           "<meta name=viewport content='width=device-width,initial-scale=1'><style>%s</style></head><body><main>"
           "<h1>%s</h1>"
           "<p class=lede>Direction F, built around your 1.6 s pick. Tick every variant you want in the game for each "
           "calibre (the cue picks one at random each shot), then copy the summary. All end exactly on impact.%s</p>"
           "<div class=top><label>Volume <input id=vol type=range min=0 max=1 step=0.05 value=0.8></label>"
           "<button onclick=\"playKind('salvo')\">&#9654; Play the 3 salvos</button>"
           "<button onclick=\"stop();queue=[]\">&#9632; Stop</button></div>"
           "<div class=grid>%s</div></main><div id=picks><div class=in><textarea id=out readonly></textarea>"
           "<textarea id=notes placeholder='Notes (optional)' style='flex:.7'></textarea>"
           "<button onclick='copyPicks()'>Copy picks</button></div></div><script>%s</script></body></html>"
           % (title, CSS, title, extra, "".join(secs), JS))
    path = os.path.join(OUT, rnd, "index.html")
    open(path, "w", encoding="utf-8").write(doc)
    print(path)


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "round3":
        JS = JS.replace("'sw2Picks'", "'sw3Picks'")
        main("round3", "report3.json", "Grounded whistle, sharper: 8 light, 8 medium, 8 heavy",
             " Round 3: clean whistle core, crisper air, less processing. The third small button plays the round 2 "
             "version for comparison (same number; only 01 is the identical shell).")
    elif len(sys.argv) > 1 and sys.argv[1] == "round4":
        JS = JS.replace("'sw2Picks'", "'sw4Picks'")
        main("round4", "report4.json", "Grounded whistle, clean ending: 8 light, 8 medium, 8 heavy",
             " Round 4: as round 3, but the noise rush fades out over the last half second so the whistle carries the "
             "moment of impact. The third small button plays the round 3 version with the same number.")
    else:
        main()

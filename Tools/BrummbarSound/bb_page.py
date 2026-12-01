"""Brummbar launch + impact sounds: build the self-contained listening page from bb_lab.py's output.

  python bb_page.py   -> Saved/BrummbarSound/listen.html (base64 MP3s, opens offline)
Preview: .claude/launch.json "brummbar-sound" (port 8783) -> http://127.0.0.1:8783/listen.html
"""
import base64
import html
import json
import os
import subprocess

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/BrummbarSound/'
OUT = ROOT + 'out/'
BAND_NAMES = ['bass < 150 Hz', '150-400 Hz', '400-1500 Hz', '1.5-6 kHz', '> 6 kHz']


def mp3_uri(wav_name):
    target = OUT + wav_name[:-4] + '.mp3'
    subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', OUT + wav_name, '-b:a', '192k', target], check=True)
    with open(target, 'rb') as handle:
        return 'data:audio/mpeg;base64,' + base64.b64encode(handle.read()).decode('ascii')


def wave_svg(points):
    width, height, mid = 280, 44, 22
    step = width / len(points)
    top = ' '.join('%.1f,%.1f' % (i * step, mid - min(1.0, p) * (mid - 1)) for i, p in enumerate(points))
    bottom = ' '.join('%.1f,%.1f' % (i * step, mid + min(1.0, p) * (mid - 1)) for i, p in reversed(list(enumerate(points))))
    return ('<svg class="wave" viewBox="0 0 %d %d" preserveAspectRatio="none" aria-hidden="true">'
            '<polygon points="%s %s"/></svg>' % (width, height, top, bottom))


def bands_html(bands):
    cells = ''.join('<i class="b%d" style="flex:%.1f" title="%s: %.0f %%"></i>' % (i, max(b, 0.4), BAND_NAMES[i], b)
                    for i, b in enumerate(bands))
    return '<div class="bands">%s</div>' % cells


def card(kind, key, entry, clip_id, current=False, label=None, pair=True):
    letter = '&#9679;' if current else key
    title = label or (('Current: ' + entry['name']) if current else entry['name'])
    blurb = '<p>%s</p>' % html.escape(entry['blurb']) if entry.get('blurb') and not current else ''
    stats = '<span><b>%.0f %%</b> bass</span><span>rings <b>%.1f s</b></span>' % (entry['low_pct'], entry['t20_s'])
    return ('<article class="card%s" data-clip="%s" data-kind="%s" data-key="%s" tabindex="0" role="button" '
            'aria-label="Play %s %s">'
            '<header><span class="letter">%s</span><h3>%s</h3><span class="play" aria-hidden="true"></span></header>'
            '%s%s%s<footer>%s</footer></article>') % (
        ' current' if current else '', clip_id, kind if pair else '', key, kind, html.escape(title), letter,
        html.escape(title), blurb, wave_svg(entry['envelope']), bands_html(entry['bands_pct']), stats)


# (report key, kind for the pair player, heading, sub heading)
SECTIONS = [
    ('launch_merge', 'launch', 'Round 2 &middot; Launch: E merged with F', 'three merges, pick one. E and F from '
     'round 1 are the dashed cards'),
    ('impact_variations', 'impact', 'Round 2 &middot; Impact D Tr&uuml;mmer: the six variants',
     'these become the random picks of the impact cue. Dashed = current sounds'),
    ('launch', 'launch', 'Round 1 &middot; Launch', 'the gun firing'),
    ('impact', 'impact', 'Round 1 &middot; Impact', 'the 15 cm HE shell landing'),
]


def main():
    with open(OUT + 'report.json') as handle:
        report = json.load(handle)
    clips, sections = {}, []
    for report_key, kind, title, sub in SECTIONS:
        if report_key not in report:
            continue
        block = report[report_key]
        cards = []
        for index, ref in enumerate(block['references']):
            if report_key == 'launch_merge':  # E and F of round 1: same clips as their round 1 cards
                letter = 'EF'[index]
                clip_id = 'launch_' + letter
                cards.append(card(kind, letter, ref, clip_id, current=True, pair=False,
                                  label='Round 1: %s %s' % (letter, ref['name'])))
            else:
                clip_id = '%s_cur%d' % (kind, index)
                cards.append(card(kind, 'cur%d' % index, ref, clip_id, current=True,
                                  pair=report_key in ('launch', 'impact')))
            clips.setdefault(clip_id, None)
            if clips[clip_id] is None:
                clips[clip_id] = mp3_uri(ref['file'])
        current_html = ''.join(cards)
        cards = []
        for key, entry in block['candidates'].items():
            clip_id = '%s_%s' % (kind, key) if report_key in ('launch', 'impact') else '%s_%s' % (report_key, key)
            clips[clip_id] = mp3_uri(entry['file'])
            cards.append(card(kind, key, entry, clip_id))
        sections.append('<section><h2>%s <small>%s</small></h2><div class="grid cur">%s</div>'
                        '<div class="grid">%s</div></section>' % (title, sub, current_html, ''.join(cards)))
    page = PAGE.replace('/*CLIPS*/', json.dumps(clips)).replace('<!--SECTIONS-->', chr(10).join(sections))
    with open(ROOT + 'listen.html', 'w', encoding='utf-8') as handle:
        handle.write(page)
    print('listen.html %.1f MB, %d clips' % (os.path.getsize(ROOT + 'listen.html') / 1e6, len(clips)))


PAGE = r"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Brummbar sounds</title>
<style>
:root{--bg:#f3f1ec;--panel:#fffdf8;--ink:#23211d;--dim:#6d675c;--line:#d9d3c6;--accent:#a8431f;--accent-ink:#fff;
--bass:#b8452a;--b1:#c98a3a;--b2:#8a9a4a;--b3:#4f8f8a;--b4:#5b76a8;--wave:#8b8576}
@media (prefers-color-scheme:dark){:root{--bg:#191815;--panel:#23211d;--ink:#ece8de;--dim:#a39c8d;--line:#3a372f;
--accent:#e0733f;--accent-ink:#1a1408;--bass:#d9603f;--b1:#d19a4c;--b2:#a3b25e;--b3:#62a8a2;--b4:#7b95c6;--wave:#8d8778}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,"Segoe UI",sans-serif;padding:20px 16px 150px}
main{max-width:1180px;margin:0 auto}
h1{font-size:24px;margin:0 0 4px} h2{font-size:19px;margin:34px 0 10px;border-bottom:1px solid var(--line);padding-bottom:6px}
h2 small{font-weight:400;color:var(--dim);font-size:14px;margin-left:6px}
.lead{color:var(--dim);max-width:76ch;margin:0 0 6px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));gap:12px}
.grid.cur{margin-bottom:12px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:12px 14px;cursor:pointer;
display:flex;flex-direction:column;gap:8px;outline-offset:2px}
.card:hover{border-color:var(--accent)} .card.playing{border-color:var(--accent);box-shadow:0 0 0 2px var(--accent)}
.card.current{border-style:dashed}
.card header{display:flex;align-items:center;gap:10px}
.letter{font:700 20px/1 Georgia,serif;width:34px;height:34px;border-radius:50%;display:grid;place-items:center;
background:var(--accent);color:var(--accent-ink);flex:none}
.current .letter{background:var(--line);color:var(--dim);font-size:13px}
h3{margin:0;font-size:16px;flex:1;overflow-wrap:anywhere}
.play{width:0;height:0;border-left:13px solid var(--accent);border-top:8px solid transparent;border-bottom:8px solid transparent}
.playing .play{border:0;width:13px;height:14px;background:var(--accent)}
.card p{margin:0;color:var(--dim);font-size:13.5px;min-height:58px;overflow-wrap:anywhere}
.wave{width:100%;height:44px;display:block} .wave polygon{fill:var(--wave)} .playing .wave polygon{fill:var(--accent)}
.bands{display:flex;height:9px;border-radius:5px;overflow:hidden;gap:1px}
.bands i{display:block;min-width:2px}.b0{background:var(--bass)}.b1{background:var(--b1)}.b2{background:var(--b2)}
.b3{background:var(--b3)}.b4{background:var(--b4)}
.card footer{display:flex;justify-content:space-between;color:var(--dim);font-size:12.5px;font-variant-numeric:tabular-nums}
.legend{display:flex;flex-wrap:wrap;gap:6px 14px;color:var(--dim);font-size:12.5px;margin:10px 0 0}
.legend i{display:inline-block;width:10px;height:10px;border-radius:2px;margin-right:5px;vertical-align:-1px}
.bar{position:fixed;left:0;right:0;bottom:0;background:var(--panel);border-top:1px solid var(--line);padding:10px 16px}
.bar div{max-width:1180px;margin:0 auto;display:flex;flex-wrap:wrap;gap:8px 12px;align-items:center}
.bar label{color:var(--dim);font-size:13px}
select,button,input{font:inherit;color:var(--ink)}
select{background:var(--bg);border:1px solid var(--line);border-radius:6px;padding:5px 8px}
button{background:var(--accent);color:var(--accent-ink);border:0;border-radius:6px;padding:7px 14px;cursor:pointer;font-weight:600}
button.ghost{background:transparent;color:var(--ink);border:1px solid var(--line)}
</style></head><body><main>
<h1>Brummb&auml;r: new launch and impact sound</h1>
<p class="lead">Click a card to play it, click again to stop. Round 2 is on top: three merges of launch E and F to
pick from, and the six variants of impact D that will be the cue's random picks. Everything of one kind is equally
loud; the current game sounds are set to the same peak level.</p>
<p class="lead">The grey shape is the loudness over 3.6 seconds. The coloured strip shows where the energy sits: the
current sounds are about 90&nbsp;% bass, the candidates 28-45&nbsp;%, with the rest moved into punch and crack.</p>
<div class="legend"><span><i class="b0"></i>bass under 150 Hz</span><span><i class="b1"></i>150-400 Hz (weight)</span>
<span><i class="b2"></i>400-1500 Hz (punch)</span><span><i class="b3"></i>1.5-6 kHz (crack)</span>
<span><i class="b4"></i>above 6 kHz (air)</span></div>
<!--SECTIONS-->
</main>
<div class="bar"><div>
<label for="pl">Shot then hit:</label>
<select id="pl" aria-label="Launch for the pair"></select><select id="pi" aria-label="Impact for the pair"></select>
<label for="gap">gap</label>
<select id="gap"><option value="900">0.9 s</option><option value="1500" selected>1.5 s</option><option value="2500">2.5 s</option></select>
<button id="pair">Play pair</button><button id="stop" class="ghost">Stop</button>
<label for="vol">Volume</label><input id="vol" type="range" min="0" max="1" step="0.01" value="0.8">
</div></div>
<script>
const CLIPS = /*CLIPS*/;
const players = {}; let timer = null;
function player(id){ if(!players[id]){ const a = new Audio(CLIPS[id]); a.preload = 'auto';
  a.addEventListener('ended', () => mark(id, false)); players[id] = a; } return players[id]; }
function mark(id, on){ document.querySelectorAll('.card[data-clip="'+id+'"]').forEach(c => c.classList.toggle('playing', on)); }
function stopAll(){ clearTimeout(timer); for(const id in players){ players[id].pause(); players[id].currentTime = 0; mark(id, false); } }
function start(id){ const a = player(id); a.volume = +document.getElementById('vol').value; a.currentTime = 0;
  a.play(); mark(id, true); }
document.querySelectorAll('.card').forEach(card => {
  const go = () => { const id = card.dataset.clip; const was = card.classList.contains('playing'); stopAll(); if(!was) start(id); };
  card.addEventListener('click', go);
  card.addEventListener('keydown', e => { if(e.key === 'Enter' || e.key === ' '){ e.preventDefault(); go(); } });
});
function fill(select, kind){ document.querySelectorAll('.card[data-kind="'+kind+'"]').forEach(card => {
  const o = document.createElement('option'); o.value = card.dataset.clip;
  o.textContent = (card.classList.contains('current') ? '' : card.dataset.key + ' ') + card.querySelector('h3').textContent;
  select.appendChild(o); }); select.selectedIndex = 0; }
fill(document.getElementById('pl'), 'launch'); fill(document.getElementById('pi'), 'impact');
document.getElementById('pair').addEventListener('click', () => { stopAll(); start(document.getElementById('pl').value);
  timer = setTimeout(() => start(document.getElementById('pi').value), +document.getElementById('gap').value); });
document.getElementById('stop').addEventListener('click', stopAll);
document.getElementById('vol').addEventListener('input', e => { for(const id in players) players[id].volume = +e.target.value; });
</script></body></html>
"""

if __name__ == '__main__':
    main()

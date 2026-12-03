"""B-4 203 mm fire sound: self-contained listening page from b4_lab.py's report (base64 MP3s, opens offline).

  python b4_page.py   -> Saved/B4Sound/listen.html
"""
import base64
import html
import json
import subprocess

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/B4Sound/'
OUT = ROOT + 'out/'


def mp3_uri(wav_name):
    target = OUT + wav_name[:-4] + '.mp3'
    subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', OUT + wav_name, '-b:a', '192k', target], check=True)
    with open(target, 'rb') as handle:
        return 'data:audio/mpeg;base64,' + base64.b64encode(handle.read()).decode('ascii')


def wave_svg(points):
    width, height, mid = 300, 44, 22
    step = width / len(points)
    top = ' '.join('%.1f,%.1f' % (i * step, mid - min(1.0, p) * (mid - 1)) for i, p in enumerate(points))
    bottom = ' '.join('%.1f,%.1f' % (i * step, mid + min(1.0, p) * (mid - 1))
                      for i, p in reversed(list(enumerate(points))))
    return ('<svg class="wave" viewBox="0 0 %d %d" preserveAspectRatio="none" aria-hidden="true">'
            '<polygon points="%s %s"/></svg>' % (width, height, top, bottom))


def card(letter, title, blurb, entry, base_weight, ref=False):
    gain = entry['weight_db'] - base_weight
    stat = ('<b>%+.1f dB</b> weight vs current' % gain) if not ref or abs(gain) > 0.05 else 'baseline'
    return ('<article class="card%s" tabindex="0" role="button" data-src="%s" aria-label="Play %s">'
            '<header><span class="letter">%s</span><h3>%s</h3><span class="play" aria-hidden="true"></span></header>'
            '%s%s<footer><span>%s</span><span>rings <b>%.1f s</b></span><span><b>%.0f %%</b> bass</span></footer>'
            '</article>') % (' ref' if ref else '', mp3_uri(entry['file']), html.escape(title), letter,
                             html.escape(title), '<p>%s</p>' % html.escape(blurb) if blurb else '',
                             wave_svg(entry['envelope']), stat, entry['t20_s'], entry['low_pct'])


CSS = """
:root{--bg:#141517;--card:#1e2023;--line:#33363b;--text:#e8e4da;--mute:#9a968c;--acc:#d9a441;--ref:#6c8fb3}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.5 system-ui,Segoe UI,sans-serif}
main{max-width:1120px;margin:0 auto;padding:32px 24px 64px}h1{font-size:26px;margin:0 0 6px}
.lead{color:var(--mute);max-width:820px;margin:0 0 24px}h2{font-size:15px;text-transform:uppercase;letter-spacing:.08em;
color:var(--mute);margin:28px 0 12px}.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(330px,1fr));gap:14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px 16px;cursor:pointer;
transition:border-color .15s}.card:hover,.card:focus{border-color:var(--acc);outline:none}.card.ref{border-style:dashed}
.card.playing{border-color:var(--acc);box-shadow:0 0 0 1px var(--acc) inset}
header{display:flex;align-items:center;gap:10px}h3{font-size:17px;margin:0;flex:1}
.letter{width:30px;height:30px;border-radius:50%;display:grid;place-items:center;background:var(--acc);color:#1a1a1a;
font-weight:700}.ref .letter{background:var(--ref)}.play{width:0;height:0;border-left:12px solid var(--text);
border-top:8px solid transparent;border-bottom:8px solid transparent}.playing .play{border:0;width:12px;height:14px;
border-left:4px solid var(--text);border-right:4px solid var(--text)}p{color:var(--mute);margin:8px 0;min-height:66px}
.wave{width:100%;height:44px;display:block;margin:6px 0}.wave polygon{fill:var(--acc);opacity:.75}
.ref .wave polygon{fill:var(--ref)}footer{display:flex;gap:14px;flex-wrap:wrap;font-size:13px;color:var(--mute)}
footer b{color:var(--text)}.note{color:var(--mute);font-size:13px;max-width:820px;margin-top:28px}
"""

JS = """
let audio=null,current=null;
function stop(){if(audio){audio.pause();audio=null}if(current){current.classList.remove('playing');current=null}}
document.querySelectorAll('.card').forEach(c=>{const go=()=>{const same=current===c;stop();if(same)return;
audio=new Audio(c.dataset.src);current=c;c.classList.add('playing');audio.onended=stop;audio.play()};
c.addEventListener('click',go);c.addEventListener('keydown',e=>{if(e.key==='Enter'||e.key===' '){e.preventDefault();go()}})});
document.addEventListener('keydown',e=>{const k=e.key.toUpperCase();const el=document.querySelector('[data-key="'+k+'"]');
if(el&&!e.ctrlKey&&!e.metaKey){el.click()}});
"""


def main():
    with open(OUT + 'report.json') as handle:
        report = json.load(handle)
    base = report['references'][0]['weight_db']
    cards = ''.join(card(key, '%s  %s' % (key, c['name']), c['blurb'], c, base).replace(
        '<article ', '<article data-key="%s" ' % key, 1) for key, c in report['candidates'].items())
    refs = ''.join(card('&#9679;', r['name'], '', r, base, ref=True) for r in report['references'])
    page = ('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>B-4 203 mm fire sound: 6 directions'
            '</title><meta name="viewport" content="width=device-width,initial-scale=1"><style>%s</style></head><body>'
            '<main><h1>B-4 203 mm howitzer: fire sound, 6 directions</h1>'
            '<p class="lead">Click a card (or press A-F) to play. Every clip is set to the same shot level the game '
            'evens launch sounds to, so they compare the way the game balances them. "Weight" is how much sound '
            'follows the shot over 3 seconds, compared to the current B-4 sound. The game levels the shot peak and '
            'gives a 203 mm the same level as a 150 mm, so the extra power is in the sustain, not in a louder hit.'
            '</p><h2>Candidates</h2><div class="grid">%s</div>'
            '<h2>For comparison (dashed)</h2><div class="grid">%s</div>'
            '<p class="note">Launch sound only; the shell impact stays on the shared cue. Pick one and it gets '
            'refined (4 variations, far layer, then wired to the B-4 team weapon and, if you want, the B-4 gun '
            'pits).</p></main><script>%s</script></body></html>') % (CSS, cards, refs, JS)
    with open(ROOT + 'listen.html', 'w', encoding='utf-8') as handle:
        handle.write(page)
    print(ROOT + 'listen.html', len(page) // 1024, 'KiB')


if __name__ == '__main__':
    main()

"""Build the offline audition sheet. PCM16 fallback for Python/NumPy-only machines."""
import base64
import json
from pathlib import Path

OUT = Path(__file__).resolve().parents[3]/'Saved'/'NebelwerferSound'


def player(name, label):
    data = base64.b64encode((OUT/(name+'.wav')).read_bytes()).decode('ascii')
    return (f'<div>{label}<audio aria-label="{label}" controls preload="none" '
            f'src="data:audio/wav;base64,{data}"></audio></div>')


def main():
    report = json.loads((OUT/'report.json').read_text())
    selected = report.get('mastered')
    page = """<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Nebelwerfer 41 • Launch trials</title>
<style>
body{max-width:970px;margin:4vh auto;padding:0 18px;font:16px/1.45 system-ui;color:#172621;background:#f4f3ec}
header{border-top:5px solid;padding:14px 0}h1{font-size:clamp(25px,4vw,36px);margin:0}
section,footer{display:grid;grid-template-columns:1.2fr 1fr 1fr;gap:18px;padding:17px 12px;border-top:1px solid #aeb8af;align-items:center}
.selected{background:#dcebdd;box-shadow:inset 4px 0 #226347}
strong{font-size:18px}small,div,mark{font-size:13px;font-weight:600;color:#426054}
mark{background:#235342;color:white;padding:2px 6px;border-radius:4px}audio{display:block;width:100%;margin-top:5px;height:40px}
footer{font-size:14px} @media(max-width:760px){section,footer{grid-template-columns:1fr;gap:8px}}
</style><header><small>15 cm &nbsp; / &nbsp; ROCKET ARTILLERY</small><h1>Nebelwerfer 41</h1>
Single launches at −6.5 dB shot level. Six different rockets per salvo at 0.8 gain, 500 ± 20 ms apart.
<br><small>Offline previews only. No launch pin wired by this tool.</small></header>"""
    for k, item in report['candidates'].items():
        tag = '<mark>Mastered</mark>' if k == selected else ''
        row = 'selected' if tag else ''
        peak = item['salvo']['headroom_db']
        page += (f'<section class="{row}"><article><strong>{k} &nbsp; {item["name"]}</strong> {tag}'
                 f'<br>{item["blurb"]}</article>'+player(k+'_1', f'Single · {item["takes"][0]["length_s"]} s')
                 +player(k+'_salvo', f'Salvo · {peak:.2f} dB headroom')+'</section>')
    page += ('<footer>Reference from the BM-13 template. The live Nebelwerfer pin is unconfirmed.'
             +player('reference', 'Small_Missile_1 · level matched'))
    if selected:
        page += player('import/SW_Far_NbW_Launch_1', f'{selected} · far master before cue gain')
    page += """</footer><script>document.addEventListener('play',e=>{
    for(const a of document.querySelectorAll('audio')) if(a!==e.target)a.pause()
    },true)</script></html>"""
    assert len(page.encode()) < 12000000
    (OUT/'listen.html').write_bytes(page.encode())
    print('listen.html', len(page.encode()), 'bytes')


if __name__ == '__main__':
    main()

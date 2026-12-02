"""Self-contained listening page for the Panther fire sound previews (base64 MP3s, opens offline).
  python pa_page.py          -> Saved/PantherSound/PA_listen.html     (round 1, pa_lab.py)
  python pa_page.py round2   -> Saved/PantherSound/PA_R2_listen.html  (round 2, pa_round2.py)
"""
import base64
import html
import json
import subprocess
import sys

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/PantherSound/'
OUT = ROOT + 'out/'
DISPLAY = {'Ueberschall': '&Uuml;berschall', 'Grosskatze': 'Gro&szlig;katze', 'Koerper': 'K&ouml;rper'}
BAND_LABELS = ['bass', 'low-mid', 'mid', 'crack', 'air']
STYLE = '''
:root{--bg:#f4f1ea;--fg:#1d1c1a;--card:#fff;--mute:#6b665d;--line:#d9d3c7}
@media (prefers-color-scheme:dark){:root{--bg:#18181b;--fg:#ecebe8;--card:#232327;--mute:#a19d95;--line:#34343a}}
body{background:var(--bg);color:var(--fg);font:16px/1.45 system-ui,sans-serif;margin:0;padding:24px 16px}
main{max-width:720px;margin:0 auto}h1{font-size:24px;margin:0 0 6px}.lead{color:var(--mute);margin:0 0 20px}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px 16px;margin:0 0 12px}
h2{font-size:18px;margin:0 0 4px}p{margin:0 0 8px}.m{color:var(--mute);font-size:14px}audio{width:100%}
'''


def mp3_uri(wav):
    target = OUT + wav[:-4] + '.mp3'
    subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', OUT + wav, '-b:a', '192k', target], check=True)
    return 'data:audio/mpeg;base64,' + base64.b64encode(open(target, 'rb').read()).decode('ascii')


def stats_line(m):
    if not m:
        return ''
    if 'bands' in m:  # round 2: show where the energy sits
        shares = ' &middot; '.join('%s %.0f %%' % (label, share) for label, share in zip(BAND_LABELS, m['bands'])
                                   if share >= 0.5)
        return '%s &middot; crack in first 50 ms %.0f %%' % (shares, m['attack_presence_pct'])
    return 'bass %.0f %% &middot; crack in first 50 ms %.0f %% &middot; ring-out %.2f s' % (
        m['low_pct'], m['attack_presence_pct'], m['t20_s'])


def card(title, blurb, m, file):
    return ('<section><h2>%s</h2><p>%s</p><p class="m">%s</p><audio controls preload="none" src="%s"></audio>'
            '</section>' % (title, blurb, stats_line(m), mp3_uri(file)))


def candidate_cards(report):
    return [card('%s &middot; %s' % (key, DISPLAY.get(c['name'], c['name'])), html.escape(c['blurb']), c, c['file'])
            for key, c in report['candidates'].items()]


def round1():
    report = json.load(open(OUT + 'report.json'))
    cur = max(report['references'], key=lambda r: r['shot_db'])
    cards = [card('Current Panther (loudest of its 4 shots)', 'Today\'s S_FireWeapon_PantherG_75mm: mostly bass, '
                  'almost no crack.', cur, cur['file']),
             card('Current: all 4 shots at their in-game levels', 'The cue\'s own gains put the four shots about '
                  '8 dB apart, so some Panther shots come out quiet whatever the waves sound like.', None,
                  'PA_Current_all_four_as_in_game.wav')]
    cards += candidate_cards(report)
    cards.append(card('A/B run', 'Current, then A to E, with short gaps.', None, 'PA_AB_current_then_A_to_E.wav'))
    lead = ('All takes are matched on the level the game evens every cannon shot out to, so what you hear here is '
            'the in-game balance. Headphones recommended.')
    return 'Panther Cannon Directions', 'Panther cannon: 5 directions', lead, cards, ROOT + 'PA_listen.html'


def round2():
    report = json.load(open(OUT + 'report_round2.json'))
    ref = report['reference']
    cards = [card('Current Panther (75mm_Shot4)', 'Today\'s shot as it is: almost all bass, nearly nothing above it. '
                  'Every option below plays this exact wave untouched and only adds sound on top.', ref, ref['file'])]
    cards += candidate_cards(report)
    cards.append(card('A/B run', 'Current, then F to J, with short gaps.', None, 'PA_R2_AB_current_then_F_to_J.wav'))
    lead = ('Closer to the original: the Panther\'s own shot stays untouched, and each option only fills in parts of '
            'the spectrum it is missing (low-mid 150-400 Hz, mid 400-1500 Hz, crack 1.5-6 kHz, air above 6 kHz). '
            'All takes are matched on the level the game evens every cannon shot out to. Headphones recommended.')
    return 'Panther Cannon Round 2', 'Panther cannon: round 2', lead, cards, ROOT + 'PA_R2_listen.html'


def main():
    title, heading, lead, cards, target = round2() if sys.argv[1:] == ['round2'] else round1()
    page = ('<!doctype html><html lang="en"><head><meta charset="utf-8">'
            '<meta name="viewport" content="width=device-width,initial-scale=1"><title>%s</title><style>%s</style>'
            '</head><body><main><h1>%s</h1><p class="lead">%s</p>%s</main></body></html>' % (
                title, STYLE, heading, html.escape(lead), '\n'.join(cards)))
    open(target, 'w', encoding='utf-8').write(page)
    print(target)


if __name__ == '__main__':
    main()

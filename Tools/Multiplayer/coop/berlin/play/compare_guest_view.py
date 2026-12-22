"""Compare what the host showed with what the guest showed in a run with -RTSNetCueLines and -NetSmokeGuestView.

Usage: python compare_guest_view.py host.log guest.log      Exit 0 when nothing failed and every gap was exercised.

CUE lines are one-off things: each one the host sent must have been played by the guest, for the same unit and with
the same numbers. SHOWN lines are lasting things: the last value on both sides must be equal, also after a rejoin.
A gap the run never triggered is reported as NOT TRIGGERED, never as a pass.
"""
import re
import sys
from collections import Counter

INCOME, HARVESTER, TEAM_WEAPON, CONVERTER, FLARE, THROW, EXPLODE, AIR_LAUNCH, AIR_BURST, SALE, REFUND, COLD_SHELL, \
	COLD_WRECK, CHATTER, STRESS, AMBUSH = range(1, 17)
# These are not sent again after packet loss, and one can be on its way when a game closes.
MAY_GET_LOST = {CONVERTER, CHATTER, STRESS}
BAR = 'bar_start'
# One-off sounds log what was played. Only that something was heard matters, the last one can differ per side.
VOICE = 'Voice'

# Gap number and name; the cues and states that prove it.
GAPS = [
	(1, 'reinforcement train', (), ('cargo_train',)),
	(2, 'swapped turret', (), ('turret_swap',)),
	(3, 'researched parts on vehicles', (), ('fittings',)),
	(4, 'gun or post on a trench', (), ('trench_position',)),
	(5, 'tank flare', (FLARE,), ()),
	(6, 'rifle grenades from vehicles', (THROW, EXPLODE), ()),
	(7, 'airburst volley', (AIR_LAUNCH,), ()),
	(8, 'rocket and bomb racks', (), ('Racks',)),
	(9, 'delivery glider', (), ('glider',)),
	(10, 'selling a building', (SALE, REFUND), ()),
	(11, 'cold mortar', (COLD_SHELL,), ('ColdMortarWreck',)),
	(12, 'low power look', (), ('LowPower',)),
	(13, 'income texts', (INCOME,), ()),
	(14, 'harvester texts', (HARVESTER,), ()),
	(15, 'team weapon texts', (TEAM_WEAPON,), ()),
	(16, 'timed bars', (), (BAR,)),
	(17, 'reload bar in the unit panel', (), ('Reload',)),
	(18, 'experience bar', (), ('Experience',)),
	(19, 'ammo indicator', (), ('Ammo',)),
	(20, 'converter text', (CONVERTER,), ()),
	(21, 'infantry chatter', (CHATTER,), ('Voice',)),
	(22, 'stress shout', (STRESS,), ('Voice',)),
	(23, 'ambush warning', (AMBUSH,), ()),
	# Proven on the host alone: it took both players' placement clicks while their previews were up.
	(24, 'placing a structure', (), ()),
	(25, 'rally onto a far resource', (), ()),
]


def read(path):
	cues, shown, triggers = [], [], []
	world = 0
	with open(path, encoding='utf-8', errors='replace') as log:
		for line in log:
			if 'RTS_NET_SMOKE ' not in line:
				continue
			row = dict(re.findall(r'(\w+)=(\S*)', line.split('RTS_NET_SMOKE ', 1)[1]))
			if 'GUESTVIEW world' in line:
				world += 1
			elif 'GUESTVIEW trigger' in line:
				triggers.append(row)
			elif 'RTS_NET_SMOKE CUE ' in line:
				cues.append((int(row['kind']), row['key'], row['param'], row['amount'], int(row['result'])))
			elif 'RTS_NET_SMOKE SHOWN ' in line:
				shown.append((row['what'], row['key'], row['value'], world))
	return cues, shown, triggers, world


def check_cues(kinds, host, guest):
	"""Result, or None when the host never sent one."""
	sent = Counter(cue[:4] for cue in host if cue[0] in kinds)
	if not sent or {kind for kind, *_ in sent} != set(kinds):
		return None
	refused = sum(1 for cue in host if cue[0] in kinds and not cue[4])
	played = Counter(cue[:4] for cue in guest if cue[0] in kinds and cue[4])
	unplayed = sum(1 for cue in guest if cue[0] in kinds and not cue[4])
	missing = sent - played
	lost = sum(missing.values())
	allowed = len(sent) // 4 if set(kinds) <= MAY_GET_LOST else 0
	good = not refused and not unplayed and lost <= allowed and sum(played.values()) > 0
	return good, f'sent={sum(sent.values())} played={sum(played.values())} missing={lost} refused={refused} no_player={unplayed}' \
		+ (f' first_missing={next(iter(missing))}' if missing else '')


def check_states(names, host, guest, worlds):
	last_host = {row[:2]: row[2] for row in host if row[0] in names}
	if not last_host:
		return None
	last_guest = {row[:2]: row[2] for row in guest if row[0] in names}
	if names == (BAR,):
		kinds = {row[2] for row in host if row[0] == BAR}
		seen = {row[2] for row in guest if row[0] == BAR}
		return kinds <= seen, f'host_kinds={sorted(kinds)} guest_kinds={sorted(seen)}'
	if names == (VOICE,):
		sounds = {row[1:3] for row in host if row[0] == VOICE}
		heard = {row[1:3] for row in guest if row[0] == VOICE}
		return len(heard & sounds) * 4 >= len(sounds) * 3, f'host_sounds={len(sounds)} guest_same={len(heard & sounds)}'
	wrong = {key: (value, last_guest.get(key)) for key, value in last_host.items() if last_guest.get(key) != value}
	text = f'units={len(last_host)} wrong={len(wrong)}'
	if worlds > 1:
		again = {row[:2] for row in guest if row[0] in names and row[3] == worlds}
		text += f' after_rejoin={len(again & set(last_host))}'
	return not wrong, text + (f' first_wrong={next(iter(wrong.items()))}' if wrong else '')


def main(host_path, guest_path):
	host_cues, host_shown, triggers, _ = read(host_path)
	guest_cues, guest_shown, _, worlds = read(guest_path)
	asked = {int(row['row']) for row in triggers if row.get('ok') == '1'}
	refused = {int(row['row']): row.get('why', '') for row in triggers if row.get('ok') != '1'}
	totals = Counter()
	for number, name, kinds, names in GAPS:
		parts = []
		if kinds:
			parts.append(check_cues(kinds, host_cues, guest_cues))
		if names:
			parts.append(check_states(names, host_shown, guest_shown, worlds))
		if not parts:
			word, text = ('PASS', '') if number in asked else ('FAIL', refused.get(number, 'not tried'))
		elif any(part is None for part in parts):
			word, text = ('NOT SHOWN BY HOST', '') if number in asked else ('NOT TRIGGERED', refused.get(number, ''))
		else:
			word = 'PASS' if all(good for good, _ in parts) else 'FAIL'
			text = ' '.join(text for _, text in parts)
		totals[word] += 1
		print(f'{number:2d} {name:32s} {word} {text}')
	print(' '.join(f'{word}={count}' for word, count in sorted(totals.items())), f'guest_worlds={worlds}')
	return 0 if totals['PASS'] == len(GAPS) else 1


if __name__ == '__main__':
	sys.exit(main(*sys.argv[1:3]))

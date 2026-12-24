"""Compare what the host showed with what the guest showed in a run with -RTSNetCueLines and -NetSmokeGuestView.

Usage: python compare_guest_view.py host.log guest.log      Exit 0 when nothing failed and every gap was exercised.

CUE lines are one-off things: each one the host sent must have been played by the guest, for the same unit and with
the same numbers. SHOWN lines are lasting things: the last value on both sides must be equal, also after a rejoin.
A gap the run never triggered is reported as NOT TRIGGERED, never as a pass.
The guest has no number for objects made during the match and logs key=0 for them. Those are compared by their values.
"""
import re
import sys
from collections import Counter

INCOME, HARVESTER, TEAM_WEAPON, CONVERTER, FLARE, THROW, EXPLODE, AIR_LAUNCH, AIR_BURST, SALE, REFUND, COLD_SHELL, \
	COLD_WRECK, CHATTER, STRESS, AMBUSH = range(1, 17)
# These are not sent again after packet loss, and one can be on its way when a game closes.
MAY_GET_LOST = {CONVERTER, CHATTER, STRESS}
BAR = 'bar_start'
NO_KEY = '0'
# The host shows this look for its own buildings too. The guest only shows it for its own.
OWN_ONLY = {'LowPower'}
# These show in the panel of the selected unit alone, so only the unit the guest selected can match.
SELECTED_ONLY = {'Reload', 'Experience'}
# One-off sounds log what was played. Only that something was heard matters, the last one can differ per side.
VOICE = 'Voice'
# Why the guest left a bar out that did arrive.
BAR_SKIP = 'bar_skip'
PLAYERS = {'1', '2'}
# A finished building of the placement check: owner/x/y.
SITE = 'site'
SITE_CM = 20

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
	(24, 'placing a structure', (), (SITE,)),
	(25, 'rally onto a far resource', (), ()),
]
# The guest plays these from what it already knows, so there is no message to pair up: its own line is the proof.
EFFECTS = [
	(26, 'promotion of an expansion', 'bxp_promotion'),
	(27, 'pack-up called back', 'packup_called_back'),
	(28, 'splitter shell bursts', 'splitter_burst'),
	(29, 'piercing laser hits', 'multi_laser_hit'),
	(30, 'dropship delivers', 'dropship_delivery'),
	(31, 'wall shrapnel volley', 'wall_shrapnel'),
	(32, 'bottle thrown at a vehicle', 'vehicle_molotov'),
	(33, 'fuel crane falls', 'crane_death'),
]


def read(path, side):
	cues, shown, triggers = [], [], []
	world = 0
	with open(path, encoding='utf-8', errors='replace') as log:
		for line in log:
			if 'RTS_NET_SMOKE ' not in line:
				continue
			row = dict(re.findall(r'(\w+)=(\S*)', line.split('RTS_NET_SMOKE ', 1)[1]))
			# A guest back in the main menu plays alone there and logs as a host.
			if row.get('side', side) != side:
				continue
			if 'GUESTVIEW world' in line:
				world += 1
			elif 'GUESTVIEW trigger' in line:
				triggers.append(row)
			elif 'RTS_NET_SMOKE WITHHELD ' in line:
				# Refused for an ally: both players always see each other's units. For an enemy in the fog it is right.
				if row['owner'] in PLAYERS:
					cues.append((int(row['kind']), row['key'], 'withheld', '', 0))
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
	# Count each repeat: a converter sends the same text over and over.
	allowed = sum(sent.values()) // 4 if set(kinds) <= MAY_GET_LOST else 0
	good = not refused and not unplayed and lost <= allowed and sum(played.values()) > 0
	return good, f'sent={sum(sent.values())} played={sum(played.values())} missing={lost} refused={refused} no_player={unplayed}' \
		+ (f' first_missing={next(iter(missing))}' if missing else '')


def check_states(names, host, guest, worlds):
	last_host = {row[:2]: row[2] for row in host if row[0] in names}
	if not last_host:
		return None
	last_guest = {row[:2]: row[2] for row in guest if row[0] in names}
	names = tuple(names)
	if names == (BAR,):
		kinds = {row[2] for row in host if row[0] == BAR}
		seen = {row[2] for row in guest if row[0] == BAR}
		drawn = {row[1:3] for row in guest if row[0] == BAR}
		missing = sorted({row[1:3] for row in host if row[0] == BAR and row[1] != NO_KEY} - drawn)
		skipped = sorted({(row[1], row[2]) for row in guest if row[0] == BAR_SKIP and not re.search('stopped|over', row[2])})
		return kinds <= seen, f'host_kinds={sorted(kinds)} guest_kinds={sorted(seen)} not_drawn={missing} skipped={skipped}'
	if names == (SITE,):
		return check_sites(host, guest)
	if set(names) <= OWN_ONLY:
		low = sum(1 for row in guest if row[0] in names and row[2] != '0')
		return low > 0, f'host_units={len(last_host)} guest_low={low}'
	if set(names) <= SELECTED_ONLY:
		return check_selected(names, host, guest)
	if {key for _, key in last_guest} == {NO_KEY}:
		return check_values(names, host, guest, worlds)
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


def check_sites(host, guest):
	"""Both players' buildings must stand on both sides, at the same place."""
	def places(rows):
		return sorted({tuple(float(part) for part in row[2].split('/')) for row in rows if row[0] == SITE})
	ours, copies = places(host), places(guest)
	same = [min((max(abs(a - b) for a, b in zip(one[1:], two[1:])) for two in copies if two[0] == one[0]), default=None)
		for one in ours]
	good = {str(int(one[0])) for one in ours} == PLAYERS and all(gap is not None and gap <= SITE_CM for gap in same)
	return good, f'host={ours} guest={copies} apart_cm={same}'


def check_selected(names, host, guest):
	def by_unit(rows):
		units = {}
		for what, key, value, _ in rows:
			if what in names:
				units.setdefault(key, set()).add(value)
		return units
	sent, seen = by_unit(host), by_unit(guest)
	both = (set(sent) & set(seen)) - {NO_KEY}
	# The time left differs by the travel time, so only ask that the guest drew something for the same unit.
	drawn = [key for key in both if any(value.split('/')[-1] != '0' for value in seen[key])]
	return bool(drawn), f'host_units={len(sent)} guest_units={len(seen)} same_unit_drawn={len(drawn)}'


def check_values(names, host, guest, worlds):
	# Later worlds repeat what still stands. The first one must have gone through the same values.
	sent = {(row[0], row[2]) for row in host if row[0] in names and row[1] != NO_KEY}
	seen = {(row[0], row[2]) for row in guest if row[0] in names and row[3] <= 1}
	again = sum(1 for row in guest if row[0] in names and row[3] == worlds and worlds > 1)
	missing = sent - seen
	return bool(sent) and not missing, f'by_value host={len(sent)} missing={len(missing)} after_rejoin={again}' \
		+ (f' first_missing={next(iter(missing))}' if missing else '')


def main(host_path, guest_path):
	host_cues, host_shown, triggers, _ = read(host_path, 'host')
	guest_cues, guest_shown, _, worlds = read(guest_path, 'guest')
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
	for number, name, what in EFFECTS:
		seen = sum(1 for row in guest_shown if row[0] == what)
		word = 'PASS' if seen else 'FAIL' if number in asked else 'NOT TRIGGERED'
		totals[word] += 1
		print(f'{number:2d} {name:32s} {word} guest_lines={seen} {refused.get(number, "")}')
	print(' '.join(f'{word}={count}' for word, count in sorted(totals.items())), f'guest_worlds={worlds}')
	return 0 if totals['PASS'] == len(GAPS) + len(EFFECTS) else 1


if __name__ == '__main__':
	sys.exit(main(*sys.argv[1:3]))

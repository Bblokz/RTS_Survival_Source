"""Compare the marker smoke of global abilities on both sides of a -NetSmokeFlareCheck run.

Usage: python compare_flares.py host.log guest.log      Exit 0 when every smoke of the host is also on the guest.
"""
import re
import sys

TOLERANCE_CM = 60  # The network sends positions rounded to a few cm.


def rows(path, word):
	found = []
	with open(path, encoding='utf-8', errors='replace') as log:
		for line in log:
			if f'RTS_NET_SMOKE FLARE {word} ' in line:
				row = dict(re.findall(r'(\w+)=(\S+)', line.split('FLARE', 1)[1]))
				if 'at' in row:
					row['at'] = tuple(float(value) for value in row['at'].split(','))
				found.append(row)
	return found


def near(row, others):
	return any(max(abs(a - b) for a, b in zip(row['at'], other['at'])) <= TOLERANCE_CM for other in others)


def main(host, guest):
	casts = [row for row in rows(host, 'cast')]
	held = {side: [row for row in rows(path, 'held') if row['held'] == '1'] for side, path in (('host', host), ('guest', guest))}
	failed = 0
	tested = {'1': 0, '2': 0}
	for row in casts:
		if row['marker'] == '0':
			print(f"seat {row['seat']} {row['ability']}: has no smoke")
			continue
		seen = {side: row['new'] != '0' and near(row, held[side]) for side in held}
		good = all(seen.values())
		failed += not good
		tested[row['seat']] += 1
		print(f"seat {row['seat']} {row['ability']}: host={seen['host']} guest={seen['guest']} {'PASS' if good else 'FAIL'}")
	orders = rows(guest, 'order')
	for row in rows(guest, 'not_sent'):
		print('guest order not sent yet:', row)
	if not orders:
		failed += 1
		print('guest order: never sent FAIL')
	for row in orders:
		seen = {side: near(row, held[side]) for side in held}
		failed += not all(seen.values())
		print(f"guest order {row['ability']}: host={seen['host']} guest={seen['guest']}")
	good = failed == 0 and min(tested.values()) > 0
	print(f"tested host kit={tested['1']} guest kit={tested['2']} failed={failed} {'PASS' if good else 'FAIL'}")
	return 0 if good else 1


if __name__ == '__main__':
	sys.exit(main(*sys.argv[1:3]))

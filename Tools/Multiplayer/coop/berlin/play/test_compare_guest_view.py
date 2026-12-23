import tempfile
import unittest
from pathlib import Path

import compare_guest_view as view


def cue(side, kind, key=9, param=1, amount=5, result=1):
	return f'LogTemp: Display: RTS_NET_SMOKE CUE side={side} kind={kind} key={key} param={param} amount={amount} result={result}'


def shown(side, what, value, key=9):
	return f'LogTemp: Display: RTS_NET_SMOKE SHOWN side={side} what={what} key={key} value={value}'


class GuestView(unittest.TestCase):
	def read(self, lines, side='guest'):
		with tempfile.TemporaryDirectory() as folder:
			path = Path(folder, 'log')
			path.write_text('\n'.join(lines))
			return view.read(path, side)

	def cues(self, host, guest, kinds=(view.FLARE,)):
		return view.check_cues(kinds, self.read(host, 'host')[0], self.read(guest)[0])

	def states(self, host, guest, names=('turret',)):
		seen = self.read(guest)
		return view.check_states(names, self.read(host, 'host')[1], seen[1], seen[3])

	def test_cue(self):
		self.assertTrue(self.cues([cue('host', 5)], [cue('guest', 5)])[0])
		self.assertIsNone(self.cues([], [cue('guest', 5)]))
		self.assertFalse(self.cues([cue('host', 5)], [])[0])
		self.assertFalse(self.cues([cue('host', 5)], [cue('guest', 5, amount=6)])[0])
		self.assertFalse(self.cues([cue('host', 5)], [cue('guest', 5, result=0)])[0])
		self.assertFalse(self.cues([cue('host', 5)] * 2, [cue('guest', 5)])[0])

	def test_both_kinds_needed(self):
		self.assertIsNone(self.cues([cue('host', 6)], [cue('guest', 6)], (view.THROW, view.EXPLODE)))

	def test_lossy(self):
		many = [cue('host', 14, key=key) for key in range(8)]
		self.assertTrue(self.cues(many, [cue('guest', 14, key=key) for key in range(7)], (view.CHATTER,))[0])
		self.assertFalse(self.cues(many, [cue('guest', 14, key=1)], (view.CHATTER,))[0])

	def test_state(self):
		self.assertTrue(self.states([shown('host', 'turret', 0), shown('host', 'turret', 1)], [shown('guest', 'turret', 1)])[0])
		self.assertFalse(self.states([shown('host', 'turret', 1)], [shown('guest', 'turret', 1), shown('guest', 'turret', 0)])[0])
		self.assertFalse(self.states([shown('host', 'turret', 1)], [])[0])
		self.assertIsNone(self.states([], [shown('guest', 'turret', 1)]))

	def test_no_guest_number(self):
		host = [shown('host', 'glider', '1/0'), shown('host', 'glider', '2/0')]
		self.assertTrue(self.states(host, [shown('guest', 'glider', '1/0', 0), shown('guest', 'glider', '2/0', 0)], ('glider',))[0])
		self.assertFalse(self.states(host, [shown('guest', 'glider', '1/0', 0)], ('glider',))[0])

	def test_sites(self):
		host = [shown('host', 'site', '1/100/200', 7), shown('host', 'site', '2/300/400', 8)]
		self.assertTrue(self.states(host, [shown('guest', 'site', '1/101/200', 0), shown('guest', 'site', '2/300/399', 0)], ('site',))[0])
		self.assertFalse(self.states(host, [shown('guest', 'site', '1/100/200', 7)], ('site',))[0])
		self.assertFalse(self.states(host, [shown('guest', 'site', '1/100/200', 7), shown('guest', 'site', '2/900/400', 8)], ('site',))[0])
		self.assertFalse(self.states(host[:1], [shown('guest', 'site', '1/100/200', 7)], ('site',))[0])
		self.assertIsNone(self.states([], [], ('site',)))

	def test_menu_lines_do_not_count(self):
		host = [shown('host', 'Experience', 5, 0)]
		self.assertFalse(self.states(host, [shown('host', 'Experience', 5, 0)], ('Experience',))[0])
		self.assertFalse(self.states(host, [shown('guest', 'Experience', 5, 0)], ('Experience',))[0])

	def test_withheld(self):
		line = 'LogTemp: Display: RTS_NET_SMOKE WITHHELD side=host kind=14 key=8 owner={} hidden=0 at=V(0)'
		sent, played = cue('host', 14), cue('guest', 14)
		self.assertFalse(self.cues([sent, line.format(1)], [played], (view.CHATTER,))[0])
		self.assertTrue(self.cues([sent, line.format(3)], [played], (view.CHATTER,))[0])

	def test_bars(self):
		host = [shown('host', 'bar_start', 0, 7), shown('host', 'bar_start', 1, 8)]
		both = [shown('guest', 'bar_start', 0, 7), shown('guest', 'bar_start', 1, 8)]
		self.assertTrue(self.states(host, both, ('bar_start',))[0])
		good, text = self.states(host, both[1:] + [shown('guest', 'bar_skip', '0/unseen/0.50/0.500', 7)], ('bar_start',))
		self.assertFalse(good)
		self.assertIn('unseen', text)

	def test_low_power(self):
		host = [shown('host', 'LowPower', 1), shown('host', 'LowPower', 1, 10)]
		self.assertTrue(self.states(host, [shown('guest', 'LowPower', 1, 0)], ('LowPower',))[0])
		self.assertFalse(self.states(host, [shown('guest', 'LowPower', 0, 0)], ('LowPower',))[0])

	def test_selected_unit(self):
		host = [shown('host', 'Reload', '0/700'), shown('host', 'Reload', '0/800', 10)]
		self.assertTrue(self.states(host, [shown('guest', 'Reload', '0/690')], ('Reload',))[0])
		self.assertFalse(self.states(host, [shown('guest', 'Reload', '0/690', 11)], ('Reload',))[0])
		self.assertFalse(self.states(host, [], ('Reload',))[0])

	def test_rejoin(self):
		world = 'LogTemp: Display: RTS_NET_SMOKE GUESTVIEW world side=guest'
		good = self.states([shown('host', 'turret', 1)], [world, shown('guest', 'turret', 1), world, shown('guest', 'turret', 1)])
		self.assertIn('after_rejoin=1', good[1])


if __name__ == '__main__':
	unittest.main()

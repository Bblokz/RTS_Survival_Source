import tempfile
import unittest
from pathlib import Path

import compare_guest_view as view


def cue(side, kind, key=9, param=1, amount=5, result=1):
	return f'LogTemp: Display: RTS_NET_SMOKE CUE side={side} kind={kind} key={key} param={param} amount={amount} result={result}'


def shown(side, what, value, key=9):
	return f'LogTemp: Display: RTS_NET_SMOKE SHOWN side={side} what={what} key={key} value={value}'


class GuestView(unittest.TestCase):
	def read(self, lines):
		with tempfile.TemporaryDirectory() as folder:
			path = Path(folder, 'log')
			path.write_text('\n'.join(lines))
			return view.read(path)

	def cues(self, host, guest, kinds=(view.FLARE,)):
		return view.check_cues(kinds, self.read(host)[0], self.read(guest)[0])

	def states(self, host, guest, names=('turret',)):
		seen = self.read(guest)
		return view.check_states(names, self.read(host)[1], seen[1], seen[3])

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

	def test_rejoin(self):
		world = 'LogTemp: Display: RTS_NET_SMOKE GUESTVIEW world side=guest'
		good = self.states([shown('host', 'turret', 1)], [world, shown('guest', 'turret', 1), world, shown('guest', 'turret', 1)])
		self.assertIn('after_rejoin=1', good[1])


if __name__ == '__main__':
	unittest.main()

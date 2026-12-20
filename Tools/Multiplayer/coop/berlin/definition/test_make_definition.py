"""Pure Python checks for the authoring machine. No editor or writes required."""
import json
import re
import unittest

import make_definition as definition


class DefinitionTests(unittest.TestCase):
	@classmethod
	def setUpClass(cls):
		cls.data = json.loads(definition.read(definition.HERE / 'definition.json'))
		cls.map = {key: item['value'] for key, item in cls.data['Map'].items()}
		cls.arrival = {key: item['value'] for key, item in cls.data['Arrival'].items()}

	def test_rebuild(self):
		self.assertEqual(definition.build(), self.data)

	def test_complete_literals(self):
		for group in self.data.values():
			for name, item in group.items():
				with self.subTest(name=name):
					self.assertTrue(item['source'].strip())
					text = item['value']
					self.assertNotRegex(text, r'/(GerCampaign|GerMissions|Missions/Berlin)/')
					self.assertEqual(text.count('"') % 2, 0)
					if name == 'SovietController':
						self.assertTrue(text.endswith('.BP_DOM_SkirmishAI_C'))
						continue
					depth = 0
					for char in text:
						depth += (char == '(') - (char == ')')
						self.assertGreaterEqual(depth, 0)
					self.assertEqual(depth, 0)
					self.assertTrue(text.startswith('(') and text.endswith(')'))

	def test_arrival(self):
		self.assertEqual(set(self.arrival), {'Classes', 'Strike', 'Other'})
		entries = re.findall(r'\((\w+),"([^"]+)"\)', self.arrival['Classes'])
		self.assertEqual(len(entries), 11)
		self.assertEqual(set(dict(entries)), set(definition.UNITS))
		for key, path in entries:
			option = definition.UNITS[key][0]
			self.assertTrue(definition.subtype_present(path, option), key)
		self.assertEqual(self.arrival['Strike'], '(IIIJ,IIICommander,Wespe,Harvester,Harvester,Scavengers,PaK38,Mortar)')
		self.assertEqual(self.arrival['Other'], '(IVF1,IVCommander,Harvester,Harvester,Scavengers,PaK38,Siege)')

	def test_alarm_and_roof(self):
		for index, level in enumerate(definition.LEVELS):
			self.assertIn(f'({level},{int(index > 0)})', self.map['RoofGuns'])
			self.assertIn(f'({level},(Centre=(X=-2167,Y=-3000),Radius=9000,North=-3000,Aircraft=()))',
				self.map['AlarmAreas'])
		self.assertIn('OwningPlayerToWatch=3', self.map['Fallback'])
		self.assertIn('RallyLocation=(X=2600.000000,Y=-15994.000000,Z=0.000000)', self.map['Fallback'])

	def test_strikes(self):
		rows = re.findall(r'\((\w+),(\d+)\)', self.map['StrikeValues'])
		self.assertEqual(set(dict(rows)), {'GA_ReconFlight', 'GA_AircraftStrafing', 'GA_AircraftBombing',
			'GA_Barrage', 'GA_RadixiteNuke', 'ColdMortar'})
		self.assertTrue(all(int(value) > 0 for _, value in rows))

	def test_rules(self):
		layout = json.loads(definition.read(definition.LAYOUT))['links']
		rows = re.findall(r'Key="([^"]+)",ActorClass="([^"]+)",Components=\([^)]*\),'
			r'ExpectedOwner=(-?\d+),Tag="([^"]+)",Children=\(\)', self.map['Rules'])
		self.assertEqual(len(rows), len(layout))
		keys = {definition.STRONGPOINTS.get(key, key) for key in layout}
		self.assertEqual(keys, {key for key, *_ in rows})
		for key, path, owner, tag in rows:
			self.assertEqual(key, tag)
			if key in definition.STRONGPOINTS.values() or key.startswith('Coop.Forge.') and key != 'Coop.Forge.Site':
				self.assertEqual(owner, '3')
			if key.startswith('Coop.SovietField.'):
				self.assertEqual(owner, '-1')
				self.assertIn('Resource_', path)

	def test_dependencies(self):
		paths = re.findall(r'"([^"]+)"', self.map['Dependencies'])
		self.assertEqual(len(paths), len(set(paths)))
		self.assertTrue(any(path.endswith('_FlakLuchs_C') for path in paths))
		for path in paths:
			self.assertTrue(definition.package(path).is_file())
			self.assertNotRegex(path, 'Mission_Berlin_|BP_MissionManager|Mission_CoopBerlin_SupplyPoint')


if __name__ == '__main__':
	unittest.main()

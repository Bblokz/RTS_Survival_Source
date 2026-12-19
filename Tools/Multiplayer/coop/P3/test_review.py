import unittest
from review import DATA, worksheet


class Review(unittest.TestCase):
    def test_inventory(self):
        revision = 'D' * 64
        log = f'BerlinInventory {revision}\n' + '\n'.join('BerlinReview ' + key for key in (
            DATA + 'DA_BerlinForces_Brutal', DATA + 'DA_Berlin_ResponseForce',
            DATA + 'DA_Berlin_ArrivalForce', '/Game/Test:Graph#123', DATA + 'DA_Unknown'))
        entries = worksheet(log)['entries']
        self.assertEqual(len(entries), 5)
        self.assertTrue(all(entry['revision'] == revision for entry in entries))
        self.assertEqual([len(entry['rows']) for entry in entries], [8, 0, 5, 0, 0])
        self.assertEqual(entries[0]['rows'][-1]['difficulty'], 'Ironman')
        self.assertEqual(entries[2]['rows'][-1]['boss']['type'], 'Tank_IS_2')
        self.assertEqual(entries[-1]['nodeId'], '123')
        self.assertEqual(entries[-2]['disposition'], 'Review')
        self.assertEqual(entries[1]['disposition'], 'Exclude')
        self.assertFalse(entries[0]['reason'])
        for bad in ('', log + '\n' + log, log + '\nBerlinReview /Game/Test:Graph#123'):
            with self.assertRaises(ValueError):
                worksheet(bad)


if __name__ == '__main__':
    unittest.main()

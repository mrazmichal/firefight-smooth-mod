"""Check isolated data preparation, not gameplay or replay determinism."""
from pathlib import Path
import tempfile
import unittest

from prepare_cloud_fixture import ASSETS, MISSION, WEATHER, prepare


class CloudFixtureTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.source = self.root / 'data'
        self.dest = self.root / 'fixture'
        self.originals = {MISSION: b'  weather = smoke_below\r\nother=1\r\n',
                          WEATHER: b' area smoke_below\r\n endarea\r\n',
                          **{p: b'asset\x00' for p in ASSETS}}
        for path, content in self.originals.items():
            target = self.source / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(content)

    def test_isolated_copy(self):
        prepare(self.source, self.dest)
        self.assertEqual((self.dest / MISSION).read_bytes(),
                         b'  weather = clouds_test\r\nother=1\r\n')
        config = (self.dest / WEATHER).read_bytes()
        self.assertTrue(config.startswith(self.originals[WEATHER]))
        self.assertIn(b' area clouds_test\r\n  overscan=64\r\n  time=1\r\n  max=24\r\n  plane=8\r\n endarea\r\n', config)
        for p in ASSETS:
            self.assertEqual((self.dest / p).read_bytes(), self.originals[p])
            (self.dest / p).write_bytes(b'changed')
        for p, content in self.originals.items():
            self.assertEqual((self.source / p).read_bytes(), content)

    def test_reject_unsafe_destinations(self):
        for target in (self.source, self.source / 'nested', self.root):
            with self.subTest(target=target), self.assertRaises(ValueError):
                prepare(self.source, target)
        self.dest.mkdir()
        with self.assertRaises(ValueError):
            prepare(self.source, self.dest)

    def test_reject_wrong_or_ambiguous_mission(self):
        for data in (b'weather=none\n', b'weather=smoke_below\nweather=none\n'):
            with self.subTest(data=data):
                (self.source / MISSION).write_bytes(data)
                with self.assertRaises(ValueError):
                    prepare(self.source, self.dest)
                self.assertFalse(self.dest.exists())

    def test_reject_existing_cloud_area(self):
        (self.source / WEATHER).write_bytes(b' area clouds_test\n endarea\n')
        with self.assertRaises(ValueError):
            prepare(self.source, self.dest)
        self.assertFalse(self.dest.exists())

    def test_reject_missing_asset(self):
        (self.source / ASSETS[0]).unlink()
        with self.assertRaises(ValueError):
            prepare(self.source, self.dest)
        self.assertFalse(self.dest.exists())


if __name__ == '__main__':
    unittest.main()

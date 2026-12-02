import tempfile
import unittest
from pathlib import Path

from prepare_rain_fixture import MISSION, WEATHER, prepare


class RainFixtureTest(unittest.TestCase):
    def test_changes_only_disposable_mission_weather(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / 'source'
            source.mkdir()
            mission = source / MISSION
            mission.parent.mkdir()
            original = b'\tdx=4096\r\n\tweather = smoke_below\r\n\tend\r\n'
            mission.write_bytes(original)
            weather = source / WEATHER
            weather.parent.mkdir()
            weather.write_bytes(b'area rain\n flake_count=300\nendarea\n')
            unrelated = source / 'untouched.bin'
            unrelated.write_bytes(b'unchanged')
            destination = root / 'fixture'

            prepare(source, destination)

            self.assertEqual(mission.read_bytes(), original)
            self.assertEqual((destination / MISSION).read_bytes(),
                             b'\tdx=4096\r\n\tweather = rain3\r\n\tend\r\n')
            self.assertEqual((destination / 'untouched.bin').read_bytes(), b'unchanged')
            self.assertEqual((destination / WEATHER).read_bytes(), weather.read_bytes())

    def test_rejects_noncanonical_mission_weather(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / 'source'
            source.mkdir()
            mission = source / MISSION
            mission.parent.mkdir()
            mission.write_text('weather = none\n', encoding='ascii')
            weather = source / WEATHER
            weather.parent.mkdir()
            weather.write_bytes(b'area rain\nendarea\n')
            with self.assertRaises(ValueError):
                prepare(source, root / 'fixture')

    def test_prepares_snow_without_changing_shared_weather_settings(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / 'source'
            source.mkdir()
            mission = source / MISSION
            mission.parent.mkdir()
            mission.write_bytes(b'weather = smoke_below\n')
            weather = source / WEATHER
            weather.parent.mkdir()
            weather.write_bytes(b'area snow\nflake_count=900\nendarea\n')
            destination = root / 'fixture'

            prepare(source, destination, 'snow2')

            self.assertEqual((destination / MISSION).read_bytes(), b'weather = snow2\n')
            self.assertEqual((destination / WEATHER).read_bytes(), weather.read_bytes())
            self.assertEqual(mission.read_bytes(), b'weather = smoke_below\n')

    def test_rejects_destination_inside_source(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)
            mission = source / MISSION
            mission.parent.mkdir()
            mission.write_bytes(b'weather = smoke_below\n')
            weather = source / WEATHER
            weather.parent.mkdir()
            weather.write_bytes(b'area rain\nendarea\n')
            with self.assertRaises(ValueError):
                prepare(source, source / 'fixture')


if __name__ == '__main__':
    unittest.main()

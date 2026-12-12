import os
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

from yrgctl import profile as profiles


class Templates(unittest.TestCase):
    def test_single_slot(self):
        msg = profiles.encode_template("F0 00 00 00 01 0C 00 {v} F7", 5)
        self.assertEqual(msg, bytes([0xF0, 0, 0, 0, 1, 0x0C, 0, 5, 0xF7]))

    def test_14bit_slot(self):
        msg = profiles.encode_template("F0 7D {v14} F7", 200)
        self.assertEqual(msg, bytes([0xF0, 0x7D, 200 & 0x7F, (200 >> 7) & 0x7F, 0xF7]))

    def test_wrapping(self):
        with self.assertRaises(profiles.ProfileError):
            profiles.encode_template("F0 01 {v}", 1)
        with self.assertRaises(profiles.ProfileError):
            profiles.encode_template("F0 {v} {v} F7", 1)
        with self.assertRaises(profiles.ProfileError):
            profiles.encode_template("F0 01 02 F7", 1)

    def test_bad_token(self):
        with self.assertRaises(profiles.ProfileError):
            profiles.encode_template("F0 zz {v} F7", 1)


class Loading(unittest.TestCase):
    def test_bundled_profile(self):
        prof = profiles.load(os.path.join(ROOT, "profiles", "generic-midi.json"))
        self.assertIn("volume", prof.parameters)
        self.assertEqual(prof.parameters["volume"].message(90),
                         bytes([0xB0, 7, 90]))

    def test_sysex_parameter(self):
        prof = profiles.Profile({
            "name": "t",
            "parameters": [{"id": "p", "type": "sysex", "template": "F0 01 {v} F7",
                            "min": 0, "max": 5}],
            "actions": [{"label": "a", "messages": ["F0 7E 7F 06 01 F7"]}],
        })
        self.assertEqual(prof.parameter("p").message(3),
                         bytes([0xF0, 1, 3, 0xF7]))
        self.assertEqual(prof.action("A").messages[0][0], 0xF0)

    def test_rejects_out_of_range(self):
        prof = profiles.Profile({
            "name": "t",
            "parameters": [{"id": "p", "type": "cc", "cc": 7, "min": 0, "max": 10}],
            "actions": [],
        })
        with self.assertRaises(profiles.ProfileError):
            prof.parameter("p").message(11)

    def test_rejects_bad_definition(self):
        with self.assertRaises(profiles.ProfileError):
            profiles.Profile({"parameters": [{"id": "p", "type": "cc"}]})
        with self.assertRaises(profiles.ProfileError):
            profiles.Profile({"parameters": [{"label": "no id", "type": "cc", "cc": 1}]})
        with self.assertRaises(profiles.ProfileError):
            profiles.Profile({"actions": [{"label": "empty", "messages": []}]})

    def test_missing_file(self):
        with self.assertRaises(profiles.ProfileError):
            profiles.load(os.path.join(ROOT, "profiles", "absent.json"))


if __name__ == "__main__":
    unittest.main()

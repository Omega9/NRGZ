import os
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

from yrgctl import config


class Frames(unittest.TestCase):
    def test_read(self):
        self.assertEqual(config.request(0x05, 0x20).hex(" ").upper(),
                         "F0 00 01 67 10 05 20 F7")

    def test_write(self):
        self.assertEqual(config.write_param(0x00, 0x02, 0x41).hex(" ").upper(),
                         "F0 00 01 67 00 02 41 F7")

    def test_apply(self):
        self.assertEqual(config.apply().hex(" ").upper(),
                         "F0 00 01 67 00 10 F7")

    def test_select_and_save(self):
        self.assertEqual(config.select_preset(0x63).hex(" ").upper(),
                         "F0 00 01 67 00 01 63 F7")
        self.assertEqual(config.save_preset(0x06).hex(" ").upper(),
                         "F0 00 01 67 02 02 06 F7")


class Parsing(unittest.TestCase):
    def _msg(self, body):
        data = bytes(body)
        full = config.HEADER[1:] + data
        return config.HEADER + data + bytes([config.checksum(full), 0xF7])

    def test_reply(self):
        msg = self._msg([0x7B, 0x00, 0x01, 0x01, 0x63, 0, 0, 0, 0, 0, 0])
        reply = config.parse(msg)
        self.assertEqual(reply["kind"], "reply")
        self.assertEqual(reply["page"], 0x00)
        self.assertEqual(reply["index"], 0x01)
        self.assertEqual(reply["values"][:2], bytes([0x01, 0x63]))

    def test_bad_checksum(self):
        msg = bytearray(self._msg([0x7E, 0x00]))
        msg[-2] ^= 0x01
        with self.assertRaises(config.ConfigError):
            config.parse(msg)

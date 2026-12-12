import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from yrgctl import midi


class Builders(unittest.TestCase):
    def test_cc_bytes(self):
        self.assertEqual(midi.cc(1, 7, 100), bytes([0xB0, 7, 100]))
        self.assertEqual(midi.cc(16, 74, 0), bytes([0xBF, 74, 0]))

    def test_cc_range(self):
        with self.assertRaises(ValueError):
            midi.cc(0, 7, 100)
        with self.assertRaises(ValueError):
            midi.cc(1, 128, 100)
        with self.assertRaises(ValueError):
            midi.cc(1, 7, 200)

    def test_sysex_wrapping(self):
        self.assertEqual(midi.sysex([0x7E, 0x7F, 0x06, 0x01]),
                         bytes([0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7]))
        self.assertEqual(midi.sysex(midi.parse_hex("F0 7E 7F 06 01 F7")),
                         bytes([0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7]))

    def test_sysex_rejects_8bit_data(self):
        with self.assertRaises(ValueError):
            midi.sysex([0x7E, 0xFF])

    def test_parse_hex(self):
        self.assertEqual(midi.parse_hex("B0 07 64"), bytes([0xB0, 0x07, 0x64]))
        self.assertEqual(midi.parse_hex("b0,07,64"), bytes([0xB0, 0x07, 0x64]))
        self.assertEqual(midi.parse_hex("0xB0 0x07"), bytes([0xB0, 0x07]))
        with self.assertRaises(ValueError):
            midi.parse_hex("B0 ZZ 64")


class Decoder(unittest.TestCase):
    def decode(self, data):
        return midi.MidiDecoder().feed(data)

    def test_cc(self):
        ev = self.decode(bytes([0xB0, 7, 100]))
        self.assertEqual(ev[0]["type"], "cc")
        self.assertEqual(ev[0]["controller"], 7)
        self.assertEqual(ev[0]["value"], 100)

    def test_note_on_and_off(self):
        ev = self.decode(bytes([0x90, 60, 100, 0x80, 60, 0]))
        self.assertEqual([e["type"] for e in ev], ["note_on", "note_off"])

    def test_note_on_zero_velocity_is_off(self):
        ev = self.decode(bytes([0x90, 60, 0]))
        self.assertEqual(ev[0]["type"], "note_off")

    def test_running_status(self):
        ev = self.decode(bytes([0xB0, 1, 1, 2, 2, 3, 3]))
        self.assertEqual(len(ev), 3)
        self.assertEqual([e["controller"] for e in ev], [1, 2, 3])

    def test_sysex_across_reads(self):
        d = midi.MidiDecoder()
        self.assertEqual(d.feed(bytes([0xF0, 0x7E])), [])
        ev = d.feed(bytes([0x7F, 0x06, 0x01, 0xF7]))
        self.assertEqual(ev[0]["type"], "sysex")
        self.assertEqual(ev[0]["data"], bytes([0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7]))

    def test_realtime_inside_stream(self):
        ev = self.decode(bytes([0xF8, 0xB0, 7, 1]))
        self.assertEqual(ev[0]["type"], "realtime")
        self.assertEqual(ev[1]["type"], "cc")

    def test_program_and_bend(self):
        ev = self.decode(bytes([0xC0, 5, 0xE0, 0x00, 0x40]))
        self.assertEqual(ev[0]["type"], "program")
        self.assertEqual(ev[1]["type"], "pitch_bend")
        self.assertEqual(ev[1]["value"], 0x2000)

    def test_orphan_data_byte(self):
        ev = self.decode(bytes([0x40]))
        self.assertEqual(ev[0]["type"], "orphan")

    def test_format_cc(self):
        ev = self.decode(bytes([0xB2, 7, 90]))[0]
        self.assertIn("volume", midi.format_event(ev))
        self.assertIn("ch3", midi.format_event(ev))


if __name__ == "__main__":
    unittest.main()

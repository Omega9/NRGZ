import os
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

from yrgctl import config, emulator


class Reply(unittest.TestCase):
    def test_checksum_matches_parser(self):
        msg = emulator.reply(0x00, 0x01, [0x01])
        parsed = config.parse(msg)
        self.assertEqual(parsed["kind"], "reply")
        self.assertEqual(parsed["page"], 0x00)
        self.assertEqual(parsed["index"], 0x01)
        self.assertEqual(parsed["values"][0], 0x01)

    def test_seven_values(self):
        msg = emulator.reply(0x0A, 0x0A, [1, 2, 3])
        body = msg[1:-2]
        self.assertEqual(len(msg), 4 + 3 + 7 + 2)
        self.assertEqual(config.checksum(body), msg[-2])
        self.assertEqual(msg[-1], 0xF7)

    def test_ack(self):
        self.assertEqual(emulator.ACK,
                         bytes([0xF0, 0x00, 0x01, 0x67, 0x7E, 0x00, 0x66, 0xF7]))


class State(unittest.TestCase):
    def make(self):
        presets = {1: {(0x06, 0x02): [0x64], (0x01, 0x02): [0x09]},
                   2: {(0x06, 0x02): [0x50]}}
        return emulator.DeviceState(presets=presets, current=1)

    def test_read_returns_stored_values(self):
        st = self.make()
        msg = config.request(0x06, 0x02)
        answer = st.handle(msg)[0]
        self.assertEqual(config.parse(answer)["values"][0], 0x64)

    def test_read_unknown_is_zero(self):
        st = self.make()
        answer = st.handle(config.request(0x07, 0x00))[0]
        self.assertEqual(config.parse(answer)["values"], b"\x00" * 7)

    def test_write_then_read(self):
        st = self.make()
        st.handle(config.write_param(0x06, 0x02, 0x61))
        answer = st.handle(config.request(0x06, 0x02))[0]
        self.assertEqual(config.parse(answer)["values"][0], 0x61)

    def test_apply_ack(self):
        st = self.make()
        self.assertEqual(st.handle(config.apply()), [emulator.ACK])

    def test_select_loads_preset(self):
        st = self.make()
        st.handle(config.select_preset(2))
        self.assertEqual(st.current, 2)
        answer = st.handle(config.request(0x06, 0x02))[0]
        self.assertEqual(config.parse(answer)["values"][0], 0x50)

    def test_panic_commits(self):
        st = self.make()
        st.handle(config.write_param(0x06, 0x02, 0x61))
        self.assertEqual(st.flash[1][(0x06, 0x02)][0], 0x64)
        st.handle(bytes([0xB0, 0x7B, 0x00]))
        st.handle(bytes([0xB1, 0x7B, 0x00]))
        self.assertEqual(st.flash[1][(0x06, 0x02)][0], 0x61)
        self.assertEqual(st.commits, 1)

    def test_commit_keeps_other_presets(self):
        st = self.make()
        st.handle(config.write_param(0x06, 0x02, 0x61))
        st.handle(bytes([0xB1, 0x7B, 0x00]))
        self.assertEqual(st.flash[2][(0x06, 0x02)][0], 0x50)

    def test_foreign_sysex_ignored(self):
        st = self.make()
        self.assertEqual(st.handle(bytes([0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7])), [])

    def test_reset_preset(self):
        st = self.make()
        st.handle(config.write_param(0x06, 0x02, 0x61))
        self.assertEqual(st.read(0x06, 0x02)[0], 0x61)
        self.assertEqual(st.handle(emulator.RESET_PRESET), [emulator.ACK])
        self.assertEqual(st.read(0x06, 0x02)[0], 0x64)
        self.assertEqual(st.read(0x01, 0x02)[0], 0x01)
        self.assertEqual(st.read(0x04, 0x02)[0], 0x0B)

    def test_reset_does_not_touch_flash(self):
        st = self.make()
        st.handle(config.write_param(0x06, 0x02, 0x61))
        st.handle(emulator.RESET_PRESET)
        self.assertEqual(st.flash[1][(0x06, 0x02)][0], 0x64)

    def test_reset_all_presets(self):
        st = self.make()
        st.handle(emulator.RESET_ALL)
        self.assertEqual(st.read(0x06, 0x02)[0], 0x64)
        self.assertEqual(st.flash[1][(0x06, 0x02)][0], 0x64)
        self.assertEqual(st.flash[2][(0x06, 0x02)][0], 0x64)

    def test_save_message_ack(self):
        st = self.make()
        self.assertEqual(st.handle(config.save_preset(1)), [emulator.ACK])

    def test_custom_tuning_slots_shared_across_presets(self):
        st = self.make()
        notes = [0x24, 0x29, 0x2E, 0x33, 0x38, 0x3D]
        frame = (config.HEADER + bytes([0x05, 0x20, 0x01])
                 + bytes(notes) + b"\x00\x00\xF7")
        self.assertEqual(st.handle(frame), [emulator.ACK])
        answer = st.handle(config.request(0x05, 0x20, [1]))[0]
        parsed = config.parse(answer)
        self.assertEqual(len(parsed["values"]), 15)
        self.assertEqual(list(parsed["values"][3:9]), notes)
        st.handle(config.select_preset(2))
        answer = st.handle(config.request(0x05, 0x20, [1]))[0]
        parsed = config.parse(answer)
        self.assertEqual(list(parsed["values"][3:9]), notes)


class PresetLoading(unittest.TestCase):
    def test_load_dump(self):
        path = os.path.join(ROOT, "..", "captures", "preset1-backup.json")
        if not os.path.exists(path):
            self.skipTest("missing captures/preset1-backup.json")
        presets = emulator.load_presets(path, 5)
        self.assertIn(5, presets)
        self.assertEqual(presets[5][(0x06, 0x02)][0], 0x64)


if __name__ == "__main__":
    unittest.main()

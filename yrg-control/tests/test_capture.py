import os
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

from yrgctl import capture, usbmon

FIXTURE = os.path.join(ROOT, "tests", "fixtures", "usbmon-sample.txt")
MONITOR = os.path.join(ROOT, "tests", "fixtures", "monitor-sample.jsonl")


class Parsing(unittest.TestCase):
    def test_bulk_out(self):
        ev = usbmon.parse_line(
            "ffff900000000001 1000000000 C Bo:1:004:1 0 6 = b0 07 64 b0 0a 40")
        self.assertEqual(ev["dir"], "out")
        self.assertEqual(ev["bus"], 1)
        self.assertEqual(ev["dev"], 4)
        self.assertEqual(ev["ep"], 1)
        self.assertEqual(ev["data"], bytes([0xB0, 7, 100, 0xB0, 10, 64]))

    def test_bulk_in(self):
        ev = usbmon.parse_line(
            "ffff900000000002 1000001000 C Bi:1:004:2 0 6 = f0 7e 7f 06 02 f7")
        self.assertEqual(ev["dir"], "in")
        self.assertEqual(ev["ep"], 2)

    def test_submit_line_carries_out_data(self):
        ev = usbmon.parse_line(
            "ffff900000000003 1000002000 S Bo:1:004:1 0 3 = b0 01 00")
        self.assertIsNotNone(ev)
        self.assertEqual(ev["dir"], "out")
        self.assertEqual(ev["data"], bytes([0xB0, 0x01, 0x00]))

    def test_empty_payload_ignored(self):
        ev = usbmon.parse_line("ffff900000000007 1000006000 C Bo:1:004:1 -32 0")
        self.assertEqual(ev["data"], b"")

    def test_garbage(self):
        self.assertIsNone(usbmon.parse_line("not a usbmon line"))


class Conversion(unittest.TestCase):
    def setUp(self):
        self.records = capture.read_capture(FIXTURE)

    def test_reads_both_directions(self):
        dirs = {r["dir"] for r in self.records}
        self.assertEqual(dirs, {"out", "in"})

    def test_profile(self):
        prof, stats = capture.summarize(self.records, name="t")
        self.assertEqual(prof["name"], "t")
        ids = {p["id"] for p in prof["parameters"]}
        self.assertIn("cc007_ch1", ids)
        self.assertIn("cc010_ch1", ids)
        volume = next(p for p in prof["parameters"] if p["id"] == "cc007_ch1")
        self.assertEqual(volume["default"], 64)
        self.assertEqual(volume["cc"], 7)
        self.assertEqual(stats["sysex"], 1)
        labels = [a["label"] for a in prof["actions"]]
        self.assertTrue(any(l.startswith("SysEx 1") for l in labels))
        self.assertIn("CC 123 ch1", labels)

    def test_skip_drops_startup(self):
        prof, _ = capture.summarize(self.records, skip=0.0015)
        ids = {p["id"] for p in prof["parameters"]}
        self.assertNotIn("cc010_ch1", ids)
        self.assertIn("cc007_ch1", ids)

    def test_min_count(self):
        prof, _ = capture.summarize(self.records, min_count=2)
        ids = {p["id"] for p in prof["parameters"]}
        self.assertEqual(ids, {"cc007_ch1"})

    def test_empty_capture(self):
        with self.assertRaises(capture.CaptureError):
            capture.summarize([])


if __name__ == "__main__":
    unittest.main()


class MonitorCapture(unittest.TestCase):
    def setUp(self):
        self.records = capture.read_capture(MONITOR)

    def test_records_are_device_to_host(self):
        self.assertTrue(self.records)
        self.assertTrue(all(r["dir"] == "in" for r in self.records))

    def test_status_byte_restored(self):
        first = self.records[0]
        self.assertEqual(first["hex"], "90 26 72")

    def test_notes_summarized(self):
        prof, stats = capture.summarize(self.records, direction="in")
        self.assertEqual(stats["note_events"], len(self.records))
        self.assertEqual(prof["parameters"], [])
        self.assertEqual(stats["cc"], 0)

    def test_wrong_direction_raises(self):
        with self.assertRaises(capture.CaptureError):
            capture.summarize(self.records, direction="out")


class BinaryUsbmon(unittest.TestCase):
    def _head(self, epnum=0x82, devnum=4, busnum=1, len_cap=3, etype=ord("C")):
        return usbmon.BINARY_HEADER.pack(
            0x1234, etype, ord("B"), epnum, devnum, busnum, 0, 0,
            100, 500000, 0, len_cap, len_cap, b"\0" * 8)

    def test_bulk_in(self):
        ev = usbmon.parse_binary_record(self._head(), bytes([0x90, 0x3C, 0x7F]))
        self.assertEqual(ev["dir"], "in")
        self.assertEqual(ev["ep"], 2)
        self.assertEqual(ev["dev"], 4)
        self.assertEqual(ev["data"], bytes([0x90, 0x3C, 0x7F]))
        self.assertAlmostEqual(ev["t"], 100.5)

    def test_submit_ignored(self):
        self.assertIsNone(usbmon.parse_binary_record(self._head(etype=ord("S"))))

    def test_read_binary_filters(self):
        import tempfile
        blob = b""
        for dev in (4, 4, 3):
            blob += self._head(devnum=dev) + bytes([0x90, 0x3C, 0x7F])
        with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as f:
            f.write(blob)
            path = f.name
        try:
            evs = list(usbmon.read_binary(path, bus=1, dev=4))
        finally:
            os.unlink(path)
        self.assertEqual(len(evs), 2)


class RawDump(unittest.TestCase):
    def test_binary_dump_imported(self):
        import tempfile
        hdr = usbmon.BINARY_HEADER.pack(
            1, ord("C"), ord("B"), 0x82, 4, 1, 0, 0,
            10, 0, 0, 3, 3, b"\0" * 8)
        with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as f:
            f.write(hdr + bytes([0xB0, 7, 64]))
            path = f.name
        try:
            recs = capture.read_capture(path)
        finally:
            os.unlink(path)
        self.assertEqual(len(recs), 1)
        self.assertEqual(recs[0]["hex"], "b0 07 40")
        self.assertEqual(recs[0]["dir"], "in")


class UsbmonNode(unittest.TestCase):
    def test_text_interface_used(self):
        self.assertEqual(usbmon.usbmon_node(1), "/sys/kernel/debug/usb/usbmon/1t")
        self.assertEqual(usbmon.usbmon_node(3, text=False),
                         "/sys/kernel/debug/usb/usbmon/3u")

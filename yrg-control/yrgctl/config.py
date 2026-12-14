"""Vendor SysEx protocol of the YRG-1000 (observed in a usbmon capture)."""

HEADER = bytes([0xF0, 0x00, 0x01, 0x67])
CMSG_SET = 0x00
CMSG_SAVE = 0x02
CMSG_READ = 0x10
CMSG_APPLY = 0x10
CMSG_REPLY = 0x7B
CMSG_INFO = 0x7E


class ConfigError(RuntimeError):
    pass


def checksum(body):
    return sum(body) & 0x7F


def request(page, index, extra=()):
    data = bytes([CMSG_READ, page & 0x7F, index & 0x7F] + [x & 0x7F for x in extra])
    return HEADER + data + b"\xF7"


def write_param(page, index, value):
    return (HEADER + bytes([page & 0x7F, index & 0x7F, value & 0x7F])
            + b"\xF7")


def apply():
    return HEADER + bytes([CMSG_SET, CMSG_APPLY]) + b"\xF7"


def select_preset(number):
    return write_param(0x00, 0x01, number)


def save_preset(number):
    return HEADER + bytes([CMSG_SAVE, 0x02, number & 0x7F]) + b"\xF7"


def parse(message):
    msg = bytes(message)
    if len(msg) < 7 or not msg.startswith(HEADER) or msg[-1] != 0xF7:
        raise ConfigError("not a vendor SysEx message")
    body = msg[1:-2]
    got = msg[-2]
    if checksum(body) != got:
        raise ConfigError(f"bad checksum {got:02X}, expected {checksum(body):02X}")
    cmd = body[3]
    if cmd == CMSG_REPLY:
        return {"kind": "reply", "page": body[4], "index": body[5],
                "values": body[6:]}
    if cmd == CMSG_INFO:
        return {"kind": "info", "values": body[4:]}
    return {"kind": "other", "cmd": cmd, "values": body[4:]}


PARAMS = [
    # page, index, label, как подтверждено
    (0x00, 0x01, "preset_number", "value"),      # 0x63 = 99, совпадает с панелью
    (0x00, 0x03, "unidentified_00_03", "raw"),
    (0x00, 0x12, "left_handed_mode", "flag"),
    (0x01, 0x00, "unidentified_01_00", "raw"),
    (0x01, 0x01, "unidentified_01_01", "raw"),
    (0x01, 0x02, "volume_guitar", "value"),      # 11 в панели
    (0x01, 0x03, "transpose", "value"),
    (0x01, 0x04, "velocity_table_guitar", "value"),
    (0x02, 0x00, "unidentified_02_00", "raw"),
    (0x02, 0x01, "unidentified_02_01", "raw"),
    (0x02, 0x02, "volume_synth", "value"),       # 5 в панели
    (0x02, 0x04, "velocity_table_synth", "value"),
    (0x03, 0x01, "patch_number", "guess"),       # 0x62 = 98, панель показывает 99
    (0x03, 0x04, "velocity_table_midi", "value"),
    (0x03, 0x05, "midi_channel", "value"),  # 0..0x13 = канал 1..20,
    (0x04, 0x01, "track_number", "value"),       # 0x4A = 74, панель показывает 75
    (0x04, 0x02, "volume_track", "value"),       # 11 в панели
    (0x05, 0x00, "open_tuning", "flag"),
    (0x05, 0x01, "unidentified_05_01", "raw"),
    (0x05, 0x02, "auto_silence_open_strings", "flag_inverted"),  # 0 = включено
    (0x06, 0x00, "tap_mode", "flag"),
    (0x06, 0x02, "velocity", "value"),           # 0x64 = 100
    (0x07, 0x00, "unidentified_07_00", "raw"),
    (0x07, 0x01, "bend_slide_range", "guess"),   # 2, но может быть transpose
    (0x07, 0x02, "bend_whammy_range", "guess"),  # 2
    (0x08, 0x00, "unidentified_08_00", "raw"),
    (0x08, 0x01, "unidentified_08_01", "raw"),
    (0x09, 0x00, "modulation_depth", "value"),   # 0x40 = 64
    (0x09, 0x01, "modulation_speed", "value"),   # 0x20 = 32
    (0x0A, 0x00, "trigger_sensitivity", "value"),       # ES, шаг 05
    (0x0A, 0x01, "unidentified_0A_01", "raw"),
    (0x0A, 0x02, "unidentified_0A_02", "raw"),
    (0x0A, 0x03, "hammer_predelay", "value"),           # HP, вектор по струнам
    (0x0A, 0x05, "unidentified_0A_05", "raw"),
    (0x0A, 0x06, "hammer_decay", "value"),
    (0x0A, 0x07, "crossfader_talk", "flag"),
    (0x0A, 0x08, "hammer_enable", "flag"),
    (0x0A, 0x09, "open_string_damping", "flag"),
    (0x0A, 0x0A, "string_gain", "value"),        # 9 9 9 9 9 9
]

WRITE_PARAMS = [
    (0x01, "preset_select"),
    (0x02, "global_volume"),
    (0x10, "apply"),
]

SETTINGS = [(0x05, 0x20, n) for n in range(9)]

import json

from . import midi


class ProfileError(ValueError):
    pass


def encode_template(template, value):
    tokens = template.split()
    if not tokens:
        raise ProfileError("empty sysEx template")
    out = bytearray()
    slots = 0
    for tok in tokens:
        if tok in ("{v}", "{v14}", "{v21}"):
            slots += 1
            if tok == "{v}":
                out.append(value & 0x7F)
            elif tok == "{v14}":
                out += bytes([value & 0x7F, (value >> 7) & 0x7F])
            else:
                out += bytes([value & 0x7F, (value >> 7) & 0x7F, (value >> 14) & 0x7F])
            continue
        try:
            out.append(int(tok, 16))
        except ValueError:
            raise ProfileError(f"bad hex token in template: {tok}") from None
    if slots != 1:
        raise ProfileError("template must contain exactly one value slot")
    if out[0] != 0xF0 or out[-1] != 0xF7:
        raise ProfileError("template must start with F0 and end with F7")
    return bytes(out)


class Parameter:
    def __init__(self, raw):
        try:
            self.id = str(raw["id"])
            self.label = str(raw.get("label", self.id))
        except (KeyError, TypeError):
            raise ProfileError("parameter needs id") from None
        self.type = raw.get("type", "cc")
        self.channel = int(raw.get("channel", 1))
        self.minimum = int(raw.get("min", 0))
        self.maximum = int(raw.get("max", 127))
        self.default = raw.get("default")
        self.unit = str(raw.get("unit", ""))
        self.cc = raw.get("cc")
        self.template = raw.get("template")
        if self.type not in ("cc", "sysex"):
            raise ProfileError(f"{self.id}: type must be cc or sysex")
        if self.type == "cc" and self.cc is None:
            raise ProfileError(f"{self.id}: cc parameter needs cc number")
        if self.type == "sysex" and not self.template:
            raise ProfileError(f"{self.id}: sysex parameter needs template")
        if self.minimum > self.maximum:
            raise ProfileError(f"{self.id}: min > max")
        if self.default is not None:
            self.value(int(self.default))

    def value(self, v):
        v = int(v)
        if not self.minimum <= v <= self.maximum:
            raise ProfileError(f"{self.id}: {v} outside {self.minimum}..{self.maximum}")
        return v

    def message(self, v):
        v = self.value(v)
        if self.type == "cc":
            return midi.cc(self.channel, int(self.cc), v)
        return encode_template(self.template, v)


class Action:
    def __init__(self, raw):
        self.label = str(raw["label"])
        self.messages = []
        for item in raw.get("messages", []):
            if isinstance(item, str):
                self.messages.append(midi.parse_hex(item))
            else:
                self.messages.append(bytes(item))
        if not self.messages:
            raise ProfileError(f"action {self.label!r} has no messages")


class Profile:
    def __init__(self, data):
        self.name = str(data.get("name", "profile"))
        self.channel = int(data.get("channel", 1))
        self.notes = str(data.get("notes", ""))
        self.match = data.get("device", {}).get("match", "you rock")
        self.parameters = {}
        self.order = []
        for raw in data.get("parameters", []):
            p = Parameter(raw)
            self.parameters[p.id] = p
            self.order.append(p.id)
        self.actions = [Action(a) for a in data.get("actions", [])]

    def parameter(self, pid):
        if pid not in self.parameters:
            raise ProfileError(f"unknown parameter: {pid}")
        return self.parameters[pid]

    def action(self, label):
        needle = label.lower()
        for a in self.actions:
            if a.label.lower() == needle:
                return a
        raise ProfileError(f"unknown action: {label}")


def load(path):
    try:
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
    except OSError as e:
        raise ProfileError(f"cannot read {path}: {e}") from None
    except json.JSONDecodeError as e:
        raise ProfileError(f"invalid json in {path}: {e}") from None
    return Profile(data)

from . import aseq, midi


class DeviceError(RuntimeError):
    pass


def _raw(path=None, match=None):
    dev = midi.find_device(path=path, match=match)
    if dev is None:
        return None
    return ({"backend": "rawmidi", "name": dev["name"] or dev["id"],
             "path": dev["path"]}, midi.MidiDevice(dev["path"]))


def open_device(path=None, match="you rock", prefer="auto"):
    errors = []
    if path:
        try:
            pair = _raw(path=path)
        except OSError as e:
            raise DeviceError(f"{path}: {e}") from None
        if pair is None:
            raise DeviceError(f"{path}: not found")
        return pair

    if prefer in ("auto", "aseq"):
        try:
            dev = aseq.AseqDevice(match)
            return ({"backend": "aseq", "name": dev.dest["name"],
                     "path": dev.describe()}, dev)
        except (aseq.AseqError, OSError) as e:
            errors.append(f"aseq: {e}")
            if prefer == "aseq":
                raise DeviceError(errors[-1]) from None

    if prefer in ("auto", "rawmidi"):
        try:
            pair = _raw(match=match)
        except OSError as e:
            errors.append(f"rawmidi: {e}")
            pair = None
        if pair is not None:
            return pair
        errors.append(f"rawmidi: no device matching {match!r}")

    raise DeviceError("; ".join(errors) or "no MIDI device")

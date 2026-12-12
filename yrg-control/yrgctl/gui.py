import tkinter as tk
from tkinter import ttk

from . import backend, midi


class Panel:
    def __init__(self, prof):
        self.prof = prof
        self.dev = None
        self.handle = None
        self.error = None
        try:
            self.dev, self.handle = backend.open_device(match=prof.match)
        except backend.DeviceError as e:
            self.error = str(e)
        self.root = tk.Tk()
        self.root.title(f"YRG control — {prof.name}")
        self.root.minsize(420, 320)

        head = ttk.Frame(self.root, padding=(10, 8))
        head.pack(fill="x")
        if self.dev:
            ttk.Label(head, text=f"{self.dev['name']}  [{self.dev['backend']}]",
                      font=("TkDefaultFont", 10, "bold")).pack(anchor="w")
            ttk.Label(head, text=self.dev["path"], foreground="#555").pack(anchor="w")
        else:
            ttk.Label(head, text=f"no MIDI device: {self.error}", foreground="red",
                      wraplength=380).pack(anchor="w")
        if prof.notes:
            ttk.Label(head, text=prof.notes, wraplength=380,
                      foreground="#555").pack(anchor="w", pady=(4, 0))

        body = ttk.Frame(self.root, padding=(10, 4))
        body.pack(fill="both", expand=True)

        if prof.order:
            ttk.Label(body, text="Parameters").pack(anchor="w", pady=(4, 2))
        for pid in prof.order:
            p = prof.parameters[pid]
            self._param_row(body, p)

        if prof.actions:
            ttk.Separator(body).pack(fill="x", pady=6)
            ttk.Label(body, text="Actions").pack(anchor="w", pady=(0, 2))
            row = ttk.Frame(body)
            row.pack(fill="x")
            for a in prof.actions:
                ttk.Button(row, text=a.label,
                           command=lambda a=a: self._action(a)).pack(side="left", padx=(0, 6))

        ttk.Separator(body).pack(fill="x", pady=6)
        ttk.Label(body, text="Log").pack(anchor="w")
        self.log = tk.Text(body, height=6, wrap="none")
        self.log.pack(fill="both", expand=True)
        self.log.configure(state="disabled")

        self.root.protocol("WM_DELETE_WINDOW", self._close)
        if self.dev:
            self._write(f"opened {self.dev['path']}")

    def _write(self, text):
        self.log.configure(state="normal")
        self.log.insert("end", text + "\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def _send(self, data, label):
        if self.handle is None:
            self._write(f"{label}: no device")
            return
        try:
            self.handle.send(data)
        except OSError as e:
            self._write(f"{label}: write failed: {e}")
            return
        self._write(f"{label}: " + " ".join(f"{b:02X}" for b in data))

    def _param_row(self, parent, p):
        frame = ttk.Frame(parent)
        frame.pack(fill="x", pady=2)
        ttk.Label(frame, text=p.label, width=22).pack(side="left")
        if p.type == "cc":
            value = tk.IntVar(value=int(p.default if p.default is not None else p.minimum))
            shown = ttk.Label(frame, width=4)
            shown.pack(side="right")
            scale = ttk.Scale(frame, from_=p.minimum, to=p.maximum,
                              orient="horizontal", variable=value,
                              command=lambda v, p=p, s=shown: self._cc_moved(p, v, s))
            scale.pack(side="left", fill="x", expand=True, padx=6)
            shown.configure(text=str(value.get()))
        else:
            entry = ttk.Entry(frame, width=6)
            entry.insert(0, str(p.default if p.default is not None else p.minimum))
            entry.pack(side="left", padx=6)
            ttk.Button(frame, text="Send", command=lambda p=p, e=entry: self._sysex(p, e)).pack(side="left")

    def _cc_moved(self, p, raw, shown):
        try:
            value = int(round(float(raw)))
        except (TypeError, ValueError):
            return
        shown.configure(text=str(value))
        self._send(p.message(value), p.id)

    def _sysex(self, p, entry):
        try:
            value = int(entry.get())
        except ValueError:
            self._write(f"{p.id}: not a number")
            return
        try:
            data = p.message(value)
        except ValueError as e:
            self._write(f"{p.id}: {e}")
            return
        self._send(data, p.id)

    def _action(self, action):
        for msg in action.messages:
            self._send(msg, action.label)

    def _close(self):
        if self.handle:
            self.handle.close()
        self.root.destroy()

    def run(self):
        self.root.mainloop()
        return 0


def run(prof):
    return Panel(prof).run()

#!/usr/bin/env python3
"""Open Stomp test GUI: import NAM models and cab IRs into the custom firmware's slots.

    tools/osgui            (NixOS launcher: a Python with Tk)
    python3 tools/osgui.py

Pedal: power on with SYS held (custom firmware), USB connected.
Open .nam / .wav files or .zips of them, pick one, pick a slot, Save. "Try" plays it from RAM without
saving. The slot list shows NAM or IR slots (switch above it; picking a file switches it too).

Kept deliberately small and flat so it is easy to change: the UI is built in App.build(), every
pedal action is a method that runs on the worker thread (see App.run_job), and the pedal protocol
lives in oslink.Link.
"""
import json
import queue
import sys
import threading
import tkinter as tk
import zipfile
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

sys.path.insert(0, str(Path(__file__).resolve().parent))
import oslink  # noqa: E402

SLOTS = 10
POLL_MS = 1000          # how often the status line is refreshed
KINDS = {"nam": "NAM", "ir": "IR"}


def read_files(path):
    """[(kind, label, source)] from a .nam / .wav, or every .nam / .wav inside a .zip (read in memory).
    source: the parsed .nam (kind "nam") or the .wav bytes (kind "ir")."""
    path = Path(path)
    out = []

    def add(name, data):
        low = name.lower()
        if low.endswith(".nam"):
            try:
                out.append(("nam", Path(name).stem, json.loads(data)))
            except ValueError:
                pass
        elif low.endswith(".wav"):
            out.append(("ir", Path(name).stem, data))
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as z:
            for n in sorted(z.namelist()):
                if not n.startswith("__MACOSX") and not n.endswith("/"):
                    add(n, z.read(n))
    else:
        add(path.name, path.read_bytes())
    return out


def make_image(item, name):
    """Slot image for an item, with the given display name. Raises ValueError if it can't be used."""
    kind, label, src = item["kind"], item["label"], item["src"]
    if kind == "nam":
        img, _, _, _ = oslink.nam_image(src, name, label)
    else:
        img, _ = oslink.ir_image(src, name)
    return img


def describe(item):
    """(ok, note) for the file list."""
    kind, label, src = item["kind"], item["label"], item["src"]
    try:
        if kind == "nam":
            img, _, loud, info = oslink.nam_image(src, None, label)
            note = f"NAM, {loud:.1f} dB"
            if info["C"] > 3 or info["weights"] > 1871:            # bigger than A2-Lite
                note += f", C={info['C']}: may be too heavy for the pedal"
        else:
            img, info = oslink.ir_image(src, label)
            note = f"IR, {info['ms']:.0f} ms" + (" (trimmed)" if info["len_in"] > 4096 else "")
        return True, note
    except ValueError as e:
        return False, f"can't use: {e}"


class App:
    def __init__(self, root):
        self.root = root
        self.jobs = queue.Queue()        # callables run on the worker thread with the Link
        self.results = queue.Queue()     # callables run back on the UI thread
        self.items = []                  # [{kind, label, src, ok, note}]
        self.slot_names = {"nam": {}, "ir": {}}
        self.build()
        threading.Thread(target=self.worker, daemon=True).start()
        self.root.after(100, self.drain)
        self.refresh_slots()

    # ---------- UI ----------
    def build(self):
        r = self.root
        r.title("Open Stomp — import (test)")
        r.geometry("880x540")

        self.status = tk.StringVar(value="looking for the pedal…")
        ttk.Label(r, textvariable=self.status, anchor="w", padding=6).pack(fill="x")

        body = ttk.Frame(r, padding=6)
        body.pack(fill="both", expand=True)

        # left: pedal slots
        left = ttk.LabelFrame(body, text="Pedal Slots", padding=6)
        left.pack(side="left", fill="y")
        self.kind = tk.StringVar(value="nam")
        row = ttk.Frame(left)
        row.pack(fill="x", pady=(0, 6))
        for k, text in KINDS.items():
            ttk.Radiobutton(row, text=text, value=k, variable=self.kind, command=self.show_slots).pack(side="left")
        self.slot_list = tk.Listbox(left, width=34, height=SLOTS, exportselection=False)
        self.slot_list.pack(fill="y", expand=True)
        for i in range(SLOTS):
            self.slot_list.insert("end", f"{i + 1}: …")
        self.slot_list.selection_set(0)
        row = ttk.Frame(left)
        row.pack(fill="x", pady=(6, 0))
        ttk.Button(row, text="Refresh", command=self.refresh_slots).pack(side="left")
        ttk.Button(row, text="Delete", command=self.delete_slot).pack(side="right")

        # right: files
        right = ttk.LabelFrame(body, text="Files", padding=6)
        right.pack(side="left", fill="both", expand=True, padx=(6, 0))
        ttk.Button(right, text="Open .nam / .wav / .zip…", command=self.open_files).pack(anchor="w")
        self.file_list = tk.Listbox(right, exportselection=False)
        self.file_list.pack(fill="both", expand=True, pady=6)
        self.file_list.bind("<<ListboxSelect>>", self.file_selected)
        row = ttk.Frame(right)
        row.pack(fill="x")
        ttk.Label(row, text="Name").pack(side="left")
        self.name = tk.StringVar()
        ttk.Entry(row, textvariable=self.name, width=32).pack(side="left", padx=6, fill="x", expand=True)
        row = ttk.Frame(right)
        row.pack(fill="x", pady=(6, 0))
        ttk.Button(row, text="Try (RAM, not saved)", command=self.try_item).pack(side="left")
        ttk.Button(row, text="Save to Selected Slot", command=self.save_item).pack(side="right")

        # bottom: log
        self.log_box = tk.Text(r, height=7, state="disabled")
        self.log_box.pack(fill="x", padx=6, pady=(0, 6))

    def log(self, text):
        self.log_box.configure(state="normal")
        self.log_box.insert("end", text + "\n")
        self.log_box.see("end")
        self.log_box.configure(state="disabled")

    def selected_slot(self):
        s = self.slot_list.curselection()
        return s[0] + 1 if s else None

    def selected_item(self):
        s = self.file_list.curselection()
        return self.items[s[0]] if s else None

    def show_slots(self):
        names = self.slot_names[self.kind.get()]
        for i in range(SLOTS):
            self.slot_list.delete(i)
            self.slot_list.insert(i, f"{i + 1}: {names.get(i + 1) or '(empty)'}")

    # ---------- files ----------
    def open_files(self):
        paths = filedialog.askopenfilenames(filetypes=[("Models and IRs", "*.nam *.wav *.zip"), ("All files", "*")])
        for p in paths:
            try:
                found = read_files(p)
            except Exception as e:  # noqa: BLE001 (show anything that goes wrong)
                self.log(f"{Path(p).name}: can't read ({e})")
                continue
            for kind, label, src in found:
                item = {"kind": kind, "label": label[:31], "src": src}
                item["ok"], item["note"] = describe(item)
                self.items.append(item)
                self.file_list.insert("end", f"{'' if item['ok'] else '✗ '}{item['label']}   ({item['note']})")
                if not item["ok"]:
                    self.file_list.itemconfig("end", foreground="gray")
            self.log(f"{Path(p).name}: {len(found)} file(s)")

    def file_selected(self, _event=None):
        item = self.selected_item()
        if item:
            self.name.set(item["label"])
            if self.kind.get() != item["kind"]:           # show the slots it would go to
                self.kind.set(item["kind"])
                self.show_slots()

    def image_for_selected(self):
        """(image, kind, name) with the name in the box (the name is stored in the image)."""
        item = self.selected_item()
        if not item:
            messagebox.showinfo("Open Stomp", "Pick a file first.")
            return None
        if not item["ok"]:
            messagebox.showerror("Open Stomp", f"{item['label']} can't be used:\n{item['note']}")
            return None
        name = (self.name.get().strip() or item["label"])[:31]
        return make_image(item, name), item["kind"], name

    # ---------- pedal actions (run on the worker thread) ----------
    def try_item(self):
        got = self.image_for_selected()
        if got:
            img, kind, name = got
            self.run_job(lambda link: link.upload(img), f"Try {KINDS[kind]} {name}")

    def save_item(self):
        got, slot = self.image_for_selected(), self.selected_slot()
        if not got or not slot:
            return
        img, kind, name = got
        current = self.slot_names[kind].get(slot)
        if current and not messagebox.askyesno("Open Stomp", f"Replace {KINDS[kind]} slot {slot} ({current}) with {name}?"):
            return

        def job(link):
            link.upload(img)
            return link.save(slot)
        self.run_job(job, f"Save {KINDS[kind]} {name} to slot {slot}", then=self.refresh_slots)

    def delete_slot(self):
        slot, kind = self.selected_slot(), self.kind.get()
        if slot and messagebox.askyesno("Open Stomp", f"Empty {KINDS[kind]} slot {slot}?"):
            self.run_job(lambda link: link.delete(slot, kind), f"Delete {KINDS[kind]} slot {slot}",
                         then=self.refresh_slots)

    def refresh_slots(self):
        def show(both):
            self.slot_names = both
            self.show_slots()
        self.run_job(lambda link: {k: link.slots(k) for k in KINDS}, None, on_result=show)

    def run_job(self, fn, what, then=None, on_result=None):
        """Queue fn(link) for the worker; log what/result, then call on_result(result) and then()."""
        if what:
            self.log(f"{what}…")

        def done(result, error):
            if error:
                if what:
                    self.log(f"{what}: {error}")
                    messagebox.showerror("Open Stomp", f"{what} failed:\n{error}")
                return
            if what:
                self.log(f"{what}: {result}")
            if on_result:
                on_result(result)
            if then:
                then()
        self.jobs.put((fn, done))

    # ---------- threads ----------
    def worker(self):
        link = None
        while True:
            try:
                fn, done = self.jobs.get(timeout=POLL_MS / 1000)
            except queue.Empty:
                fn, done = None, None
            if link is None:
                try:
                    link = oslink.Link()
                except SystemExit as e:              # open_port reports with sys.exit
                    self.results.put(lambda e=e: self.status.set(f"Not connected: {e}"))
                    if done:
                        self.results.put(lambda d=done: d(None, "pedal not connected"))
                    continue
                self.results.put(self.refresh_slots)
            try:
                if fn:
                    res = fn(link)
                    self.results.put(lambda d=done, r=res: d(r, None))
                st = link.poll(0.3)
                self.results.put(lambda s=st: self.show_status(s))
            except Exception as e:  # noqa: BLE001
                if done and fn:
                    self.results.put(lambda d=done, e=e: d(None, e))
                if isinstance(e, OSError):           # unplugged: reconnect next round
                    try:
                        link.close()
                    except OSError:
                        pass
                    link = None

    def show_status(self, line):
        f = dict(kv.split("=", 1) for kv in line.split() if "=" in kv)
        if not f:
            self.status.set("Connected (custom firmware)")
            return
        self.status.set(f"Connected (custom firmware)   amp: {f.get('nam', '?').replace('_', ' ')}"
                        f"   cab: {f.get('ir', '–').replace('_', ' ')}"
                        f"   DSP {f.get('dsp', '?')}%   late {f.get('late', '?')}")

    def drain(self):
        while not self.results.empty():
            self.results.get()()
        self.root.after(100, self.drain)


if __name__ == "__main__":
    root = tk.Tk()
    App(root)
    root.mainloop()

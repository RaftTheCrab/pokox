#!/usr/bin/env python3
"""On-device smoke check for the Poko Android client, driven through adb.

    python tools/android/smoke.py                 # check the connected phone
    python tools/android/smoke.py --serial X      # pick a device
    python tools/android/smoke.py --apk path.apk  # install before checking

Checks, in order: the device answers, the app installs and cold-starts, the
chrome renders without exposing its private native handle to accessibility,
tab taps and the theme toggle react, a tap on the native surface reaches the
engine's own input counter, rotation and Home/resume keep the process, and
logcat holds no FATAL or ANR.

Exit codes: 0 all checks passed, 1 a check failed, 2 no usable device/adb.
Stdlib only; the adb path comes from --adb, $ADB, or the usual SDK locations.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

PACKAGE = "com.poko.client"
ACTIVITY = f"{PACKAGE}/.PokoActivity"

failures: list[str] = []


def run(args: list[str], timeout: int = 60) -> subprocess.CompletedProcess[str]:
    return subprocess.run(args, capture_output=True, text=True, timeout=timeout)


def check(ok: bool, what: str, detail: str = "") -> bool:
    if ok:
        print(f"  ok   {what}")
        return True
    failures.append(what)
    print(f"  FAIL {what}{(' — ' + detail) if detail else ''}")
    return False


def find_adb(explicit: str | None) -> str | None:
    if explicit:
        return explicit
    if os.environ.get("ADB"):
        return os.environ["ADB"]
    found = shutil.which("adb")
    if found:
        return found
    for base in (os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"), r"C:\Android"):
        if base:
            candidate = Path(base) / "platform-tools" / ("adb.exe" if os.name == "nt" else "adb")
            if candidate.exists():
                return str(candidate)
    return None


class Device:
    def __init__(self, adb: str, serial: str | None):
        self.adb = adb
        self.serial = serial
        self._ui_round = 0

    def sh(self, *args: str, timeout: int = 60) -> str:
        cmd = [self.adb] + (["-s", self.serial] if self.serial else []) + ["shell", *args]
        return run(cmd, timeout).stdout

    def ui(self) -> str:
        # uiautomator refuses to overwrite, so every dump gets its own file.
        self._ui_round += 1
        name = f"/sdcard/poko-smoke-{self._ui_round}.xml"
        for _ in range(3):
            out = self.sh("uiautomator", "dump", name, timeout=60)
            if "dumped" in out:
                data = run([self.adb] + (["-s", self.serial] if self.serial else []) + ["exec-out", "cat", name])
                if "<hierarchy" in data.stdout:
                    return data.stdout
            time.sleep(1)
        return ""


def texts(xml: str) -> list[str]:
    return [t for t in re.findall(r'text="([^"]*)"', xml) if t.strip()]


def node_center(xml: str, label: str) -> tuple[int, int] | None:
    for m in re.finditer(r'<node[^>]*>', xml):
        node = m.group(0)
        t = re.search(r'text="([^"]*)"', node)
        b = re.search(r'bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', node)
        if t and b and t.group(1) == label:
            x1, y1, x2, y2 = (int(v) for v in b.groups())
            return (x1 + x2) // 2, (y1 + y2) // 2
    return None


def selected_tab(xml: str) -> str | None:
    """Label of the tab Android reports as selected.

    The debug HUD no longer publishes "Tab: <name>" to accessibility, so the
    selection state on the tab itself is the only honest source. A selected tab
    is a container node carrying selected="true" whose first child holds the
    label, which is exactly what a screen reader reads out.
    """
    m = re.search(r'selected="true"[^>]*>\s*<node[^>]*?\stext="([^"]+)"', xml)
    return m.group(1) if m else None


def hud(xml: str, field: str) -> int | None:
    m = re.search(rf"{field}:\s*(\d+)", xml)
    return int(m.group(1)) if m else None


def screen_center(dev: Device) -> tuple[int, int]:
    m = re.search(r"(\d+)x(\d+)", dev.sh("wm", "size"))
    if not m:
        return 540, 1200
    return int(m.group(1)) // 2, int(m.group(2)) // 2


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description="adb smoke check for the Poko Android client")
    ap.add_argument("--serial", help="device serial (default: the only attached device)")
    ap.add_argument("--adb", help="path to adb")
    ap.add_argument("--apk", help="install this APK before checking")
    args = ap.parse_args(argv)

    adb = find_adb(args.adb)
    if not adb or not Path(adb).exists():
        print("no adb found; pass --adb or set $ADB", file=sys.stderr)
        return 2
    dev = Device(adb, args.serial)

    print("device")
    serial = args.serial
    if not serial:
        attached = [line.split()[0] for line in run([adb, "devices"]).stdout.splitlines()[1:] if line.strip().endswith("device")]
        if len(attached) != 1:
            print(f"expected one attached device, found {attached}", file=sys.stderr)
            return 2
        dev.serial = serial = attached[0]
    check(True, f"adb sees {serial}")

    print("install")
    if args.apk:
        out = run([adb] + (["-s", serial] if serial else []) + ["install", "-r", args.apk], timeout=600).stdout
        check("Success" in out, "apk installs", out.strip()[-200:])
    check(bool(dev.sh("pm", "path", PACKAGE).strip()), "package is installed")

    print("launch")
    rotation_on = dev.sh("settings", "get", "system", "accelerometer_rotation").strip()
    try:
        dev.sh("am", "force-stop", PACKAGE)
        dev.sh("logcat", "-c")
        started = dev.sh("am", "start", "-W", "-n", ACTIVITY, timeout=120)
        pid = dev.sh("pidof", PACKAGE).strip()
        check("Status: ok" in started or "Complete" in started, "activity starts")
        check(bool(pid), "process is alive", started.strip()[-200:])
        time.sleep(2)

        print("chrome")
        xml = dev.ui()
        labels = texts(xml)
        for want in ("PokoX", "Library", "Store", "Social"):
            check(want in labels, f"chrome shows {want}")
        combined = " ".join(labels)
        leaked_handle = re.search(r"Handle:\s*0x[0-9a-fA-F-]+", xml)
        check(
            leaked_handle is None,
            "accessibility tree hides the native handle",
            leaked_handle.group(0) if leaked_handle else "",
        )
        frames_before = hud(combined, "Frames")
        check((frames_before or 0) > 0, "frame loop is running", str(frames_before))

        print("input")
        store = node_center(xml, "Store")
        if store:
            before_tab = selected_tab(xml)
            dev.sh("input", "tap", str(store[0]), str(store[1]))
            time.sleep(1)
            xml = dev.ui()
            after_tab = selected_tab(xml)
            check(after_tab == "Store", "tab tap switches the tab",
                  f"{before_tab} -> {after_tab}")
        else:
            check(False, "Store tab is reachable")

        theme_label = next((t for t in labels if t in ("Flat", "Classic")), None)
        theme_btn = node_center(xml, theme_label) if theme_label else None
        if theme_btn:
            dev.sh("input", "tap", str(theme_btn[0]), str(theme_btn[1]))
            time.sleep(1)
            xml = dev.ui()
            flipped = "Classic" if theme_label == "Flat" else "Flat"
            check(flipped in texts(xml), "theme toggle flips the theme")
        else:
            check(False, "theme toggle is reachable")

        cx, cy = screen_center(dev)
        touch_before = hud(" ".join(texts(xml)), "Touch") or 0
        dev.sh("input", "tap", str(cx), str(cy))
        time.sleep(1)
        xml = dev.ui()
        combined = " ".join(texts(xml))
        touch_after = hud(combined, "Touch") or 0
        frames_after = hud(combined, "Frames") or 0
        check(touch_after > touch_before, "surface tap reaches the engine input counter",
              f"{touch_before} -> {touch_after}")
        check(frames_after > (frames_before or 0), "frames advance while checking",
              f"{frames_before} -> {frames_after}")

        print("lifecycle")
        dev.sh("settings", "put", "system", "accelerometer_rotation", "0")
        dev.sh("settings", "put", "system", "user_rotation", "1")
        time.sleep(2)
        check(dev.sh("pidof", PACKAGE).strip() == pid, "process survives rotation")
        xml = dev.ui()
        check("PokoX" in texts(xml), "chrome still renders in landscape")
        dev.sh("input", "keyevent", "KEYCODE_HOME")
        time.sleep(2)
        check(dev.sh("pidof", PACKAGE).strip() == pid, "process survives Home")
        dev.sh("am", "start", "-n", ACTIVITY, timeout=120)
        time.sleep(2)
        check(dev.sh("pidof", PACKAGE).strip() == pid, "resume keeps the same process")

        print("faults")
        log = dev.sh("logcat", "-d")
        check("FATAL EXCEPTION" not in log, "no FATAL EXCEPTION in logcat")
        check(f"ANR in {PACKAGE}" not in log, "no ANR in logcat")
    finally:
        dev.sh("settings", "put", "system", "accelerometer_rotation", rotation_on or "1")
        dev.sh("settings", "put", "system", "user_rotation", "0")

    print()
    if failures:
        print(f"{len(failures)} check(s) failed: " + "; ".join(failures))
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

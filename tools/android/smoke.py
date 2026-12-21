#!/usr/bin/env python3
"""On-device smoke check for the Poko Android client, driven through adb.

    python tools/android/smoke.py                 # check the connected phone
    python tools/android/smoke.py --serial X      # pick a device
    python tools/android/smoke.py --apk path.apk  # install before checking
    python tools/android/smoke.py --join --endpoint ws://127.0.0.1:7778 \
        --token <jwt>                             # OD-2: the Join smoke

Checks, in order: the device answers, the app installs and cold-starts, the
chrome renders without exposing its private native handle to accessibility,
tab taps and the theme toggle react, a tap on the native surface reaches the
engine's own input counter, rotation and Home/resume keep the process, and
logcat holds no FATAL or ANR.

With --join, after the chrome checks the script reverses tcp:7778 to the
laptop-hosted pokox_host, relaunches the app with the endpoint/token intent
extras, taps the Join button, and polls logcat (tags PokoX and PokoNet) until
"joined session=" appears — the OD-2 acceptance evidence.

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
JOIN_REVERSE_SPEC = "tcp:7778"  # OD-2: phone 127.0.0.1:7778 → laptop listener
JOIN_PORT = 7778
JOIN_SUCCESS = "joined session="
JOIN_TIMEOUT_S = 30
JOIN_LOG_TAGS = ["PokoX", "PokoNet"]  # adb logcat -d -s PokoX PokoNet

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


def join_log(dev: Device) -> str:
    """Dumps the join-relevant logcat (tags PokoX + PokoNet)."""
    return dev.sh("logcat", "-d", "-s", *JOIN_LOG_TAGS)


def join_phase(dev: Device, endpoint: str, token: str) -> None:
    """OD-2 Join smoke: reverse, relaunch with extras, tap Join, poll logcat.

    Passes only when the PokoNet log shows "joined session=" within the
    timeout and the FATAL/ANR sweep stays clean. On failure the captured
    logcat tail is printed — the same contract the existing phases have.
    """
    print("join")
    adb_prefix = [dev.adb] + (["-s", dev.serial] if dev.serial else [])
    # The engine surface floods the main log buffer; without a bigger buffer
    # the short-lived PokoNet join lines churn out before the first poll.
    run(adb_prefix + ["logcat", "-G", "4M"])
    # The laptop host listens on 7778; adb reverse maps the phone's loopback
    # to it, so the app's ws://127.0.0.1:7778 lands on the laptop listener.
    rev = run(adb_prefix + ["reverse", JOIN_REVERSE_SPEC, JOIN_REVERSE_SPEC])
    check(rev.returncode == 0, f"adb reverse {JOIN_REVERSE_SPEC} set up", rev.stderr.strip()[:200])

    # Relaunch with the endpoint/token intent extras. The extras auto-start a
    # join; the button tap below is the UI-driven path the runbook wants to
    # see, and the controller's single-flight guard makes the double start
    # harmless.
    dev.sh("am", "force-stop", PACKAGE)
    dev.sh("logcat", "-c")
    started = dev.sh(
        "am", "start", "-W", "-n", ACTIVITY,
        "--es", "poko_endpoint", endpoint,
        "--es", "poko_token", token,
        timeout=120,
    )
    check("Status: ok" in started or "Complete" in started, "activity starts with join extras")
    time.sleep(2)

    join_btn = node_center(dev.ui(), "Join")
    if join_btn:
        dev.sh("input", "tap", str(join_btn[0]), str(join_btn[1]))
    else:
        # Auto-join may have already flipped the footer past "Join"; that is
        # a pass condition, not a failure — the log decides below.
        print("  note Join button not in the dump (may have already joined)")

    log = ""
    deadline = time.time() + JOIN_TIMEOUT_S
    while time.time() < deadline:
        log = join_log(dev)
        if JOIN_SUCCESS in log:
            break
        time.sleep(1)
    session = re.search(r"joined session=(\d+)", log)
    check(JOIN_SUCCESS in log, f"join reaches '{JOIN_SUCCESS}' within {JOIN_TIMEOUT_S}s",
          f"session={session.group(1) if session else '?'}")
    if JOIN_SUCCESS not in log:
        print("--- logcat tail (PokoX PokoNet) ---")
        print(log.strip()[-2000:])
        print("--- end tail ---")

    print("faults")
    full = dev.sh("logcat", "-d")
    check("FATAL EXCEPTION" not in full, "no FATAL EXCEPTION in logcat")
    check(f"ANR in {PACKAGE}" not in full, "no ANR in logcat")

    # Leave no reverse mapping behind: it would point the next launch's
    # loopback at a dead port.
    run(adb_prefix + ["reverse", "--remove", JOIN_REVERSE_SPEC])


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description="adb smoke check for the Poko Android client")
    ap.add_argument("--serial", help="device serial (default: the only attached device)")
    ap.add_argument("--adb", help="path to adb")
    ap.add_argument("--apk", help="install this APK before checking")
    ap.add_argument("--join", action="store_true",
                    help="run the OD-2 Join phase (needs --token; --endpoint defaults to loopback)")
    ap.add_argument("--endpoint", default=f"ws://127.0.0.1:{JOIN_PORT}",
                    help="ws:// endpoint the phone connects to (default: loopback 7778)")
    ap.add_argument("--token", help="Firebase ID token (a test token minted laptop-side)")
    args = ap.parse_args(argv)

    if args.join and not args.token:
        print("--join needs --token (a test Firebase ID token minted laptop-side)", file=sys.stderr)
        return 2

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

        if args.join:
            join_phase(dev, args.endpoint, args.token)
            # join_phase force-stopped and relaunched the app; the pid the
            # lifecycle phase compares against must be the new process's.
            pid = dev.sh("pidof", PACKAGE).strip()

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

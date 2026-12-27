#!/usr/bin/env python3
"""On-device 120/144 Hz performance, memory, and gesture gate for Solaris Monolith on pipa.

Runs scenarios via DeskProbe (`org.naomi.DeskTest /probe ShellState(), Scene(), Gc()`),
`/sys/class/kgsl/kgsl-3d0/gpubusy`, and pipa-calibrated evdev touch injection directly into
`/dev/input/event9` (the grabbed NVTCapacitiveTouchScreen read by EvdevTouchReader, with
fixed uinput fallback):
  0. ShellState snapshot: shellMode == "solaris", fallbackReason == "", lastErrors == [].
  1. Idle HomeCanvas (display ON, 5.2 s settle): activeAnimations == 0, framesInIdle <= 1, GPU < 1%.
  2. AppSpaceSheet open + scroll @ 144 Hz: opens via bottom gesture, verifies Scene() visibility,
     active 120/144 Hz wake, sync+render < 3.0 ms.
  3. LeftContextPanel & RightControlPanel dual-corner gestures (top & bottom corners) + close.
  5. Memory GC drift across 10 overlay cycles: rssAfterTrim < 280 MB, drift < 10 MB.

Usage:
  py -3 tools/tests/bench_solaris_144hz.py --ssh pipa-wifi [--scenarios 0,1,2,3,5]
  python3 tools/tests/bench_solaris_144hz.py --local
"""

from __future__ import annotations

import argparse
import json
import shlex
import subprocess
import sys
import time
from typing import Any

PIPA_PANEL_W = 1800
PIPA_PANEL_H = 2880


def run_cmd(cmd: list[str], timeout: int = 30) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=timeout, check=True)


class TargetRunner:
    def __init__(self, ssh_host: str | None) -> None:
        self.ssh_host = ssh_host

    def shell(self, script: str, timeout: int = 30) -> str:
        if self.ssh_host:
            cmd = [
                "ssh", "-T", "-o", "BatchMode=yes", "-o", "ConnectTimeout=8",
                "-l", "phablet", self.ssh_host, "sh -s",
            ]
            proc = subprocess.run(
                cmd, input=script.replace("\r\n", "\n").encode("utf-8"),
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout, check=True,
            )
            return proc.stdout.decode("utf-8", errors="replace").strip()
        return run_cmd(["sh", "-c", script], timeout=timeout).stdout.strip()

    def probe(self, method: str, *args: str) -> str:
        arg_str = " ".join(shlex.quote(a) for a in args)
        script = (
            "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u)/bus "
            f"gdbus call --session --dest org.naomi.DeskTest --object-path /probe "
            f"--method org.naomi.DeskTest.{method} {arg_str}\n"
        )
        return self.shell(script)

    def shell_state(self) -> dict[str, Any]:
        raw = self.probe("ShellState")
        start = raw.find("{")
        end = raw.rfind("}")
        if start < 0 or end < start:
            raise RuntimeError(f"Unexpected ShellState output: {raw!r}")
        payload = raw[start : end + 1].replace("\\'", "'").replace('\\"', '"')
        return json.loads(payload)

    def gc_snapshot(self) -> dict[str, Any]:
        raw = self.probe("Gc")
        start = raw.find("{")
        end = raw.rfind("}")
        if start < 0 or end < start:
            raise RuntimeError(f"Unexpected Gc output: {raw!r}")
        payload = raw[start : end + 1].replace("\\'", "'").replace('\\"', '"')
        return json.loads(payload)

    def scene_items(self) -> list[dict[str, Any]]:
        path = "/tmp/solaris_bench_scene.json"
        self.probe("Scene", path)
        raw = self.shell(f"cat {shlex.quote(path)} && rm -f {shlex.quote(path)}\n")
        return json.loads(raw).get("items", [])

    def gpu_busy_pct(self) -> float:
        raw = self.shell("cat /sys/class/kgsl/kgsl-3d0/gpubusy 2>/dev/null || echo '0 1'\n")
        parts = raw.split()
        if len(parts) >= 2 and int(parts[1]) > 0:
            return 100.0 * int(parts[0]) / int(parts[1])
        return 0.0

    def display_is_on(self) -> bool:
        raw = self.shell(
            "cat /sys/class/backlight/panel0-backlight/brightness 2>/dev/null || "
            "head -n1 /sys/class/backlight/*/brightness 2>/dev/null || echo 1\n"
        )
        try:
            return int(raw.splitlines()[0].strip()) > 0
        except (ValueError, IndexError):
            return True

    def ensure_awake(self) -> None:
        if not self.display_is_on():
            self.tap_pipa(720, 450)
            time.sleep(1.2)

    def _inject_evdev_script(self, gestures: list[dict[str, Any]], rotation: int = 270) -> None:
        """Inject calibrated touch gestures directly into NVTCapacitiveTouchScreen evdev (with uinput fallback)."""
        gestures_json = json.dumps(gestures)
        py_code = f"""
import fcntl, json, os, struct, time

ROT = {int(rotation)}
GESTURES = json.loads({gestures_json!r})
EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
BTN_TOUCH = 330
ABS_MT_SLOT, ABS_MT_TRACKING_ID, ABS_MT_POSITION_X, ABS_MT_POSITION_Y = 0x2f, 0x39, 0x35, 0x36
EVIOCGABS_X = 0x80184540 + ABS_MT_POSITION_X
EVIOCGABS_Y = 0x80184540 + ABS_MT_POSITION_Y

def find_touch_dev():
    for i in range(16):
        sys_name = f"/sys/class/input/event{{i}}/device/name"
        if os.path.exists(sys_name):
            name = open(sys_name).read().strip()
            if "NVTCapacitiveTouchScreen" in name:
                return f"/dev/input/event{{i}}"
    return "/dev/input/event9"

dev = find_touch_dev()
min_x, max_x, min_y, max_y = 0, 17999, 0, 28799
fd = None
used_uinput = False
try:
    rfd = os.open(dev, os.O_RDONLY | os.O_NONBLOCK)
    try:
        ax = struct.unpack("6i", fcntl.ioctl(rfd, EVIOCGABS_X, bytes(24)))
        ay = struct.unpack("6i", fcntl.ioctl(rfd, EVIOCGABS_Y, bytes(24)))
        if ax[2] > ax[1] and ay[2] > ay[1]:
            min_x, max_x = ax[1], ax[2]
            min_y, max_y = ay[1], ay[2]
    finally:
        os.close(rfd)
    fd = os.open(dev, os.O_WRONLY | os.O_NONBLOCK)
except OSError:
    used_uinput = True
    UI_SET_EVBIT, UI_SET_KEYBIT, UI_SET_ABSBIT = 0x40045564, 0x40045565, 0x40045567
    UI_ABS_SETUP, UI_DEV_SETUP, UI_DEV_CREATE, UI_DEV_DESTROY = 0x401c5504, 0x405c5503, 0x5501, 0x5502
    fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    for ev in (EV_SYN, EV_KEY, EV_ABS):
        fcntl.ioctl(fd, UI_SET_EVBIT, ev)
    fcntl.ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH)
    for code, mx in ((ABS_MT_SLOT, 9), (ABS_MT_TRACKING_ID, 65535), (ABS_MT_POSITION_X, max_x), (ABS_MT_POSITION_Y, max_y)):
        fcntl.ioctl(fd, UI_SET_ABSBIT, code)
        fcntl.ioctl(fd, UI_ABS_SETUP, struct.pack("HH6i", code, 0, 0, 0, mx, 0, 0, 0))
    fcntl.ioctl(fd, UI_DEV_SETUP, struct.pack("HHHH80sI", 0x03, 0x1234, 0x5678, 1, b"pipa-solaris-bench", 0))
    fcntl.ioctl(fd, UI_DEV_CREATE)
    time.sleep(0.15)

def logical_to_raw(x_dp, y_dp):
    # Inverse of panelToLogicalDp() for panel 1800x2880 (win 900x1440 at DPR 2.0)
    win_w, win_h = {PIPA_PANEL_W / 2.0}, {PIPA_PANEL_H / 2.0}
    if ROT == 270:
        wx, wy = y_dp, win_h - x_dp
    elif ROT == 90:
        wx, wy = win_w - y_dp, x_dp
    elif ROT == 180:
        wx, wy = win_w - x_dp, win_h - y_dp
    else:
        wx, wy = x_dp, y_dp
    nx = max(0.0, min(1.0, wx / win_w))
    ny = max(0.0, min(1.0, wy / win_h))
    rx = int(round(min_x + nx * (max_x - min_x)))
    ry = int(round(min_y + ny * (max_y - min_y)))
    return rx, ry

def send(t, c, v):
    os.write(fd, struct.pack("qqHHi", 0, 0, t, c, int(v)))

try:
    tid = 200
    for g in GESTURES:
        tid += 1
        x0, y0, x1, y1 = g["x0"], g["y0"], g["x1"], g["y1"]
        steps = max(1, int(g.get("steps", 12)))
        dur_s = float(g.get("ms", 180)) / 1000.0
        pause_s = float(g.get("pause_ms", 0)) / 1000.0
        rx0, ry0 = logical_to_raw(x0, y0)
        send(EV_ABS, ABS_MT_SLOT, 0)
        send(EV_ABS, ABS_MT_TRACKING_ID, tid)
        send(EV_ABS, ABS_MT_POSITION_X, rx0)
        send(EV_ABS, ABS_MT_POSITION_Y, ry0)
        send(EV_KEY, BTN_TOUCH, 1)
        send(EV_SYN, 0, 0)
        if g.get("tap"):
            time.sleep(dur_s)
        else:
            for i in range(1, steps + 1):
                time.sleep(dur_s / float(steps))
                frac = i / float(steps)
                rx, ry = logical_to_raw(x0 + (x1 - x0) * frac, y0 + (y1 - y0) * frac)
                send(EV_ABS, ABS_MT_POSITION_X, rx)
                send(EV_ABS, ABS_MT_POSITION_Y, ry)
                send(EV_SYN, 0, 0)
        send(EV_ABS, ABS_MT_TRACKING_ID, -1)
        send(EV_KEY, BTN_TOUCH, 0)
        send(EV_SYN, 0, 0)
        if pause_s > 0:
            time.sleep(pause_s)
finally:
    if used_uinput:
        try:
            fcntl.ioctl(fd, 0x5502)
        except OSError:
            pass
    os.close(fd)
"""
        self.shell("sudo -n python3 - <<'PY'\n" + py_code + "\nPY\n", timeout=30)

    def tap_pipa(self, x_dp: float, y_dp: float, rotation: int = 270) -> None:
        self._inject_evdev_script([{"x0": x_dp, "y0": y_dp, "x1": x_dp, "y1": y_dp, "tap": True, "ms": 50}], rotation)

    def swipe_pipa(self, x0_dp: float, y0_dp: float, x1_dp: float, y1_dp: float,
                   steps: int = 16, ms: int = 220, rotation: int = 270) -> None:
        self._inject_evdev_script([{"x0": x0_dp, "y0": y0_dp, "x1": x1_dp, "y1": y1_dp, "steps": steps, "ms": ms}], rotation)


def scene_has_file(items: list[dict[str, Any]], filename: str) -> bool:
    return any(str(it.get("f", "")).startswith(filename + ":") for it in items)


def check_probe_snapshot(runner: TargetRunner) -> dict[str, Any]:
    st = runner.shell_state()
    disp = st.get("display", {})
    wm = st.get("wm", {})
    ok = (
        st.get("shellMode") == "solaris"
        and st.get("fallbackReason", "") == ""
        and len(st.get("lastErrors", [])) == 0
    )
    return {
        "scenario": "0_shell_state_snapshot",
        "pass": ok,
        "shellMode": st.get("shellMode"),
        "fallbackReason": st.get("fallbackReason"),
        "lastErrorsCount": len(st.get("lastErrors", [])),
        "refreshHz": round(float(disp.get("refreshHz", 0.0)), 1),
        "baseRefreshHz": disp.get("baseRefreshHz"),
        "syncPlusRenderMs": round(disp.get("guiPolishSyncMs", 0.0) + disp.get("renderThreadMs", 0.0), 3),
        "waylandConfigureCount": wm.get("waylandConfigureCount"),
    }


def check_idle(runner: TargetRunner) -> dict[str, Any]:
    runner.ensure_awake()
    # Wait past HWC 2.2s idle drop + full 5.0s idle frame window; prime KGSL gpubusy first (read-and-clear)
    time.sleep(6.8)
    _ = runner.gpu_busy_pct()
    time.sleep(1.2)
    st = runner.shell_state()
    disp = st.get("display", {})
    gpu = round(runner.gpu_busy_pct(), 2)
    ok = (
        runner.display_is_on()
        and disp.get("activeAnimations", 1) == 0
        and disp.get("framesInIdle", 99) <= 1
        and gpu < 1.0
    )
    return {
        "scenario": "1_idle_home_canvas",
        "pass": ok,
        "displayOn": runner.display_is_on(),
        "refreshHz": round(float(disp.get("refreshHz", 0.0)), 1),
        "activeAnimations": disp.get("activeAnimations"),
        "framesInIdle": disp.get("framesInIdle"),
        "gpuBusyPct": gpu,
    }


def check_app_space_144hz(runner: TargetRunner) -> dict[str, Any]:
    runner.ensure_awake()
    # Tap bottom gesture pill ("Приложения") on HomeCanvas to open AppSpaceSheet, then swipe-scroll it
    runner.tap_pipa(720, 882)
    time.sleep(0.45)
    opened = scene_has_file(runner.scene_items(), "AppSpaceSheet.qml")
    st_before = runner.shell_state()
    drops_before = int(st_before.get("display", {}).get("drops", 0))

    runner._inject_evdev_script([
        {"x0": 720, "y0": 680, "x1": 720, "y1": 280, "steps": 24, "ms": 220, "pause_ms": 80},
        {"x0": 720, "y0": 320, "x1": 720, "y1": 700, "steps": 24, "ms": 220, "pause_ms": 50},
    ])
    st_active = runner.shell_state()
    disp = st_active.get("display", {})
    sync_render = round(disp.get("guiPolishSyncMs", 0.0) + disp.get("renderThreadMs", 0.0), 3)
    drops_delta = int(disp.get("drops", 0)) - drops_before
    hz = round(float(disp.get("refreshHz", 0.0)), 1)

    # Dismiss AppSpaceSheet by tapping top scrim
    runner.tap_pipa(720, 50)
    time.sleep(0.4)
    closed = not scene_has_file(runner.scene_items(), "AppSpaceSheet.qml")

    ok = opened and closed and hz >= 120.0 and sync_render < 3.0 and drops_delta <= 2
    return {
        "scenario": "2_app_space_144hz",
        "pass": ok,
        "opened": opened,
        "closed": closed,
        "activeRefreshHz": hz,
        "syncPlusRenderMs": sync_render,
        "dropsDelta": drops_delta,
    }


def check_corner_panels(runner: TargetRunner) -> dict[str, Any]:
    runner.ensure_awake()
    # Top-left corner swipe -> LeftContextPanel
    runner.swipe_pipa(120, 4, 140, 260, steps=16, ms=180)
    time.sleep(0.4)
    left_top = scene_has_file(runner.scene_items(), "LeftContextPanel.qml")
    runner.tap_pipa(1100, 450)
    time.sleep(0.35)

    # Bottom-left corner diagonal swipe -> LeftContextPanel
    runner.swipe_pipa(16, 888, 180, 720, steps=16, ms=180)
    time.sleep(0.4)
    left_bottom = scene_has_file(runner.scene_items(), "LeftContextPanel.qml")
    runner.tap_pipa(1100, 450)
    time.sleep(0.35)

    # Top-right corner swipe -> RightControlPanel
    runner.swipe_pipa(1320, 4, 1300, 260, steps=16, ms=180)
    time.sleep(0.4)
    right_top = scene_has_file(runner.scene_items(), "RightControlPanel.qml")
    runner.tap_pipa(300, 450)
    time.sleep(0.35)

    # Bottom-right corner diagonal swipe -> RightControlPanel
    runner.swipe_pipa(1424, 888, 1260, 720, steps=16, ms=180)
    time.sleep(0.4)
    right_bottom = scene_has_file(runner.scene_items(), "RightControlPanel.qml")
    runner.tap_pipa(300, 450)
    time.sleep(0.35)

    all_closed = (
        not scene_has_file(runner.scene_items(), "LeftContextPanel.qml")
        and not scene_has_file(runner.scene_items(), "RightControlPanel.qml")
    )
    ok = left_top and left_bottom and right_top and right_bottom and all_closed
    return {
        "scenario": "3_dual_corner_panels",
        "pass": ok,
        "leftTopCorner": left_top,
        "leftBottomCorner": left_bottom,
        "rightTopCorner": right_top,
        "rightBottomCorner": right_bottom,
        "allClosedAfter": all_closed,
    }


def check_memory_gc(runner: TargetRunner) -> dict[str, Any]:
    runner.ensure_awake()
    gc_before = runner.gc_snapshot()
    rss_before = gc_before.get("rssAfterTrim", 0) / 1024.0
    for _ in range(10):
        runner._inject_evdev_script([
            {"x0": 720, "y0": 882, "x1": 720, "y1": 882, "tap": True, "ms": 45, "pause_ms": 220},
            {"x0": 720, "y0": 45, "x1": 720, "y1": 45, "tap": True, "ms": 45, "pause_ms": 220},
        ])
    time.sleep(0.4)
    gc_after = runner.gc_snapshot()
    rss_after = gc_after.get("rssAfterTrim", 0) / 1024.0
    drift = rss_after - rss_before
    return {
        "scenario": "5_memory_gc_drift",
        "pass": rss_after < 280.0 and drift < 10.0,
        "rssBeforeMb": round(rss_before, 2),
        "rssAfterMb": round(rss_after, 2),
        "driftMb": round(drift, 2),
        "objectsBefore": gc_before.get("objects"),
        "objectsAfter": gc_after.get("objects"),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Solaris Monolith 144 Hz on-device benchmark gate")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--ssh", metavar="HOST", help="SSH host alias/address for pipa")
    group.add_argument("--local", action="store_true", help="Run directly on pipa")
    parser.add_argument("--scenarios", default="0,1,2,3,5", help="Comma-separated scenario IDs to run (default: 0,1,2,3,5)")
    args = parser.parse_args()

    runner = TargetRunner(None if args.local else args.ssh)
    wanted = {s.strip() for s in args.scenarios.split(",") if s.strip()}
    results: list[dict[str, Any]] = []

    if "0" in wanted:
        results.append(check_probe_snapshot(runner))
    if "1" in wanted:
        results.append(check_idle(runner))
    if "2" in wanted:
        results.append(check_app_space_144hz(runner))
    if "3" in wanted:
        results.append(check_corner_panels(runner))
    if "5" in wanted:
        results.append(check_memory_gc(runner))

    print(json.dumps({"results": results}, indent=2, ensure_ascii=False))
    return 0 if all(r.get("pass", False) for r in results) else 1


if __name__ == "__main__":
    sys.exit(main())

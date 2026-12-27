import shlex
import shutil
import subprocess
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from tools.tests.test_pipa import SH

ROOT = Path(__file__).resolve().parents[2]
CPP = shutil.which("g++") or shutil.which("clang++") or shutil.which("c++")


class TabletRotationTest(unittest.TestCase):
    @unittest.skipUnless(CPP, "requires a C++ compiler")
    def test_orientation_validation_and_quick_toggle(self):
        source = r"""
#include "scene_rotation.h"
using namespace SceneRotation;
static_assert(isValid(0) && isValid(90) && isValid(180) && isValid(270));
static_assert(!isValid(-90) && !isValid(45) && !isValid(360));
static_assert(!isLandscape(0) && isLandscape(90) && !isLandscape(180) && isLandscape(270));
static_assert(toggle(0) == 90 && toggle(90) == 0);
static_assert(toggle(180) == 270 && toggle(270) == 180);
"""
        result = subprocess.run(
            [CPP, "-std=c++17", "-I", str(ROOT / "shell/app"), "-x", "c++", "-fsyntax-only", "-"],
            input=source, capture_output=True, text=True, timeout=20, check=False,
        )
        self.assertEqual(result.returncode, 0, result.stderr)


@unittest.skipUnless(SH, "requires sh")
class TabletBacklightAndComposerPrepareTest(unittest.TestCase):
    @staticmethod
    def _base_script() -> str:
        script = (ROOT / "device/shell-prepare").read_text(encoding="utf-8")
        script = script.replace("/usr/local/lib/naomi/device.env", "device.env")
        script = script.replace("/usr/local/lib/naomi/naomid", "mock_naomid")
        script = script.replace("/sys/class/backlight", "backlight")
        script = script.replace("/proc/sys/vm", "vm")
        # Isolate backlight test from host /sys, /proc, /userdata post-boot tuning
        script = script.replace("        pipa_disk_memory\n        pipa_post_boot\n", "")
        return script

    def prepare(self, selected, brightness):
        script = self._base_script()
        stubs = f"""
getprop() {{ :; }}
mock_naomid() {{ printf '%s\\n' 'backlight/{selected}/'; }}
runuser() {{ return 1; }}
chgrp() {{ printf '%s\\n' "$*"; }}
chmod() {{ printf '%s\\n' "$*"; }}
readlink() {{ return 1; }}
"""
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "vm").mkdir()
            (root / "device.env").write_bytes(b"NAOMI_DEVICE=pipa\n")
            for node, maximum in (("4-0011", 4095), ("panel0-backlight", 255)):
                path = root / "backlight" / node
                path.mkdir(parents=True)
                (path / "brightness").write_bytes(f"{brightness}\n".encode())
                (path / "max_brightness").write_bytes(f"{maximum}\n".encode())
            result = subprocess.run(
                [SH, "-s"], cwd=root, input=stubs + script, capture_output=True,
                encoding="utf-8", timeout=10, check=False,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stderr, "")
            if selected:
                self.assertEqual(result.stdout.splitlines(), [
                    f"video backlight/{selected}/brightness", f"g+w backlight/{selected}/brightness",
                ])
            return (root / "backlight/4-0011/brightness").read_text().strip()

    def test_zero_hardware_brightness_gets_restored(self):
        self.assertEqual(self.prepare("4-0011", 0), "2047")

    def test_nonzero_hardware_brightness_is_preserved(self):
        self.assertEqual(self.prepare("4-0011", 712), "712")

    def test_virtual_backlight_does_not_trigger_restore(self):
        self.assertEqual(self.prepare("panel0-backlight", 0), "0")

    def test_restart_pipa_composer_guards_active_shell_and_restarts_qti_service(self):
        script = self._base_script()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "device.env").write_bytes(b"NAOMI_DEVICE=pipa\n")

            busy_stubs = """
systemctl() { return 0; }
pgrep() { return 1; }
setprop() { printf 'setprop %s\\n' "$*"; }
"""
            state_file = root / "composer_state"
            state_file.write_text("running\n", encoding="ascii")
            idle_stubs = f"""
systemctl() {{ return 1; }}
pgrep() {{ return 1; }}
sleep() {{ :; }}
getprop() {{
    if [ "$1" = "init.svc.vendor.qti.hardware.display.composer-service" ]; then
        cat {shlex.quote(state_file.as_posix())}
    fi
}}
setprop() {{
    printf 'setprop %s\\n' "$*"
    case "$1:$2" in
        ctl.stop:vendor.qti.hardware.display.composer-service) printf 'stopped\\n' > {shlex.quote(state_file.as_posix())} ;;
        ctl.start:vendor.qti.hardware.display.composer-service) printf 'running\\n' > {shlex.quote(state_file.as_posix())} ;;
    esac
}}
"""
            def _run(stubs_text: str):
                return subprocess.run(
                    [SH, "-s", "--", "--restart-pipa-composer"], cwd=root,
                    input=stubs_text + script, capture_output=True, encoding="utf-8", timeout=10, check=False,
                )

            with ThreadPoolExecutor(max_workers=2) as pool:
                res_busy, res_ok = list(pool.map(_run, (busy_stubs, idle_stubs)))

            # 1. Must refuse while naomi-shell or lightdm is active
            self.assertNotEqual(res_busy.returncode, 0)
            self.assertIn("остановите Lomiri и naomi-shell", res_busy.stderr)
            self.assertEqual(res_busy.stdout, "")

            # 2. When idle, stops QTI composer, waits for stopped, starts it, and waits for running
            self.assertEqual(res_ok.returncode, 0, res_ok.stderr)
            self.assertEqual(res_ok.stdout.splitlines(), [
                "setprop ctl.stop vendor.qti.hardware.display.composer-service",
                "setprop ctl.start vendor.qti.hardware.display.composer-service",
            ])


@unittest.skipUnless(SH, "requires sh")
class PipaDeviceScriptsTest(unittest.TestCase):
    def test_device_scripts_use_lf_and_valid_posix_shell_syntax(self):
        device_dir = ROOT / "device"
        shell_scripts = []
        for path in sorted(device_dir.iterdir()):
            if not path.is_file():
                continue
            raw = path.read_bytes()
            self.assertNotIn(b"\r\n", raw, f"{path.relative_to(ROOT)} must use LF line endings")
            if raw.startswith(b"#!/bin/sh\n"):
                shell_scripts.append(path)
        self.assertGreaterEqual(len(shell_scripts), 8)

        def _check_syntax(path: Path):
            return path, subprocess.run(
                [SH, "-n", path.as_posix()], capture_output=True, encoding="utf-8", timeout=10, check=False,
            )

        with ThreadPoolExecutor(max_workers=min(8, len(shell_scripts))) as pool:
            results = list(pool.map(_check_syntax, shell_scripts))
        for path, res in results:
            with self.subTest(script=path.name):
                self.assertEqual(res.returncode, 0, f"{path.name}: {res.stderr}")


if __name__ == "__main__":
    unittest.main()

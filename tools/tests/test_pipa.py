import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from tools.pipa import GUARD

PIPA_V020_OS_RELEASE = """\
PRETTY_NAME="Ubuntu 26.04 LTS"
VERSION_ID="26.04"
VERSION_CODENAME=resolute
ID=ubuntu
VARIANT=Touch
VARIANT_ID=touch
"""
PIPA_CHANNEL = "[service]\nchannel: utnext/arm64/android9plus/daily\ndevice: pipa\n"
SLOT_SWITCH_SCRIPT = (Path(__file__).resolve().parents[2] / "device" / "naomi-pipa-slot-switch").read_text(encoding="utf-8")


def find_sh():
    shell = shutil.which("sh")
    if shell is None and sys.platform == "win32":
        git = shutil.which("git")
        if git:
            git_shell = Path(git).parents[1] / "bin" / "sh.exe"
            if git_shell.is_file():
                shell = str(git_shell)
    return shell


SH = find_sh()


@unittest.skipUnless(SH, "requires sh (Git for Windows provides it)")
class PipaGuardTest(unittest.TestCase):
    def run_guard(self, os_release, *, release_path="usr/lib/os-release", lomiri=False,
                  device="pipa", slot="_b", arch="aarch64", files=None):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for path, contents in {release_path: os_release, **(files or {})}.items():
                fixture = root / path
                fixture.parent.mkdir(parents=True, exist_ok=True)
                fixture.write_bytes(contents.encode("ascii"))
            guard = GUARD
            for path in (
                "etc/os-release", "usr/lib/os-release", "etc/deviceinfo", "etc/system-image/channel.ini",
                "proc/device-tree/model",
                "sys/firmware/devicetree/base/model", "proc/cmdline", "proc/bootconfig",
            ):
                guard = guard.replace(f"/{path}", shlex.quote((root / path).as_posix()))
            stubs = rf"""
getprop() {{
    case "$1" in
        ro.product.device) printf '%s\n' {shlex.quote(device)} ;;
        ro.boot.slot_suffix) printf '%s\n' {shlex.quote(slot)} ;;
    esac
}}
uname() {{ printf '%s\n' {shlex.quote(arch)}; }}
"""
            if lomiri:
                stubs += "lomiri() { :; }\n"
            return subprocess.run([SH, "-s"], input=stubs + guard, capture_output=True,
                                  encoding="utf-8", timeout=10, check=False)

    def assert_release(self, result, release):
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn(f"Ubuntu Touch {release} arm64", result.stdout)

    def test_resolute_image_v020(self):
        self.assert_release(self.run_guard(PIPA_V020_OS_RELEASE), "26.04")

    def test_deviceinfo_directory_uses_device_tree_or_channel(self):
        cases = (
            ("proc/device-tree/model", "Qualcomm Technologies, Inc. xiaomi pipa\0"),
            ("etc/system-image/channel.ini", PIPA_CHANNEL),
        )
        with ThreadPoolExecutor(max_workers=len(cases)) as pool:
            results = list(pool.map(
                lambda item: self.run_guard(PIPA_V020_OS_RELEASE, device="", slot="", files={
                    "etc/deviceinfo/default.yaml": "Name: generic\n",
                    "proc/cmdline": "androidboot.slot_suffix=_b\n",
                    item[0]: item[1],
                }),
                cases,
            ))
        for (path, _), result in zip(cases, results):
            with self.subTest(path=path):
                self.assert_release(result, "26.04")
                self.assertEqual(result.stderr, "")

    def test_pipa_channel_cannot_override_redfin_property(self):
        result = self.run_guard(PIPA_V020_OS_RELEASE, device="redfin",
                                files={"etc/system-image/channel.ini": PIPA_CHANNEL})
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Обнаружен redfin", result.stderr)

    def test_resolute_accepts_either_touch_marker(self):
        markers = ('VARIANT_ID="touch"\n', "VARIANT='Touch'\n")
        with ThreadPoolExecutor(max_workers=len(markers)) as pool:
            results = list(pool.map(
                lambda m: self.run_guard("ID=ubuntu\nVERSION_ID=26.04\nVERSION_CODENAME=resolute\n" + m,
                                         release_path="etc/os-release"),
                markers,
            ))
        for marker, result in zip(markers, results):
            with self.subTest(marker=marker):
                self.assert_release(result, "26.04")

    def test_noble_legacy_lomiri(self):
        os_release = 'ID=ubuntu\nVERSION_ID="24.04"\nVERSION_CODENAME=noble\n'
        self.assert_release(self.run_guard(os_release, release_path="etc/os-release", lomiri=True), "24.04")

    def test_resolute_desktop_with_lomiri_is_rejected(self):
        os_release = PIPA_V020_OS_RELEASE.replace("VARIANT=Touch\nVARIANT_ID=touch", "VARIANT_ID=desktop")
        result = self.run_guard(os_release, lomiri=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Ubuntu Touch 24.04 или 26.04 arm64", result.stderr)

    def test_device_slot_and_arch_guards(self):
        cases = (
            ({"device": "pipa", "slot": "_a"}, "только подтверждённый активный слот _b"),
            ({"device": "redfin"}, "Устройство pipa не подтверждено"),
            ({"arch": "x86_64"}, "Ubuntu Touch 24.04 или 26.04 arm64"),
        )
        with ThreadPoolExecutor(max_workers=len(cases)) as pool:
            results = list(pool.map(lambda c: self.run_guard(PIPA_V020_OS_RELEASE, **c[0]), cases))
        for (overrides, message), result in zip(cases, results):
            with self.subTest(overrides=overrides):
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(message, result.stderr)


@unittest.skipUnless(SH, "requires sh (Git for Windows provides it)")
class PipaBootSwitchTest(unittest.TestCase):
    _BOOTCTL_CASE_BODY = """
    printf 'bootctl %s\\n' "$*" >> "$MOCK_LOG"
    case "$*" in
        get-number-slots) echo "$MOCK_SLOTS" ;;
        get-current-slot) echo "$MOCK_CURRENT" ;;
        "get-suffix $MOCK_TARGET") echo "$MOCK_SUFFIX" ;;
        "is-slot-bootable $MOCK_TARGET") return "$MOCK_BOOTABLE_RESULT" ;;
        get-snapshot-merge-status) echo "$MOCK_MERGE" ;;
        get-active-boot-slot)
            [ "$MOCK_HAL" = 1.2 ] || return 70
            read -r slot < "$MOCK_ACTIVE" && echo "$slot"
            ;;
        hal-info) echo "HAL Version: android.hardware.boot@$MOCK_HAL::IBootControl" ;;
        "set-active-boot-slot $MOCK_TARGET")
            [ "$MOCK_SET_RESULT" = 0 ] || return "$MOCK_SET_RESULT"
            printf '%s\\n' "$MOCK_READBACK" > "$MOCK_ACTIVE"
            ;;
        *) exit 91 ;;
    esac
"""

    def run_boot(self, direction="one-ui", **overrides):
        to_ubuntu = direction.endswith("ubuntu-touch")
        current, target = ("0", "1") if to_ubuntu else ("1", "0")
        without_bootctl = overrides.pop("WITHOUT_BOOTCTL", False)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            log = root / "commands"
            active = root / "active"
            active.write_text(overrides.pop("ACTIVE", current) + "\n", encoding="ascii")

            # Use POSIX shell functions for standard commands to avoid 100+ Windows MSYS2 fork+execs.
            # Keep `lxc-attach` (hyphenated name, illegal as a dash function) as a single script in one-ui mode.
            stubs = [
                "export PATH=.",
                'id() { [ "$*" = -u ] && printf "%s\\n" "$MOCK_UID"; }',
                'timeout() { [ "$1 $2 $3" = \'-k 1s 3s\' ] || exit 94; shift 3; "$@"; }',
                'getprop() { [ "$*" != ro.product.vendor.device ] || echo "$MOCK_DEVICE"; }',
                """systemctl() {
    [ "$*" = '--no-block reboot' ] || exit 92
    [ "$SYSTEMCTL_SKIP_AUTO_KEXEC $SYSTEMCTL_SKIP_AUTO_SOFT_REBOOT" = '1 1' ] || exit 93
    [ "$MOCK_LXC" = 1 ] || exit 96
    printf 'reboot\\n' >> "$MOCK_LOG"
    return "$MOCK_REBOOT_RESULT"
}""",
                """reboot() {
    [ "$#" = 0 ] && [ "$MOCK_LXC" = 0 ] || exit 97
    printf 'reboot\\n' >> "$MOCK_LOG"
    return "$MOCK_REBOOT_RESULT"
}""",
            ]

            if to_ubuntu:
                if not without_bootctl:
                    stubs.append(
                        'bootctl() {\n'
                        '    [ "${MOCK_INSIDE_LXC:-0}" = "$MOCK_LXC" ] || exit 95\n'
                        + self._BOOTCTL_CASE_BODY
                        + "}\n"
                    )
            else:
                lxc_script = (
                    "#!/bin/sh\n"
                    "[ \"$1 $2 $3 $4 $5\" = '-n android --clear-env -- /system/bin/bootctl' ] || exit 90\n"
                    "shift 5\n"
                    "[ \"$MOCK_LXC\" = 1 ] || exit 95\n"
                    "bootctl_impl() {\n"
                    + self._BOOTCTL_CASE_BODY
                    + "}\n"
                    'bootctl_impl "$@"\n'
                )
                lxc_path = root / "lxc-attach"
                lxc_path.write_bytes(lxc_script.encode("ascii"))
                lxc_path.chmod(0o755)

            env = {
                **os.environ,
                "MOCK_LOG": log.name,
                "MOCK_ACTIVE": active.name,
                "MOCK_UID": "0",
                "MOCK_LXC": "0" if to_ubuntu else "1",
                "MOCK_HAL": "1.2",
                "MOCK_DEVICE": "pipa",
                "MOCK_SLOTS": "2",
                "MOCK_CURRENT": current,
                "MOCK_TARGET": target,
                "MOCK_SUFFIX": "_b" if to_ubuntu else "_a",
                "MOCK_BOOTABLE_RESULT": "0",
                "MOCK_MERGE": "none",
                "MOCK_SET_RESULT": "0",
                "MOCK_READBACK": target,
                "MOCK_REBOOT_RESULT": "0",
                **{f"MOCK_{name}": value for name, value in overrides.items()},
            }
            payload = "\n".join(stubs) + "\n" + SLOT_SWITCH_SCRIPT
            result = subprocess.run([SH, "-s", "--", direction], input=payload,
                                    cwd=root, capture_output=True, encoding="utf-8", env=env, timeout=10, check=False)
            commands = log.read_text(encoding="ascii").splitlines() if log.is_file() else []
            return result, commands

    def _run_boot_cases(self, cases):
        with ThreadPoolExecutor(max_workers=min(8, len(cases))) as pool:
            return list(pool.map(lambda c: self.run_boot(c[0], **c[1]), cases))

    def test_reboots_only_after_selecting_and_reading_back_slot_a(self):
        result, commands = self.run_boot()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(commands, [
            "bootctl get-number-slots", "bootctl get-current-slot", "bootctl get-suffix 0",
            "bootctl is-slot-bootable 0", "bootctl get-snapshot-merge-status", "bootctl get-active-boot-slot",
            "bootctl set-active-boot-slot 0", "bootctl get-active-boot-slot", "reboot",
        ])

    def test_preflight_failures_never_change_the_slot_or_reboot(self):
        invalids = (
            {"UID": "32011"}, {"SLOTS": "1"}, {"CURRENT": "0"}, {"SUFFIX": "_b"},
            {"BOOTABLE_RESULT": "1"}, {"MERGE": "merging"}, {"MERGE": "snapshotted"},
            {"MERGE": "unknown"}, {"ACTIVE": "4294967295"},
        )
        outcomes = self._run_boot_cases([("one-ui", inv) for inv in invalids])
        for invalid, (result, commands) in zip(invalids, outcomes):
            with self.subTest(invalid=invalid):
                self.assertNotEqual(result.returncode, 0)
                self.assertTrue(result.stderr)
                self.assertNotIn("bootctl set-active-boot-slot 0", commands)
                self.assertNotIn("reboot", commands)

    def test_failed_selection_or_readback_never_reboots(self):
        failures = ({"SET_RESULT": "1"}, {"READBACK": "1"}, {"READBACK": "4294967295"})
        outcomes = self._run_boot_cases([("one-ui", fail) for fail in failures])
        for failure, (result, commands) in zip(failures, outcomes):
            with self.subTest(failure=failure):
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("_a", result.stderr)
                self.assertIn("bootctl set-active-boot-slot 0", commands)
                self.assertNotIn("reboot", commands)

    def test_reboot_failure_reports_pending_slot_and_retry_skips_slot_write(self):
        (res_fail, cmds_fail), (res_retry, cmds_retry) = self._run_boot_cases([
            ("one-ui", {"REBOOT_RESULT": "1"}),
            ("one-ui", {"ACTIVE": "0"}),
        ])
        self.assertNotEqual(res_fail.returncode, 0)
        self.assertIn("Слот _a с One UI уже выбран", res_fail.stderr)
        self.assertEqual(cmds_fail[-1], "reboot")

        self.assertEqual(res_retry.returncode, 0, res_retry.stderr)
        self.assertNotIn("bootctl set-active-boot-slot 0", cmds_retry)
        self.assertEqual(cmds_retry[-1], "reboot")

    def test_android_reboots_to_b_after_verifying_the_slot_and_reports_success(self):
        result, commands = self.run_boot("ubuntu-touch")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), "UBUNTU_TOUCH_REBOOT_REQUESTED")
        self.assertEqual(commands, [
            "bootctl get-number-slots", "bootctl get-current-slot", "bootctl get-suffix 1",
            "bootctl is-slot-bootable 1", "bootctl get-snapshot-merge-status", "bootctl get-active-boot-slot",
            "bootctl set-active-boot-slot 1", "bootctl get-active-boot-slot", "reboot",
        ])

    def test_android_declines_unsupported_device_or_unavailable_boot_control(self):
        invalids = ({"DEVICE": "redfin"}, {"WITHOUT_BOOTCTL": True}, {"UID": "10245"})
        outcomes = self._run_boot_cases([("ubuntu-touch", inv) for inv in invalids])
        for invalid, (result, commands) in zip(invalids, outcomes):
            with self.subTest(invalid=invalid):
                self.assertNotEqual(result.returncode, 0)
                self.assertTrue(result.stderr)
                self.assertEqual(commands, [])

    def test_android_never_reboots_after_unsafe_selection_or_pending_update(self):
        invalids = (
            {"CURRENT": "1"}, {"SUFFIX": "_a"}, {"BOOTABLE_RESULT": "1"},
            {"MERGE": "merging"}, {"SET_RESULT": "7"}, {"READBACK": "0"},
        )
        outcomes = self._run_boot_cases([("ubuntu-touch", inv) for inv in invalids])
        for invalid, (result, commands) in zip(invalids, outcomes):
            with self.subTest(invalid=invalid):
                self.assertNotEqual(result.returncode, 0)
                self.assertNotIn("reboot", commands)

    def test_android_boot_control_1_1_requires_successful_slot_selection(self):
        (res_ok, cmds_ok), (res_fail11, cmds_fail11), (res_fail10, cmds_fail10), (res_oneui, cmds_oneui) = (
            self._run_boot_cases([
                ("ubuntu-touch", {"HAL": "1.1"}),
                ("ubuntu-touch", {"HAL": "1.1", "SET_RESULT": "7"}),
                ("ubuntu-touch", {"HAL": "1.0", "SET_RESULT": "0"}),
                ("one-ui", {"HAL": "1.1"}),
            ])
        )
        self.assertEqual(res_ok.returncode, 0, res_ok.stderr)
        self.assertEqual(cmds_ok[-4:], [
            "bootctl get-active-boot-slot", "bootctl hal-info", "bootctl set-active-boot-slot 1", "reboot",
        ])

        self.assertNotEqual(res_fail11.returncode, 0)
        self.assertNotIn("reboot", cmds_fail11)

        self.assertNotEqual(res_fail10.returncode, 0)
        self.assertNotIn("reboot", cmds_fail10)
        self.assertNotIn("bootctl set-active-boot-slot 1", cmds_fail10)

        self.assertNotEqual(res_oneui.returncode, 0)
        self.assertNotIn("bootctl set-active-boot-slot 0", cmds_oneui)
        self.assertNotIn("reboot", cmds_oneui)

    def test_android_check_mode_leaves_the_slot_unchanged(self):
        result, commands = self.run_boot("check-ubuntu-touch", HAL="1.1")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(commands, [
            "bootctl get-number-slots", "bootctl get-current-slot", "bootctl get-suffix 1",
            "bootctl is-slot-bootable 1", "bootctl get-snapshot-merge-status",
        ])

    def test_android_reboot_failure_keeps_b_confirmed_and_allows_retry_without_writing(self):
        (res_fail, cmds_fail), (res_retry, cmds_retry) = self._run_boot_cases([
            ("ubuntu-touch", {"REBOOT_RESULT": "1"}),
            ("ubuntu-touch", {"ACTIVE": "1"}),
        ])
        self.assertNotEqual(res_fail.returncode, 0)
        self.assertIn("Слот _b с Ubuntu Touch уже выбран", res_fail.stderr)
        self.assertEqual(cmds_fail[-1], "reboot")

        self.assertEqual(res_retry.returncode, 0, res_retry.stderr)
        self.assertNotIn("bootctl set-active-boot-slot 1", cmds_retry)
        self.assertEqual(cmds_retry[-1], "reboot")

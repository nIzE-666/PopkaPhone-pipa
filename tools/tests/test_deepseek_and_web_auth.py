import os
import shutil
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools.tests.test_pipa import SH

ROOT = Path(__file__).resolve().parents[2]
CPP = shutil.which("g++") or shutil.which("clang++") or shutil.which("c++")

GOOGLE_AUTH_CPP_TEST = r"""
#include "google_auth.h"
#include <cassert>
#include <string>

int main() {
    using namespace naomi::web;

    // User-Agent cleaning
    const std::string raw =
        "Mozilla/5.0 (X11; Linux aarch64) AppleWebKit/537.36 (KHTML, like Gecko) "
        "QtWebEngine/6.10.2 Chrome/134.0.6998.208 Safari/537.36";
    const std::string clean = cleanChromeUserAgent(raw);
    assert(clean == "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "
                    "Chrome/134.0.6998.208 Safari/537.36");
    assert(clean.find("QtWebEngine") == std::string::npos);
    assert(clean.find("aarch64") == std::string::npos);

    // Auth host matching
    assert(isGoogleAuthHost("accounts.google.com"));
    assert(isGoogleAuthHost("ACCOUNTS.GOOGLE.COM."));
    assert(isGoogleAuthHost("sub.accounts.google.com"));
    assert(isGoogleAuthHost("accounts.youtube.com"));
    assert(isGoogleAuthHost("gds.google.com"));
    assert(!isGoogleAuthHost("evilaccounts.google.com"));
    assert(!isGoogleAuthHost("accounts.google.com.evil.com"));
    assert(!isGoogleAuthHost("www.google.com"));
    assert(!isGoogleAuthHost("example.com"));

    // Adblock bypass on Google auth pages/resources
    assert(shouldBypassBlockForGoogleAuth("csi.gstatic.com", "accounts.google.com"));
    assert(shouldBypassBlockForGoogleAuth("google-analytics.com", "accounts.google.com"));
    assert(shouldBypassBlockForGoogleAuth("accounts.google.com", "github.com"));
    assert(shouldBypassBlockForGoogleAuth("csi.gstatic.com", "myaccount.google.com"));
    assert(!shouldBypassBlockForGoogleAuth("google-analytics.com", "example.com"));
    assert(!shouldBypassBlockForGoogleAuth("doubleclick.net", "www.youtube.com"));

    // Header override scoping
    assert(shouldOverrideAuthHeaders("accounts.google.com", "accounts.google.com"));
    assert(shouldOverrideAuthHeaders("accounts.google.com", "github.com"));
    assert(shouldOverrideAuthHeaders("ssl.gstatic.com", "accounts.google.com"));
    assert(shouldOverrideAuthHeaders("lh3.googleusercontent.com", "accounts.google.com"));
    assert(!shouldOverrideAuthHeaders("ssl.gstatic.com", "www.youtube.com"));
    assert(!shouldOverrideAuthHeaders("www.youtube.com", "www.youtube.com"));
    assert(!shouldOverrideAuthHeaders("www.google.com", "www.google.com"));

    // Auth User-Agent sanity
    const std::string authUa(kGoogleAuthUserAgent);
    assert(authUa.find("Firefox/") != std::string::npos);
    assert(authUa.find("QtWebEngine") == std::string::npos);
    assert(kClientHintHeaders.size() >= 3);
    return 0;
}
"""


@unittest.skipUnless(SH, "requires sh")
class DeepseekWrapperTest(unittest.TestCase):
    def _run_wrapper(self, systemctl_body: str, journalctl_body: str, extra_env=None):
        script_bytes = (ROOT / "device/naomi-deepseek").read_bytes()
        self.assertNotIn(b"\r\n", script_bytes, "device/naomi-deepseek must use LF line endings")
        script_text = script_bytes.decode("utf-8")

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            args_file = root / "web_args.txt"
            calls_file = root / "calls.txt"
            mock_web = root / "mock-naomi-web"
            mock_web.write_bytes(
                f"#!/bin/sh\nprintf '%s\\n' \"$@\" > {args_file.as_posix()}\n".encode("utf-8")
            )
            mock_web.chmod(mock_web.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)

            stubs = (
                "id() { printf '32011\\n'; }\n"
                "sleep() { :; }\n"
                f"systemctl() {{\n{systemctl_body}\n}}\n"
                f"journalctl() {{\n{journalctl_body}\n}}\n"
            )

            env = os.environ.copy()
            env["NAOMI_WEB_BIN"] = mock_web.as_posix()
            env["NAOMI_DSH_POLL_INTERVAL"] = "0.01"
            env["NAOMI_DSH_POLL_MAX"] = "5"
            env["CALLS_FILE"] = calls_file.as_posix()
            env["XDG_RUNTIME_DIR"] = "/run/user/32011"
            env["DBUS_SESSION_BUS_ADDRESS"] = "unix:path=/run/user/32011/bus"
            if extra_env:
                env.update(extra_env)

            res = subprocess.run(
                [SH, "-s"],
                input=stubs + script_text,
                env=env,
                capture_output=True,
                text=True,
                timeout=10,
                check=False,
            )
            args = args_file.read_text(encoding="utf-8").splitlines() if args_file.exists() else []
            calls = calls_file.read_text(encoding="utf-8").splitlines() if calls_file.exists() else []
            return res, args, calls

    def test_starts_service_uses_current_invocation_and_hides_token(self):
        secret = "tok_live_9876543210"
        systemctl = (
            'printf "systemctl %s\\n" "$*" >> "$CALLS_FILE"\n'
            'if [ "$2" = "show" ]; then printf "inv-current-42\\n"; fi'
        )
        journalctl = (
            'printf "journalctl %s\\n" "$*" >> "$CALLS_FILE"\n'
            'case "$*" in\n'
            f'  *_SYSTEMD_INVOCATION_ID=inv-current-42*) printf "dsh web: http://127.0.0.1:3080/?token={secret}\\n" ;;\n'
            '  *) printf "dsh web: http://127.0.0.1:3080/?token=stale_dead_token\\n" ;;\n'
            "esac"
        )
        res, args, calls = self._run_wrapper(systemctl, journalctl)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertNotIn(secret, res.stdout)
        self.assertNotIn(secret, res.stderr)
        self.assertEqual(args, ["--app", f"http://127.0.0.1:3080/?token={secret}", "--name", "DeepSeek"])
        self.assertTrue(any("systemctl --user start dsh-web.service" in c for c in calls))
        self.assertTrue(any("_SYSTEMD_INVOCATION_ID=inv-current-42" in c for c in calls))

    def test_polls_until_url_published(self):
        secret = "tok_delayed_1122"
        with tempfile.TemporaryDirectory() as tmp:
            counter = Path(tmp) / "count"
            systemctl = 'if [ "$2" = "show" ]; then printf "inv-poll-7\\n"; fi'
            journalctl = (
                f'n=0; [ -f "{counter.as_posix()}" ] && n=$(cat "{counter.as_posix()}")\n'
                "n=$((n + 1))\n"
                f'printf "%s" "$n" > "{counter.as_posix()}"\n'
                'if [ "$n" -ge 3 ]; then\n'
                f'  printf "dsh web: http://127.0.0.1:3080/?token={secret}\\n"\n'
                "fi"
            )
            res, args, _ = self._run_wrapper(systemctl, journalctl)
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertEqual(args, ["--app", f"http://127.0.0.1:3080/?token={secret}", "--name", "DeepSeek"])

    def test_fails_cleanly_on_timeout(self):
        systemctl = 'if [ "$2" = "show" ]; then printf "inv-empty\\n"; fi'
        journalctl = "return 0"
        res, args, _ = self._run_wrapper(systemctl, journalctl, extra_env={"NAOMI_DSH_POLL_MAX": "2"})
        self.assertNotEqual(res.returncode, 0)
        self.assertEqual(args, [])
        self.assertIn("session URL", res.stderr)


class WebGoogleAuthTest(unittest.TestCase):
    @unittest.skipUnless(CPP, "requires a C++ compiler")
    def test_cpp_google_auth_helpers(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            src = tmp_path / "test_google_auth.cpp"
            exe = tmp_path / "test_google_auth.exe"
            src.write_text(GOOGLE_AUTH_CPP_TEST, encoding="utf-8")
            compile_res = subprocess.run(
                [CPP, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 f"-I{ROOT / 'shell/apps/web'}", str(src), "-o", str(exe)],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(compile_res.returncode, 0, compile_res.stderr)
            run_res = subprocess.run([str(exe)], capture_output=True, text=True, check=False)
            self.assertEqual(run_res.returncode, 0, run_res.stderr)


if __name__ == "__main__":
    unittest.main()

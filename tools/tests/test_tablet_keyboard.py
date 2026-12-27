import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CPP = shutil.which("g++") or shutil.which("clang++") or shutil.which("c++")

CPP_LOGIC_TEST = r"""
#include "keyboard_logic.h"
#include <cassert>

int main() {
    using namespace naomi::keyboard;

    // Layout normalization and toggling
    assert(normalizeLayout("en") == "EN");
    assert(normalizeLayout("EN") == "EN");
    assert(normalizeLayout("ru") == "RU");
    assert(normalizeLayout("RU") == "RU");
    assert(normalizeLayout("").empty());
    assert(normalizeLayout("DE").empty());
    assert(toggledLayout("EN") == "RU");
    assert(toggledLayout("RU") == "EN");
    assert(toggledLayout("ru") == "EN");
    assert(toggledLayout("") == "RU");

    // Automatic show requests vs tablet manual-only mode
    assert(shouldShowOnAutoRequest(false, true));
    assert(!shouldShowOnAutoRequest(false, false));
    assert(!shouldShowOnAutoRequest(true, true));
    assert(!shouldShowOnAutoRequest(true, false));

    // Automatic vs manual dismissal on focus changes
    assert(!shouldDismissOnFocusChange(false, false, true, false, true));
    assert(shouldDismissOnFocusChange(true, false, true, false, false));
    assert(!shouldDismissOnFocusChange(true, false, true, true, true));
    assert(!shouldDismissOnFocusChange(true, false, false, false, false));
    assert(shouldDismissOnFocusChange(true, false, false, false, true));
    // Manual keyboard stays open across non-IM focus (desktop, naomi-web, Waydroid) and focus loss
    assert(!shouldDismissOnFocusChange(true, true, true, false, true));
    assert(!shouldDismissOnFocusChange(true, true, false, false, true));

    // Automatic vs manual dismissal on ImEnabled updates
    assert(shouldDismissOnImUpdate(true, false, true, false));
    assert(!shouldDismissOnImUpdate(true, false, true, true));
    assert(!shouldDismissOnImUpdate(true, true, true, false));
    assert(!shouldDismissOnImUpdate(false, false, true, false));

    // Direct input vs fallback routing
    // QML TextInput / TermView -> direct
    assert(shouldUseDirectInput(true, true, true, false));
    // Wayland client (naomi-web, Waydroid, Linux app with text-input) on tablet -> fallback
    assert(!shouldUseDirectInput(true, false, true, true));
    assert(!shouldUseDirectInput(true, true, true, true));
    // Desktop non-IM item on tablet -> fallback
    assert(!shouldUseDirectInput(true, false, true, false));
    // No focus -> fallback
    assert(!shouldUseDirectInput(false, false, true, false));
    // Phone / client process without fallback preserves ImEnabled direct path even for Wayland items
    assert(shouldUseDirectInput(true, true, false, true));
    assert(!shouldUseDirectInput(true, false, false, false));
    return 0;
}
"""


class TabletKeyboardTest(unittest.TestCase):
    @unittest.skipUnless(CPP, "requires a C++ compiler")
    def test_cpp_keyboard_logic(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            src = tmp_path / "test_keyboard_logic.cpp"
            exe = tmp_path / "test_keyboard_logic.exe"
            src.write_text(CPP_LOGIC_TEST, encoding="utf-8")
            compile_res = subprocess.run(
                [CPP, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 f"-I{ROOT / 'shell/input'}", str(src), "-o", str(exe)],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(compile_res.returncode, 0, compile_res.stderr)
            run_res = subprocess.run([str(exe)], capture_output=True, text=True, check=False)
            self.assertEqual(run_res.returncode, 0, run_res.stderr)


if __name__ == "__main__":
    unittest.main()

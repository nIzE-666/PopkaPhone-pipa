#!/usr/bin/env python3
r"""Static architectural isolation & hygiene linter for Solaris Monolith (Phase 1A/1B).

Enforces 5 invariants:
1. Zero imports of `(?:\.\./)+desktop` or `Naomi.Ui` outside `shell/app/qml/shell_v2/adapters/`.
2. Zero `MonolithSurface` or `ShaderEffect` inside `ListView`/`GridView` delegates and inside
   `Repeater` outside `shell/app/qml/shell_v2/home/HomeCanvas.qml` (with recursive resolution
   of external delegate components).
3. Zero `hasOwnProperty` calls and zero dynamic `Qt.binding` calls in `WorkspaceStage.qml`.
4. Zero changes in `shell/app/qml/desktop/**` relative to BASE_REF.
5. Zero `QtQuick.Controls` imports anywhere in `shell_v2/` or `Popka/Design/`.

Usage:
  python -m unittest tools/tests/test_solaris_isolation.py
  python tools/tests/test_solaris_isolation.py --base-ref 653e271
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SHELL_V2_DIR = ROOT / "shell" / "app" / "qml" / "shell_v2"
ADAPTERS_DIR = SHELL_V2_DIR / "adapters"
HOME_CANVAS = SHELL_V2_DIR / "home" / "HomeCanvas.qml"
WORKSPACE_STAGE = SHELL_V2_DIR / "stage" / "WorkspaceStage.qml"
POPKA_DESIGN_DIR = ROOT / "shell" / "ui" / "Popka" / "Design"

_CLI_BASE_REF: str | None = None


def strip_qml_comments(src: str) -> str:
    """Remove // and /* ... */ comments while preserving string literals and newlines."""
    out: list[str] = []
    i = 0
    n = len(src)
    in_str: str | None = None
    while i < n:
        ch = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if in_str:
            out.append(ch)
            if ch == "\\" and i + 1 < n:
                out.append(nxt)
                i += 2
                continue
            if ch == in_str:
                in_str = None
            i += 1
            continue
        if ch in ('"', "'"):
            in_str = ch
            out.append(ch)
            i += 1
            continue
        if ch == "/" and nxt == "/":
            i += 2
            while i < n and src[i] != "\n":
                i += 1
            continue
        if ch == "/" and nxt == "*":
            i += 2
            while i + 1 < n and not (src[i] == "*" and src[i + 1] == "/"):
                if src[i] == "\n":
                    out.append("\n")
                i += 1
            i += 2
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def extract_brace_block(src: str, open_brace_idx: int) -> tuple[str, int]:
    """Return substring inside matching `{ ... }` starting at open_brace_idx and end index."""
    depth = 0
    in_str: str | None = None
    i = open_brace_idx
    n = len(src)
    while i < n:
        ch = src[i]
        if in_str:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == in_str:
                in_str = None
            i += 1
            continue
        if ch in ('"', "'"):
            in_str = ch
            i += 1
            continue
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return src[open_brace_idx + 1 : i], i + 1
        i += 1
    return src[open_brace_idx + 1 :], n


def collect_instantiated_types(qml_body: str) -> set[str]:
    """Collect QML component type names instantiated as `TypeName {` or `Alias.TypeName {`."""
    types: set[str] = set()
    for m in re.finditer(r"(?<![A-Za-z0-9_$.])(?:[A-Za-z_][A-Za-z0-9_]*\.)?([A-Z][A-Za-z0-9_]*)\s*\{", qml_body):
        types.add(m.group(1))
    return types


def resolve_local_component(type_name: str, from_file: Path) -> Path | None:
    """Resolve a QML component name to its source file in sibling dirs or Popka/Design."""
    candidates = [
        from_file.parent / f"{type_name}.qml",
        POPKA_DESIGN_DIR / f"{type_name}.qml",
    ]
    # Also resolve any relative directory imports declared in from_file
    raw = strip_qml_comments(from_file.read_text(encoding="utf-8"))
    for m in re.finditer(r'^\s*import\s+"([^"]+)"', raw, re.MULTILINE):
        rel = m.group(1)
        candidates.append((from_file.parent / rel / f"{type_name}.qml").resolve())
    for cand in candidates:
        if cand.is_file():
            return cand
    return None


def find_forbidden_types_recursive(body: str, current_file: Path, visited: set[Path] | None = None) -> list[str]:
    """Recursively inspect instantiated QML types for MonolithSurface or ShaderEffect."""
    if visited is None:
        visited = set()
    forbidden = {"MonolithSurface", "ShaderEffect"}
    hits: list[str] = []
    for tname in sorted(collect_instantiated_types(body)):
        if tname in forbidden:
            hits.append(f"{tname} (in {current_file.relative_to(ROOT).as_posix()})")
            continue
        comp_path = resolve_local_component(tname, current_file)
        if comp_path is None or comp_path in visited:
            continue
        visited.add(comp_path)
        comp_src = strip_qml_comments(comp_path.read_text(encoding="utf-8"))
        sub_hits = find_forbidden_types_recursive(comp_src, comp_path, visited)
        for h in sub_hits:
            hits.append(f"{tname} -> {h}")
    return hits


def resolve_base_ref() -> str | None:
    """Resolve base git ref for desktop/** zero-diff check."""
    explicit = _CLI_BASE_REF or os.environ.get("SOLARIS_BASE_REF", "").strip()
    if explicit:
        return explicit

    def git_ok(*args: str) -> str | None:
        proc = subprocess.run(
            ["git", *args], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True
        )
        if proc.returncode == 0:
            val = proc.stdout.strip()
            return val or None
        return None

    def git_is_ancestor(ancestor: str, descendant: str = "HEAD") -> bool:
        proc = subprocess.run(
            ["git", "merge-base", "--is-ancestor", ancestor, descendant],
            cwd=ROOT,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        return proc.returncode == 0

    for ref in ("origin/upgrade/pipa-v0.6", "653e271", "v0.5.0-pipa", "fork/main"):
        if git_ok("rev-parse", "--verify", "--quiet", ref) and git_is_ancestor(ref):
            return ref
    if git_ok("rev-parse", "--verify", "--quiet", "HEAD~1"):
        return "HEAD~1"
    return git_ok("rev-parse", "--verify", "--quiet", "HEAD")


class SolarisIsolationTest(unittest.TestCase):
    def _all_qml_files(self) -> list[Path]:
        files: list[Path] = []
        if SHELL_V2_DIR.is_dir():
            files.extend(sorted(SHELL_V2_DIR.rglob("*.qml")))
        if POPKA_DESIGN_DIR.is_dir():
            files.extend(sorted(POPKA_DESIGN_DIR.rglob("*.qml")))
        return files

    def test_no_desktop_or_naomi_ui_imports_outside_adapters(self) -> None:
        desktop_import_re = re.compile(r'^\s*import\s+"[^"]*(?:\.\./)+desktop(?:/[^"]*)?"', re.MULTILINE)
        naomi_ui_re = re.compile(r"^\s*import\s+Naomi\.Ui\b", re.MULTILINE)
        violations: list[str] = []

        for path in self._all_qml_files():
            if ADAPTERS_DIR in path.parents:
                continue
            src = strip_qml_comments(path.read_text(encoding="utf-8"))
            rel = path.relative_to(ROOT).as_posix()
            for m in desktop_import_re.finditer(src):
                violations.append(f"{rel}: forbidden desktop import: {m.group(0).strip()}")
            for m in naomi_ui_re.finditer(src):
                violations.append(f"{rel}: forbidden Naomi.Ui import: {m.group(0).strip()}")

        self.assertEqual(violations, [], "\n".join(violations))

    def test_no_qtquick_controls_anywhere_in_solaris(self) -> None:
        controls_re = re.compile(r"^\s*import\s+QtQuick\.Controls\b", re.MULTILINE)
        violations: list[str] = []
        for path in self._all_qml_files():
            src = strip_qml_comments(path.read_text(encoding="utf-8"))
            if controls_re.search(src):
                violations.append(path.relative_to(ROOT).as_posix())
        self.assertEqual(violations, [], f"QtQuick.Controls is not installed on pipa: {violations}")

    def test_no_monolith_surface_or_shader_in_delegates_and_repeaters(self) -> None:
        # Check ListView/GridView delegates everywhere in shell_v2 & Popka/Design,
        # and Repeater delegates everywhere EXCEPT HomeCanvas.qml.
        container_re = re.compile(r"\b(ListView|GridView|Repeater)\s*\{")
        delegate_block_re = re.compile(r"\bdelegate\s*:\s*(?:[A-Za-z_][A-Za-z0-9_]*\.)?([A-Z][A-Za-z0-9_]*)\s*\{")
        delegate_ref_re = re.compile(r"\bdelegate\s*:\s*([a-zA-Z_][A-Za-z0-9_]*)\b(?!\s*\{)")
        violations: list[str] = []

        for path in self._all_qml_files():
            src = strip_qml_comments(path.read_text(encoding="utf-8"))
            rel = path.relative_to(ROOT).as_posix()
            for m in container_re.finditer(src):
                kind = m.group(1)
                if kind == "Repeater" and path.resolve() == HOME_CANVAS.resolve():
                    continue
                brace_pos = m.end() - 1
                block, _ = extract_brace_block(src, brace_pos)

                # Inline delegate: TypeName { ... }
                for dm in delegate_block_re.finditer(block):
                    del_type = dm.group(1)
                    del_brace = dm.end() - 1
                    del_body, _ = extract_brace_block(block, del_brace)
                    synthetic = f"{del_type} {{\n{del_body}\n}}"
                    hits = find_forbidden_types_recursive(synthetic, path)
                    for h in hits:
                        violations.append(f"{rel} ({kind} delegate): {h}")

                # External/Component delegate reference: delegate: MyComponent
                for rm in delegate_ref_re.finditer(block):
                    ref_name = rm.group(1)
                    if ref_name[0].isupper():
                        hits = find_forbidden_types_recursive(f"{ref_name} {{}}", path)
                        for h in hits:
                            violations.append(f"{rel} ({kind} delegate ref {ref_name}): {h}")
                    else:
                        # Component { id: ref_name; ... } in same file
                        comp_pat = re.compile(
                            r"\bComponent\s*\{[^{}]*\bid\s*:\s*" + re.escape(ref_name) + r"\b"
                        )
                        cm = comp_pat.search(src)
                        if cm:
                            c_brace = src.find("{", cm.start())
                            c_body, _ = extract_brace_block(src, c_brace)
                            hits = find_forbidden_types_recursive(c_body, path)
                            for h in hits:
                                violations.append(f"{rel} ({kind} Component {ref_name}): {h}")

                # Repeater shorthand without explicit `delegate:` (direct child Item inside Repeater)
                if kind == "Repeater" and not re.search(r"\bdelegate\s*:", block):
                    hits = find_forbidden_types_recursive(block, path)
                    for h in hits:
                        violations.append(f"{rel} (Repeater implicit delegate): {h}")

        self.assertEqual(violations, [], "\n".join(violations))

    def test_workspace_stage_no_has_own_property_or_dynamic_binding(self) -> None:
        self.assertTrue(WORKSPACE_STAGE.is_file(), f"Missing {WORKSPACE_STAGE}")
        src = strip_qml_comments(WORKSPACE_STAGE.read_text(encoding="utf-8"))
        self.assertNotRegex(src, r"\bhasOwnProperty\b", "WorkspaceStage.qml must not call hasOwnProperty")
        self.assertNotRegex(src, r"\bQt\.binding\b", "WorkspaceStage.qml must not create dynamic Qt.binding()")

    def test_zero_diff_in_legacy_desktop_tree(self) -> None:
        base_ref = resolve_base_ref()
        self.assertIsNotNone(base_ref, "Unable to resolve git base ref for desktop/ diff check")

        diff_proc = subprocess.run(
            ["git", "diff", "--name-only", base_ref, "--", "shell/app/qml/desktop/"],
            cwd=ROOT,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            check=True,
        )
        untracked_proc = subprocess.run(
            ["git", "ls-files", "--others", "--exclude-standard", "--", "shell/app/qml/desktop/"],
            cwd=ROOT,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            check=True,
        )
        changed = [line.strip() for line in diff_proc.stdout.splitlines() if line.strip()]
        untracked = [line.strip() for line in untracked_proc.stdout.splitlines() if line.strip()]
        all_bad = changed + untracked
        self.assertEqual(
            all_bad,
            [],
            f"shell/app/qml/desktop/** must have ZERO diff against {base_ref}: {all_bad}",
        )


def main() -> int:
    global _CLI_BASE_REF
    parser = argparse.ArgumentParser(description="Solaris Monolith static isolation linter")
    parser.add_argument("--base-ref", dest="base_ref", default=None, help="Git ref to diff desktop/** against")
    args, remaining = parser.parse_known_args()
    _CLI_BASE_REF = args.base_ref
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(SolarisIsolationTest)
    runner = unittest.TextTestRunner(verbosity=2)
    result = runner.run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main())

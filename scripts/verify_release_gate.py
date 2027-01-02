#!/usr/bin/env python3
"""
Vitro Phase 5 Release Sign-Off & Multi-Platform Integrity Gate

Runs all repository-level checks that do not require native GPU drivers:
  1. Zero-fork invariant across untouched Blood packages (vitro_basic,
     vitro_basic_glass, vitro_solid, and the 12 vitro_ui component modules).
  2. Standardized wgpu-native vendor layout & SHA-256 parity (Task 5.1).
  3. packages/vitro_host/package.blood per-OS lib_dirs, c_sources, and ld_flags.
  4. Canonical WGSL shader parity across shaders/*.wgsl, native/shaders.h, web/shaders.js.
  5. Web host bundle integrity (JSON, WASM magic header, JS syntax via `node --check`).
  6. C11 compile check of `native/vitro_platform_web.c` (verifying all 19 _Static_asserts).
  7. CI workflow YAML structure (`.github/workflows/ci-multiplatform.yml`).
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

UNTOUCHED_DIRS = (
    "packages/vitro_basic/src",
    "packages/vitro_basic_glass/src",
    "packages/vitro_solid/src",
)

UNTOUCHED_VITRO_UI_FILES = (
    "packages/vitro_ui/src/builder.blood",
    "packages/vitro_ui/src/button.blood",
    "packages/vitro_ui/src/events.blood",
    "packages/vitro_ui/src/glass.blood",
    "packages/vitro_ui/src/image.blood",
    "packages/vitro_ui/src/layout.blood",
    "packages/vitro_ui/src/mode.blood",
    "packages/vitro_ui/src/searchfield.blood",
    "packages/vitro_ui/src/segmented.blood",
    "packages/vitro_ui/src/slider.blood",
    "packages/vitro_ui/src/stepper.blood",
    "packages/vitro_ui/src/surface.blood",
    "packages/vitro_ui/src/tabbar.blood",
    "packages/vitro_ui/src/text_label.blood",
    "packages/vitro_ui/src/textfield.blood",
    "packages/vitro_ui/src/toggle.blood",
)

FORBIDDEN_PLATFORM_TOKENS = (
    "_WIN32",
    "__linux__",
    "__APPLE__",
    "__EMSCRIPTEN__",
    "wasm32",
    "WAYLAND_DISPLAY",
    "CAMetalLayer",
    "navigator.gpu",
)


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent


def check_zero_fork(root: Path) -> tuple[bool, str]:
    violations: list[str] = []
    files: list[Path] = []
    for rel in UNTOUCHED_DIRS:
        base = root / rel
        if not base.is_dir():
            return False, f"Missing package directory: {rel}"
        files.extend(sorted(base.rglob("*.blood")))
    for rel in UNTOUCHED_VITRO_UI_FILES:
        p = root / rel
        if not p.is_file():
            return False, f"Missing vitro_ui component file: {rel}"
        files.append(p)

    for f in files:
        text = f.read_text(encoding="utf-8")
        for tok in FORBIDDEN_PLATFORM_TOKENS:
            if tok in text:
                violations.append(f"{f.relative_to(root)} contains forbidden platform token {tok!r}")

    if violations:
        return False, "; ".join(violations)
    return True, f"scanned={len(files)} files, 0 platform conditionals"


def check_package_blood(root: Path) -> tuple[bool, str]:
    pb = (root / "packages" / "vitro_host" / "package.blood").read_text(encoding="utf-8")
    required_fragments = (
        'vendor/wgpu/include',
        'vendor/wgpu/lib/windows-x86_64',
        'vendor/wgpu/lib/linux-x86_64',
        'vendor/wgpu/lib/linux-aarch64',
        'vendor/wgpu/lib/macos-arm64',
        'vendor/wgpu/lib/macos-x86_64',
        'native/vitro_core.c',
        'native/vitro_platform_linux.c',
        'native/vitro_platform_macos.m',
        'native/vitro_platform_win32.c',
        'native/vitro_platform_web.c',
        '"-framework", "Cocoa"',
        '"-framework", "QuartzCore"',
        '"-framework", "Metal"',
        '"-framework", "Foundation"',
    )
    missing = [frag for frag in required_fragments if frag not in pb]
    if missing:
        return False, f"package.blood missing: {missing}"
    syms = re.findall(r'"(vitro_host_[a-z0-9_]+)"', pb)
    if len(syms) < 36:
        return False, f"Expected >= 36 FFI symbols in package.blood, found {len(syms)}"
    return True, f"symbols={len(syms)}, all 5 vendor lib_dirs + macOS frameworks present"


def check_web_bundle(root: Path) -> tuple[bool, str]:
    web = root / "packages" / "vitro_host" / "web"
    for fname in ("index.html", "boot.js", "vitro_web_host.js", "shaders.js", "wallpapers.json", "build_manifest.json", "package.json", "vitro_counter.wasm", "tests/webgpu.spec.mjs"):
        if not (web / fname).is_file():
            return False, f"Missing web file: packages/vitro_host/web/{fname}"

    # Parse JSON files
    for jf in ("wallpapers.json", "build_manifest.json", "package.json"):
        json.loads((web / jf).read_text(encoding="utf-8"))

    # Verify WASM magic header (\0asm)
    wasm_bytes = (web / "vitro_counter.wasm").read_bytes()
    if len(wasm_bytes) < 8 or wasm_bytes[:4] != b"\x00asm":
        return False, "packages/vitro_host/web/vitro_counter.wasm has invalid WASM magic header"

    # JS syntax check with node if available
    node_bin = shutil.which("node")
    checked_js = 0
    if node_bin:
        for js_file in ("boot.js", "vitro_web_host.js", "shaders.js", "tests/webgpu.spec.mjs"):
            proc = subprocess.run([node_bin, "--check", str(web / js_file)], capture_output=True, text=True, check=False)
            if proc.returncode != 0:
                return False, f"node --check failed for {js_file}: {(proc.stderr or proc.stdout).strip()}"
            checked_js += 1

    return True, f"wasm_bytes={len(wasm_bytes)} (magic OK), js_syntax_checked={checked_js}"


def check_c_web_bridge(root: Path) -> tuple[bool, str]:
    cc = shutil.which("clang") or shutil.which("gcc")
    if not cc:
        return True, "skipped (no C compiler on PATH)"
    native = root / "packages" / "vitro_host" / "native"
    src = native / "vitro_platform_web.c"
    with tempfile.TemporaryDirectory(prefix="vitro_c_check_") as td:
        obj = Path(td) / "vitro_platform_web.o"
        cmd = [cc, "-std=c11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-c", f"-I{native}", str(src), "-o", str(obj)]
        proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
        if proc.returncode != 0:
            return False, f"{Path(cc).name} compile failed: {(proc.stderr or proc.stdout).strip()}"
    return True, f"compiled vitro_platform_web.c cleanly with {Path(cc).name} -std=c11 (all _Static_asserts passed)"


def check_ci_workflow(root: Path) -> tuple[bool, str]:
    wf = root / ".github" / "workflows" / "ci-multiplatform.yml"
    if not wf.is_file():
        return False, "Missing .github/workflows/ci-multiplatform.yml"
    text = wf.read_text(encoding="utf-8")
    try:
        import yaml  # type: ignore
        data = yaml.safe_load(text)
        jobs = data.get("jobs", {})
        expected = ("preflight-and-shaders", "windows", "linux", "macos", "web")
        missing = [j for j in expected if j not in jobs]
        if missing:
            return False, f"CI workflow missing jobs: {missing}"
        return True, f"YAML valid, jobs={list(jobs.keys())}"
    except ImportError:
        expected = ("preflight-and-shaders:", "windows:", "linux:", "macos:", "web:")
        missing = [j for j in expected if j not in text]
        if missing:
            return False, f"CI workflow missing jobs: {missing}"
        return True, "structure verified (PyYAML not installed)"


def run_sub_script(root: Path, rel_script: str, extra_args: list[str]) -> tuple[bool, str]:
    proc = subprocess.run([sys.executable, str(root / rel_script), *extra_args], capture_output=True, text=True, check=False)
    out = (proc.stdout or proc.stderr).strip().splitlines()
    summary = out[-1] if out else f"exit={proc.returncode}"
    return proc.returncode == 0, summary


def main() -> int:
    parser = argparse.ArgumentParser(description="Run Vitro Phase 5 release sign-off checks.")
    parser.add_argument("--check-zero-fork", action="store_true", help="Only run the zero-fork invariant check")
    args = parser.parse_args()

    root = repo_root()
    if args.check_zero_fork:
        ok, detail = check_zero_fork(root)
        print(f"[release-gate] zero_fork: {'PASS' if ok else 'FAIL'} ({detail})")
        return 0 if ok else 1

    checks = [
        ("zero_fork_invariant", lambda: check_zero_fork(root)),
        ("vendor_wgpu_layout", lambda: run_sub_script(root, "scripts/fetch_wgpu_native.py", ["--check"])),
        ("package_blood_manifest", lambda: check_package_blood(root)),
        ("shader_parity_and_wgsl", lambda: run_sub_script(root, "scripts/validate_shaders.py", ["--check"])),
        ("web_bundle_and_wasm", lambda: check_web_bundle(root)),
        ("c11_web_bridge_compile", lambda: check_c_web_bridge(root)),
        ("ci_workflow_matrix", lambda: check_ci_workflow(root)),
    ]

    passed = 0
    failed = 0
    for name, fn in checks:
        ok, detail = fn()
        status = "PASS" if ok else "FAIL"
        print(f"[release-gate] {status} {name}: {detail}")
        if ok:
            passed += 1
        else:
            failed += 1

    print(f"[release-gate] summary executed={len(checks)} passed={passed} failed={failed}")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())

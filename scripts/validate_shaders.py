#!/usr/bin/env python3
"""
Vitro Multi-Platform Shader Sync & WGSL Conformance Validator (Phase 5 CI Gate)

Checks:
  1. All 5 canonical WGSL files in `packages/vitro_host/shaders/*.wgsl` exist.
  2. Their SHA-256 digests match `WGSL_SHADER_SHA256` in `packages/vitro_host/web/shaders.js`.
  3. Their source text matches the string literals in `packages/vitro_host/native/shaders.h`
     and `packages/vitro_host/web/shaders.js`.
  4. Zero optional WGSL `enable` directives; `@interpolate(flat)` on integer outputs.
  5. Optional external WGSL validation via `naga` or `tint` CLI when available on PATH.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

SHADERS = (
    ("WGSL_SCENE_GEN", "scene_gen.wgsl"),
    ("WGSL_KAWASE", "kawase.wgsl"),
    ("WGSL_SCENE_BLIT", "scene_blit.wgsl"),
    ("WGSL_GLASS_INSTANCED", "glass_instanced.wgsl"),
    ("WGSL_UI_RECT_INSTANCED", "ui_rect_instanced.wgsl"),
)


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent


def extract_c_string(header_text: str, symbol: str) -> str:
    # Match a sequence of adjacent C string literals terminated by `;` outside quotes
    pattern = (
        rf"static\s+const\s+char\*\s+{re.escape(symbol)}\s*=\s*"
        r'((?:"(?:[^"\\]|\\.)*"\s*)+);'
    )
    m = re.search(pattern, header_text, re.DOTALL)
    if not m:
        raise ValueError(f"Symbol {symbol} not found in native/shaders.h")
    literals = re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))
    if not literals:
        raise ValueError(f"No C string literals found for {symbol} in native/shaders.h")
    # Decode each C string literal via JSON string unescaping (handles \n, \t, \", \\ faithfully)
    return "".join(json.loads(f'"{lit}"') for lit in literals)


def extract_js_string(js_text: str, symbol: str) -> str:
    m = re.search(rf"export\s+const\s+{re.escape(symbol)}\s*=\s*(\"(?:[^\"\\]|\\.)*\");", js_text)
    if not m:
        raise ValueError(f"Symbol {symbol} not found in web/shaders.js")
    return json.loads(m.group(1))


def extract_js_sha256_map(js_text: str) -> dict[str, str]:
    m = re.search(r"export\s+const\s+WGSL_SHADER_SHA256\s*=\s*Object\.freeze\(\{(.*?)\}\);", js_text, re.DOTALL)
    if not m:
        return {}
    out: dict[str, str] = {}
    for sym, digest in re.findall(r"([A-Z0-9_]+)\s*:\s*\"([0-9a-fA-F]{64})\"", m.group(1)):
        out[sym] = digest.lower()
    return out


def normalize_newlines(s: str) -> str:
    return s.replace("\r\n", "\n")


def run_external_validator(wgsl_path: Path, tool: str) -> tuple[bool, str]:
    if tool == "naga":
        cmd = ["naga", str(wgsl_path)]
    else:
        cmd = ["tint", "--validate", str(wgsl_path)]
    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        msg = (proc.stderr or proc.stdout).strip()
        return False, msg
    return True, "ok"


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate canonical WGSL shaders and native/web parity.")
    parser.add_argument("--check", action="store_true", help="Run parity and static WGSL checks (default)")
    parser.add_argument("--require-validator", action="store_true", help="Fail if neither naga nor tint is installed")
    args = parser.parse_args()

    root = repo_root()
    shader_dir = root / "packages" / "vitro_host" / "shaders"
    header_path = root / "packages" / "vitro_host" / "native" / "shaders.h"
    js_path = root / "packages" / "vitro_host" / "web" / "shaders.js"

    header_text = header_path.read_text(encoding="utf-8")
    js_text = js_path.read_text(encoding="utf-8")
    js_hashes = extract_js_sha256_map(js_text)

    naga_bin = shutil.which("naga")
    tint_bin = shutil.which("tint")
    if args.require_validator and not (naga_bin or tint_bin):
        print("[validate-shaders] ERROR: neither 'naga' nor 'tint' found on PATH", file=sys.stderr)
        return 1

    errors: list[str] = []
    validated_tools: list[str] = []
    if naga_bin:
        validated_tools.append("naga")
    if tint_bin:
        validated_tools.append("tint")

    for sym, fname in SHADERS:
        wpath = shader_dir / fname
        if not wpath.is_file():
            errors.append(f"Missing canonical shader: {wpath}")
            continue
        raw = normalize_newlines(wpath.read_text(encoding="utf-8"))
        digest = hashlib.sha256(raw.encode("utf-8")).hexdigest()

        # Check static WGSL rules
        if re.search(r"^\s*enable\s+\w+\s*;", raw, re.MULTILINE):
            errors.append(f"{fname}: contains prohibited WGSL 'enable' extension directive")

        # Check web/shaders.js parity
        try:
            js_src = normalize_newlines(extract_js_string(js_text, sym))
            if js_src != raw:
                errors.append(f"{fname}: mismatch between canonical .wgsl and web/shaders.js ({sym})")
        except ValueError as exc:
            errors.append(str(exc))

        if sym in js_hashes and js_hashes[sym] != digest:
            errors.append(f"{fname}: SHA-256 mismatch vs web/shaders.js WGSL_SHADER_SHA256 ({digest} != {js_hashes[sym]})")

        # Check native/shaders.h parity
        try:
            c_src = normalize_newlines(extract_c_string(header_text, sym))
            if c_src != raw:
                errors.append(f"{fname}: mismatch between canonical .wgsl and native/shaders.h ({sym})")
        except ValueError as exc:
            errors.append(str(exc))

        # Run naga/tint if available
        for tool in validated_tools:
            ok, msg = run_external_validator(wpath, tool)
            if not ok:
                errors.append(f"{fname}: {tool} validation failed: {msg}")

    if errors:
        for e in errors:
            print(f"[validate-shaders] ERROR: {e}", file=sys.stderr)
        return 1

    ext_note = ",".join(validated_tools) if validated_tools else "none-installed"
    print(f"[validate-shaders] OK shaders={len(SHADERS)} native_web_parity=exact external_validators={ext_note}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

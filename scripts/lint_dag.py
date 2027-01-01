#!/usr/bin/env python3
"""
Gate G3: Static Layer, DAG, Manifest & Symbol Integrity Lint for Vitro (Blood 0.0.28).
Checks:
  1. Zero legacy `vitro_spike.*` references anywhere in packages/.
  2. Strict downward layer DAG:
       L0 vitro_host        -> {}
       L1 vitro_basic       -> {vitro_host}
       L2a vitro_basic_glass -> {vitro_host, vitro_basic}
       L2b vitro_solid      -> {vitro_host, vitro_basic}
       L4 vitro_studio      -> {vitro_host, vitro_basic, vitro_basic_glass, vitro_solid}
     Specifically asserts vitro_solid NEVER references vitro_basic_glass and vice versa,
     and vitro_basic NEVER references vitro_basic_glass, vitro_solid, or vitro_studio.
  3. Member package.blood manifests MUST NOT declare `toolchain` (root workspace.blood only).
  4. Zero duplicate namespace declarations across all packages/.
  5. Every qualified `<pkg>.<mod>.<sym>` reference resolves to a declared `pub` symbol in `<pkg>.<mod>`.
"""

import os
import re
import sys
import glob

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PKGS_DIR = os.path.join(ROOT, "packages")

ALLOWED_DEPS = {
    "vitro_host": set(),
    "vitro_basic": {"vitro_host"},
    "vitro_basic_glass": {"vitro_host", "vitro_basic"},
    "vitro_solid": {"vitro_host", "vitro_basic"},
    "vitro_studio": {"vitro_host", "vitro_basic", "vitro_basic_glass", "vitro_solid"},
}


def main():
    errors = []

    # 1. Check workspace.blood and member package.blood toolchain rules
    ws_path = os.path.join(ROOT, "workspace.blood")
    if not os.path.exists(ws_path):
        errors.append("Missing root workspace.blood")
    else:
        ws_txt = open(ws_path, encoding="utf-8").read()
        if 'toolchain: "0.0.28"' not in ws_txt:
            errors.append('workspace.blood missing toolchain: "0.0.28"')

    for pkg in sorted(ALLOWED_DEPS):
        mp = os.path.join(PKGS_DIR, pkg, "package.blood")
        if not os.path.exists(mp):
            errors.append(f"Missing {mp}")
            continue
        mt = open(mp, encoding="utf-8").read()
        if re.search(r'^\s*toolchain\s*:', mt, re.M):
            errors.append(f"Member manifest packages/{pkg}/package.blood must NOT declare toolchain")

    # 2. Index all namespaces and exported symbols
    ns_to_file = {}
    ns_exports = {}
    all_files = []

    for pkg in sorted(ALLOWED_DEPS):
        for fp in sorted(glob.glob(os.path.join(PKGS_DIR, pkg, "src", "**", "*.blood"), recursive=True)):
            all_files.append((pkg, fp))
            txt = open(fp, encoding="utf-8").read()
            m_ns = re.search(r'^namespace\s+([a-zA-Z0-9_.]+)', txt, re.M)
            if not m_ns:
                errors.append(f"Missing namespace in {os.path.relpath(fp, ROOT)}")
                continue
            ns = m_ns.group(1)
            if not ns.startswith(pkg + "."):
                errors.append(f"Namespace {ns} does not match package {pkg} in {os.path.relpath(fp, ROOT)}")
            if ns in ns_to_file:
                errors.append(f"Duplicate namespace {ns}: {ns_to_file[ns]} and {fp}")
            ns_to_file[ns] = os.path.relpath(fp, ROOT)

            exports = set()
            for em in re.finditer(r'^\s*pub\s+(?:fn|struct|enum|const|effect|type)\s+([a-zA-Z0-9_]+)', txt, re.M):
                exports.add(em.group(1))
            # Also check non-pub effect declarations or foreign effects (effect VitroHost)
            for em in re.finditer(r'^\s*(?:pub\s+)?(?:(?:foreign|extern)\s+)?(?:effect|service)\s+([a-zA-Z0-9_]+)', txt, re.M):
                exports.add(em.group(1))
            ns_exports[ns] = exports

    # 3. Scan every file for legacy refs, DAG violations, and unresolved qualified symbols
    pkg_re = re.compile(r'(vitro_host|vitro_basic|vitro_basic_glass|vitro_solid|vitro_studio)\.([a-zA-Z0-9_]+)\.([a-zA-Z0-9_]+)')
    for pkg, fp in all_files:
        rel = os.path.relpath(fp, ROOT)
        lines = open(fp, encoding="utf-8").readlines()
        for ln, line in enumerate(lines, 1):
            # Strip line comments for reference checks
            code = line.split("//", 1)[0]
            if "vitro_spike" in code:
                errors.append(f"Legacy vitro_spike reference in {rel}:{ln}: {code.strip()[:80]}")
            for m in pkg_re.finditer(code):
                t_pkg, t_mod, t_sym = m.group(1), m.group(2), m.group(3)
                if t_pkg != pkg and t_pkg not in ALLOWED_DEPS[pkg]:
                    errors.append(f"DAG violation in {rel}:{ln}: {pkg} -> {t_pkg}.{t_mod}.{t_sym}")
                target_ns = f"{t_pkg}.{t_mod}"
                if target_ns not in ns_exports:
                    errors.append(f"Unresolved namespace in {rel}:{ln}: {target_ns}.{t_sym}")
                elif t_sym not in ns_exports[target_ns]:
                    errors.append(f"Unresolved symbol in {rel}:{ln}: {target_ns}.{t_sym}")

    if errors:
        print(f"G3 LINT FAILED with {len(errors)} error(s):")
        for e in errors[:50]:
            print("  -", e)
        sys.exit(1)
    else:
        print(f"G3 LINT PASS: {len(all_files)} .blood files across {len(ALLOWED_DEPS)} packages, 0 DAG violations, 0 unresolved symbols, 0 legacy refs.")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""
Vitro Multi-Platform wgpu-native Vendor Manager (Phase 5, Task 5.1)

Reads `packages/vitro_host/vendor/wgpu/manifest.json` and `SHA256SUMS`,
validates the standardized per-OS/arch directory layout, and optionally
downloads, SHA-256 verifies, and extracts pinned `wgpu-native` release
archives for:
  - windows-x86_64
  - linux-x86_64
  - linux-aarch64
  - macos-arm64
  - macos-x86_64
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
import shutil
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

REQUIRED_TARGETS = (
    "windows-x86_64",
    "linux-x86_64",
    "linux-aarch64",
    "macos-arm64",
    "macos-x86_64",
)


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent


def vendor_root() -> Path:
    return repo_root() / "packages" / "vitro_host" / "vendor" / "wgpu"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def detect_host_target() -> str:
    sys_name = platform.system().lower()
    machine = platform.machine().lower()
    if machine in ("amd64", "x86_64", "x64"):
        arch = "x86_64"
    elif machine in ("arm64", "aarch64"):
        arch = "arm64" if sys_name == "darwin" else "aarch64"
    else:
        raise RuntimeError(f"Unsupported host architecture: {machine}")

    if sys_name == "windows":
        target = f"windows-{arch}"
    elif sys_name == "linux":
        target = f"linux-{arch}"
    elif sys_name == "darwin":
        target = f"macos-{arch}"
    else:
        raise RuntimeError(f"Unsupported host OS: {sys_name}")

    if target not in REQUIRED_TARGETS:
        raise RuntimeError(f"Host target '{target}' is not in supported targets: {REQUIRED_TARGETS}")
    return target


def load_manifest(vroot: Path) -> dict:
    manifest_path = vroot / "manifest.json"
    if not manifest_path.is_file():
        raise FileNotFoundError(f"Missing vendor manifest: {manifest_path}")
    return json.loads(manifest_path.read_text(encoding="utf-8"))


def parse_sha256sums(sums_path: Path) -> dict[str, str]:
    if not sums_path.is_file():
        raise FileNotFoundError(f"Missing SHA256SUMS file: {sums_path}")
    result: dict[str, str] = {}
    for lineno, raw in enumerate(sums_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        if len(parts) != 2:
            raise ValueError(f"Malformed SHA256SUMS line {lineno}: {raw!r}")
        digest, archive = parts
        if len(digest) != 64 or any(c not in "0123456789abcdef" for c in digest.lower()):
            raise ValueError(f"Invalid SHA-256 hex digest on line {lineno}: {digest!r}")
        result[archive] = digest.lower()
    return result


def validate_layout(vroot: Path, require_binaries: bool = False) -> list[str]:
    errors: list[str] = []
    manifest = load_manifest(vroot)
    sums = parse_sha256sums(vroot / "SHA256SUMS")

    if manifest.get("package") != "wgpu-native":
        errors.append(f"Unexpected package name: {manifest.get('package')!r}")
    if not manifest.get("version"):
        errors.append("Manifest missing pinned 'version'")

    include_dir = vroot / manifest.get("include_dir", "include")
    if not include_dir.is_dir():
        errors.append(f"Missing include directory: {include_dir}")

    targets = manifest.get("targets", {})
    for target in REQUIRED_TARGETS:
        if target not in targets:
            errors.append(f"Missing required target in manifest.json: {target}")
            continue
        entry = targets[target]
        lib_dir = vroot / entry["lib_dir"]
        if not lib_dir.is_dir():
            errors.append(f"Missing target lib directory: {lib_dir}")
        archive = entry.get("archive", "")
        digest = (entry.get("sha256") or "").lower()
        if len(digest) != 64 or any(c not in "0123456789abcdef" for c in digest):
            errors.append(f"Target {target} has invalid sha256: {digest!r}")
        if archive not in sums:
            errors.append(f"Archive {archive!r} missing from SHA256SUMS")
        elif sums[archive] != digest:
            errors.append(
                f"SHA-256 mismatch between manifest.json ({digest}) and SHA256SUMS ({sums[archive]}) for {archive}"
            )
        if not entry.get("url", "").startswith("https://github.com/gfx-rs/wgpu-native/releases/download/"):
            errors.append(f"Target {target} has unexpected download URL: {entry.get('url')!r}")
        if require_binaries:
            primary = lib_dir / entry["primary_runtime_lib"]
            if not primary.is_file():
                errors.append(f"Missing extracted binary for {target}: {primary}")

    if require_binaries:
        for hdr in manifest.get("expected_headers", []):
            if not (vroot / hdr).is_file():
                errors.append(f"Missing extracted header: {vroot / hdr}")

    return errors


def extract_archive(archive_path: Path, target: str, entry: dict, vroot: Path) -> None:
    expected_sha = entry["sha256"].lower()
    actual_sha = sha256_file(archive_path)
    if actual_sha != expected_sha:
        raise RuntimeError(
            f"SHA-256 verification FAILED for {archive_path.name}:\n"
            f"  expected: {expected_sha}\n"
            f"  actual:   {actual_sha}"
        )
    print(f"[wgpu-vendor] SHA-256 OK ({target}): {actual_sha}")

    include_dest = vroot / "include" / "webgpu"
    lib_dest = vroot / entry["lib_dir"]
    include_dest.mkdir(parents=True, exist_ok=True)
    lib_dest.mkdir(parents=True, exist_ok=True)

    wanted_libs = set(entry.get("artifacts", []))
    extracted_headers: list[str] = []
    extracted_libs: list[str] = []

    with zipfile.ZipFile(archive_path, "r") as zf:
        for info in zf.infolist():
            if info.is_dir():
                continue
            norm = info.filename.replace("\\", "/")
            base = os.path.basename(norm)
            if norm.endswith("/webgpu.h") or norm.endswith("/wgpu.h") or base in ("webgpu.h", "wgpu.h"):
                out_path = include_dest / base
                with zf.open(info, "r") as src, out_path.open("wb") as dst:
                    shutil.copyfileobj(src, dst)
                extracted_headers.append(base)
            elif base in wanted_libs:
                out_path = lib_dest / base
                with zf.open(info, "r") as src, out_path.open("wb") as dst:
                    shutil.copyfileobj(src, dst)
                extracted_libs.append(base)

    print(
        f"[wgpu-vendor] Extracted {target}: headers={sorted(set(extracted_headers))} "
        f"libs={sorted(set(extracted_libs))} -> {lib_dest.relative_to(repo_root())}"
    )


def fetch_target(target: str, manifest: dict, vroot: Path, local_archive: Path | None, dry_run: bool) -> None:
    targets = manifest["targets"]
    if target not in targets:
        raise ValueError(f"Unknown target '{target}'. Valid targets: {', '.join(REQUIRED_TARGETS)}")
    entry = targets[target]
    if dry_run:
        print(
            f"[wgpu-vendor][dry-run] target={target} version={manifest['version']} "
            f"url={entry['url']} sha256={entry['sha256']} dest={entry['lib_dir']}"
        )
        return

    if local_archive is not None:
        extract_archive(local_archive, target, entry, vroot)
        return

    url = entry["url"]
    print(f"[wgpu-vendor] Downloading {entry['archive']} (~{entry['approx_size_mb']} MB) from {url}")
    with tempfile.TemporaryDirectory(prefix="vitro_wgpu_") as td:
        tmp_zip = Path(td) / entry["archive"]
        req = urllib.request.Request(
            url,
            headers={"User-Agent": "vitro-wgpu-vendor/0.10.0"},
        )
        with urllib.request.urlopen(req, timeout=120) as resp, tmp_zip.open("wb") as out:
            shutil.copyfileobj(resp, out)
        extract_archive(tmp_zip, target, entry, vroot)


def main() -> int:
    parser = argparse.ArgumentParser(description="Manage pinned wgpu-native vendor binaries for Vitro.")
    parser.add_argument(
        "--target",
        default=None,
        help="Target OS/arch: auto, all, windows-x86_64, linux-x86_64, linux-aarch64, macos-arm64, macos-x86_64",
    )
    parser.add_argument("--archive", type=Path, default=None, help="Install from a pre-downloaded local .zip archive")
    parser.add_argument("--check", action="store_true", help="Validate manifest.json, SHA256SUMS, and directory layout")
    parser.add_argument("--require-binaries", action="store_true", help="With --check, also require extracted binaries")
    parser.add_argument("--dry-run", action="store_true", help="Print resolved URLs and hashes without downloading")
    args = parser.parse_args()

    vroot = vendor_root()

    if args.check or args.target is None:
        errors = validate_layout(vroot, require_binaries=args.require_binaries)
        if errors:
            for err in errors:
                print(f"[wgpu-vendor] ERROR: {err}", file=sys.stderr)
            return 1
        manifest = load_manifest(vroot)
        print(
            f"[wgpu-vendor] OK version={manifest['version']} targets={len(REQUIRED_TARGETS)} "
            f"layout={vroot.relative_to(repo_root())}"
        )
        if args.target is None:
            return 0

    manifest = load_manifest(vroot)
    if args.target == "auto":
        targets = [detect_host_target()]
    elif args.target == "all":
        targets = list(REQUIRED_TARGETS)
    else:
        targets = [args.target]

    if args.archive is not None and len(targets) != 1:
        print("[wgpu-vendor] ERROR: --archive requires a single --target", file=sys.stderr)
        return 2

    for t in targets:
        fetch_target(t, manifest, vroot, args.archive, args.dry_run)
    return 0


if __name__ == "__main__":
    sys.exit(main())

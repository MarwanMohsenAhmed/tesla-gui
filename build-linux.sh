#!/usr/bin/env bash
# One-command build & headless Vulkan verification script for Linux x86_64 (Vitro v0.6.0)
# Vulkan-first default; override with VITRO_BACKEND=vulkan|d3d12|auto or --backend <mode>.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WGPU_VER="v29.0.1.1"
WGPU_URL="https://github.com/gfx-rs/wgpu-native/releases/download/${WGPU_VER}/wgpu-linux-x86_64-release.zip"
VENDOR_DIR="${SCRIPT_DIR}/vendor/wgpu"

if ! command -v blood >/dev/null 2>&1; then
  echo "Error: blood not found on PATH. Install Blood 0.0.28 from https://blood-lang.org" >&2
  exit 1
fi

if [ ! -f "${VENDOR_DIR}/lib/libwgpu_native.so" ]; then
  echo "Downloading wgpu-native ${WGPU_VER} for Linux x86_64 (~16.0 MB)..."
  mkdir -p "${VENDOR_DIR}"
  curl -fsSL "${WGPU_URL}" -o "${SCRIPT_DIR}/wgpu-linux.zip"
  unzip -qo "${SCRIPT_DIR}/wgpu-linux.zip" -d "${VENDOR_DIR}"
  rm -f "${SCRIPT_DIR}/wgpu-linux.zip"
fi

cd "${SCRIPT_DIR}"
blood check
blood lint
blood test --engine vm
blood build --release -o "${SCRIPT_DIR}/vitro-glasssurface-spike"

export LD_LIBRARY_PATH="${VENDOR_DIR}/lib:${LD_LIBRARY_PATH:-}"
mkdir -p "${SCRIPT_DIR}/snapshots"
"${SCRIPT_DIR}/vitro-glasssurface-spike" --headless --out "${SCRIPT_DIR}/snapshots"
cat "${SCRIPT_DIR}/snapshots/frame_times.csv"

# One-command build & run script for Windows (Vitro v0.6.0 — Vulkan-first default)
# Downloads wgpu-native v29.0.1.1 (~16.3 MB) once into vendor/wgpu, builds Blood release binary
# (vitro-glasssurface-spike.exe in repo root), copies wgpu_native.dll beside the .exe, and runs it.
param(
    [switch]$NoRun,
    [switch]$Headless,
    [ValidateSet("auto", "vulkan", "d3d12")]
    [string]$Backend = "auto"
)

$ErrorActionPreference = "Stop"
$WgpuVersion = "v29.0.1.1"
$WgpuZipUrl  = "https://github.com/gfx-rs/wgpu-native/releases/download/$WgpuVersion/wgpu-windows-x86_64-msvc-release.zip"
$VendorDir   = Join-Path $PSScriptRoot "vendor\wgpu"
$ZipPath     = Join-Path $PSScriptRoot "wgpu-windows.zip"

Write-Host "=== Vitro v0.6.0: Liquid Glass UI (Windows Build, Vulkan-first default) ===" -ForegroundColor Cyan

# 1. Verify Blood 0.0.28 toolchain
if (-not (Get-Command blood -ErrorAction SilentlyContinue)) {
    Write-Error "Blood compiler not found on PATH. Install Blood 0.0.28 first: https://blood-lang.org"
    exit 1
}
blood --version

# 2. Download wgpu-native v29.0.1.1 (~16.3 MB) if missing
if (-not (Test-Path (Join-Path $VendorDir "lib\wgpu_native.dll"))) {
    Write-Host "Downloading wgpu-native $WgpuVersion for Windows x86_64 (~16.3 MB)..." -ForegroundColor Yellow
    New-Item -ItemType Directory -Force -Path $VendorDir | Out-Null
    Invoke-WebRequest -Uri $WgpuZipUrl -OutFile $ZipPath -UseBasicParsing
    Expand-Archive -Path $ZipPath -DestinationPath $VendorDir -Force
    Remove-Item $ZipPath -Force
    Write-Host "Extracted wgpu-native to $VendorDir" -ForegroundColor Green
}

# 3. Verify & Build Blood release executable
Push-Location $PSScriptRoot
try {
    Write-Host "Running Blood typecheck, lint & unit tests..." -ForegroundColor Cyan
    blood check
    blood lint
    blood test --engine vm

    Write-Host "Building native Windows release executable..." -ForegroundColor Cyan
    $OutExe = Join-Path $PSScriptRoot "vitro-glasssurface-spike.exe"
    blood build --release -o $OutExe

    # Copy wgpu_native.dll beside the executable
    Copy-Item (Join-Path $VendorDir "lib\wgpu_native.dll") -Destination $PSScriptRoot -Force
    Write-Host "Build complete: $OutExe" -ForegroundColor Green

    if (-not $NoRun) {
        if ($Headless) {
            & $OutExe --backend $Backend --headless --out snapshots
        } else {
            & $OutExe --backend $Backend
        }
    }
} finally {
    Pop-Location
}

# Build Tesla Studio (packages workspace) -> vitro-studio.exe in repo root
$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$VendorDir = Join-Path $Root "packages\vitro_host\vendor\wgpu"
if (-not (Test-Path (Join-Path $VendorDir "lib\wgpu_native.dll"))) {
    Write-Host "Downloading wgpu-native v29.0.1.1 (~16.3 MB)..." -ForegroundColor Yellow
    New-Item -ItemType Directory -Force -Path $VendorDir | Out-Null
    $Zip = Join-Path $Root "wgpu-windows.zip"
    Invoke-WebRequest -Uri "https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-windows-x86_64-msvc-release.zip" -OutFile $Zip -UseBasicParsing
    Expand-Archive -Path $Zip -DestinationPath $VendorDir -Force
}
Push-Location (Join-Path $Root "packages\vitro_studio")
blood build --release -o (Join-Path $Root "vitro-studio.exe")
Pop-Location
Copy-Item (Join-Path $VendorDir "lib\wgpu_native.dll") -Destination $Root -Force
Write-Host "Built vitro-studio.exe in repo root" -ForegroundColor Green
& (Join-Path $Root "vitro-studio.exe")

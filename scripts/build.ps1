<#
.SYNOPSIS
  One-shot local build of easyMirror on Windows 10/11 x64.

.DESCRIPTION
  Checks the toolchain, fetches an LGPL FFmpeg build with D3D11VA, configures
  with the CMake preset (vcpkg manifest installs libimobiledevice, libplist,
  libusbmuxd, spdlog), builds, runs unit tests and produces:
     build\release\easyMirror.exe
     build\release\easyMirror-<ver>-win64.zip   (portable)
     build\release\easyMirror-<ver>-win64.exe   (NSIS installer, if makensis is on PATH)

.EXAMPLE
  # From "x64 Native Tools Command Prompt for VS 2022" or a Developer PowerShell:
  powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -QtDir C:\Qt\6.8.1\msvc2022_64
#>
param(
    [string]$QtDir = $env:QTDIR,
    [string]$VcpkgRoot = $env:VCPKG_ROOT,
    [string]$FFmpegRoot = $env:FFMPEG_ROOT,
    [switch]$Debug,
    [switch]$NoPackage
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

function Need($cmd, $hint) {
    if (-not (Get-Command $cmd -ErrorAction SilentlyContinue)) { throw "Thiếu '$cmd'. $hint" }
}

Need cmake "Cài CMake 3.21+ (https://cmake.org) hoặc dùng bản đi kèm Visual Studio."
Need ninja "Cài Ninja (winget install Ninja-build.Ninja) hoặc dùng Developer PowerShell của VS 2022."
Need cl "Mở 'x64 Native Tools Command Prompt for VS 2022' (Visual Studio 2022, workload Desktop C++)."

if (-not $VcpkgRoot) {
    $VcpkgRoot = Join-Path $root ".vcpkg"
    if (-not (Test-Path "$VcpkgRoot\vcpkg.exe")) {
        Write-Host "==> Tải vcpkg vào $VcpkgRoot"
        git clone --depth 1 https://github.com/microsoft/vcpkg $VcpkgRoot
        & "$VcpkgRoot\bootstrap-vcpkg.bat" -disableMetrics
    }
}
if (-not $QtDir -or -not (Test-Path "$QtDir\lib\cmake\Qt6")) {
    throw "Không tìm thấy Qt 6. Cài Qt 6.8 (MSVC 2022 64-bit) rồi chạy lại với -QtDir C:\Qt\6.8.1\msvc2022_64"
}
if (-not $FFmpegRoot) {
    $FFmpegRoot = Join-Path $root ".deps\ffmpeg"
    if (-not (Test-Path "$FFmpegRoot\include\libavcodec")) {
        Write-Host "==> Tải FFmpeg LGPL shared (BtbN) có D3D11VA"
        New-Item -ItemType Directory -Force (Join-Path $root ".deps") | Out-Null
        $zip = Join-Path $root ".deps\ffmpeg.zip"
        $rel = Invoke-RestMethod https://api.github.com/repos/BtbN/FFmpeg-Builds/releases/tags/latest -Headers @{ "User-Agent" = "pcm-ios" }
        $asset = $rel.assets |
            Where-Object { $_.name -match '^ffmpeg-n[0-9.]+-latest-win64-lgpl-shared-[0-9.]+\.zip$' } |
            Sort-Object { [version]($_.name -replace '^ffmpeg-n([0-9.]+)-.*$', '$1') } -Descending |
            Select-Object -First 1
        if (-not $asset) { throw "Không tìm thấy bản FFmpeg LGPL shared cho win64" }
        Write-Host "    $($asset.name)"
        Invoke-WebRequest $asset.browser_download_url -OutFile $zip
        Expand-Archive $zip -DestinationPath (Join-Path $root ".deps") -Force
        $dir = Get-ChildItem (Join-Path $root ".deps") -Directory | Where-Object Name -like "ffmpeg-*" | Select-Object -First 1
        Move-Item $dir.FullName $FFmpegRoot -Force
    }
}

$env:VCPKG_ROOT = $VcpkgRoot
$env:QTDIR = $QtDir
$env:FFMPEG_ROOT = $FFmpegRoot
$preset = if ($Debug) { "windows-debug" } else { "windows-release" }

Write-Host "==> Configure ($preset)"
cmake --preset $preset
Write-Host "==> Build"
cmake --build --preset $preset
Write-Host "==> Unit tests"
ctest --test-dir "build\$($preset -replace 'windows-','')" --output-on-failure

if (-not $NoPackage -and -not $Debug) {
    Push-Location build\release
    $gens = "ZIP"
    if (Get-Command makensis -ErrorAction SilentlyContinue) { $gens = "ZIP;NSIS" }
    Write-Host "==> Package ($gens)"
    cpack -G $gens
    Pop-Location
}
Write-Host "`nXong. Chạy: build\$($preset -replace 'windows-','')\src\app\easyMirror.exe" -ForegroundColor Green

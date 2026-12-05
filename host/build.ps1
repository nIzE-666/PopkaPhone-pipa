# Сборка нативного хоста PopkaLink (popkalink-host.exe) через MSYS2 UCRT64 g++
$ErrorActionPreference = "Stop"
$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
$out = Join-Path $dir "popkalink-host.exe"
$gpp = "C:\msys64\ucrt64\bin\g++.exe"
if (-not (Test-Path $gpp)) { $gpp = "g++" }

$srcs = @(
    "main.cpp",
    "crypto.cpp",
    "vdd.cpp",
    "capture.cpp",
    "encoder.cpp",
    "audio.cpp",
    "input.cpp",
    "transport.cpp",
    "cast_server.cpp"
) | ForEach-Object { Join-Path $dir $_ }

$args = @(
    "-std=c++20", "-O3", "-Wall", "-Wextra",
    "-DWINVER=0x0A00", "-D_WIN32_WINNT=0x0A00", "-DUNICODE", "-D_UNICODE"
) + $srcs + @(
    "-o", $out,
    "-static-libgcc", "-static-libstdc++",
    "-ld3d11", "-ldxgi", "-lmfplat", "-lmfuuid", "-lmf",
    "-lole32", "-loleaut32", "-luuid",
    "-lsetupapi", "-lbcrypt", "-lws2_32", "-luser32", "-lgdi32", "-ladvapi32"
)

Write-Host "Building $out ..."
& $gpp @args
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "OK: $out ($([Math]::Round((Get-Item $out).Length / 1KB, 1)) KB)"

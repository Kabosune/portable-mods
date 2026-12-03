<#
.SYNOPSIS
    Builds the Emscripten WebAssembly + WebGL 2 browser bundle for portable-mods/sandbox.
.EXAMPLE
    .\sandbox\web\build_web.ps1
    .\sandbox\web\build_web.ps1 -BuildType Release -OutDir sandbox\web\dist
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')]
    [string]$BuildType = 'Release',
    [string]$BuildDir = '',
    [string]$OutDir = '',
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'

$SandboxDir = Split-Path -Parent $PSScriptRoot
$RepoRoot   = Split-Path -Parent $SandboxDir
if (-not $BuildDir) { $BuildDir = Join-Path $SandboxDir 'build-web' }
if (-not $OutDir)   { $OutDir   = Join-Path $PSScriptRoot 'dist' }

function Test-EmsdkDir([string]$Dir) {
    if (-not $Dir) { return $false }
    $emBin = Join-Path $Dir 'upstream\emscripten'
    return (Test-Path (Join-Path $emBin 'emcc.exe')) -or
           (Test-Path (Join-Path $emBin 'emcc.bat')) -or
           (Test-Path (Join-Path $emBin 'emcc.py'))
}

function Find-EmsdkRoot {
    if (Test-EmsdkDir $env:EMSDK) {
        return $env:EMSDK
    }
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA 'emsdk'),
        'C:\emsdk',
        (Join-Path $env:USERPROFILE 'emsdk')
    )
    foreach ($c in $candidates) {
        if (Test-EmsdkDir $c) {
            return $c
        }
    }
    return $null
}

function Find-Ninja {
    $cmd = Get-Command ninja -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($p in @(
        'C:\msys64\mingw64\bin\ninja.exe',
        'C:\msys64\ucrt64\bin\ninja.exe',
        'C:\msys64\clang64\bin\ninja.exe'
    )) {
        if (Test-Path $p) { return $p }
    }
    return $null
}

# Activate emsdk environment in-process if emcmake is not already on PATH
if (-not (Get-Command emcmake -ErrorAction SilentlyContinue)) {
    $emsdk = Find-EmsdkRoot
    if (-not $emsdk) {
        throw "Emscripten SDK not found. Install emsdk (e.g. under %LOCALAPPDATA%\emsdk) and activate latest."
    }
    $emBin   = Join-Path $emsdk 'upstream\emscripten'
    $nodeDir = Get-ChildItem (Join-Path $emsdk 'node') -Directory -ErrorAction SilentlyContinue | Select-Object -First 1
    $pyDir   = Get-ChildItem (Join-Path $emsdk 'python') -Directory -ErrorAction SilentlyContinue | Select-Object -First 1

    $env:EMSDK = $emsdk
    $extraPaths = @($emsdk, $emBin)
    if ($nodeDir) {
        $extraPaths += (Join-Path $nodeDir.FullName 'bin')
        $extraPaths += $nodeDir.FullName
        $nodeExe = Join-Path $nodeDir.FullName 'bin\node.exe'
        if (-not (Test-Path $nodeExe)) { $nodeExe = Join-Path $nodeDir.FullName 'node.exe' }
        if (Test-Path $nodeExe) { $env:EMSDK_NODE = $nodeExe }
    }
    if ($pyDir) {
        $extraPaths += $pyDir.FullName
        $pyExe = Join-Path $pyDir.FullName 'python.exe'
        if (Test-Path $pyExe) { $env:EMSDK_PYTHON = $pyExe }
    }
    $env:PATH = ($extraPaths -join ';') + ';' + $env:PATH
}

$emcmake = (Get-Command emcmake -ErrorAction Stop).Source
Write-Host "Using emcmake: $emcmake"
& emcc --version | Select-Object -First 2 | ForEach-Object { Write-Host $_ }

if ($Clean -and (Test-Path $BuildDir)) {
    Write-Host "Cleaning $BuildDir..."
    Remove-Item -Recurse -Force $BuildDir
}

$cmakeArgs = @(
    'cmake',
    '-S', $SandboxDir,
    '-B', $BuildDir,
    "-DCMAKE_BUILD_TYPE=$BuildType",
    '-DSANDBOX_WITH_FPV=OFF'
)

$ninja = Find-Ninja
if ($ninja) {
    Write-Host "Using Ninja: $ninja"
    $cmakeArgs += @('-G', 'Ninja', "-DCMAKE_MAKE_PROGRAM=$ninja")
}

Write-Host "`n=== Configuring Emscripten build ($BuildType) ==="
& $emcmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "emcmake configure failed (exit $LASTEXITCODE)" }

Write-Host "`n=== Building portable_mods_sandbox (WebAssembly + WebGL 2) ==="
& cmake --build $BuildDir --target portable_mods_sandbox --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed (exit $LASTEXITCODE)" }

New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
$bundleFiles = @('index.html', 'index.js', 'index.wasm', 'webhid_controller.js')
Write-Host "`n=== Staging static web bundle to $OutDir ==="
foreach ($f in $bundleFiles) {
    $src = Join-Path $BuildDir $f
    if (-not (Test-Path $src)) { throw "Expected build artifact missing: $src" }
    $dst = Join-Path $OutDir $f
    Copy-Item $src $dst -Force
    $sizeKB = [math]::Round((Get-Item $dst).Length / 1KB, 1)
    Write-Host ("  {0,-22} {1,8} KB" -f $f, $sizeKB)
}

Write-Host "`nDone! Test locally with:"
Write-Host "  python -m http.server 8080 --directory `"$OutDir`""
Write-Host "  Open http://localhost:8080/"

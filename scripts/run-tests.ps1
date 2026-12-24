<#
.SYNOPSIS
    Compiles and runs all pure-C11 core unit tests in portable-mods.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$TempDir = Join-Path ([System.IO.Path]::GetTempPath()) ("portable-mods-tests-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $TempDir -Force | Out-Null

function Find-CCompiler {
    foreach ($name in @('clang', 'gcc')) {
        $cmd = Get-Command $name -ErrorAction SilentlyContinue
        if ($cmd) {
            return @{ Kind = 'gnu'; Path = $cmd.Source }
        }
    }

    $msysCandidates = @(
        'C:\msys64\mingw64\bin\gcc.exe',
        'C:\msys64\ucrt64\bin\gcc.exe',
        'C:\msys64\clang64\bin\clang.exe',
        'C:\Program Files\LLVM\bin\clang.exe'
    )
    foreach ($candidate in $msysCandidates) {
        if (Test-Path $candidate) {
            return @{ Kind = 'gnu'; Path = $candidate }
        }
    }

    $zig = Get-Command 'zig' -ErrorAction SilentlyContinue
    if ($zig) {
        return @{ Kind = 'zig'; Path = $zig.Source }
    }

    $cl = Get-Command 'cl' -ErrorAction SilentlyContinue
    if ($cl) {
        return @{ Kind = 'msvc'; Path = $cl.Source }
    }

    return $null
}

$compiler = Find-CCompiler
if (-not $compiler) {
    Write-Error "No C11 compiler found (checked clang, gcc, MSYS2 MinGW64/UCRT64, zig, cl)."
    exit 1
}

Write-Host "Using compiler: $($compiler.Path) ($($compiler.Kind))"
$compilerDir = Split-Path -Parent $compiler.Path
if ($compilerDir -and ($env:PATH -notlike "*$compilerDir*")) {
    $env:PATH = "$compilerDir;$env:PATH"
}

$tests = @(
    @{
        Name    = 'test_qm_physics'
        Sources = @(
            (Join-Path $RepoRoot 'mods\quake-movement\core\qm_physics.c'),
            (Join-Path $RepoRoot 'mods\quake-movement\core\test_qm_physics.c')
        )
        Include = (Join-Path $RepoRoot 'mods\quake-movement\core')
    },
    @{
        Name    = 'test_grapple_physics'
        Sources = @(
            (Join-Path $RepoRoot 'mods\grapple\core\grapple_physics.c'),
            (Join-Path $RepoRoot 'mods\quake-movement\core\qm_physics.c'),
            (Join-Path $RepoRoot 'mods\grapple\core\test_grapple_physics.c')
        )
        Include = @(
            (Join-Path $RepoRoot 'mods\grapple\core'),
            (Join-Path $RepoRoot 'mods\quake-movement\core')
        )
    },
    @{
        Name    = 'test_weighty_aim'
        Sources = @(
            (Join-Path $RepoRoot 'mods\weighty-aim\core\weighty_aim.c'),
            (Join-Path $RepoRoot 'mods\weighty-aim\core\test_weighty_aim.c')
        )
        Include = (Join-Path $RepoRoot 'mods\weighty-aim\core')
    },
    @{
        Name    = 'test_free_aim'
        Sources = @(
            (Join-Path $RepoRoot 'mods\free-aim\core\free_aim.c'),
            (Join-Path $RepoRoot 'mods\free-aim\core\test_free_aim.c')
        )
        Include = (Join-Path $RepoRoot 'mods\free-aim\core')
    },
    @{
        Name    = 'test_touch_controls'
        Sources = @(
            (Join-Path $RepoRoot 'mods\touch-controls\core\touch_controls.c'),
            (Join-Path $RepoRoot 'mods\touch-controls\core\tc_look_accel.c'),
            (Join-Path $RepoRoot 'mods\touch-controls\core\test_touch_controls.c')
        )
        Include = (Join-Path $RepoRoot 'mods\touch-controls\core')
    },
    @{
        Name    = 'test_trackpad_aim'
        Sources = @(
            (Join-Path $RepoRoot 'mods\trackpad-aim\core\trackpad_aim.c'),
            (Join-Path $RepoRoot 'mods\touch-controls\core\tc_look_accel.c'),
            (Join-Path $RepoRoot 'mods\trackpad-aim\core\test_trackpad_aim.c')
        )
        Include = @(
            (Join-Path $RepoRoot 'mods\trackpad-aim\core'),
            (Join-Path $RepoRoot 'mods\touch-controls\core')
        )
    },
    @{
        Name    = 'test_zoom_sens'
        Sources = @(
            (Join-Path $RepoRoot 'mods\zoom-sens\core\test_zoom_sens.c')
        )
        Include = (Join-Path $RepoRoot 'mods\zoom-sens\core')
    },
    @{
        Name    = 'test_aim_analytics'
        Sources = @(
            (Join-Path $RepoRoot 'mods\aim-analytics\core\aim_analytics.c'),
            (Join-Path $RepoRoot 'mods\aim-analytics\core\test_aim_analytics.c')
        )
        Include = (Join-Path $RepoRoot 'mods\aim-analytics\core')
    },
    @{
        Name    = 'test_pogo_action'
        Sources = @(
            (Join-Path $RepoRoot 'mods\pogo-action\core\pogo_action.c'),
            (Join-Path $RepoRoot 'mods\pogo-action\core\test_pogo_action.c')
        )
        Include = (Join-Path $RepoRoot 'mods\pogo-action\core')
    },
    @{
        # GPL-3.0-only, with the unmodified Web Shooters 0.1.1 swing core as a test fixture
        Name    = 'test_web_swing'
        Sources = @(
            (Join-Path $RepoRoot 'mods\web-swing\core\web_swing.c'),
            (Join-Path $RepoRoot 'mods\web-swing\fixtures\original_host.c'),
            (Join-Path $RepoRoot 'mods\web-swing\core\test_web_swing.c')
        )
        Include = (Join-Path $RepoRoot 'mods\web-swing\core')
    },
    @{
        # the speed settings and the test page's presets, with measured speeds
        Name    = 'test_web_swing_speed'
        Sources = @(
            (Join-Path $RepoRoot 'mods\web-swing\core\web_swing.c'),
            (Join-Path $RepoRoot 'mods\web-swing\core\test_web_swing_speed.c')
        )
        Include = (Join-Path $RepoRoot 'mods\web-swing\core')
    },
    @{
        # the same parity test with the animation and web layers running
        Name    = 'test_web_swing_with_layers'
        Sources = @(
            (Join-Path $RepoRoot 'mods\web-swing\core\web_swing.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\web_swing_anim.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\wsa_clips_data.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\wsa_motion.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\wsa_moves_data.c'),
            (Join-Path $RepoRoot 'mods\web-swing\fx\web_swing_fx.c'),
            (Join-Path $RepoRoot 'mods\web-swing\fixtures\original_host.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\test_parity_with_layers.c')
        )
        Include = (Join-Path $RepoRoot 'mods\web-swing\core')
    },
    @{
        Name    = 'test_web_swing_anim'
        Sources = @(
            (Join-Path $RepoRoot 'mods\web-swing\core\web_swing.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\web_swing_anim.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\wsa_clips_data.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\wsa_motion.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\wsa_moves_data.c'),
            (Join-Path $RepoRoot 'mods\web-swing\anim\test_web_swing_anim.c')
        )
        Include = (Join-Path $RepoRoot 'mods\web-swing\core')
    },
    @{
        Name    = 'test_web_swing_fx'
        Sources = @(
            (Join-Path $RepoRoot 'mods\web-swing\core\web_swing.c'),
            (Join-Path $RepoRoot 'mods\web-swing\fx\web_swing_fx.c'),
            (Join-Path $RepoRoot 'mods\web-swing\fx\web_swing_sound.c'),
            (Join-Path $RepoRoot 'mods\web-swing\fx\test_web_swing_fx.c')
        )
        Include = (Join-Path $RepoRoot 'mods\web-swing\core')
    },
    @{
        Name    = 'test_web_swing_pad'
        Sources = @(
            (Join-Path $RepoRoot 'mods\web-swing\core\web_swing.c'),
            (Join-Path $RepoRoot 'mods\web-swing\web\pad.c'),
            (Join-Path $RepoRoot 'mods\web-swing\web\test_pad.c')
        )
        Include = (Join-Path $RepoRoot 'mods\web-swing\core')
    },
    @{
        Name    = 'test_brush_stroke'
        Sources = @(
            (Join-Path $RepoRoot 'sandbox\src\brush_stroke.c'),
            (Join-Path $RepoRoot 'sandbox\tests\test_brush_stroke.c')
        )
        Include = (Join-Path $RepoRoot 'sandbox\src')
    },
    @{
        Name    = 'test_web_pad_layout'
        Sources = @(
            (Join-Path $RepoRoot 'sandbox\src\web_pad_layout.c'),
            (Join-Path $RepoRoot 'sandbox\tests\test_web_pad_layout.c')
        )
        Include = (Join-Path $RepoRoot 'sandbox\src')
    },
    @{
        Name    = 'test_ascii_glyphs'
        Sources = @(
            (Join-Path $RepoRoot 'sandbox\src\ascii_glyphs.c'),
            (Join-Path $RepoRoot 'sandbox\tests\test_ascii_glyphs.c')
        )
        Include = (Join-Path $RepoRoot 'sandbox\src')
    },
    @{
        Name    = 'test_player_model'
        Sources = @(
            (Join-Path $RepoRoot 'sandbox\src\player_model.c'),
            (Join-Path $RepoRoot 'sandbox\tests\test_player_model.c')
        )
        Include = (Join-Path $RepoRoot 'sandbox\src')
    }
)

$exitCode = 0
try {
    foreach ($t in $tests) {
        $exePath = Join-Path $TempDir ($t.Name + '.exe')
        Write-Host "`n=== Building $($t.Name) ==="
        $incGnu  = @($t.Include | ForEach-Object { "-I$_" })
        $incMsvc = @($t.Include | ForEach-Object { "/I$_" })

        if ($compiler.Kind -eq 'gnu') {
            $args = @('-std=c11', '-O2', '-Wall', '-Wextra', '-Werror') + $incGnu + $t.Sources + @('-lm', '-o', $exePath)
            & $compiler.Path @args
        } elseif ($compiler.Kind -eq 'zig') {
            $args = @('cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror') + $incGnu + $t.Sources + @('-lm', '-o', $exePath)
            & $compiler.Path @args
        } else {
            $objDir = (Join-Path $TempDir $t.Name) + '\'
            New-Item -ItemType Directory -Path $objDir -Force | Out-Null
            $args = @('/nologo', '/std:c11', '/O2', '/W4', '/WX') + $incMsvc + @("/Fo$objDir", "/Fe$exePath") + $t.Sources
            & $compiler.Path @args
        }

        if ($LASTEXITCODE -ne 0) {
            throw "Compilation failed for $($t.Name) (exit code $LASTEXITCODE)"
        }

        Write-Host "=== Running $($t.Name) ==="
        & $exePath
        if ($LASTEXITCODE -ne 0) {
            throw "Test failed for $($t.Name) (exit code $LASTEXITCODE)"
        }
    }

    Write-Host "`nAll pure-C11 core test suites passed!"
} catch {
    Write-Error $_
    $exitCode = 1
} finally {
    if (Test-Path $TempDir) {
        Remove-Item -Recurse -Force $TempDir -ErrorAction SilentlyContinue
    }
}

exit $exitCode

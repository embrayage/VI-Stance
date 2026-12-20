param([switch]$Install, [string]$RunnerDirectory)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$vswhere = 'C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC C++ Build Tools not found' }
$cmake = Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
& $cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $cmake --build build --config Release --parallel 2
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $ctest --test-dir build -C Release --output-on-failure --no-tests=error
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if ($Install) {
    if (-not $RunnerDirectory) {
        $localConfig = Join-Path $PSScriptRoot 'build.local.json'
        if (Test-Path -LiteralPath $localConfig) {
            $RunnerDirectory = (Get-Content -LiteralPath $localConfig -Raw | ConvertFrom-Json).runner_directory
        }
    }
    if (-not $RunnerDirectory) { throw 'Use -RunnerDirectory to select the runner installation' }
    $runner = (Resolve-Path -LiteralPath $RunnerDirectory).Path
    $lab = if (Test-Path -LiteralPath (Join-Path $runner 'bin/larp.exe')) { Join-Path $runner 'bin' } else { $runner }
    if (-not (Test-Path -LiteralPath (Join-Path $lab 'vise_core.dll'))) { throw 'VISE is not installed in the selected runner directory' }
    $active = Get-Process -ErrorAction SilentlyContinue | Where-Object {
        $_.Path -and $_.Path.StartsWith($lab.Replace('/','\') + '\', 'OrdinalIgnoreCase')
    }
    if ($active) { throw 'Close the laboratory before replacing its plugin' }
    $plugins = Join-Path $lab 'plugins'
    if (-not (Test-Path -LiteralPath (Join-Path $plugins 'vise-luau.asi'))) { throw 'Install the official VISE Luau plugin first; VI-Stance does not replace VISE components' }
    New-Item -ItemType Directory -Path $plugins -Force | Out-Null
    Copy-Item -LiteralPath 'build/Release/vi-stance.asi' -Destination (Join-Path $plugins 'vi-stance.asi')
    $stanceUi = Join-Path $plugins 'vi-stance/ui'
    New-Item -ItemType Directory -Path $stanceUi -Force | Out-Null
    Copy-Item -LiteralPath 'ui/vi_stance.luau' -Destination (Join-Path $stanceUi 'vi_stance.luau')
    $hudLib = Join-Path $lab 'scripts/lib'
    New-Item -ItemType Directory -Path $hudLib -Force | Out-Null
    foreach ($asset in 'vi_stance_hud.luau','vi_stance_font.luau','vi_stance_font.png') {
        Copy-Item -LiteralPath (Join-Path 'ui/lib' $asset) -Destination (Join-Path $hudLib $asset)
    }
}

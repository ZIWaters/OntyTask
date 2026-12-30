param(
    [string]$OutputDir = "",
    [switch]$TestVariant
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$workspace = (Resolve-Path (Join-Path $repo '..')).Path
if (-not $OutputDir) {
    $OutputDir = Join-Path $repo 'build'
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null

$candidates = @()
if ($env:LLVM_MINGW_BIN) { $candidates += $env:LLVM_MINGW_BIN }
foreach ($toolsRoot in @((Join-Path $repo 'tools'), (Join-Path $workspace 'tools'))) {
    $candidates += (Get-ChildItem $toolsRoot -Directory -Filter 'llvm-mingw*' -ErrorAction SilentlyContinue |
        ForEach-Object { Join-Path $_.FullName 'bin' })
}
$bin = $candidates | Where-Object { Test-Path (Join-Path $_ 'clang++.exe') } | Select-Object -First 1
if (-not $bin) {
    throw 'LLVM-MinGW was not found. Set LLVM_MINGW_BIN to the directory containing clang++.exe.'
}
$env:Path = "$bin;$env:Path"

$intermediate = Join-Path $repo 'build-mingw'
New-Item -ItemType Directory -Force -Path $intermediate | Out-Null

# The upstream Visual C++ project enforces UTF-8 with BOM on every source file.
$utf8BomSource = @('src\main.cpp', 'src\core\config.cpp', 'src\core\config.h',
    'src\core\update.cpp',
    'src\engine\engine.cpp', 'src\engine\engine.h', 'src\lang\lang.cpp',
    'src\lang\lang.h', 'src\app.rc')
foreach ($relative in $utf8BomSource) {
    $path = Join-Path $repo $relative
    $bytes = [System.IO.File]::ReadAllBytes($path)
    if ($bytes.Length -lt 3 -or $bytes[0] -ne 0xEF -or $bytes[1] -ne 0xBB -or $bytes[2] -ne 0xBF) {
        $text = [System.IO.File]::ReadAllText($path, [System.Text.Encoding]::UTF8)
        [System.IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($true)))
    }
}

$sources = @('src\main.cpp', 'src\core\config.cpp', 'src\core\update.cpp',
    'src\engine\engine.cpp', 'src\engine\clicker.cpp', 'src\lang\lang.cpp',
    'src\ui\gfx.cpp', 'src\ui\statusbar.cpp', 'src\ui\msgbox.cpp')
$libraries = @('-lgdiplus', '-lwininet', '-lcomdlg32', '-lcomctl32', '-luxtheme',
    '-lshell32', '-luser32', '-lgdi32', '-lwinmm', '-lole32', '-luuid',
    '-ladvapi32', '-lshlwapi', '-ldwmapi')

Push-Location $repo
try {
    & windres.exe --input 'src\app.rc' --output (Join-Path $intermediate 'app.res') `
        --format=coff --target=pe-x86-64
    if ($LASTEXITCODE -ne 0) { throw 'windres failed for app.rc' }

    $manifestPath = Join-Path $repo 'src\app.manifest'
    $manifestName = 'OntyTask'
    $exeName = 'OntyTask.exe'
    if ($TestVariant) {
        $manifestText = Get-Content $manifestPath -Raw
        $manifestText = $manifestText -replace 'level="requireAdministrator"', 'level="asInvoker"' `
            -replace 'OntyTask\.Recorder', 'OntyTask.Test'
        $testManifest = Join-Path $intermediate 'test.manifest'
        Set-Content -Path $testManifest -Value $manifestText -Encoding utf8
        $testManifestRc = Join-Path $intermediate 'test_manifest.rc'
        Set-Content -Path $testManifestRc -Value '1 24 "build-mingw/test.manifest"' -Encoding ascii
        & windres.exe --input $testManifestRc --output (Join-Path $intermediate 'manifest.o') `
            --format=coff --target=pe-x86-64
        if ($LASTEXITCODE -ne 0) { throw 'windres failed for the test manifest' }
        $exeName = 'OntyTaskTest.exe'
    } else {
        $manifestRc = Join-Path $intermediate 'manifest.rc'
        Set-Content -Path $manifestRc -Value '1 24 "src/app.manifest"' -Encoding ascii
        & windres.exe --input $manifestRc --output (Join-Path $intermediate 'manifest.o') `
            --format=coff --target=pe-x86-64
        if ($LASTEXITCODE -ne 0) { throw 'windres failed for the application manifest' }
    }

    $outputExe = Join-Path $OutputDir $exeName
    $temporaryExe = Join-Path $intermediate ($exeName + '.new')
    $extraDefs = @()
    if ($TestVariant) {
        # QA only: lets SendInput-driven tests exercise the fallback hotkey path.
        $extraDefs += '-DONTYTASK_ALLOW_INJECTED_HOTKEYS'
        $extraDefs += '-DONTYTASK_ALLOW_INJECTED_RECORD'
        $extraDefs += '-DONTYTASK_QA_BUILD'
    }
    & clang++.exe -std=c++20 -O2 -municode -mwindows -DUNICODE -D_UNICODE -DWIN32 `
        -DNDEBUG @extraDefs -Isrc -static -static-libgcc -static-libstdc++ -s `
        '-Wl,--dynamicbase' '-Wl,--high-entropy-va' '-Wl,--nxcompat' `
        -o $temporaryExe @sources (Join-Path $intermediate 'app.res') `
        (Join-Path $intermediate 'manifest.o') @libraries
    if ($LASTEXITCODE -ne 0) { throw 'clang++ failed' }
    Move-Item -Force -Path $temporaryExe -Destination $outputExe
    Write-Output "Built: $outputExe ($((Get-Item $outputExe).Length) bytes)"
} finally {
    Pop-Location
}

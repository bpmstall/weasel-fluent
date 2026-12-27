param(
    [string]$BuildDir,
    [string]$RimeRoot,
    [string]$QtDir = $env:QTDIR,
    [string]$RuntimeDir = $env:VCToolsRedistDir,
    [string]$OutputDir
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path -Parent $PSScriptRoot
if (!$BuildDir) { $BuildDir = Join-Path $root 'build\windows\x64\release' }
if (!$OutputDir) { $OutputDir = Join-Path $root 'dist' }
if (!$RimeRoot) {
    foreach ($key in 'HKLM:\Software\Rime\Weasel','HKLM:\Software\WOW6432Node\Rime\Weasel') {
        $RimeRoot = Get-ItemPropertyValue -LiteralPath $key -Name WeaselRoot -ErrorAction SilentlyContinue
        if ($RimeRoot) { break }
    }
}
if (!$RimeRoot) { throw 'Specify -RimeRoot pointing to a clean x64 Weasel installation.' }
$deploy = if ($QtDir) { Join-Path $QtDir 'bin\windeployqt.exe' } else { (Get-Command windeployqt.exe).Source }
$version = [regex]::Match((Get-Content (Join-Path $root 'xmake.lua') -Raw), 'set_version\("([0-9.]+)"\)').Groups[1].Value
if (!$version) { throw 'Missing xmake release version.' }
$zipName = "weasel-fluent-v$version-windows-x64.zip"
$zip = Join-Path $OutputDir $zipName
if (Test-Path -LiteralPath $zip) { throw "Refusing to overwrite $zip. Choose a fresh -OutputDir." }

# Always stage into an empty directory. No build hooks touch a user's live installation.
$stage = Join-Path $OutputDir ("stage-" + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($stage) | Out-Null
foreach ($file in 'weasel-fluent-cpp-qt.exe','weasel-fluent-tsf.dll') {
    Copy-Item -LiteralPath (Join-Path $BuildDir $file) -Destination $stage
}
& $deploy --release --no-translations --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler (Join-Path $stage 'weasel-fluent-cpp-qt.exe')
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)" }
Copy-Item -LiteralPath (Join-Path $RimeRoot 'rime.dll') -Destination $stage

# Ship the redistributable x64 C++ runtime next to Qt. The in-process TIP uses /MT.
if (!$RuntimeDir) { throw 'Set -RuntimeDir to the x64 Microsoft.VC*.CRT folder or use the VS developer shell.' }
if (!(Test-Path -LiteralPath (Join-Path $RuntimeDir 'msvcp140.dll'))) {
    $RuntimeDir = (Get-ChildItem -Path (Join-Path $RuntimeDir 'x64\Microsoft.VC*.CRT') -Directory |
        Sort-Object Name -Descending | Select-Object -First 1).FullName
}
foreach ($runtime in 'vcruntime140.dll','vcruntime140_1.dll','msvcp140.dll','msvcp140_1.dll',
                     'msvcp140_2.dll','msvcp140_atomic_wait.dll','msvcp140_codecvt_ids.dll','concrt140.dll') {
    Copy-Item -LiteralPath (Join-Path $RuntimeDir $runtime) -Destination $stage
}
Copy-Item -LiteralPath (Join-Path $root 'licenses') -Destination $stage -Recurse

# Only stock shared resources are distributable. Never read a personal Rime directory.
$data = Join-Path $stage 'data'
[IO.Directory]::CreateDirectory($data) | Out-Null
$stock = Join-Path $RimeRoot 'data'
Get-ChildItem -LiteralPath $stock -File | Where-Object {
    $_.Name -match '\.yaml$|^essay\.txt$' -and
    $_.Name -notmatch '\.custom\.yaml$|^(user|installation)\.yaml$'
} | Copy-Item -Destination $data
$opencc = Join-Path $data 'opencc'
[IO.Directory]::CreateDirectory($opencc) | Out-Null
Get-ChildItem -LiteralPath (Join-Path $stock 'opencc') -File |
    Where-Object { $_.Extension -in '.ocd2','.json','.txt' } | Copy-Item -Destination $opencc

Copy-Item -LiteralPath (Join-Path $root 'LICENSE'),(Join-Path $root 'README.md') -Destination $stage
Copy-Item -LiteralPath (Join-Path $root '3rdparty\Fluent-Qt\LICENSE') -Destination (Join-Path $stage 'Fluent-Qt-LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $RimeRoot 'LICENSE.txt') -Destination (Join-Path $stage 'Weasel-LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'bundle\service.ps1') -Destination $stage
$commands = @{ install_and_run = 'Install'; uninstall_restore = 'Uninstall'; stop = 'Stop'; settings = 'Settings' }
foreach ($item in $commands.GetEnumerator()) {
    $lines = @(
        '@echo off',
        'setlocal',
        'set "ps=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"',
        'if exist "%SystemRoot%\Sysnative\WindowsPowerShell\v1.0\powershell.exe" set "ps=%SystemRoot%\Sysnative\WindowsPowerShell\v1.0\powershell.exe"',
        ('"%ps%" -NoProfile -ExecutionPolicy Bypass -File "%~dp0service.ps1" -Action ' + $item.Value),
        'set "rc=%errorlevel%"',
        'if not "%rc%"=="0" pause',
        'exit /b %rc%'
    )
    [IO.File]::WriteAllLines((Join-Path $stage ($item.Key + '.bat')), $lines, [Text.Encoding]::ASCII)
}
& "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File (Join-Path $stage 'service.ps1') -Action Check
if ($LASTEXITCODE -ne 0) { throw 'Bundle validation failed.' }
if (Get-ChildItem -LiteralPath $stage -Recurse -Force | Where-Object {
    $_.Name -match '^user_dicts$|^sync$|^backup$|\.userdb$|\.log$|\.custom\.yaml$|^(installation|user)\.yaml$|^custom_phrase\.txt$'
}) { throw 'Unexpected user data in staging area.' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Optimal, $false)
$sha = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText("$zip.sha256", "$sha  $zipName" + [Environment]::NewLine, [Text.Encoding]::ASCII)
Write-Host "Verified bundle: $stage"
Write-Host "$sha  $zip"

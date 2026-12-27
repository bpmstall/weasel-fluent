# Windows PowerShell 5.1, x64. Only Register/Unregister run with elevation.
param([ValidateSet('Install','Check','Settings','Stop','Uninstall','Register','Unregister')]
      [string]$Action = 'Install')
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$exe = Join-Path $PSScriptRoot 'weasel-fluent-cpp-qt.exe'
$dll = 'weasel-fluent-tsf.dll'
$source = Join-Path $PSScriptRoot $dll
$folder = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'WeaselFluent'
$target = Join-Path $folder $dll
$inproc = 'SOFTWARE\Classes\CLSID\{D7B1C618-9F3E-4E7B-B96E-5C13D1A5B4C2}\InprocServer32'

function Get-Registration([string]$hive) {
    [Microsoft.Win32.Registry]::GetValue("$hive\$inproc", '', $null)
}

function Test-Bundle {
    foreach ($name in @('weasel-fluent-cpp-qt.exe', $dll, 'rime.dll', 'data\default.yaml',
                        'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'platforms\qwindows.dll')) {
        $file = Join-Path $PSScriptRoot $name
        if (!(Test-Path -LiteralPath $file -PathType Leaf) -or (Get-Item -LiteralPath $file).Length -eq 0) {
            throw "Missing or empty file: $name. Extract the full release ZIP into a new folder."
        }
    }
}

function Invoke-Registration([bool]$remove) {
    $existing = Get-Registration 'HKEY_LOCAL_MACHINE'
    if ($existing -and $existing -ne $target) {
        throw "A different Fluent DLL is registered: $existing. Remove that installation first."
    }
    if ((Test-Path -LiteralPath $folder) -and
        ((Get-Item -LiteralPath $folder).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected directory link: $folder"
    }
    if ((Test-Path -LiteralPath $target) -and
        ((Get-Item -LiteralPath $target).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected DLL link: $target"
    }
    if ($remove -and !$existing) { return }
    $copied = $false
    if (!$remove) {
        [IO.Directory]::CreateDirectory($folder) | Out-Null
        if (Test-Path -LiteralPath $target) {
            if ((Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
                throw 'An older Fluent TSF DLL is present. Uninstall it and sign out before updating.'
            }
        } else {
            [IO.File]::Copy($source, $target, $false)
            $copied = $true
        }
    }
    $arguments = if ($remove) { '/u /s' } else { '/s' }
    $reg = Start-Process -FilePath "$env:SystemRoot\System32\regsvr32.exe" -WindowStyle Hidden -Wait -PassThru -ArgumentList "$arguments ""$target"""
    if ($reg.ExitCode -ne 0) {
        if ($copied -and !(Get-Registration 'HKEY_LOCAL_MACHINE')) { [IO.File]::Delete($target) }
        throw "regsvr32 failed: $($reg.ExitCode)"
    }
    if ($remove) {
        if (Get-Registration 'HKEY_LOCAL_MACHINE') { throw 'Fluent is still registered.' }
        try { [IO.File]::Delete($target) }
        catch { Write-Warning "DLL in use. Sign out before deleting $target." }
    } elseif ((Get-Registration 'HKEY_LOCAL_MACHINE') -ne $target) {
        throw 'TSF registration could not be verified.'
    }
}

function Invoke-AdminStep([string]$mode) {
    $arguments = "-NoProfile -ExecutionPolicy Bypass -File ""$PSCommandPath"" -Action $mode"
    $process = Start-Process -FilePath "$PSHOME\powershell.exe" -Verb RunAs -WindowStyle Hidden -Wait -PassThru -ArgumentList $arguments
    if ($process.ExitCode -ne 0) { throw "TSF $mode failed ($($process.ExitCode)). Check administrator access and any older installation." }
}

function Get-FluentProcess {
    $session = [Diagnostics.Process]::GetCurrentProcess().SessionId
    Get-Process -Name 'weasel-fluent-cpp-qt' -ErrorAction SilentlyContinue |
        Where-Object { $_.SessionId -eq $session }
}

function Stop-Fluent {
    $running = @(Get-FluentProcess)
    if (!$running.Count) { return }
    if ($running.Count -ne 1 -or $running[0].Path -ne $exe) {
        throw 'Quit the other Fluent instance from its tray menu first.'
    }
    $control = Start-Process -FilePath $exe -WindowStyle Hidden -ArgumentList '--stop' -PassThru -Wait
    if ($control.ExitCode -ne 0 -or !$running[0].WaitForExit(15000)) {
        throw 'Could not shut down Fluent cleanly. Use Exit from the tray menu.'
    }
}

function Start-Fluent {
    $log = Join-Path ([IO.Path]::GetTempPath()) ("WeaselFluent-" + [guid]::NewGuid().ToString('N') + '.log')
    $env:QT_FORCE_STDERR_LOGGING = '1'
    $process = Start-Process -FilePath $exe -WorkingDirectory $PSScriptRoot -WindowStyle Hidden -PassThru -RedirectStandardError $log
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt 180) {
        if ($process.WaitForExit(200)) {
            throw "Fluent exited ($($process.ExitCode)). 4: Weasel still busy, 5: Rime data, 8: IPC, 9: TSF activation. Startup log: $log"
        }
        try {
            $ready = [Threading.EventWaitHandle]::OpenExisting("Local\WeaselFluent.Ready.$($process.Id)")
            try { if ($ready.WaitOne(0) -and !$process.HasExited) { return } }
            finally { $ready.Dispose() }
        } catch [Threading.WaitHandleCannotBeOpenedException] { }
    }
    Stop-Fluent
    throw 'Fluent startup timed out.'
}

function Install-Fluent {
    Test-Bundle
    if (@(Get-FluentProcess).Count) { throw 'Fluent is already running. Exit it first.' }
    if (Get-Registration 'HKEY_CURRENT_USER') {
        throw 'A legacy per-user Fluent registration exists. Resolve that conflict before installing.'
    }
    $existing = Get-Registration 'HKEY_LOCAL_MACHINE'
    if ($existing -and ($existing -ne $target -or !(Test-Path -LiteralPath $target) -or
        (Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $target).Hash)) {
        throw 'A different Fluent version is registered. Uninstall it before updating.'
    }
    if (!$existing) {
        Write-Host 'Registering the Fluent TSF component in Program Files. Approve the UAC prompt.'
        Invoke-AdminStep 'Register'
    }
    Write-Host 'Loading your Rime profile. The first deployment may take a few minutes.'
    try { Start-Fluent }
    catch {
        if (!$existing -and !@(Get-FluentProcess).Count) {
            Write-Warning $_.Exception.Message
            Invoke-AdminStep 'Unregister'
        }
        throw
    }
    Write-Host 'Fluent is ready. Use Win+Space to select Weasel Fluent.'
}

# Dot-sourcing exposes the functions for isolated tests only.
if ($MyInvocation.InvocationName -eq '.') { return }

try {
    if (![Environment]::Is64BitProcess) { throw 'Use 64-bit Windows PowerShell.' }
    switch ($Action) {
        'Check'      { Test-Bundle; Write-Host 'Bundle OK'; exit 0 }
        'Register'   { Invoke-Registration $false; exit 0 }
        'Unregister' { Invoke-Registration $true; exit 0 }
        'Stop'       { Stop-Fluent; exit 0 }
        'Settings'   {
            $control = Start-Process -FilePath $exe -WindowStyle Hidden -ArgumentList '--settings' -PassThru -Wait
            if ($control.ExitCode -ne 0) { throw 'Start Fluent with install_and_run.bat first.' }
            exit 0
        }
        'Uninstall'  {
            Stop-Fluent
            if (Get-Registration 'HKEY_LOCAL_MACHINE') { Invoke-AdminStep 'Unregister' }
            Write-Host 'Fluent unregistered. Your original Weasel and Rime data were kept.'
            exit 0
        }
    }
    Install-Fluent
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}

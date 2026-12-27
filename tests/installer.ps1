# Mock every boundary that could alter Windows or launch an IME.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\scripts\bundle\service.ps1')
function Get-Registration([string]$hive) {
    if ($scenario -eq 'conflict') { return 'D:\Other\weasel-fluent-tsf.dll' }
    if ($scenario -eq 'existing' -and $hive -eq 'HKEY_LOCAL_MACHINE') { return $target }
}
function Get-FluentProcess { if ($scenario -eq 'busy') { return 1 } }
function Invoke-AdminStep([string]$mode) {
    $calls.Add($mode)
    if ($scenario -eq 'denied') { throw 'UAC cancelled' }
}
function Start-Fluent {
    $calls.Add('Start')
    if ($scenario -in 'rollback','existing') { throw 'Failed to activate' }
}
function Test-Bundle {
    $calls.Add('Check')
    if ($scenario -eq 'missing') { throw 'No DLL' }
}
function Start-Process { throw 'Unexpected external process' }
$source = $target = $PSCommandPath
$cases = @{
    success  = 'Check Register Start'
    missing  = 'Check'
    conflict = 'Check'
    busy     = 'Check'
    denied   = 'Check Register'
    rollback = 'Check Register Start Unregister'
    existing = 'Check Start'
}
foreach ($scenario in $cases.Keys) {
    $calls = New-Object 'System.Collections.Generic.List[string]'
    $failure = $null
    try { Install-Fluent } catch { $failure = $_ }
    if (($calls -join ' ') -ne $cases[$scenario] -or [bool]$failure -eq ($scenario -eq 'success')) {
        throw "$scenario failed. Calls = $calls. Error = $failure"
    }
    Write-Host "PASS $scenario"
}

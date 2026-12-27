param([Parameter(Mandatory)][string]$BundleDir)
$ErrorActionPreference = 'Stop'
$script = Join-Path $BundleDir 'service.ps1'
if (!(Test-Path -LiteralPath $script -PathType Leaf)) { throw 'Pass the extracted v1.1+ bundle directory.' }
& $script -Action Uninstall
exit $LASTEXITCODE

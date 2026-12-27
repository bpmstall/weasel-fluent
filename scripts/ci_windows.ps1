# Windows CI only: fetch fixed tool versions and stock Rime resources, then test
# the same ZIP that will be uploaded. No installer or IME service is launched.
param(
    [Parameter(Mandatory = $true)]
    [string]$OutputDir
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
Set-StrictMode -Version Latest

if (!$env:GITHUB_ACTIONS -or !$env:RUNNER_TEMP -or !$env:VCToolsRedistDir) {
    throw 'Run CI in the GitHub Actions x64 Visual Studio developer environment.'
}
if (![Environment]::Is64BitProcess) { throw 'Expected a 64-bit PowerShell process.' }

$repo = Split-Path -Parent $PSScriptRoot
$work = Join-Path $env:RUNNER_TEMP ('weasel-ci-' + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($work) | Out-Null

function Invoke-Checked([string]$Executable, [string[]]$Arguments) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Executable failed with exit code $LASTEXITCODE" }
}

# GUI executables invoked directly from PowerShell may return before the
# process exits. Always wait, capture both streams, and check the real exit.
function Invoke-Verification([string]$Executable, [string]$ArgumentLine, [string]$WorkingDirectory) {
    $name = [IO.Path]::GetFileNameWithoutExtension($Executable)
    $stdout = Join-Path $work "$name.stdout.log"
    $stderr = Join-Path $work "$name.stderr.log"
    $started = Get-Date
    $process = Start-Process -FilePath $Executable -ArgumentList $ArgumentLine -WorkingDirectory $WorkingDirectory -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    Get-Content -LiteralPath $stdout,$stderr -Encoding UTF8
    if ($process.ExitCode -ne 0) {
        # Report relevant Windows application-crash diagnostics when available.
        $events = @(Get-WinEvent -FilterHashtable @{LogName='Application'; Id=1000,1001; StartTime=$started} -ErrorAction SilentlyContinue |
            Where-Object { $_.Message -like "*$name.exe*" } | Select-Object -First 2)
        foreach ($event in $events) { Write-Warning $event.Message }
        throw "$Executable failed with exit code $($process.ExitCode)"
    }
}

function Get-VerifiedAsset([string]$Url, [string]$Sha256, [string]$FileName) {
    $file = Join-Path $work $FileName
    Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $file
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $Sha256) {
        throw "SHA256 mismatch for $FileName"
    }
    return $file
}

function Test-X64Pe([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    $reader = [IO.BinaryReader]::new($stream)
    try {
        if ($reader.ReadUInt16() -ne 0x5A4D) { return $false }
        $stream.Position = 0x3C
        $stream.Position = $reader.ReadUInt32()
        return ($reader.ReadUInt32() -eq 0x4550 -and $reader.ReadUInt16() -eq 0x8664)
    } finally {
        $reader.Dispose()
    }
}

function Test-Utf8Manifest([string]$Path) {
    $mt = (Get-Command mt.exe -ErrorAction Stop).Source
    $name = [IO.Path]::GetFileName($Path)
    $outFile = Join-Path $work "$name.manifest.xml"
    Invoke-Checked $mt @('-nologo', "-inputresource:$Path;#1", "-out:$outFile")
    if (!(Test-Path -LiteralPath $outFile -PathType Leaf)) {
        throw "mt.exe did not extract an embedded manifest from $name."
    }
    [xml]$doc = Get-Content -LiteralPath $outFile -Raw -Encoding UTF8
    $ns = [Xml.XmlNamespaceManager]::new($doc.NameTable)
    $ns.AddNamespace('asm1', 'urn:schemas-microsoft-com:asm.v1')
    $ns.AddNamespace('asm3', 'urn:schemas-microsoft-com:asm.v3')
    $ns.AddNamespace('ws2019', 'http://schemas.microsoft.com/SMI/2019/WindowsSettings')
    $codePages = @($doc.SelectNodes('/asm1:assembly/asm3:application/asm3:windowsSettings/ws2019:activeCodePage', $ns))
    if ($codePages.Count -ne 1 -or $codePages[0].InnerText.Trim() -cne 'UTF-8') {
        throw "$name must embed exactly one activeCodePage=UTF-8 setting."
    }
    $execLevels = @($doc.SelectNodes('/asm1:assembly/asm3:trustInfo/asm3:security/asm3:requestedPrivileges/asm3:requestedExecutionLevel', $ns))
    if ($execLevels.Count -ne 1 -or
        $execLevels[0].GetAttribute('level') -cne 'asInvoker' -or
        $execLevels[0].GetAttribute('uiAccess') -cne 'false') {
        throw "$name must preserve requestedExecutionLevel level='asInvoker' uiAccess='false'."
    }
    Write-Host "PASS: $name embeds activeCodePage=UTF-8 and asInvoker/uiAccess=false"
}

function Test-NoActiveCodePageManifest([string]$Path) {
    if (!('WeaselManifestProbe' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class WeaselManifestProbe {
    const uint LOAD_LIBRARY_AS_DATAFILE = 0x00000002;
    const uint LOAD_LIBRARY_AS_IMAGE_RESOURCE = 0x00000020;
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr LoadLibraryExW(string path, IntPtr file, uint flags);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool FreeLibrary(IntPtr module);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr FindResourceW(IntPtr module, IntPtr name, IntPtr type);
    public static int[] FindManifestIds(string path) {
        IntPtr module = LoadLibraryExW(path, IntPtr.Zero, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (module == IntPtr.Zero) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        try {
            var found = new System.Collections.Generic.List<int>();
            foreach (int id in new[] { 1, 2, 3 }) {
                if (FindResourceW(module, new IntPtr(id), new IntPtr(24)) != IntPtr.Zero) found.Add(id);
            }
            return found.ToArray();
        } finally {
            FreeLibrary(module);
        }
    }
}
'@
    }
    $mt = (Get-Command mt.exe -ErrorAction Stop).Source
    $name = [IO.Path]::GetFileName($Path)
    foreach ($resourceId in [WeaselManifestProbe]::FindManifestIds($Path)) {
        if ($resourceId -eq 1) {
            throw "$name must not embed a process manifest (#1)."
        }
        $outFile = Join-Path $work "$name.$resourceId.manifest.xml"
        Invoke-Checked $mt @('-nologo', "-inputresource:$Path;#$resourceId", "-out:$outFile")
        [xml]$doc = Get-Content -LiteralPath $outFile -Raw -Encoding UTF8
        $nodes = @($doc.SelectNodes("//*[local-name()='activeCodePage']"))
        if ($nodes.Count -gt 0) {
            throw "$name must not declare activeCodePage in its embedded manifest (#$resourceId)."
        }
    }
    Write-Host "PASS: $name does not embed activeCodePage or a process manifest"
}

# xmake v3.0.1 from its official release, portable ZIP.
$xmakeZip = Get-VerifiedAsset -Url 'https://github.com/xmake-io/xmake/releases/download/v3.0.1/xmake-v3.0.1.win64.zip' -Sha256 'd0e407d90d8095fb478fbed1987280f273efcb3a7027021238b1241926a5996e' -FileName 'xmake.zip'
$xmakeRoot = Join-Path $work 'xmake'
Expand-Archive -LiteralPath $xmakeZip -DestinationPath $xmakeRoot
$xmakeBinaries = @(Get-ChildItem -LiteralPath $xmakeRoot -Recurse -File -Filter 'xmake.exe')
if ($xmakeBinaries.Count -ne 1) { throw 'Expected one xmake.exe in the portable x64 ZIP.' }
$xmake = $xmakeBinaries[0].FullName
Invoke-Checked $xmake @('--version')

# aqtinstall v3.3.0 standalone x64 executable (includes Python dependencies).
# Qt SDK version and architecture match the project documentation.
$aqt = Get-VerifiedAsset -Url 'https://github.com/miurahr/aqtinstall/releases/download/v3.3.0/aqt_x64.exe' -Sha256 '4f74d4c95c464d238d7e17ec2d9b7f22a7c333f0f5270a62584e2b47fc765150' -FileName 'aqt.exe'
$qtRoot = Join-Path $work 'Qt'
Invoke-Checked $aqt @('install-qt', 'windows', 'desktop', '6.8.2', 'win64_msvc2022_64', '--outputdir', $qtRoot)
$env:QTDIR = Join-Path $qtRoot '6.8.2\msvc2022_64'
if (!(Test-Path -LiteralPath (Join-Path $env:QTDIR 'bin\windeployqt.exe') -PathType Leaf)) {
    throw 'Missing expected Qt 6.8.2 MSVC x64 SDK.'
}

# Extract the upstream NSIS archive instead of executing its installer:
# this supplies only clean stock librime/data and never touches HKCU or TSF.
$weasel = Get-VerifiedAsset -Url 'https://github.com/rime/weasel/releases/download/0.17.4/weasel-0.17.4.0-installer.exe' -Sha256 'cf509534a8f5f8af9c98ed7cbb8f135439f145a8cbe7e50ede42bb5b5ab45c29' -FileName 'weasel-installer.exe'
$weaselRoot = Join-Path $work 'weasel'
$sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
# NSIS contains two entries named rime.dll: x64 first, then x86. Keep both;
# otherwise a default overwrite could leave the incompatible x86 DLL.
Invoke-Checked $sevenZip @('x', '-aou', "-o$weaselRoot", $weasel)
$stockRoots = @(Get-ChildItem -LiteralPath $weaselRoot -Recurse -File -Filter 'rime.dll' |
    Where-Object {
        (Test-Path -LiteralPath (Join-Path $_.DirectoryName 'data\default.yaml') -PathType Leaf) -and
        (Test-Path -LiteralPath (Join-Path $_.DirectoryName 'LICENSE.txt') -PathType Leaf) -and
        (Test-X64Pe $_.FullName)
    })
if ($stockRoots.Count -ne 1) {
    throw 'Expected a single x64 librime DLL beside stock data and license in the upstream installer.'
}
$rimeRoot = $stockRoots[0].DirectoryName

$originalPath = $env:PATH
$env:PATH = "$(Split-Path -Parent $xmake);$env:QTDIR\bin;$originalPath"
Push-Location $repo
try {
    Invoke-Checked $xmake @('f', '-p', 'windows', '-a', 'x64', '-m', 'release', "--qt=$env:QTDIR", '-y')
    Invoke-Checked $xmake @('build', '-a', '-j', '2')
    $buildDir = Join-Path $repo 'build\windows\x64\release'
    foreach ($name in 'weasel-fluent-cpp-qt.exe', 'weasel-fluent-tsf.dll', 'rime-integration.exe') {
        $file = Join-Path $buildDir $name
        if (!(Test-Path -LiteralPath $file -PathType Leaf) -or !(Test-X64Pe $file)) {
            throw "Missing x64 build target: $name"
        }
    }
    Invoke-Checked 'powershell.exe' @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests\installer.ps1')
    Invoke-Checked 'powershell.exe' @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'scripts\package_dist.ps1',
        '-BuildDir', $buildDir, '-RimeRoot', $rimeRoot, '-QtDir', $env:QTDIR, '-OutputDir', $OutputDir
    )
    $archives = @(Get-ChildItem -LiteralPath $OutputDir -File -Filter 'weasel-fluent-v*-windows-x64.zip')
    if ($archives.Count -ne 1) { throw 'Expected one packaged release ZIP.' }
    $archive = $archives[0].FullName

    # Verify the artifact, not the unbundled build. Drop the SDK from PATH so
    # deployment errors cannot be concealed by the development Qt installation.
    $env:PATH = $originalPath
    Remove-Item Env:QT_PLUGIN_PATH,Env:QT_QPA_PLATFORM_PLUGIN_PATH,Env:QML_IMPORT_PATH,Env:QML2_IMPORT_PATH -ErrorAction SilentlyContinue
    Invoke-Checked 'python.exe' @('tests\release.py', $archive)
    $bundle = Join-Path $work 'verification'
    Expand-Archive -LiteralPath $archive -DestinationPath $bundle
    # Run the integration executable beside the packaged DLLs, not from the
    # development build directory. Keep this test-only executable out of the ZIP.
    $integration = Join-Path $bundle 'rime-integration.exe'
    Copy-Item -LiteralPath (Join-Path $buildDir 'rime-integration.exe') -Destination $integration
    Test-Utf8Manifest (Join-Path $bundle 'weasel-fluent-cpp-qt.exe')
    Test-Utf8Manifest $integration
    Test-NoActiveCodePageManifest (Join-Path $bundle 'weasel-fluent-tsf.dll')

    # Only deployed DLLs and system DLLs are available to these test processes.
    $env:PATH = "$bundle;$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_FORCE_STDERR_LOGGING = '1'
    $env:TEMP = Join-Path $work 'test-temp'
    $env:TMP = $env:TEMP
    $env:APPDATA = Join-Path $work 'test-roaming'
    $env:LOCALAPPDATA = Join-Path $work 'test-local'
    foreach ($dir in $env:TEMP,$env:APPDATA,$env:LOCALAPPDATA) {
        [IO.Directory]::CreateDirectory($dir) | Out-Null
    }
    Invoke-Verification $integration ('"{0}"' -f $bundle) $bundle
    Invoke-Verification (Join-Path $bundle 'weasel-fluent-cpp-qt.exe') '--verify' $bundle
} finally {
    $env:PATH = $originalPath
    Pop-Location
}

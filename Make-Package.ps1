[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$StockExe,
    [Parameter(Mandatory)][string]$VrExe,
    [Parameter(Mandatory)][string]$XrSdk,
    [Parameter(Mandatory)][string]$SourceZip,
    [Parameter(Mandatory)][string]$OutputZip,
    [string]$RuntimeDir,
    [Parameter(Mandatory)][string]$XdeltaDir
)
$ErrorActionPreference = 'Stop'
function Hash([string]$file) { (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash }
$base = Get-Item -LiteralPath $StockExe
$target = Get-Item -LiteralPath $VrExe
if ($base.Name -notin @('ng2.exe','ng2-avx2.exe')) { throw 'Select an original ng2.exe or ng2-avx2.exe.' }
if ((Hash $base.FullName) -eq (Hash $target.FullName)) { throw 'The VR executable is identical to the stock executable.' }
if (Test-Path -LiteralPath $OutputZip) { throw "Output already exists: $OutputZip" }
$staging = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ("ng2-release-" + [guid]::NewGuid().ToString('N')))
try {
    $folder = (New-Item -ItemType Directory -Path (Join-Path $staging.FullName 'NG2-VR')).FullName
    foreach ($name in 'Play-VR.cmd','Play-VR.ps1','graphics-defaults.toml') {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $folder
    }
    foreach ($textFile in 'README.txt','VR-settings.default.ini') {
        [IO.File]::WriteAllText((Join-Path $folder $textFile),
            [IO.File]::ReadAllText((Join-Path $PSScriptRoot $textFile)), [Text.UTF8Encoding]::new($true))
    }
    [IO.File]::WriteAllText((Join-Path $folder 'portable.txt'), '')
    $delta = Join-Path $folder 'ng2-vr.delta'
    $decoder = Get-Item -LiteralPath (Join-Path $XdeltaDir 'xdelta3-3.1.0-x86_64.exe')
    $decoderSource = Get-Item -LiteralPath (Join-Path $XdeltaDir 'xdelta-3.1.0-source.tar.gz')
    if ((Hash $decoder.FullName) -ne '6855C01CF4A1662BA421E6F95370CF9AFA2B3AB6C148473C63EFE60D634DFB9A' -or
        (Hash $decoderSource.FullName) -ne '40188AC0AE07D682B102C665A9C4D37CEA414393EEEAF9A1D36209E87722D032') {
        throw 'The xdelta3 redistribution must match the pinned upstream release and source archive.'
    }
    Copy-Item -LiteralPath $decoder.FullName -Destination (Join-Path $folder 'xdelta3.exe')
    Copy-Item -LiteralPath $decoderSource.FullName -Destination $folder
    $stockCopy = Join-Path $staging.FullName 'stock.exe'
    $targetCopy = Join-Path $staging.FullName 'target.exe'
    Copy-Item -LiteralPath $base.FullName -Destination $stockCopy
    Copy-Item -LiteralPath $target.FullName -Destination $targetCopy
    Push-Location -LiteralPath $staging.FullName
    try {
        & $decoder.FullName -3 -e -s stock.exe target.exe 'NG2-VR\ng2-vr.delta'
        if ($LASTEXITCODE -ne 0) { throw "xdelta3 encoding failed with exit code $LASTEXITCODE." }
    } finally { Pop-Location }
    Remove-Item -LiteralPath $stockCopy,$targetCopy
    Copy-Item -LiteralPath (Join-Path $XrSdk 'x64/bin/openxr_loader.dll') -Destination $folder
    Copy-Item -LiteralPath (Join-Path $XrSdk 'share/doc/openxr/LICENSE') -Destination (Join-Path $folder 'OPENXR-LICENSE.txt')
    Copy-Item -LiteralPath $SourceZip -Destination (Join-Path $folder 'source.zip')
    # Only copy runtime files that differ from the stock release. No recursive
    # copies from the game, build or SDK directories are used.
    $names = 'rexruntime.dll','SDL3.dll','avcodec-63.dll','avformat-63.dll','avutil-61.dll',
             'swresample-7.dll','swscale-10.dll','msvcp140.dll','msvcp140_1.dll',
             'msvcp140_2.dll','msvcp140_atomic_wait.dll','vcruntime140.dll','vcruntime140_1.dll'
    if ($RuntimeDir) {
        foreach ($name in $names) {
            $candidate = Join-Path $RuntimeDir $name
            $stock = Join-Path $base.Directory.FullName $name
            if ((Test-Path -LiteralPath $candidate) -and (!(Test-Path -LiteralPath $stock) -or (Hash $stock) -ne (Hash $candidate))) {
                Copy-Item -LiteralPath $candidate -Destination $folder
            }
        }
    }
    $libraries = [ordered]@{}
    foreach ($dll in (Get-ChildItem -LiteralPath $folder -Filter '*.dll' -File)) { $libraries[$dll.Name] = Hash $dll.FullName }
    $knownBuilds = @('E0BB0A3C0B894D88C3F14D9A1B9AAA660BFF0AD9CF814DB5C73E5B5D1C9EF6A2',
                     'F5E26B35BFA574A89816C383D3388D5467FE4E983FB9EB1CEFD6905428E7247C',
                     'DD3846FAAFA822713EF96662F15BD1838F8E541A5D5986E658A20456C994CB42')
    $manifest = [ordered]@{schema=2; base=$base.Name; baseHash=Hash $base.FullName; targetHash=Hash $target.FullName; deltaHash=Hash $delta; libraries=$libraries; upgradeFrom=$knownBuilds}
    $manifest | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $folder 'manifest.json') -Encoding ASCII
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputZip)
    [IO.Compression.ZipFile]::CreateFromDirectory($staging.FullName, $zip)
    Write-Output "$zip ($((Get-Item -LiteralPath $zip).Length) bytes), SHA256 $(Hash $zip)"
} finally {
    $resolved = (Resolve-Path -LiteralPath $staging.FullName).Path
    $tempBase = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
    if ((Split-Path $resolved -Parent) -eq $tempBase -and (Split-Path $resolved -Leaf) -match '^ng2-release-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

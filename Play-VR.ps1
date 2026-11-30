[CmdletBinding()]
param([switch]$InstallOnly)
$ErrorActionPreference = 'Stop'

function Hash([string]$file) { (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash }

function Read-VrSettings([string]$path) {
    $culture = [Globalization.CultureInfo]::InvariantCulture
    $limits = @{
        render_scale = @(0.25, 1.5)
        menu_width_degrees = @(30, 75)
    }
    $values = @{}
    foreach ($raw in [IO.File]::ReadAllLines($path)) {
        $line = ($raw -split '[#;]', 2)[0].Trim()
        if (!$line -or $line -eq '[VR]') { continue }
        $parts = $line -split '=', 2
        $key = $parts[0].Trim()
        if (!$limits.ContainsKey($key)) {
            throw "Unknown VR setting '$key' in $path. Supported keys: render_scale and menu_width_degrees."
        }
        $min, $max = $limits[$key]
        $hint = "Set $key in $path to a number from $min to $max using a decimal point."
        if ($values.ContainsKey($key)) { throw "Duplicate $key. $hint" }
        if ($parts.Length -ne 2 -or $parts[1].Trim() -notmatch '^(\d+(?:\.\d*)?|\.\d+)$') { throw $hint }
        $value = [decimal]0
        if (![decimal]::TryParse($parts[1].Trim(), [Globalization.NumberStyles]::AllowDecimalPoint, $culture, [ref]$value) -or
            $value -lt $min -or $value -gt $max) { throw $hint }
        $values[$key] = $value.ToString('G29', $culture)
    }
    if (!$values.ContainsKey('render_scale')) { throw "Missing render_scale in $path. Set render_scale to a number from 0.25 to 1.5." }
    if (!$values.ContainsKey('menu_width_degrees')) { $values.menu_width_degrees = '48' }
    return $values
}

$game = Split-Path $PSScriptRoot -Parent
$manifest = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'manifest.json') | ConvertFrom-Json
if ($manifest.schema -ne 2 -or $manifest.base -notin @('ng2.exe', 'ng2-avx2.exe')) {
    throw 'Unsupported package manifest.'
}
$base = Join-Path $game $manifest.base
if (!(Test-Path -LiteralPath $base -PathType Leaf)) {
    throw "Extract the NG2-VR folder next to your existing $($manifest.base), then launch again."
}
if ((Hash $base) -ne $manifest.baseHash) {
    throw "This package requires the matching v0.7.1 release. Expected SHA256 for $($manifest.base): $($manifest.baseHash)"
}
$exe = Join-Path $PSScriptRoot 'ng2-vr.exe'
$installedHash = if (Test-Path -LiteralPath $exe) { Hash $exe }
if ($installedHash -ne $manifest.targetHash) {
    if ($installedHash -and $installedHash -notin $manifest.upgradeFrom) {
        throw 'An existing NG2-VR/ng2-vr.exe has a different hash. Close the game and extract this release in a fresh folder.'
    }
    $delta = Join-Path $PSScriptRoot 'ng2-vr.delta'
    if ((Hash $delta) -ne $manifest.deltaHash) { throw 'Patch is damaged. Extract a fresh copy of the ZIP.' }
    $tmp = Join-Path $PSScriptRoot ("ng2-vr-" + [guid]::NewGuid().ToString('N') + '.tmp')
    try {
        $decoder = Join-Path $PSScriptRoot 'xdelta3.exe'
        if ((Hash $decoder) -ne '6855C01CF4A1662BA421E6F95370CF9AFA2B3AB6C148473C63EFE60D634DFB9A') {
            throw 'Patch decoder failed verification.'
        }
        # xdelta3 v3.1.0 accepts narrow command-line paths. Windows supplies
        # its working directory in Unicode; use only ASCII relative arguments.
        Push-Location -LiteralPath $PSScriptRoot
        try {
            & $decoder -d -s ("..\" + $manifest.base) 'ng2-vr.delta' ([IO.Path]::GetFileName($tmp))
            if ($LASTEXITCODE -ne 0) { throw "xdelta3 decoding failed with exit code $LASTEXITCODE." }
        } finally { Pop-Location }
        if ((Hash $tmp) -ne $manifest.targetHash) { throw 'Patched executable failed SHA256 verification.' }
        if ($installedHash) {
            $previous = "$tmp.previous"
            [IO.File]::Replace($tmp, $exe, $previous)
            [IO.File]::Delete($previous)
        } else {
            [IO.File]::Move($tmp, $exe)
        }
    } finally {
        if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force }
    }
}
foreach ($file in $manifest.libraries.PSObject.Properties) {
    if ($file.Name -notmatch '^[\w.-]+\.dll$' -or (Hash (Join-Path $PSScriptRoot $file.Name)) -ne $file.Value) {
        throw "Could not verify bundled library $($file.Name). Extract the ZIP again."
    }
}
$settings = Join-Path $PSScriptRoot 'VR-settings.ini'
if (!(Test-Path -LiteralPath $settings)) {
    try {
        [IO.File]::Copy((Join-Path $PSScriptRoot 'VR-settings.default.ini'), $settings, $false)
    } catch [IO.IOException] {
        if (!(Test-Path -LiteralPath $settings -PathType Leaf)) { throw }
    }
}
$vrSettings = Read-VrSettings $settings
$env:NG2_VR_SCALE = $vrSettings.render_scale
$env:NG2_VR_MENU_WIDTH = $vrSettings.menu_width_degrees
if ($InstallOnly) {
    Write-Host "VR executable and libraries verified. Per-eye render_scale = $env:NG2_VR_SCALE, menu_width_degrees = $env:NG2_VR_MENU_WIDTH"
    return
}

$originalData = if (Test-Path -LiteralPath (Join-Path $game 'portable.txt')) {
    Join-Path $game 'userdata'
} else {
    Join-Path $env:LOCALAPPDATA 'NinjaGaiden2'
}
$data = Join-Path $originalData 'game'
$remembered = Join-Path $originalData 'game_dir.txt'
if (Test-Path -LiteralPath $remembered) {
    $rememberedPath = [IO.File]::ReadAllText($remembered).Trim()
    if ($rememberedPath -and (Test-Path -LiteralPath (Join-Path $rememberedPath 'default.xex'))) {
        $data = $rememberedPath
    }
}
if (!(Test-Path -LiteralPath (Join-Path $data 'default.xex')) -or
    !(Test-Path -LiteralPath (Join-Path $data 'default.xexp'))) {
    throw 'Start the stock game and complete its game data and World TU3 setup first.'
}
# Portable mode keeps the VR configuration and saves inside the package.
$env:NG2_NO_AVX2 = '1'
$env:NG2_VR = '1'
if (!$env:NG2_VR_MOTION) { $env:NG2_VR_MOTION = '1' }
$env:NG2_INTERP = '0'
$profileDir = [IO.Directory]::CreateDirectory((Join-Path $PSScriptRoot 'userdata')).FullName
$profilePath = Join-Path $profileDir 'ng2.toml'
if (!(Test-Path -LiteralPath $profilePath)) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'graphics-defaults.toml') -Destination $profilePath
}
Remove-Item Env:NG2_CONFIG -ErrorAction SilentlyContinue  # Use the native Unicode portable path.
$stockSeed = Join-Path $game 'ng2-pipelines-seed.bin'
$vrSeed = Join-Path $PSScriptRoot 'ng2-pipelines-seed.bin'
if ((Test-Path -LiteralPath $stockSeed) -and !(Test-Path -LiteralPath $vrSeed)) {
    Copy-Item -LiteralPath $stockSeed -Destination $vrSeed
}
$env:PATH = "$game;$env:PATH"
Push-Location -LiteralPath $PSScriptRoot
try {
    & $exe "--game_data_root=$data" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "VR process exited with code $LASTEXITCODE. See userdata/ng2.log." }
} finally { Pop-Location }

# Run with Windows PowerShell 5.1 from a source kit. Only the fixture below is touched.
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$scratch = Join-Path $root ('ng2-vr-settings-' + [guid]::NewGuid().ToString('N'))
$install = [IO.Directory]::CreateDirectory((Join-Path $scratch 'NG2-VR')).FullName
$launcher = Join-Path $install 'Play-VR.ps1'
$settings = Join-Path $install 'VR-settings.ini'
$thread = [Threading.Thread]::CurrentThread
$originalCulture = $thread.CurrentCulture
$originalScale = $env:NG2_VR_SCALE
$originalMenu = $env:NG2_VR_MENU_WIDTH
try {
    # Matching hashes exercise the real verified-install entry point with tiny fixture files.
    $base = Join-Path $scratch 'ng2-avx2.exe'
    $exe = Join-Path $install 'ng2-vr.exe'
    [IO.File]::WriteAllText($base, 'stock fixture')
    [IO.File]::WriteAllText($exe, 'VR fixture')
    @{schema=2; base='ng2-avx2.exe'; baseHash=(Get-FileHash -LiteralPath $base).Hash;
      targetHash=(Get-FileHash -LiteralPath $exe).Hash; libraries=@{}} | ConvertTo-Json |
        Set-Content -LiteralPath (Join-Path $install 'manifest.json') -Encoding Ascii
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Play-VR.ps1') -Destination $launcher
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'VR-settings.default.ini') -Destination $install
    $thread.CurrentCulture = [Globalization.CultureInfo]::GetCultureInfo('de-DE')
    $env:NG2_VR_MENU_WIDTH = '75'
    & $launcher -InstallOnly
    if ($env:NG2_VR_SCALE -ne '1' -or $env:NG2_VR_MENU_WIDTH -ne '48') { throw 'Fresh-install defaults failed.' }
    foreach ($case in @(
        @{line=''; expected='48'},
        @{line='menu_width_degrees = 40'; expected='40'},
        @{line='menu_width_degrees = 30'; expected='30'},
        @{line=' MENU_WIDTH_DEGREES = 55.500 ; comment '; expected='55.5'},
        @{line='menu_width_degrees = 75'; expected='75'}
    )) {
        [IO.File]::WriteAllText($settings, "[VR]`r`nrender_scale = .5`r`n$($case.line)`r`n")
        $before = (Get-FileHash -LiteralPath $settings).Hash
        & $launcher -InstallOnly
        if ($env:NG2_VR_SCALE -ne '0.5' -or $env:NG2_VR_MENU_WIDTH -ne $case.expected -or
            (Get-FileHash -LiteralPath $settings).Hash -ne $before) { throw "Failed to preserve $($case.line)" }
    }
    foreach ($case in @(
        @{body="render_scale = 1`nmenu_width_degrees = 29.9"; key='menu_width_degrees'},
        @{body="render_scale = 1`nmenu_width_degrees = 75.1"; key='menu_width_degrees'},
        @{body="render_scale = 1`nmenu_width_degrees = 40,5"; key='menu_width_degrees'},
        @{body="render_scale = 1`nmenu_width_degrees ="; key='menu_width_degrees'},
        @{body="render_scale = 1`nmenu_width_degrees = 40`nmenu_width_degrees = 42"; key='menu_width_degrees'},
        @{body='menu_width_degrees = 48'; key='render_scale'},
        @{body='render_scale = 1.51'; key='render_scale'},
        @{body='render_scale = 1e0'; key='render_scale'},
        @{body="render_scale = 1`nrender_scale = 0.5"; key='render_scale'}
    )) {
        [IO.File]::WriteAllText($settings, "[VR]`r`n$($case.body)`r`n")
        $problem = ''
        try { & $launcher -InstallOnly } catch { $problem = $_.Exception.Message }
        if (!$problem.Contains($case.key)) { throw "Invalid value did not identify $($case.key) in '$($case.body)'." }
    }
    Write-Host 'Verified fresh, legacy, and edited settings, both limits, invariant decimals, and rejection of invalid input.'
} finally {
    $thread.CurrentCulture = $originalCulture
    $env:NG2_VR_SCALE = $originalScale
    $env:NG2_VR_MENU_WIDTH = $originalMenu
    $resolved = (Resolve-Path -LiteralPath $scratch).Path
    if ((Split-Path $resolved -Parent) -eq $root.TrimEnd('\') -and
        (Split-Path $resolved -Leaf) -match '^ng2-vr-settings-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

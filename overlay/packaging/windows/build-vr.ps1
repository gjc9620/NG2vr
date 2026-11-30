<#
Build the x86-64-v3 OpenXR executable on a Windows x64 developer command prompt.
Requires Clang 22 (clang and clang++), Ninja, CMake 3.25+, the MSVC x64 toolchain and
Windows SDK. Clone with --recursive. Supply FFmpeg's unpacked Windows shared development
build (the version pinned by build.sh) and an OpenXR SDK with its x64 loader import library.
game_files/default.xex and game_files/default.xexp must come from the player's World/TU3 copy.
#>
param(
    [Parameter(Mandatory)][string]$FFmpegRoot,
    [Parameter(Mandatory)][string]$OpenXRRoot,
    [ValidateRange(1, 128)][int]$Jobs = [Math]::Max(1, [Environment]::ProcessorCount - 2)
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$ffmpeg = (Resolve-Path $FFmpegRoot).Path
$xr = (Resolve-Path $OpenXRRoot).Path
$sdk = "$root/out/sdk-install"
function Invoke-CMake([string[]]$Arguments) {
    & cmake @Arguments
    if ($LASTEXITCODE -ne 0) { throw "CMake failed with exit code $LASTEXITCODE" }
}
foreach ($tool in 'clang', 'clang++', 'ninja', 'cmake', 'rc') {
    Get-Command $tool -ErrorAction Stop | Out-Null
}
foreach ($inputFile in 'default.xex', 'default.xexp') {
    if (!(Test-Path -LiteralPath "$root/game_files/$inputFile" -PathType Leaf)) {
        throw "Missing game_files/$inputFile"
    }
}
$common = @('-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
    '-DCMAKE_C_COMPILER=clang', '-DCMAKE_CXX_COMPILER=clang++')
$oldPath = $env:PATH
try {
    Invoke-CMake (@('-S', "$root/thirdparty/rexglue-sdk", '-B', "$root/out/sdk") + $common +
        @("-DCMAKE_INSTALL_PREFIX=$sdk", '-DCMAKE_CXX_STANDARD=23', '-DREXGLUE_USE_VULKAN=ON',
          '-DREXGLUE_USE_D3D12=OFF', '-DREXGLUE_ENABLE_TRACY=OFF',
          '-DCMAKE_C_FLAGS=-march=x86-64-v2', '-DCMAKE_CXX_FLAGS=-march=x86-64-v2'))
    Invoke-CMake @('--build', "$root/out/sdk", '--parallel', "$Jobs", '--target', 'install')
    $env:PATH = "$sdk/bin;$oldPath"
    Invoke-CMake (@('-S', $root, '-B', "$root/out/game") + $common +
        @("-DCMAKE_PREFIX_PATH=$sdk", "-DNG2_FFMPEG_DIR=$ffmpeg", "-DNG2_OPENXR_ROOT=$xr",
          '-DNG2_VERSION_SUFFIX=-vr', '-DREXGLUE_RECOMP_DEBUG_INFO=none',
          '-DCMAKE_C_FLAGS=-march=x86-64-v3', '-DCMAKE_CXX_FLAGS=-march=x86-64-v3'))
    Invoke-CMake @('--build', "$root/out/game", '--parallel', "$Jobs", '--target', 'ng2')
} finally {
    $env:PATH = $oldPath
}

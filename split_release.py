"""Split a finished release ZIP into 9 MiB attachments and a Windows recovery helper."""
import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


def split(release, output):
    output.mkdir(parents=True, exist_ok=False)
    parts = []
    complete = hashlib.sha256()
    with release.open("rb") as stream:
        while chunk := stream.read(9 * 1024 * 1024):
            filename = f"NG2-VR.zip.{len(parts) + 1:03d}"
            (output / filename).write_bytes(chunk)
            complete.update(chunk)
            parts.append({"name": filename, "size": len(chunk), "sha256": hashlib.sha256(chunk).hexdigest()})
    with ZipFile(output / "NG2-VR-Installer.zip", "x", ZIP_DEFLATED) as boot:
        boot.writestr("parts.json", json.dumps({"parts": parts, "sha256": complete.hexdigest()}))
        boot.writestr("Join-VR.cmd",
                      '@echo off\r\nsetlocal\r\nset "PSModulePath=%SystemRoot%\\System32\\WindowsPowerShell\\v1.0\\Modules"\r\n'
                      '"%SystemRoot%\\System32\\WindowsPowerShell\\v1.0\\powershell.exe" '
                      '-NoProfile -ExecutionPolicy Bypass -File "%~dp0Join-VR.ps1"\r\npause\r\n')
        boot.writestr("Join-VR.ps1", r"""
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$spec = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'parts.json') | ConvertFrom-Json
$dir = $PSScriptRoot
if (!(Test-Path -LiteralPath (Join-Path $dir $spec.parts[0].name))) { $dir = Split-Path $dir -Parent }
$destination = Join-Path $dir 'NG2-VR'
$temp = Join-Path $dir ('ng2-' + [guid]::NewGuid().ToString('N') + '.zip')
$stage = Join-Path $dir ('ng2-stage-' + [guid]::NewGuid().ToString('N'))
try {
    $stream = [IO.File]::Open($temp, [IO.FileMode]::CreateNew)
    try {
        foreach ($part in $spec.parts) {
            $path = Join-Path $dir $part.name
            if (!(Test-Path -LiteralPath $path)) { throw "Missing $($part.name). Place all parts in the same folder." }
            if ((Get-Item -LiteralPath $path).Length -ne $part.size -or
                (Get-FileHash -LiteralPath $path).Hash -ne $part.sha256) { throw "Damaged part: $($part.name)" }
            $fragment = [IO.File]::OpenRead($path)
            try { $fragment.CopyTo($stream) } finally { $fragment.Dispose() }
        }
    } finally { $stream.Dispose() }
    if ((Get-FileHash -LiteralPath $temp).Hash -ne $spec.sha256) { throw 'Assembled archive failed SHA256 verification.' }
    if (Test-Path -LiteralPath $destination) {
        $update = Join-Path $dir ("NG2-VR-update-" + $spec.sha256.Substring(0, 12) + '.zip')
        if (Test-Path -LiteralPath $update) {
            if ((Get-FileHash -LiteralPath $update).Hash -ne $spec.sha256) {
                throw "Another file exists at $update. Rename that file and retry."
            }
        } else {
            [IO.File]::Move($temp, $update)
        }
        Write-Host "For your existing install, extract $update beside ng2.exe, replace package files, then run Play-VR.cmd."
        return
    }
    [IO.Compression.ZipFile]::ExtractToDirectory($temp, $stage)
    [IO.Directory]::Move((Join-Path $stage 'NG2-VR'), $destination)
    Write-Host "Verified and extracted: $destination"
    Write-Host 'Place NG2-VR beside ng2.exe, then double-click Play-VR.cmd inside NG2-VR.'
} finally {
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
    if (Test-Path -LiteralPath $stage) {
        $resolved = (Resolve-Path -LiteralPath $stage).Path
        if ((Split-Path $resolved -Parent) -eq $dir -and (Split-Path $resolved -Leaf) -match '^ng2-stage-[0-9a-f]{32}$') {
            Remove-Item -LiteralPath $resolved -Recurse -Force
        }
    }
}
""".lstrip())
    print(f"{len(parts)} parts, original SHA256 {complete.hexdigest()}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    split(args.release, args.output)

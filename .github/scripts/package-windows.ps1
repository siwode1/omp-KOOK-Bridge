param(
  [Parameter(Mandatory = $true)][string]$Preset,
  [Parameter(Mandatory = $true)][string]$Arch,
  [Parameter(Mandatory = $true)][string]$Version
)

$ErrorActionPreference = 'Stop'
$Version = $Version -replace '^v', ''
$Repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Pkg = "kook-bridge-windows-$Arch-$Version"
$StageRoot = Join-Path $Repo 'artifacts\stage'
$Stage = Join-Path $StageRoot $Pkg
$OutDir = Join-Path $Repo 'artifacts'
$Zip = Join-Path $OutDir "$Pkg.zip"

Remove-Item -Recurse -Force $Stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$Stage\components", "$Stage\include", $OutDir | Out-Null

Copy-Item "$Repo\build\$Preset\Release\kook-bridge.dll" "$Stage\components\kook-bridge.dll"
Copy-Item "$Repo\build\$Preset\pawno\include\kook-bridge.inc" "$Stage\include\kook-bridge.inc"
Copy-Item -Path "$Repo\kook-command.inc", "$Repo\README.md", "$Repo\LICENSE" -Destination $Stage

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
if (Test-Path $Zip) { Remove-Item -Force $Zip }

$base = (Resolve-Path $StageRoot).Path
$zip = [System.IO.Compression.ZipFile]::Open($Zip, [System.IO.Compression.ZipArchiveMode]::Create)
try {
  Get-ChildItem $Stage -Recurse -File | ForEach-Object {
    $rel = $_.FullName.Substring($base.Length).TrimStart('\') -replace '\\', '/'
    $entry = $zip.CreateEntry($rel)
    $in = [System.IO.File]::OpenRead($_.FullName)
    $out = $entry.Open()
    $in.CopyTo($out)
    $out.Dispose()
    $in.Dispose()
  }
} finally {
  $zip.Dispose()
}

Write-Output "Created $Zip"

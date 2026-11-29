# Builds src\handmesh (CUE4Parse) into tools\handmesh, exports the Kerfur hand mesh to hand-mesh\kerfur_hands.glb,
# and zips the Blender add-on to hand-mesh\vr_hand_poses.zip. Output is game-derived: hand-mesh\ is gitignored.
param([string]$GameDir = 'F:\Games\Voices of the Void')
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$out = Join-Path $repo 'hand-mesh'
New-Item -ItemType Directory -Force $out | Out-Null
$zip = Join-Path $out 'vr_hand_poses.zip'
if (Test-Path $zip) { Remove-Item $zip -Force }
# Entries named with '/' by hand (Compress-Archive on Windows PowerShell 5 writes '\', which Blender's installer rejects).
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$src = Join-Path $repo 'src\blender-hand-poses\vr_hand_poses'
$z = [System.IO.Compression.ZipFile]::Open($zip, 'Create')
try {
    Get-ChildItem $src -File -Filter *.py | ForEach-Object {
        [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $_.FullName, "vr_hand_poses/$($_.Name)")
    }
} finally { $z.Dispose() }
Write-Host "add-on: $zip"
$bin = Join-Path $repo 'tools\handmesh'
& dotnet build (Join-Path $repo 'src\handmesh\handmesh.csproj') -c Release -o $bin --nologo -v q
if ($LASTEXITCODE -ne 0) { throw 'handmesh build failed' }
& dotnet (Join-Path $bin 'handmesh.dll') (Join-Path $GameDir 'VotV\Content\Paks') $out
if ($LASTEXITCODE -ne 0) { throw 'hand mesh export failed' }
# The flashlight the left hand holds, to size the grip (hand-mesh\flashlight.glb).
& dotnet (Join-Path $bin 'handmesh.dll') (Join-Path $GameDir 'VotV\Content\Paks') $out 'VotV/Content/meshes/flashlight/flashlight.flashlight' 'flashlight'
if ($LASTEXITCODE -ne 0) { Write-Warning 'flashlight export failed' }
Write-Host "In Blender: install vr_hand_poses.zip, then Sidebar (N) > VR Hands > Hand mesh = $(Join-Path $out 'kerfur_hands.glb')"

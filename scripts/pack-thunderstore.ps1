# Build the VotV VR loader (UE4SS C++ mod, src\votv_vr_loader) and pack the r2modman / Thunderstore package:
#   dist\thunderstore\VotV_VR\  and  dist\VotV_VR-<version>.zip  (import in r2modman: Settings > Import local mod)
# Package = loader + UEVR 1.05 backend + our UEVR profile (scripts, controls + pointer plugins, first-run config).
# Dev-only tools (marks plugin, calibration, .bat files) are never packed (release safety rules).
param([string]$Version = '0.1.0', [string]$Runtime = 'openxr', [int]$DelaySeconds = 15)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$src  = Join-Path $repo 'src\votv_vr_loader'
$out  = Join-Path $repo 'build\votv_vr_loader'
$uevr = Join-Path $repo 'tools\UEVR\1.05\UEVR'
$prof = Join-Path $repo 'profile\VotV-Win64-Shipping'

# 1. Build main.dll (MSVC Build Tools + Ninja, as build-pointer.ps1).
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC Build Tools not found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$ninja = (Get-Command ninja -ErrorAction SilentlyContinue).Source
if (-not $ninja) { $ninja = 'E:\Programs\Ninja\ninja.exe' }
New-Item -ItemType Directory -Force $out | Out-Null
cmd /c "`"$vcvars`" >nul && cmake -S `"$src`" -B `"$out`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM=`"$ninja`" >nul && cmake --build `"$out`""
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }
$dll = Join-Path $out 'main.dll'

# 2. Assemble the package.
$pkg = Join-Path $repo 'dist\thunderstore\VotV_VR'
if (Test-Path $pkg) { Get-ChildItem $pkg -Recurse -File | Remove-Item -Force; Get-ChildItem $pkg -Recurse -Directory | Sort-Object FullName -Descending | Remove-Item -Force }
$mod = Join-Path $pkg 'mod'
foreach ($d in 'dlls', 'UEVR', 'profile\plugins', 'profile\scripts', 'profile_seed') { New-Item -ItemType Directory -Force (Join-Path $mod $d) | Out-Null }
Copy-Item $dll (Join-Path $mod 'dlls\main.dll')
Set-Content (Join-Path $mod 'enabled.txt') '' -Encoding ascii
Set-Content (Join-Path $mod 'votv_vr.txt') -Encoding ascii -Value @(
    '# VotV VR loader settings (read at game start). enabled=0 turns VR off without uninstalling.',
    'enabled=1', "runtime=$Runtime", "delay_s=$DelaySeconds")
foreach ($f in 'UEVRBackend.dll', 'openxr_loader.dll', 'openvr_api.dll', 'DISCLAIMER.txt', 'revision.txt') { Copy-Item (Join-Path $uevr $f) (Join-Path $mod "UEVR\$f") }
foreach ($p in 'votv_controls', 'votv_pointer') {
    $pd = Join-Path $repo "build\$p\$p.dll"
    if (-not (Test-Path $pd)) { throw "missing $pd (build it first)" }
    Copy-Item $pd (Join-Path $mod "profile\plugins\$p.dll")
}
$ps = Join-Path $prof 'scripts'
$devOnly = '^(votv_controls_probe\.lua|votv_marks\.txt)$'   # debug tools: never in a player package
Get-ChildItem $ps -File -Recurse | Where-Object { $_.Name -notmatch $devOnly } | ForEach-Object {
    $rel = $_.FullName.Substring($ps.Length).TrimStart('\')
    $dst = Join-Path $mod "profile\scripts\$rel"
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    Copy-Item $_.FullName $dst
}
Copy-Item (Join-Path $prof 'config.txt') (Join-Path $mod 'profile_seed\config.txt')
Copy-Item (Join-Path $src 'icon.png') (Join-Path $pkg 'icon.png')
Copy-Item (Join-Path $repo 'LICENSE') (Join-Path $pkg 'LICENSE')
Set-Content (Join-Path $pkg 'README.md') -Encoding utf8 -Value @(
    '# VotV VR', '',
    'Play Voices of the Void in VR with motion controls, together with your other Thunderstore mods.',
    'Click Start modded in r2modman. VR starts about 15 seconds after the game window opens.', '',
    'Based on UEVR 1.05 by praydog (MIT). Source and credits: https://github.com/MasterRoshiHehe/Voices-of-the-Void-VR', '',
    'Settings: votv_vr.txt in this mod folder (enabled, runtime=openxr|openvr, delay_s). Log: votv_vr_loader.log.')
$manifest = [ordered]@{
    name = 'VotV_VR'; version_number = $Version
    website_url = 'https://github.com/MasterRoshiHehe/Voices-of-the-Void-VR'
    description = 'Voices of the Void in VR (UEVR based) with motion controls; works with other mods.'
    dependencies = @('Thunderstore-unreal_shimloader-1.1.7')
}
($manifest | ConvertTo-Json) | Set-Content (Join-Path $pkg 'manifest.json') -Encoding ascii

# 3. Zip (r2modman: Settings > Import local mod).
$zip = Join-Path $repo "dist\VotV_VR-$Version.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $pkg '*') -DestinationPath $zip
# 4. Dev deploy (no re-import ever): into every r2modman / Thunderstore Mod Manager VotV profile, put the loader in
#    shimloader\mod\<existing *VotV_VR* folder, else Local-VotV_VR> with dev_repo=<this repo>. The loader then takes
#    scripts, built plugins and UEVR live from this repo at each Start modded, so other builds need no deploy either.
function Get-ShimloaderProfileRoots([string]$win64) {
    # r2modman's data folder can be moved (Settings > Change data folder). The shimloader logs the --mod-dir it was
    # started with (Win64\shimloader-log.txt, first lines): <data>\VotV\profiles\<profile>\shimloader\mod.
    $log = Join-Path $win64 'shimloader-log.txt'
    if (-not (Test-Path $log)) { return @() }
    $m = Get-Content $log -TotalCount 20 | Select-String -Pattern '"--mod-dir", "([^"]+)"' | Select-Object -First 1
    if (-not $m) { return @() }
    $mod = $m.Matches[0].Groups[1].Value -replace '\\\\', '\'
    return @(Split-Path (Split-Path (Split-Path $mod)))   # ...\profiles
}
$roots = @((Join-Path $env:APPDATA 'r2modmanPlus-local\VotV\profiles'), (Join-Path $env:APPDATA 'Thunderstore Mod Manager\DataFolder\VotV\profiles')) + @(Get-ShimloaderProfileRoots 'F:\Games\Voices of the Void\VotV\Binaries\Win64') | Where-Object { $_ -and (Test-Path $_) } | Select-Object -Unique
$deployed = 0
foreach ($r in $roots) {
    foreach ($prof in Get-ChildItem $r -Directory) {
        $modRoot = Join-Path $prof.FullName 'shimloader\mod'
        New-Item -ItemType Directory -Force $modRoot | Out-Null
        $t = Get-ChildItem $modRoot -Directory | Where-Object { $_.Name -match 'VotV_VR' } | Select-Object -First 1
        $t = if ($t) { $t.FullName } else { Join-Path $modRoot 'Local-VotV_VR' }
        New-Item -ItemType Directory -Force (Join-Path $t 'dlls') | Out-Null
        try { Copy-Item $dll (Join-Path $t 'dlls\main.dll') -Force } catch { Write-Host "WARNING: $t\dlls\main.dll is in use (game running?): not updated"; continue }
        if (-not (Test-Path (Join-Path $t 'enabled.txt'))) { Set-Content (Join-Path $t 'enabled.txt') '' -Encoding ascii }
        $cfg = Join-Path $t 'votv_vr.txt'
        $lines = @(if (Test-Path $cfg) { Get-Content $cfg | Where-Object { $_ -notmatch '^\s*dev_repo\s*=' } } else { @('enabled=1', "runtime=$Runtime", "delay_s=$DelaySeconds") })
        Set-Content $cfg -Encoding ascii -Value (@($lines) + "dev_repo=$repo")
        Write-Host "deployed (dev): $t"
        $deployed++
    }
}
if (-not $deployed) { Write-Host 'dev deploy: no VotV profile found yet (make one in r2modman, then rerun this script)' }

Write-Host "packed: $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB), main.dll sha256 $((Get-FileHash $dll).Hash.Substring(0,12))"

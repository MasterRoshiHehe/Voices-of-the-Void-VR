# UE4SS / Thunderstore mods together with UEVR (dot-sourced by run-vr.ps1).
#
# How the two load (proven 2026-12-02, docs/UE4SS-MODS.md):
#  - UEVR: injected at runtime by UEVRInjector --attach; its files live in %APPDATA%\UnrealVRMod. Nothing in the game folder.
#  - UE4SS: Thunderstore "unreal shimloader" = dwmapi.dll proxy + ue4ss.dll + UE4SS-settings.ini in VotV\Binaries\Win64,
#    loaded at process start. r2modman keeps them in the profile root and copies them to Win64 on "Start modded"
#    (r2modmanPlus ModLinker.ts), then starts VotV.exe with --mod-dir/--pak-dir/--cfg-dir/--overlay-dir pointing at
#    <profile>\shimloader\{mod,pak,cfg,overlay} (ShimloaderGameInstructions.ts).
#  - No file-name clash: UEVR uses no proxy DLL. We do the same two steps r2modman does, so VR + mods start from one launcher.
#
# Profile choice: newest mods.yml among r2modman / Thunderstore Mod Manager VotV profiles (= the profile last edited).
# Override with run-vr.ps1 -ModProfile <name or full path>, or -ModProfile none for a run without mods.

$script:ModAdded = @()   # loader files this run copied into Win64 (removed again at the end)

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

function Find-ModProfile([string]$want, [string]$win64 = '') {
    if ($want -eq 'none') { return $null }
    if ($want -and (Test-Path (Join-Path $want 'shimloader'))) { return (Resolve-Path $want).Path }
    $roots = @(
        (Join-Path $env:APPDATA 'r2modmanPlus-local\VotV\profiles'),
        (Join-Path $env:APPDATA 'Thunderstore Mod Manager\DataFolder\VotV\profiles')
    ) + @(if ($win64) { Get-ShimloaderProfileRoots $win64 }) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -Unique
    $cands = foreach ($r in $roots) {
        Get-ChildItem $r -Directory -ErrorAction SilentlyContinue |
            Where-Object { Test-Path (Join-Path $_.FullName 'shimloader') } |
            Where-Object { -not $want -or $_.Name -eq $want }
    }
    if (-not $cands) { return $null }
    $best = $cands | Sort-Object {
        $y = Join-Path $_.FullName 'mods.yml'
        if (Test-Path $y) { (Get-Item $y).LastWriteTime } else { $_.LastWriteTime }
    } -Descending | Select-Object -First 1
    return $best.FullName
}

function Enable-ModProfile([string]$want, [string]$win64, [scriptblock]$log) {
    # Returns the extra game arguments (empty = no mods this run).
    $p = Find-ModProfile $want $win64
    if (-not $p) {
        & $log "mods: none loaded ($(if ($want -eq 'none') { '-ModProfile none' } elseif ($want) { "no VotV profile '$want' with shimloader" } else { 'no r2modman / Thunderstore Mod Manager VotV profile with shimloader' }))"
        return @()
    }
    & $log "mods: profile $p"
    # 1. Loader files into Win64, exactly as r2modman's Start modded does (only these three names).
    foreach ($n in @('dwmapi.dll', 'ue4ss.dll', 'UE4SS-settings.ini')) {
        $src = Get-ChildItem $p -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -ieq $n } | Select-Object -First 1
        if (-not $src) { & $log "mods: WARNING $n missing in the profile (install unreal_shimloader in r2modman); mods may not load"; continue }
        $dst = Get-ChildItem $win64 -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -ieq $n } | Select-Object -First 1
        $dstPath = if ($dst) { $dst.FullName } else { Join-Path $win64 $src.Name }
        if ($dst -and $dst.Length -eq $src.Length -and (Get-FileHash $dst.FullName).Hash -eq (Get-FileHash $src.FullName).Hash) { continue }
        if (-not $dst) { $script:ModAdded += $dstPath }
        Copy-Item $src.FullName $dstPath -Force
        & $log "mods: copied $n into the game's Win64 folder ($(if ($dst) { 'replaced a different copy' } else { 'new, removed after the run' }))"
    }
    # 2. Effective UE4SS settings that can matter next to UEVR (logged, not changed: no crash proven yet).
    $ini = Get-ChildItem $win64 -File | Where-Object { $_.Name -ieq 'UE4SS-settings.ini' } | Select-Object -First 1
    if ($ini) {
        $keys = 'GuiConsoleEnabled|GuiConsoleVisible|GraphicsAPI|bUseUObjectArrayCache|ConsoleEnabled|EnableHotReloadSystem'
        $vals = Select-String -Path $ini.FullName -Pattern "^\s*($keys)\s*=\s*(\S*)" | ForEach-Object { "$($_.Matches[0].Groups[1].Value)=$($_.Matches[0].Groups[2].Value)" }
        & $log "mods: UE4SS settings in effect: $($vals -join ', ')"
    }
    # 3. What will load.
    $sh = Join-Path $p 'shimloader'
    $lua = Get-ChildItem (Join-Path $sh 'mod') -Directory -ErrorAction SilentlyContinue | ForEach-Object Name
    $paks = Get-ChildItem (Join-Path $sh 'pak') -Recurse -File -Filter *.pak -ErrorAction SilentlyContinue | ForEach-Object Name
    & $log "mods: script mods: $(if ($lua) { $lua -join ', ' } else { 'none' }) | pak mods: $(if ($paks) { $paks -join ', ' } else { 'none' })"
    foreach ($d in 'mod', 'pak', 'cfg', 'overlay') { New-Item -ItemType Directory -Force (Join-Path $sh $d) | Out-Null }
    return @('--mod-dir', (Join-Path $sh 'mod'), '--pak-dir', (Join-Path $sh 'pak'), '--cfg-dir', (Join-Path $sh 'cfg'), '--overlay-dir', (Join-Path $sh 'overlay'))
}

function Complete-ModRun([string]$win64, [string]$runDir, [scriptblock]$log) {
    # UE4SS writes UE4SS.log next to ue4ss.dll: keep it with the run's logs.
    $ul = Get-ChildItem $win64 -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -ieq 'UE4SS.log' } | Select-Object -First 1
    if ($ul) { Copy-Item $ul.FullName (Join-Path $runDir 'UE4SS.log') -Force; & $log 'mods: UE4SS.log copied to the run folder' }
    foreach ($f in $script:ModAdded) {
        if (Test-Path $f) { Remove-Item $f -Force -ErrorAction SilentlyContinue; & $log "mods: removed $(Split-Path $f -Leaf) from Win64 (added by this run)" }
    }
}

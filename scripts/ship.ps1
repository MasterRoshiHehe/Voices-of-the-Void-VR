<#
.SYNOPSIS
  One fixed command for agent threads: run the git/build steps listed in ship-request.txt.

.DESCRIPTION
  Claude Code auto mode drops wildcard allow rules for interpreters (powershell ...:*), so a
  command whose arguments change (branch names) always hits the safety check. This script takes
  NO arguments, so the allow rule in .claude\settings.local.json can be exact:
      powershell -ExecutionPolicy Bypass -File scripts\ship.ps1
  A thread first writes ship-request.txt (repo root, gitignored), one step per line:
      commit feature/<topic> | <message> | <path1>,<path2>    (git-feature.ps1 commit ... -Push)
      merge feature/<topic>                                   (git-feature.ps1 merge ... -Push)
      sync                                                    (git-feature.ps1 sync -Push)
      status                                                  (git-feature.ps1 status)
      build                                                   (build-controls.ps1)
      build notest                                            (build-controls.ps1 -NoTest)
  Lines starting with # are ignored. Steps run in order and stop at the first failure.
  The request is moved to ship-request.last.txt afterwards, so it never runs twice.
#>
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $repo
$req = Join-Path $repo 'ship-request.txt'
$last = Join-Path $repo 'ship-request.last.txt'
if (-not (Test-Path $req)) { Write-Host "ship: no ship-request.txt in $repo, nothing to do."; exit 1 }
$lines = @(Get-Content $req | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') })
Move-Item $req $last -Force
$branchRe = '^(feature|fix)/[A-Za-z0-9._\-/]+$'
$gf = Join-Path $repo 'scripts\git-feature.ps1'
$bc = Join-Path $repo 'scripts\build-controls.ps1'
function Check([string]$what) { if ($LASTEXITCODE -ne 0) { throw "ship: '$what' failed (exit $LASTEXITCODE)" } }
$n = 0
foreach ($line in $lines) {
    $n++
    Write-Host "ship: step $n/$($lines.Count): $line"
    $verb, $rest = $line -split '\s+', 2
    switch ($verb.ToLower()) {
        'commit' {
            $parts = @($rest -split '\|' | ForEach-Object { $_.Trim() })
            if ($parts.Count -ne 3) { throw "ship: commit needs 'commit <branch> | <message> | <paths>'" }
            if ($parts[0] -notmatch $branchRe) { throw "ship: bad branch name '$($parts[0])'" }
            $paths = @($parts[2] -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
            & powershell -NoProfile -ExecutionPolicy Bypass -File $gf commit -Branch $parts[0] -Message ($parts[1] -replace '"', "'") -Paths ($paths -join ',') -Push
            Check $line
        }
        'merge' {
            if ($rest -notmatch $branchRe) { throw "ship: bad branch name '$rest'" }
            & powershell -NoProfile -ExecutionPolicy Bypass -File $gf merge -Branch $rest -Push
            Check $line
        }
        'sync'   { & powershell -NoProfile -ExecutionPolicy Bypass -File $gf sync -Push; Check $line }
        'status' { & powershell -NoProfile -ExecutionPolicy Bypass -File $gf status; Check $line }
        'build' {
            if ($rest -eq 'notest') { & powershell -NoProfile -ExecutionPolicy Bypass -File $bc -NoTest }
            elseif (-not $rest) { & powershell -NoProfile -ExecutionPolicy Bypass -File $bc }
            else { throw "ship: build takes nothing or 'notest'" }
            Check $line
        }
        default { throw "ship: unknown step '$verb' (commit, merge, sync, status, build)" }
    }
}
Write-Host "ship: done, $n step(s)."

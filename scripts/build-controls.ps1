# Build the VOTV controls UEVR plugin and its offline test (MSVC Build Tools + Ninja), run the test.
# Output: build\votv_controls\votv_controls.dll (run-vr.ps1 copies it into the UEVR profile's plugins folder).
param([switch]$NoTest)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$src = Join-Path $repo 'src\votv_controls'
$out = Join-Path $repo 'build\votv_controls'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC Build Tools not found' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$ninja = (Get-Command ninja -ErrorAction SilentlyContinue).Source
if (-not $ninja) { $ninja = 'E:\Programs\Ninja\ninja.exe' }
New-Item -ItemType Directory -Force $out | Out-Null
$cmd = "`"$vcvars`" >nul && cmake -S `"$src`" -B `"$out`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM=`"$ninja`" >nul && cmake --build `"$out`""
cmd /c $cmd
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }
Write-Host "built: $(Join-Path $out 'votv_controls.dll')"
if (-not $NoTest) {
    & (Join-Path $out 'mapper_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'mapper_test failed' }
    & (Join-Path $out 'settings_menu_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'settings_menu_test failed' }
    & (Join-Path $out 'typing_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'typing_test failed' }
    & (Join-Path $out 'terminals_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'terminals_test failed' }
    & (Join-Path $out 'head_pose_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'head_pose_test failed' }
    & (Join-Path $out 'claude_screen_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'claude_screen_test failed' }
    & (Join-Path $out 'grab_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'grab_test failed' }
    & (Join-Path $out 'notes_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'notes_test failed' }
    & (Join-Path $out 'lid_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'lid_test failed' }
    & (Join-Path $out 'slide_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'slide_test failed' }
    & (Join-Path $out 'switch_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'switch_test failed' }
    & (Join-Path $out 'climb_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'climb_test failed' }
    & (Join-Path $out 'bag_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'bag_test failed' }
    & (Join-Path $out 'world_ui_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'world_ui_test failed' }
    & (Join-Path $out 'view_overlay_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'view_overlay_test failed' }
    & (Join-Path $out 'physmod_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'physmod_test failed' }
    & (Join-Path $out 'groundwork_test.exe')
    if ($LASTEXITCODE -ne 0) { throw 'groundwork_test failed' }
}

# UE4SS / Thunderstore mods together with the VR mod

Updated 2026-12-02 (thread "Make UEVR mod work with UE4SS mods").

## How each side loads (facts)

| | UEVR (our VR mod) | UE4SS via Thunderstore "unreal shimloader" |
|---|---|---|
| How it gets in | `UEVRInjector --attach=VotV-Win64-Shipping` after the window is up (run-vr.ps1) | `dwmapi.dll` proxy in `VotV\Binaries\Win64`, loaded at process start, loads `ue4ss.dll` |
| Files in game folder | none (profile in `%APPDATA%\UnrealVRMod\VotV-Win64-Shipping`) | `dwmapi.dll`, `ue4ss.dll`, `UE4SS-settings.ini` in Win64 |
| Where mods live | `profile\...\scripts`, `plugins` | r2modman profile `%APPDATA%\r2modmanPlus-local\VotV\profiles\<name>\shimloader\{mod,pak,cfg,overlay}` |
| How mods are found | UEVR profile folder | launch args `--mod-dir --pak-dir --cfg-dir --overlay-dir` (r2modman `ShimloaderGameInstructions.ts`) |

r2modman "Start modded" = copy those 3 loader files from the profile root to Win64 (`ModLinker.ts`), then start `VotV.exe` with the 4 args.
Thunderstore Mod Manager (Overwolf) uses the same layout under `%APPDATA%\Thunderstore Mod Manager\DataFolder\VotV\profiles`.

**No clash found:** different load paths, no shared DLL names, our UEVR plugins install no hooks of their own
(no MinHook/detours in `src/`), Lua scripts live in UEVR's own folder and VM. Both UE4SS and UEVR hook engine
functions internally; untested together on VOTV, so run 1 logs the UE4SS settings that most often matter
(`GuiConsoleEnabled/Visible`, `GraphicsAPI`, `bUseUObjectArrayCache`) and keeps `UE4SS.log`. Other games'
reports (Stalker 2, Palworld) fix UE4SS crashes with `bUseUObjectArrayCache = false` and `GuiConsoleEnabled = 0`;
we change these only if a crash in this game proves it (PROOF RULE).

## What Play-VOTV-VR.bat does now (build 1)

`scripts/ue4ss-mods.ps1`, called by `run-vr.ps1`:
1. Picks the VotV r2modman profile edited last (newest `mods.yml`). `run-vr.ps1 -ModProfile <name|path|none>` overrides.
2. Copies the 3 loader files to Win64 if missing or different (same as r2modman), removes the ones it added after the run.
3. Adds the 4 shimloader args to the game command line, then injects UEVR as before.
4. Logs `mods: ...` lines (profile, files, UE4SS settings, script + pak mods); copies `UE4SS.log` to `logs\<run>\`.
No profile = vanilla VR run, unchanged. No VR menu setting: which mods load is chosen in r2modman (enable/disable).

## Bridge ideas (best of both worlds)

Already free: mod UI (UMG) shows in VR like game UI; mod items that are normal game props work with hand pickup.

1. **VR through r2modman (one button).** Load UEVR's backend from the shimloader side (overlay folder / small UE4SS
   C++ loader) so r2modman "Start modded" starts VR + all mods, no .bat. Also fits the public-release rule (no .bat).
   Needs a feasibility test: how UEVR 1.05's backend picks OpenXR vs OpenVR without the injector.
2. **VR bridge mod for other mods.** Small UE4SS Lua mod ("VotV VR Bridge") on Thunderstore: tells mods VR is on,
   exposes hand positions, and lets our VR menu fire a mod's keybind (mods built for keyboard get VR buttons).
   Channel: console commands (UEVR `execute_command` -> UE4SS `RegisterConsoleCommandHandler`), plus a UObject the
   bridge owns that our plugin reads by reflection.
3. **Move parts of our mod to a pak** (BPModLoader `ModActor`) where UEVR Lua can't make real actors/widgets.

## Public release path: r2modman package, no .bat (user pick 2026-12-02, build 2)

Proven from source: UEVRInjector only does `LoadLibrary(<runtime dll>)` then `LoadLibrary(UEVRBackend.dll)` inside the
game (UEVR-Frontend MainWindow.xaml.cs); the backend picks the runtime from `Frontend_RequestedRuntime` in its
config.txt (UEVR VR.cpp) and keeps its profile in `%APPDATA%\UnrealVRMod\<exe>` (Framework.cpp). UE4SS loads
`Mods/<name>/dlls/main.dll` and calls `start_mod()`; returning nullptr is safe, every later call is guarded
(RE-UE4SS CppMod.cpp). r2modman puts a package's `mod/` folder at `shimloader/mod/<package>/` (r2modman tests).

So `src/votv_vr_loader` (main.dll, no UE4SS headers, any UE4SS version) does the injector's job from inside:
syncs our profile (scripts, controls + pointer plugins, first-run config), sets the runtime, waits for the game
window + 15 s, loads UEVR. `scripts/pack-thunderstore.ps1` builds it and packs `dist/VotV_VR-<ver>.zip`
(manifest depends on Thunderstore-unreal_shimloader). Settings: `votv_vr.txt` in the mod folder (enabled,
runtime, delay_s); log `votv_vr_loader.log`. Play-VOTV-VR.bat sets `VOTVVR_INJECTOR=1` so the loader stays idle
in dev runs (no double inject). Dev keeps the .bat (logs, marks); players get Start modded.

Open: Thunderstore upload rules for bundling UEVR's DLLs (MIT, credited); VR menu row for loader settings.

## Test candidates

| Mod | Type | Expectation |
|---|---|---|
| ContainerCrafting | data/pak | should just work; test crafting UI in VR |
| Fusion / ReFusion | content/pak | should just work; test new items with hand pickup |
| Multivoid / Watchers | multiplayer, own Present + ProcessEvent hooks | later; real clash risk with UEVR (COMMUNITY-MODS.md) |

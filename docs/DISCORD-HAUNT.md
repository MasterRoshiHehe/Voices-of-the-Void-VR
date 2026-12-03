# Discord Haunt mod: design (research only, nothing built)

Goal: friends/viewers on Discord scare the VR player: 3D sounds from far-away directions, spawned items, flickering lights, slamming doors, weather. Like the Twitch chaos mods, but horror-paced and with caps so nobody can soft-lock the player.

## 1. Discord side

| Option | Can friends trigger? | Verdict |
|---|---|---|
| Webhook | No (outgoing only: game -> Discord) | Only for "player status" posts later |
| Bot + slash commands + button panel | Yes | **Recommended** |
| Discord Activity (embedded web app) | Yes | Needs hosting, overkill |
| Bot code inside the game DLL | Yes | No: puts internet code in the DLL, looks like malware |

**Recommended setup**
- User makes a free bot in the Discord Developer Portal, invites it to their server. Token saved locally (`haunt/discord_token.txt`, gitignored, never logged, never in releases).
- Small **companion program** ("Haunt bot", open source) connects to Discord. Friends use:
  - a pinned **control panel message with buttons** (Knock behind, Footsteps, Flicker, Slam door, Spawn item...), and
  - slash commands: `/sound <name> <direction: behind|left|right|far|above>`, `/spawn <item>`, `/haunt status`.
  - Owner only: `/haunt on|off`, `/haunt panic`.
- Only members with a **Haunter** role can trigger. Everything else is ignored.
- Companion -> game over a **local named pipe** (`\\.\pipe\votv_haunt`, this PC only). The game DLL has **no network code at all**: it only reads short commands like `sound knock behind`.
- Opt-in: off by default. Play-VOTV-VR.bat starts the companion only when Haunt > Discord is ON.
- How existing mods do it: VotVChaosMod (Twitch) uses the same split: an external bot exe + in-game mod talking locally, plus a voting mode and an "offline random" mode.
- Companion language: Python + discord.py for dev (readable source). Release packaging decided before any public build (RELEASE SAFETY: no .bat, explain networking in README, hashes, AI-assisted note).

## 2. Game side (from dumps, verify again when building)

Everything below is called from our existing C++ plugin (votv_controls) the same way tear/collide/broom already call game functions (find_uobject + Call). No UE4SS needed, so no conflict with the UE4SS thread.

| Effect | Game function (dumps) | Notes |
|---|---|---|
| 3D game sound from a direction | `GameplayStatics.PlaySoundAtLocation` + attenuation `/Game/audio/misc/att_far` / `att_med` (collide_game.hpp already uses it) | Position = head pose + direction x 4-25 m. Real cues exist: doorImpact, door0_sqeak, doorbell1-4, blackFog_whispers_0-3, dreamscream-01..03, argemusScream, antibreather_gr_1-3, crematorDoorBang |
| Custom soundboard clips (user's own files) | Game ships RuntimeAudioImporter (`URuntimeAudioImporterLibrary.ImportAudioFromFile`, used by propProcessor) | Result comes back through a delegate: must prove we can catch it. Fallback: our own spatial player (wav_player.hpp + head pose, simple 3D pan/distance/muffle) |
| Spawn item | `mainGamemode.spawnPropThroughGamemode(Name prop, Transform, amount)` | Prop names from the game's prop table. Spawn behind/out of view, trace to floor |
| Flicker lights | `ticker_flickerer` drives `trigger_lightRoot_C` roots | Same mechanism the game uses |
| Power cut | `mainGamemode.setPower(calc, downl, coords, play, light)` | Save old state, restore after <= 20 s |
| Door slam/open | `door_C.doorOpen(bypassCheck)` / `doorClose(bypassCheck)` | Nearest door only if player > 1.5 m away |
| Fog / rain / lightning | `daynightCycle.fogEvent`, `superFogEvent`, `causeRain(bool)` | Long cooldown |
| Red sky / black fog | `mainGamemode.spawnRedSky`, `spawnBlackFog` | Check if harmful/persistent before allowing |
| Viewer email on the PC | `mainGamemode.addEmail(struct_email)` | Fun, low scare |
| Creatures (kerfur, wisps) | `spawnThroughGamemode(Class, ...)` | killerwisp can kill: "Deadly" group, OFF by default |
| Story events | `trigger_eventer` (event_bigmRoar, event_falseEnter...) | **Not allowed**: can break story/save |

## 3. Effects ranked (scare vs ease)

| # | Effect | Scare | Ease | Per-user / global cooldown |
|---|---|---|---|---|
| 1 | Knock / footsteps / whisper / scream from a direction (game sounds) | High | Easy | 20 s / 8 s |
| 2 | Lights flicker 3-8 s | High | Easy | 60 s / 30 s |
| 3 | Door slams or creaks open | High | Easy | 45 s / 30 s |
| 4 | Item appears behind you (allowlist) | Med | Easy | 60 s / 20 s, max 20 alive |
| 5 | Custom soundboard clip from a direction | High | Medium | 30 s / 10 s, max 10 s long |
| 6 | Power cut, auto restore | High | Medium | 5 min |
| 7 | Fog / storm | Med | Easy | 10 min |
| 8 | Viewer email | Low | Easy | 2 min |
| 9 | Creature spawn (non-deadly) | High | Hard | 10 min |
| later | Friend's live voice from a direction (bot in voice channel) | Very high | Hard | |

## 4. Safety caps (so friends can't soft-lock the player)
- **Fear budget**: shared pool (e.g. 10 points, +1 per 20 s); each effect costs 1-5.
- Per-user and global cooldowns (table above); max 6 effects per minute.
- **Paused** while: game paused, main menu, loading, sleeping/dreams, typing at a terminal, in a server mini game, saving. Commands are dropped, not queued.
- Everything temporary auto-restores (lights, power, doors) before the game saves.
- No teleport, no damage, no deleting items, no story triggers. Deadly group off by default.
- Panic: VR menu button + `/haunt panic` stops all and turns the mod off.
- Spawned items: tagged, capped, optional cleanup.

## 5. VR debug menu (from build 1)
`Debug menu > Haunt`: Enabled, Discord on/off + status, fear budget, cooldowns, max per minute, one toggle per effect, Deadly effects (off), Volume, Panic, and **Test buttons for every effect** (so effects can be tested in VR without Discord). Offline random mode (like ChaosMod). All autosave.

## 6. Recommended build order
1. Game side only: Haunt submenu + effects 1-4 with test buttons and offline random mode. No network.
2. Companion bot + named pipe + Haunter role + panel buttons + slash commands.
3. Custom soundboard clips, power cut, weather, emails, voting mode.

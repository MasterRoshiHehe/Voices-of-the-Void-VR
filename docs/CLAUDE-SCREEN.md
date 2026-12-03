# Claude on an in-game computer screen

Build 1, 2026-12-02 (thread "Put Claude chat on base computer screen"). Port of the Sims 4 mod's "Open Claude"
(handoff section 9A) to VOTV.

## For the player
- Point your right hand at a computer screen, click the right stick: the real Claude desktop app shows on that screen
  (started if it isn't open). Click the right stick on the picture again to close it. Walking 3 m away also closes it.
- First trigger pull on the picture brings Claude to the front. Then the laser moves the real mouse in Claude,
  trigger = click, right stick up/down = scroll, and your real keyboard types into Claude.
- While Claude has the front, the controllers don't move you (their keys would type into Claude). Pull the trigger
  off the picture, or push the left stick, and the game has the front again.
- Settings: B > Claude screen (on/off, the usual offsets, width/height, sharpness, pictures a second, scroll speed,
  laser reach, beam, close distance, any surface). Every change saves at once.

## How it works (code: src/votv_controls/claude_*.hpp)
- Picking (claude_screen_game.hpp pick): line trace from the right-hand laser (Visibility); of the hit actor's
  StaticMesh/Widget components, those named like a screen (dumps: analogDScreenTest screen_play/_download/_coords/
  _comp, laptop "screen" WidgetComponent) are tested against the laser (oriented local bounds); the face the laser
  enters is the picture (claude_screen.hpp face_frame). The game's own screen is not changed.
- Picture: ProceduralMeshComponent quad + Widget3DPassThrough_Opaque material instance + render target (the VR menu's
  recipe). Window pixels go into the render target's D3D11 texture on the render thread (on_present, UpdateSubresource).
  The texture is found via UTexture::Resource -> FTexture::TextureRHI, scanned and accepted only when its vtable equals
  UEVR's UI render target's (the engine's own D3D11 texture class) and its size matches; log line "picture texture found".
- Capture (claude_capture.hpp): window of claude.exe only; PrintWindow(PW_RENDERFULLCONTENT) on its own thread, BitBlt
  after 15 black pictures, cursor drawn in, window sized to the picture (its old size/place restored on close).
- Input: SetCursorPos + SendInput into the Claude window only while it has the front (moving the cursor while the game
  has the front would turn the player). Controller state read from UEVR actions (work while the game is in the back).

## Safety
Reads only the Claude app's own window; never reads or logs keys; no network; no API key (it is the user's signed-in
desktop app). Starts Claude from its usual install path or the claude:// link the app registers.

## Known limits / next
- Game sound may get quieter while Claude has the front (the engine's unfocused volume), as with alt-tab.
- No mip maps yet (text may shimmer from far away; fine at desk distance). Per-screen offsets not remembered yet.
- Typing with the in-game keyboard / typing hands is not wired; the real keyboard types.

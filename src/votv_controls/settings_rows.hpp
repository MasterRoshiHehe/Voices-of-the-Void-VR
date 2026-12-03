// Rows and pages of the in-headset settings menu (settings_menu.hpp). Adding a setting is one line here.
// Rules (user's Sims 4 menu): no page over 11 rows + Back (only the first page scrolls), related rows on their own
// sub page, a plain-words tip on every row (what more/less or On/Off does, and "next start" where true).
// Every standalone mod gets its own page (project MOD MENU RULE).
#pragma once

#include "settings_menu.hpp"
#include "terminals.hpp"

namespace vmenu {

inline void build_rows(Menu& m) {
    auto& R = m.rows;
    auto page = [&](const char* g, const char* name, const char* parent) {
        m.add_page(g, name, parent);
        if (parent[0]) { Row b; b.group = g; b.label = "< Back"; b.kind = Kind::Back; b.tip = "Back to the page above (B or Y does the same)."; R.push_back(b); }
    };
    auto link = [&](const char* g, const char* label, const char* to, const char* tip) {
        Row r; r.group = g; r.label = label; r.kind = Kind::Link; r.link = to; r.tip = tip; R.push_back(r);
    };
    auto num = [&](const char* g, const char* label, const char* key, float def, float mn, float mx, float step, const char* fmt, const char* tip, float shown = 1, int comp = -1) -> Row& {
        Row r; r.group = g; r.label = label; r.key = key; r.def = def; r.min = mn; r.max = mx; r.step = step; r.fmt = fmt; r.tip = tip; r.shown = shown; r.comp = comp;
        R.push_back(r); return R.back();
    };
    auto cm = [&](const char* g, const char* label, const char* key, float def, const char* tip) -> Row& { return num(g, label, key, def, -40, 40, 0.5f, "%.1f cm", tip); };
    auto deg = [&](const char* g, const char* label, const char* key, float def, const char* tip, int comp = -1) -> Row& {
        Row& r = num(g, label, key, def, -180, 180, 5, "%.0f deg", tip, 1, comp); r.wrap = true; return r;
    };
    auto pct = [&](const char* g, const char* label, const char* key, float def, const char* tip) -> Row& { return num(g, label, key, def, 0, 1, 0.02f, "%.0f %%", tip, 100); };
    auto tog = [&](const char* g, const char* label, const char* key, float def, const char* tip) -> Row& {
        Row r; r.group = g; r.label = label; r.key = key; r.kind = Kind::Toggle; r.def = def; r.tip = tip; R.push_back(r); return R.back();
    };
    auto choice = [&](const char* g, const char* label, const char* key, float def, std::vector<std::string> names, const char* tip) -> Row& {
        Row r; r.group = g; r.label = label; r.key = key; r.kind = Kind::Choice; r.def = def; r.choices = std::move(names); r.tip = tip; R.push_back(r); return R.back();
    };
    auto act = [&](const char* g, const char* label, int id, const char* tip) -> Row& {
        Row r; r.group = g; r.label = label; r.kind = Kind::Action; r.action = id; r.tip = tip; R.push_back(r); return R.back();
    };

    // ---- first page
    page("main", "VR settings", "");
    // Cheats: same as the game's own cheat menu (ui_cheatMenu sets mainPlayer.save_food / save_sleep = 100).
    act("main", "Cheat: max hunger", kActMaxFood, "Fills the hunger bar (well fed, 100), like the game's own cheat menu.");
    act("main", "Cheat: max energy", kActMaxSleep, "Fills the energy (sleep) bar (fully rested, 100), like the game's own cheat menu.");
    act("main", "Cheat: recharge flashlight", kActFlashBattery, "Recharges the battery in your flashlight to 100%, the way the game itself sets it (ticker_playerFlashlight.setFlashlightValue).");
    link("main", "Hand placement", "hands", "Move and scale the VR hands on the controllers.");
    link("main", "Hand rotation", "handrot", "Turn the VR hands on the controllers.");
    link("main", "Hand poses", "poses", "Finger curl: open hand, buttons, pointing, and the flashlight grip.");
    link("main", "Menu placement", "menu", "Where this menu opens, how big it is, and how you open it.");
    link("main", "Game HUD and pause menu", "hud", "Where the game's flat HUD and pause menu sit in front of you (UEVR UI screen).");
    link("main", "3D HUD", "hud3d", "Game screens shown in the world instead of on the flat HUD (for now: the inventory over the bag), and the laser that clicks them.");
    link("main", "View overlays", "vov", "Damage red and similar effects shown right on your eyes instead of on the flat HUD square: on/off and strength per effect.");
    link("main", "Player body", "body", "Player body mod: move the body you see when you look down (forward/back, left/right, up/down).");
    link("main", "Flashlight", "flash", "Flashlight mod: which hand, where it sits, brightness.");
    link("main", "Finger touch", "touch", "Finger touch mod: pressing keypad buttons with your fingertip.");
    link("main", "Hand pickup", "grab", "Hand pickup mod: pick props up with your hand, and pull far ones to you (Half-Life: Alyx style).");
    link("main", "Body slots and bag", "slots", "Inventory bag mod: pull a bag off your shoulder to open your inventory, and choose what each body slot (shoulders, hips) holds.");
    link("main", "Collision", "coll", "Collision mod: hands and head stop at walls, hands shove and punch loose things (mannequins).");
    link("main", "Climbing", "climb", "Climbing mod: VR or vanilla climbing; grip + trigger on ledges, edges, pipes and rails, pull yourself up, let go at the top to climb over.");
    link("main", "Switches", "switches", "Switches mod: light switches and buttons (red garage button, cargo lift) react when a hand, a carried item or a pushed object hits them.");
    link("main", "Haunt", "haunt", "Haunt mod (separate mod, also in flat play with F7): friends scare you with whispers, footsteps, flickering lights, doors and items. Settings, limits and test buttons.");
    link("main", "Doors", "doors", "Door push mod: open swing doors by pushing them with your hand, grip + trigger to grab and pull them.");
    link("main", "Eating", "eat", "Eating mod: hold food to your mouth to take a bite.");
    link("main", "Delivery drone", "drone", "What the trigger does when you aim at the delivery drone.");
    link("main", "Broom", "broom", "Broom mod: sweep by moving the broom head along the floor, and hold it like a real broom.");
    link("main", "Tearing packets", "tear", "Tear mod: hold a packet (MRE, medkit pack) in one hand, grip + trigger it with the other and pull apart to rip it open.");
    link("main", "Drive box lids", "lid", "Lid mod: grip + trigger a drive box on its lid to take the lid off (also while the other hand carries the box); let go of the lid on an open box to put it back.");
    link("main", "Notes", "notes", "World notes mod: a note's text printed on the paper you hold, no reading menu needed.");
    link("main", "Object actions", "objects", "Objects with several actions (ATV: Sit or Upgrades; crates: Open): hold grip on them for the game's action list.");
    link("main", "ATV", "atv", "ATV mod: your hands on the handlebars while you ride, and the handbrake letting go when you drive off.");
    link("main", "Typing hands", "typing", "Typing hands mod: put the controllers down at a computer and the hands type on its keyboard.");
    link("main", "Claude screen", "claude", "Claude app on an in-game computer screen: point your right hand at a screen and click the right stick to open or close it. Placement and picture settings.");
    link("main", "Terminal controls", "terms", "Which controller button sends which key while you sit at a computer or panel (signal desk, main computer, consoles).");
    link("main", "Marks", "marks", "Marks mod: bookmarking a moment for bug reports (left grip + right stick click).");
    link("main", "Turning and moving", "turn", "Smooth or snap turning, turn speed, running.");
    link("main", "Buttons and triggers", "buttons", "How far the triggers go before they count, and button timings.");
    link("main", "Game window", "window", "The game's window on your desktop: windowed instead of fullscreen, so alt-tab to other programs is clean.");
    link("main", "Developer", "dev", "Save your values as new defaults, reload files, debug switches.");
    { Row r; r.group = "main"; r.label = "Reset all to defaults"; r.kind = Kind::Reset; r.tip = "Press twice within 4 seconds: forgets every value you changed in this menu."; R.push_back(r); }

    // ---- hands (votv_hands.lua frame offsets; PolyOne mesh offsets)
    page("hands", "Hand placement", "main");
    tog("hands", "Show hands", "hands_show", 1, "Off hides the VR hands.");
    cm("hands", "Forward / back", "hands_x", 3, "More moves both hands forward along the controllers, less pulls them back.");
    cm("hands", "Out / in", "hands_y", 3, "More moves both hands outwards (away from each other), less inwards.");
    cm("hands", "Up / down", "hands_z", 1.5, "More moves both hands up, less down.");
    num("hands", "Size", "hands_scale", 0.88f, 0.5f, 1.5f, 0.01f, "%.0f %%", "Bigger or smaller hands. 100 % is the model's own size.", 100);
    cm("hands", "Mesh forward / back", "handsp_x", -8, "Fine offset of the hand model inside the hand frame (forward / back). Mostly for lining up the grip.");
    cm("hands", "Mesh out / in", "handsp_y", 0, "Fine offset of the hand model inside the hand frame (outwards / inwards).");
    cm("hands", "Mesh up / down", "handsp_z", 0, "Fine offset of the hand model inside the hand frame (up / down).");

    page("handrot", "Hand rotation", "main");
    deg("handrot", "Tilt (pitch)", "hands_pitch", 0, "Tips both hands up or down around the controller.");
    deg("handrot", "Turn (yaw)", "hands_yaw", 0, "Turns both hands left or right (mirrored, so both turn outwards or inwards).");
    deg("handrot", "Roll", "hands_roll", 0, "Rolls both hands around the forearm axis (mirrored).");
    deg("handrot", "Mesh tilt", "handsp_pitch", 0, "Fine tilt of the hand model inside the hand frame.");
    deg("handrot", "Mesh turn", "handsp_yaw", 0, "Fine turn of the hand model inside the hand frame (mirrored).");
    deg("handrot", "Mesh roll", "handsp_roll", 90, "Fine roll of the hand model inside the hand frame (mirrored).");

    // ---- poses (hand_mesh.hpp HandSettings)
    page("poses", "Hand poses", "main");
    tog("poses", "Animated fingers", "handsp_on", 1, "Off leaves the fingers in the open pose whatever you press.");
    link("poses", "Open hand and buttons", "anim", "How curled the hand is at rest, and how far the trigger, grip and thumb buttons curl it.");
    link("poses", "Pointing", "point", "The pointing pose (grip held, trigger released) used for pressing keypads.");
    link("poses", "Flashlight grip: thumb", "hold_thumb", "Thumb joint angles while holding the flashlight.");
    link("poses", "Flashlight grip: index, middle", "hold_im", "Index and middle finger joint angles while holding the flashlight.");
    link("poses", "Flashlight grip: ring, pinky", "hold_rp", "Ring and pinky finger joint angles while holding the flashlight.");

    page("anim", "Open hand and buttons", "poses");
    pct("anim", "Resting curl", "handsp_relax", 0.12f, "How curled the fingers are when you touch nothing. 0 % is a flat hand.");
    pct("anim", "Trigger curl", "handsp_trigger", 0.85f, "How far the index finger curls with the trigger fully pulled.");
    pct("anim", "Grip curl", "handsp_grip", 0.85f, "How far the middle, ring and pinky fingers curl with the grip fully held.");
    pct("anim", "Thumb on a button", "handsp_thumb_press", 0.4f, "How far the thumb bends when it presses A/B/X/Y or the stick.");
    pct("anim", "Thumb with grip", "handsp_thumb_grip", 0.25f, "How far the thumb bends while the grip is held.");
    num("anim", "Finger speed", "handsp_speed", 18, 2, 40, 1, "%.0f", "How fast the fingers follow the buttons. More is snappier, less is smoother.");

    page("point", "Pointing", "poses");
    tog("point", "Pointing pose", "touch_point", 1, "On: grip held with the trigger released points the index finger.");
    pct("point", "Trigger limit", "touch_point_trig", 0.3f, "Trigger pulled past this ends the pointing pose (fist).");
    pct("point", "Other fingers curl", "touch_point_curl", 0.98f, "How curled the middle, ring and pinky fingers are while pointing.");
    pct("point", "Thumb curl", "touch_point_thumb", 0.72f, "How curled the thumb is while pointing.");

    page("hold_thumb", "Grip: thumb", "poses");
    deg("hold_thumb", "Thumb base", "handsp_hold_thumb", 0, "Thumb base joint bend while holding the flashlight.", 0);
    deg("hold_thumb", "Thumb middle", "handsp_hold_thumb", -15, "Thumb middle joint bend while holding the flashlight.", 1);
    deg("hold_thumb", "Thumb tip", "handsp_hold_thumb", 15, "Thumb tip joint bend while holding the flashlight.", 2);
    deg("hold_thumb", "Thumb swing across", "handsp_hold_thumb_swing", -30, "Swings the thumb across the palm (around the palm's normal).", 0);
    deg("hold_thumb", "Thumb swing up", "handsp_hold_thumb_swing", 40, "Lifts the thumb up onto the barrel.", 1);

    auto finger = [&](const char* g, const char* name, const char* key, const float d[3]) {
        static const char* jn[3] = {"knuckle", "middle", "tip"};
        for (int j = 0; j < 3; ++j)
            deg(g, (std::string(name) + " " + jn[j]).c_str(), key, d[j], (std::string(name) + " finger " + jn[j] + " joint bend while holding the flashlight.").c_str(), j);
    };
    static const float d_index[3] = {35, 55, 50}, d_middle[3] = {45, 50, 50}, d_ring[3] = {35, 50, 50}, d_pinky[3] = {30, 50, 30};
    page("hold_im", "Grip: index, middle", "poses");
    finger("hold_im", "Index", "handsp_hold_index", d_index);
    finger("hold_im", "Middle", "handsp_hold_middle", d_middle);
    page("hold_rp", "Grip: ring, pinky", "poses");
    finger("hold_rp", "Ring", "handsp_hold_ring", d_ring);
    finger("hold_rp", "Pinky", "handsp_hold_pinky", d_pinky);

    // ---- this menu
    page("menu", "Menu placement", "main");
    num("menu", "Distance", "vrmenu_dist", 75, 30, 150, 5, "%.0f cm", "How far in front of your eyes the menu opens. Takes effect the next time it opens.");
    num("menu", "Height", "vrmenu_down", 8, -40, 60, 2, "%.0f cm", "How far below eye level the menu opens. Next time it opens.");
    num("menu", "Sideways", "vrmenu_right", 0, -60, 60, 2, "%.0f cm", "More opens the menu to your right, less to your left. Next time it opens.");
    num("menu", "Width", "vrmenu_width", 62, 30, 120, 2, "%.0f cm", "Menu size. Next time it opens.");
    num("menu", "Tilt", "vrmenu_tilt", 0, -45, 45, 5, "%.0f deg", "Leans the top of the menu away from you (more) or towards you (less). Next time it opens.");
    tog("menu", "Laser beam", "vrmenu_beam", 1, "Off hides the laser beam (the dot on the menu stays).");
    num("menu", "Size on main menu", "vrmenu_flat_size", 80, 40, 100, 5, "%.0f %%", "Main menu only: how much of the screen's height this menu covers there.");
    act("menu", "Place it here now", kActReplace, "Moves the open menu in front of you with the values above.");

    // ---- UEVR UI screen (game HUD, pause menu): UEVR mod values, applied live
    page("hud", "Game HUD and pause menu", "main");
    num("hud", "Distance", "uevr.UI_Distance", 2, 0.5f, 6, 0.1f, "%.1f m", "How far away the game's flat HUD / pause menu screen is.");
    num("hud", "Size", "uevr.UI_Size", 2, 0.5f, 6, 0.1f, "%.1f m", "How big the game's flat HUD / pause menu screen is.");
    num("hud", "Sideways", "uevr.UI_X_Offset", 0, -2, 2, 0.02f, "%.2f m", "More moves the game HUD to the right, less to the left.");
    num("hud", "Up / down", "uevr.UI_Y_Offset", 0, -2, 2, 0.02f, "%.2f m", "More moves the game HUD up, less down.");
    tog("hud", "Follow head", "uevr.UI_FollowView", 0, "On keeps the HUD in front of your face as you turn your head. Off leaves it where it is (comfort default).");
    tog("hud", "Pause menu stays put", "ctl_ui_still", 1, "On: the pause menu and inventory stay fixed in place while open. Off: they turn with your head (old way).");
    num("hud", "Cursor sideways", "ptr_game_cursor_x", 0, -50, 50, 0.5f, "%.1f %%", "Pause menu and inventory only: more moves the cursor right of where you point, less left (percent of the screen width).");
    num("hud", "Cursor up / down", "ptr_game_cursor_y", 0, -50, 50, 0.5f, "%.1f %%", "Pause menu and inventory only: more moves the cursor up from where you point, less down (percent of the screen height).");
    num("hud", "Click hold", "ptr_click_hold", 2, 0, 10, 0.5f, "%.1f %%", "Pause menu and inventory: while the trigger or A is held, the cursor stays where you clicked until your hand moves this far (percent of the screen width). Bigger = steadier clicks, smaller = drags start sooner. 0 = off.");
    num("hud", "Double-click help", "ptr_click_snap", 4, 0, 10, 0.5f, "%.1f %%", "Pause menu and inventory: a second click this close to the first one (percent of the screen width), done quickly, lands exactly on the first, so double-clicks work. 0 = off.");
    link("hud", "Main menu screen", "mainmenu", "Where the main menu sits and its cursor, separate from the HUD.");

    // ---- main menu (UEVR 2D screen): own placement + cursor offset (votv_controls check_main_menu_screen, votv_pointer)
    page("mainmenu", "Main menu screen", "hud");
    num("mainmenu", "Distance", "mm_ui_distance", 2, 0.5f, 6, 0.1f, "%.1f m", "How far away the main menu screen is. In the main menu it changes at once.");
    num("mainmenu", "Size", "mm_ui_size", 2, 0.5f, 6, 0.1f, "%.1f m", "How big the main menu screen is. In the main menu it changes at once.");
    num("mainmenu", "Sideways", "mm_ui_x", 0, -2, 2, 0.02f, "%.2f m", "More moves the main menu right, less left. In the main menu it changes at once.");
    num("mainmenu", "Up / down", "mm_ui_y", 0, -2, 2, 0.02f, "%.2f m", "More moves the main menu up, less down. In the main menu it changes at once.");
    num("mainmenu", "Cursor sideways", "ptr_menu_cursor_x", 0, -50, 50, 0.5f, "%.1f %%", "Main menu only: more moves the cursor right of where you point, less left (percent of the screen width).");
    num("mainmenu", "Cursor up / down", "ptr_menu_cursor_y", 0, -50, 50, 0.5f, "%.1f %%", "Main menu only: more moves the cursor up from where you point, less down (percent of the screen height).");

    // ---- flashlight mod (votv_hands.lua)
    page("flash", "Flashlight", "main");
    tog("flash", "Hand-held light", "flash_on", 1, "Off leaves the flashlight on your head as in the flat game.");
    tog("flash", "Stick click light", "ctl_stick_flashlight", 0, "On: right stick click turns the flashlight on/off (as before the holster). Off: the holding hand's trigger does.");
    choice("flash", "Hand", "flash_hand", 0, {"Left", "Right"}, "Which hand holds the flashlight.");
    tog("flash", "Show the flashlight", "flash_model", 1, "Shows the game's flashlight model in your hand while the light is on.");
    tog("flash", "Hand grips it", "flash_hold", 1, "On: the hand closes around the flashlight (grip pose).");
    tog("flash", "Busy hand", "flash_busy", 1, "On: the hand holding the flashlight can't grab, pull, open or use things. Off: it can, as before.");
    num("flash", "Beam mode hold", "ctl_flash_mode_ms", 400, 0, 1500, 50, "%.0f ms", "Hold the flashlight's on/off button this long while the light is on to switch beam mode (as holding F). A short press still turns it off. 0 = off (the button acts as the F key).");
    num("flash", "Draw hold time", "flash_draw_ms", 0, 0, 1000, 50, "%.0f ms", "How long the grip must be held at the holster before the flashlight comes out. 0 = at once. Stops pulling it out by accident.");
    link("flash", "Held flashlight", "flashheld", "Where the flashlight sits in your hand and how it is turned.");
    link("flash", "Body holster", "holster", "Where the flashlight hangs on your body, and how close the hand must be to grab it.");
    link("flash", "Light, glow and glare", "flashfx", "Brightness, the glowing lens, and being blinded by your own light.");

    page("flashheld", "Held flashlight", "flash");
    cm("flashheld", "Forward / back", "flash_hold_x", -11, "Moves the held flashlight forward or back in the hand.");
    cm("flashheld", "Out / in", "flash_hold_y", -1.5f, "Moves the held flashlight outwards or inwards in the hand.");
    cm("flashheld", "Up / down", "flash_hold_z", -0.5f, "Moves the held flashlight up or down in the hand.");
    deg("flashheld", "Grip tilt", "flash_hold_tilt", 20, "Tips the barrel across the palm (hand and flashlight together, as in a real power grip).");
    deg("flashheld", "Aim up / down", "flash_hold_pitch", 0, "Turns the flashlight (and its beam) up or down in the hand.");
    deg("flashheld", "Aim left / right", "flash_hold_yaw", 0, "Turns the flashlight (and its beam) left or right in the hand (mirrored for the left hand).");
    deg("flashheld", "Roll", "flash_hold_roll", 0, "Rolls the flashlight around its own barrel.");
    num("flashheld", "Beam start", "flash_hold_beam", 19, 0, 40, 0.5f, "%.1f cm", "How far along the flashlight the light starts (the lens).");

    page("holster", "Body holster", "flash");
    tog("holster", "Holster", "flash_holster", 1, "On: grab the flashlight from your body with grip + trigger and put it back there. Off: it is always in the hand.");
    cm("holster", "Forward / back", "flash_holster_x", 12, "Holster position ahead of your head (in your body's facing direction).");
    cm("holster", "Right / left", "flash_holster_y", -8, "More moves the holster to your right, less to your left.");
    num("holster", "Down", "flash_holster_z", -55, -100, 20, 1, "%.0f cm", "Holster height relative to your head (more negative = lower).");
    deg("holster", "Hang angle", "flash_holster_pitch", -75, "How the stowed flashlight is tipped (beam pitch).");
    deg("holster", "Hang turn", "flash_holster_yaw", 0, "Turns the stowed flashlight left or right.");
    deg("holster", "Hang roll", "flash_holster_roll", 0, "Rolls the stowed flashlight around its barrel.");
    num("holster", "Grab distance", "flash_holster_r", 15, 3, 40, 1, "%.0f cm", "How close the hand must be to the holster for the grip to grab or stow it.");
    num("holster", "Body turn follow", "flash_holster_follow", 45, 0, 120, 5, "%.0f deg", "The holster turns with you once your head turns further than this from your body.");
    pct("holster", "Body turn settle", "flash_holster_settle", 0.5f, "How fast the holster settles back in front of your body while you look ahead (per second).");
    tog("holster", "Off when stowed", "flash_stow_off", 1, "On: putting the flashlight back turns it off.");

    page("flashfx", "Light, glow and glare", "flash");
    num("flashfx", "Brightness", "flash_intensity", 500, 50, 5000, 50, "%.0f", "Light strength of the hand-held flashlight.");
    tog("flashfx", "Lit lens", "flash_lit", 1, "On: the lens looks lit while the light is on (the game's own lit flashlight material).");
    tog("flashfx", "Lens glow", "flash_glow", 1, "A small light just ahead of the lens, so your hand and close things catch light.");
    num("flashfx", "Glow strength", "flash_glow_int", 150, 0, 2000, 10, "%.0f", "Strength of the lens glow light.");
    num("flashfx", "Glow radius", "flash_glow_radius", 30, 5, 200, 5, "%.0f cm", "How far the lens glow reaches.");
    tog("flashfx", "Self glare", "flash_blind", 1, "On: shining the flashlight into your own face blinds you for a moment.");
    num("flashfx", "Glare strength", "flash_blind_ev", 5, 0, 10, 0.5f, "%.1f stops", "How much brighter the view gets at full glare.");
    num("flashfx", "Glare cone", "flash_blind_cone", 12, 2, 60, 1, "%.0f deg", "How directly the beam must point at your eyes to glare.");
    num("flashfx", "Glare distance", "flash_blind_dist", 250, 20, 1000, 10, "%.0f cm", "Glare only when the flashlight is closer than this.");

    // ---- finger touch mod (votv_touch.lua + this plugin)
    page("touch", "Finger touch", "main");
    tog("touch", "Finger touch", "touch_on", 1, "Off: keypads go back to aiming and the use button.");
    tog("touch", "Only while pointing", "touch_need_point", 1, "On: a key registers only with the pointing pose (grip held, trigger released).");
    num("touch", "Press depth", "touch_depth", 0.2f, 0, 3, 0.05f, "%.2f cm", "How far the fingertip must push into a key before it counts. More is harder to press by accident.");
    num("touch", "Release", "touch_release", 0.8f, 0, 3, 0.05f, "%.2f cm", "How far the fingertip must come back out before the same key can be pressed again.");
    num("touch", "Repeat wait", "touch_cooldown_ms", 150, 0, 1000, 10, "%.0f ms", "Shortest time between two key presses.");
    num("touch", "Search range", "touch_range", 60, 10, 200, 5, "%.0f cm", "How close a keypad must be before touch looks for its keys.");
    tog("touch", "Block use at keypads", "touch_block_use", 1, "On: grip (E) with the fingertip at a keypad is kept from the game, so only the finger presses keys.");
    tog("touch", "Block aimed use", "touch_block_aim", 1, "On: pressing grip (E) while aiming at a keypad does nothing.");
    tog("touch", "Fingertip dot", "touch_marker", 1, "Shows a small dot on the fingertip that presses keys (only with Developer > Debug squares on).");
    num("touch", "Dot size", "touch_marker_cm", 0.5f, 0.1f, 3, 0.1f, "%.1f cm", "Size of the fingertip dot.");
    tog("touch", "Vibrate on press", "touch_haptic", 0, "A short buzz when a key registers (off by default: haptics stay off unless you want them).");

    // ---- typing hands mod (typing.hpp + votv_typing.lua)
    page("typing", "Typing hands", "main");
    tog("typing", "Typing hands", "typing_on", 1, "Put both controllers down at a computer and the VR hands move onto its keyboard and type what you type. Off: hands stay on the controllers.");
    tog("typing", "Hold typing pose", "typing_hold", 0, "On: at a computer the hands stay on the keyboard even while you hold the controllers, so you can tune them here. Turn off when done.");
    tog("typing", "Only at computers", "typing_need_computer", 1, "On: only while the game holds your view on a screen. Off: anywhere (the hands still need a computer nearby).");
    num("typing", "Wait before typing", "typing_idle_s", 1.5f, 0.2f, 10, 0.1f, "%.1f s", "How long both controllers must lie still before the hands go to the keyboard.");
    num("typing", "Pick-up distance", "typing_wake_cm", 3, 0.5f, 20, 0.5f, "%.1f cm", "How far a controller must move to bring the hands back. Less reacts faster, more ignores bumps on the desk.");
    tog("typing", "Moving ends typing", "typing_wake_move", 0, "On: lifting a controller (moving it past the pick-up distance) brings the hands back. Off: only a button, trigger or stick does. Keep off on Quest: it switches to hand tracking when the controllers lie still, which moves them.");
    link("typing", "Position: keyboards", "typing_kb", "Where the hands sit on an in-game keyboard (computer and signal desk keys are measured from the game's models), plus fine-tuning per keyboard and key group.");
    link("typing", "Position: no keyboard found", "typing_view", "Where the hands go when no keyboard is near (fallback: a spot in front of you).");
    link("typing", "Rotation", "typing_rot", "Tilt and turn the typing hands.");
    link("typing", "Fingers", "typing_fingers", "How the fingers move when you type.");

    page("typing_view", "Position: no keyboard found", "typing");
    cm("typing_view", "Forward", "typing_desk_fwd", 72, "How far in front of you the fingertips sit (measured from where the game puts your view). More moves the hands away.").max = 120;
    cm("typing_view", "Down", "typing_desk_down", 55, "How far below your view the fingertips sit. More moves the hands down.").max = 120;
    num("typing_view", "Apart", "typing_desk_side", 13, 0, 40, 0.5f, "%.1f cm", "How far each hand sits from the middle. More moves the hands apart.");
    num("typing_view", "Key size", "typing_key_cm", 2.4f, 1, 4, 0.1f, "%.1f cm", "How far a hand slides per key when you type away from the home keys.");

    page("typing_kb", "Position: keyboards", "typing");
    tog("typing_kb", "Use measured keys", "typing_measured", 1, "On: key positions come from the game's keyboard models (computer and signal desk). Off: keys are spread over the keyboard's outline.");
    cm("typing_kb", "Towards screen / you", "typing_kb_x", 0, "More moves both hands towards the screen, less towards you.");
    cm("typing_kb", "Out / in", "typing_kb_y", 3.5, "More moves the hands apart, less together.");
    num("typing_kb", "Height over keys", "typing_kb_height", -0.3f, -3, 6, 0.1f, "%.1f cm", "How high the fingertips rest above the keys. More lifts the hands.");
    num("typing_kb", "Keyboard columns", "typing_cols", 22.5f, 10, 26, 0.5f, "%.1f keys", "Key columns across the in-game keyboard: 22.5 with a number pad, 18.5 without, 15 for a small one. Fixes keys landing too far left or right.");
    tog("typing_kb", "Flip keyboard", "typing_flip", 0, "On if the hands sit at the back of the keyboard facing you.");
    // per keyboard, per key group offsets (user 2026-11-30: arrows "a little off"; "let me configure precise placement
    // ... for the keyboards"): typing_<kb>_<group>_<x|y|z>, read by votv_typing.lua
    {
        struct Kb { const char* id; const char* name; const char* tip; };
        const Kb kbs[] = {
            {"pc", "Computer keyboard", "The keyboard on the desk computers (and laptops)."},
            {"coords", "Signal desk: coordinates keyboard", "The left keyboard on the big signal desk (the one with the small number keypad)."},
            {"download", "Signal desk: download keyboard", "The right keyboard on the big signal desk."},
            {"other", "Other keyboards", "Any other keyboard model the game puts on a computer."},
        };
        struct Grp { const char* id; const char* name; const char* what; };
        const Grp grps[] = {{"main", "Main keys", "letters, numbers and space (and the hands at rest)"},
                            {"arrow", "Arrows", "the arrow keys and the keys above them"},
                            {"pad", "Number pad", "the number pad"}};
        struct Ax { const char* id; const char* name; const char* more; };
        const Ax axes[] = {{"x", "towards screen", "towards the screen, less towards you"},
                           {"y", "right / left", "to the right, less to the left"},
                           {"z", "up / down", "up, less down"}};
        for (const auto& k : kbs) {
            const std::string pg = std::string("typing_kb_") + k.id;
            link("typing_kb", k.name, pg.c_str(), (std::string("Fine-tune where the hands go for each group of keys on this keyboard. ") + k.tip).c_str());
            page(pg.c_str(), k.name, "typing_kb");
            for (const auto& g : grps)
                for (const auto& a : axes) {
                    const std::string key = std::string("typing_") + k.id + "_" + g.id + "_" + a.id;
                    const std::string label = std::string(g.name) + ": " + a.name;
                    const std::string tip = std::string("Moves the hand while it types ") + g.what + " on this keyboard. More moves it " + a.more + ".";
                    num(pg.c_str(), label.c_str(), key.c_str(), 0, -10, 10, 0.2f, "%.1f cm", tip.c_str());
                }
        }
    }

    page("typing_rot", "Rotation", "typing");
    deg("typing_rot", "Fingers down (pitch)", "typing_pitch", -10, "More tips the fingers down towards the keys, less levels the hands.");
    deg("typing_rot", "Turn inwards (yaw)", "typing_yaw", -10, "More turns both hands so the fingers point towards the middle, less points them straight ahead.");
    deg("typing_rot", "Tilt (roll)", "typing_roll", -5, "More raises the thumb side of both hands, less lays the hands flat.");

    page("typing_fingers", "Fingers", "typing");
    num("typing_fingers", "Finger press", "typing_press", 0.7f, 0.3f, 1, 0.05f, "%.0f %%", "How far a finger bends down when it presses a key.", 100);
    num("typing_fingers", "Press time", "typing_press_ms", 120, 40, 400, 10, "%.0f ms", "How long a finger stays down per key press.");
    num("typing_fingers", "Hand slide", "typing_follow", 1, 0, 1, 0.05f, "%.0f %%", "How far a hand slides towards a key away from the home row. 100 %: the finger lands on the key.", 100);
    tog("typing_fingers", "Log keys", "typing_log", 0, "Writes every key press to the log (for bug reports).");

    // ---- object actions (votv_hand_aim.lua use lock: keeps the look ray on the object while the game's E is held)
    page("objects", "Object actions", "main");
    tog("objects", "Hold on target", "hand_use_lock", 1, "On: while you hold grip on an object, the game keeps looking at it, so its action list (ATV: Sit / Upgrades) opens and letting go picks the lit entry. Off: the list follows your hand and can slip off.");
    tog("objects", "Wake up where you fell", "hand_ragdoll_head", 1, "On: when you collapse (hunger, sleep, a hit), the game's look ray stays on your head, so getting back up puts you where your body lies. Off: it follows your hand, and getting up can drop you through the floor.");

    // ---- ATV mod (votv_atv.lua): hands on the handlebar grips while seated, handbrake auto release
    page("atv", "ATV", "main");
    tog("atv", "Hands on handlebars", "atv_hands", 1, "On: while you sit on the ATV your hands hold its handlebar grips and turn with the steering. Off: no hands while riding (the game hides your body).");
    cm("atv", "Along the grip", "atv_grip_out", 0, "Slides both hands along the grips. More: towards the bar ends. Less: towards the middle.");
    cm("atv", "Forward / back", "atv_grip_fwd", 0, "Moves both hands. More: forward, away from you. Less: back, towards you.");
    cm("atv", "Up / down", "atv_grip_up", 0, "Moves both hands. More: up. Less: down.");
    deg("atv", "Wrist tilt", "atv_hand_tilt", 20, "Turns the hands around the grips. More: knuckles tip forward over the bar. Less: knuckles tip back towards you.");
    tog("atv", "Release handbrake to drive", "atv_brake_auto", 1, "On: pushing the stick forward or back with the handbrake on lets the handbrake go (the game's own lever, as pressing A). Off: A (Space) toggles the handbrake, as in the flat game.");

    // ---- door push mod (door.hpp / door_game.hpp): swing doors (prop_swinger_C) moved by the hand
    page("doors", "Doors", "main");
    tog("doors", "Push doors", "door_on", 1, "On: swing doors (not the sliding base doors) move when your hand pushes them, no E needed. Off: doors work as in the flat game.");
    tog("doors", "Grab doors", "door_grip_pull", 1, "On: with your hand on a door (the handle), grab it and it swings with your hand until you let go of grip. A shut door (fridge, microwave) opens only this way. Off: grabbing a door does nothing.");
    num("doors", "Push strength", "door_push_k", 1, 0.05f, 2, 0.05f, "%.2f", "1 = a pushed door moves exactly as fast as your hand. More: doors fly further. Less: doors feel heavier.");
    num("doors", "Pull follow", "door_drag_gain", 12, 1, 40, 1, "%.0f", "With grip held: how tightly the door follows your hand. More: snappier. Less: softer, heavier feel.");
    link("doors", "Fine tuning", "doors_fine", "Touch distance, slowest and fastest push, and when a held door lets go.");
    tog("doors", "Locked sound", "door_locked_sound", 1, "On: pushing a locked door plays the game's own locked sound.");
    tog("doors", "Heavy doors", "door_heavy", 1, "On: heavy doors (cremator door, village gate) can be pushed by hand too. Off: those keep the game's E.");
    tog("doors", "Vibrate", "door_haptic", 0, "A short buzz when your hand first touches a door.");
    pct("doors", "Vibration strength", "door_haptic_amp", 0.25f, "Strength of the door touch buzz.");
    link("doors", "Sliding doors", "slide", "Sliding base doors: touch a red handle in the middle of the door and press grip + trigger to open it.");
    { Row& r = tog("doors", "Log doors", "door_log", 1, "Writes door touches, pushes and locks to the log (for bug reports)."); r.dev = true; }

    page("doors_fine", "Door fine tuning", "doors");
    num("doors_fine", "Touch distance", "door_touch_cm", 4, 0.5f, 20, 0.5f, "%.1f cm", "How close your palm must be to a door to push it. More pushes from further away.");
    num("doors_fine", "Slowest push", "door_min_speed", 8, 0, 100, 1, "%.0f cm/s", "Hand moves slower than this don't push, so resting a hand on a door leaves it. Less: the gentlest touch moves it.");
    num("doors_fine", "Fastest push", "door_max_speed", 400, 50, 2000, 25, "%.0f cm/s", "Caps how fast a push counts, so a tracking jump can't slam a door. More allows harder shoves.");
    num("doors_fine", "Let go distance", "door_break_cm", 35, 5, 100, 1, "%.0f cm", "With grip held: if the door gets this far from your hand (blocked), it lets go.");
    tog("doors_fine", "Grab needs trigger", "door_grab_trigger", 1, "Old control scheme only (New always uses grip + trigger). On: grab a door with grip + trigger together. Off: grip alone grabs it.");
    num("doors_fine", "Grab distance", "door_grab_cm", 8, 1, 25, 1, "%.0f cm", "How close your palm must be to a door (its handle) to grab it.");
    tog("doors_fine", "Touch opens shut doors", "door_touch_unlatch", 0, "On: touching a latched door (fridge, microwave, fire door) frees it so a push swings it. Off: a shut door stays shut until you grab it, so it can't bounce back open while you close it.");

    // ---- collision (collide_game.hpp): hands/head stop at walls, shove/punch
    page("coll", "Collision", "main");
    tog("coll", "Hands stop at walls", "coll_on", 1, "On: walls, tables and other fixed things stop the VR hands (your real hand can go on, the game hand waits at the surface). Off: hands go through everything.");
    num("coll", "Hand size", "coll_r_cm", 4, 1, 10, 0.5f, "%.1f cm", "Size of the invisible ball around the palm that touches walls. More: the hand stops further from walls.");
    tog("coll", "Shove loose things", "coll_push", 1, "On: moving your hand into loose objects (mannequins, boxes, cans) pushes them; a fast hit is a punch. Off: hands pass through them.");
    num("coll", "Shove strength", "coll_strength", 1, 0.1f, 5, 0.1f, "%.1f x", "How hard shoves and punches push. More: things fly further.");
    tog("coll", "Punch sound", "coll_sound", 1, "On: a fast hit plays the game's own impact sound for that surface.");
    tog("coll", "Punches do damage", "coll_damage", 0, "On: a fast hit damages what it hits, like the game's fist (things can break). Off: punches only push.");
    choice("coll", "Head in walls", "head_coll", 1, {"Off", "Push body back", "Fade to black"}, "Push body back: leaning or walking into a wall moves your body back so your head stays out. Fade to black: the view darkens instead. Off: head goes through walls.");
    tog("coll", "Loose things are solid", "coll_props_block", 1, "On: loose objects (boxes, cans, mannequins) stop your hands and head like walls do, and still get shoved. Off: hands pass through them while shoving them.");
    link("coll", "Fine tuning", "coll_fine", "Slowest shove, punch speed, hand weight, head size, fade depth, vibration.");
    { Row& r = tog("coll", "Log collision", "coll_log", 1, "Writes hand stops, shoves, punches and head pushes to the log (for bug reports)."); r.dev = true; }

    page("coll_fine", "Collision fine tuning", "coll");
    num("coll_fine", "Slowest shove", "coll_min_speed", 40, 0, 300, 5, "%.0f cm/s", "Hand moves slower than this don't push things, so reaching for an object doesn't knock it. Less: gentlest touch pushes.");
    num("coll_fine", "Punch speed", "coll_punch_speed", 150, 30, 800, 10, "%.0f cm/s", "A hit at least this fast counts as a punch (sound, damage). Less: lighter taps count.");
    num("coll_fine", "Hand weight", "coll_hand_kg", 5, 0.5f, 30, 0.5f, "%.1f kg", "Things lighter than this take your hand's full speed; heavier ones move less. More: heavy things move more.");
    num("coll_fine", "Chest height", "coll_anchor_cm", 20, 0, 50, 1, "%.0f cm", "The hand check starts this far below your eyes. Only change if hands catch on things near your body.");
    num("coll_fine", "Head size", "head_r_cm", 10, 3, 25, 1, "%.0f cm", "Size of the ball around your eyes that touches walls. More: you stay further from walls.");
    num("coll_fine", "Fade depth", "head_fade_cm", 10, 1, 40, 1, "%.0f cm", "How deep in a wall your head must be for a full black screen (also used when the body can't be pushed back).");
    tog("coll_fine", "Vibrate", "coll_haptic", 0, "A short buzz on a punch.");
    pct("coll_fine", "Vibration strength", "coll_haptic_amp", 0.3f, "Strength of the punch buzz.");

    // ---- climbing (climb.hpp / climb_game.hpp): grip a ledge, pull the body, the game's own climb over the top
    page("climb", "Climbing", "main");
    choice("climb", "Climbing style", "climb_style", 0, {"VR climbing", "Vanilla climbing"}, "VR climbing: grip + trigger on real holds (tops, ledge edges, pipes, rails, rungs) with your hands and pull yourself up; the game's double-jump climb is off. Vanilla climbing: hand climbing off, the game's double-tap jump climbs as normal.");
    tog("climb", "Climb over at the top", "climb_mantle", 1, "On: letting go of a ledge top or edge lifts you onto it if there is room (costs energy like the game's climb, not when too tired). Off: you just drop.");
    num("climb", "Energy per second, one hand", "climb_cost_one", 0.10f, 0, 2, 0.01f, "%.2f /s", "Energy (sleep bar) used each second you hang on one hand. More: tires you faster. Under 15 energy you can't grab new holds.");
    num("climb", "Energy per second, two hands", "climb_cost_two", 0.05f, 0, 2, 0.01f, "%.2f /s", "Energy used each second you hang on both hands. More: tires you faster.");
    num("climb", "Energy per climb-over", "climb_over_cost", 0.5f, 0, 5, 0.1f, "%.1f", "Energy a climb-over costs (the game's own climb costs 0.5).");
    link("climb", "Climbing fine tuning", "climb_tune", "Grab reach, ledge edges, thin parts, slopes, climb-over speed, throw and lose-grip distances.");
    { Row& r = tog("climb", "Log climbing", "climb_log", 1, "Writes grips, let-gos, energy and climb-overs to the log (for bug reports)."); r.dev = true; }
    page("climb_tune", "Climbing fine tuning", "climb");
    num("climb_tune", "Grab reach", "climb_reach_cm", 6, 1, 20, 0.5f, "%.1f cm", "How close the palm must be to a surface to grab it. More: grabs from further away.");
    num("climb_tune", "Ledge edge reach", "climb_edge_cm", 25, 0, 60, 5, "%.0f cm", "Hand on the side of a wall or box: grips its top edge if the top is this close above the palm. 0: only the top itself.");
    num("climb_tune", "Thin part grip", "climb_thin_cm", 12, 0, 30, 1, "%.0f cm", "Parts thinner than this can be wrapped by the hand (pipes, rails, fence bars, ladder rungs, shelf boards). 0: off.");
    num("climb_tune", "Steepest ledge", "climb_slope_deg", 60, 10, 85, 5, "%.0f deg", "How steep a top can be and still count as a ledge (0 = flat). More: slopes count too.");
    num("climb_tune", "Climb-over time", "climb_over_ms", 400, 100, 2000, 50, "%.0f ms", "How long lifting you onto a ledge takes. Less: faster.");
    num("climb_tune", "Throw strength", "climb_fling", 1, 0, 2, 0.1f, "%.1f x", "How much of your speed you keep when you let go (pulling hard then letting go throws you). 0: drop straight down.");
    num("climb_tune", "Fastest throw", "climb_fling_max", 350, 0, 1000, 25, "%.0f cm/s", "Top speed a let-go can throw you. Less: safer landings.");
    num("climb_tune", "Lose grip at", "climb_let_go_cm", 60, 20, 150, 5, "%.0f cm", "If your body can't follow (blocked) and the hand gets this far from where it holds, that hand lets go.");

    // ---- switches (switches.hpp / switch_game.hpp): light switches and buttons pressed by touch, the game's own Use
    page("switches", "Switches", "main");
    tog("switches", "Press by touch", "switch_on", 1, "On: light switches, the red garage button, map buttons and cargo lift buttons react when your hand hits them, in any pose, with or without buttons held (the game's own Use, so power and wiring still apply). Off: use grip or E as before.");
    tog("switches", "Carried items press too", "switch_items", 1, "On: the thing you carry (broom, crowbar, box, a tool in the hand) presses switches it hits.");
    tog("switches", "Pushed objects press too", "switch_props", 1, "On: loose objects that move into a switch (pushed, thrown, sliding) press it.");
    tog("switches", "Grip on a pressed switch", "switch_grip_block", 1, "On: a grip pressed on a switch your hand just pressed does nothing, so the switch is not flipped straight back. Off: grip still sends E there.");
    link("switches", "Fine tuning", "switches_fine", "Touch distance, back-off distance, pause between presses, object speed, vibration.");
    { Row& r = tog("switches", "Log switches", "switch_log", 1, "Writes presses, near misses with their distance, and kept grips to the log (for bug reports)."); r.dev = true; }

    page("switches_fine", "Switches fine tuning", "switches");
    num("switches_fine", "Touch distance", "switch_touch_cm", 3, 0.5f, 10, 0.5f, "%.1f cm", "How close a fingertip, palm or object must get to a switch to press it. More: presses from further away.");
    num("switches_fine", "Back-off distance", "switch_rearm_cm", 3, 1, 20, 0.5f, "%.1f cm", "After a press, everything must move this much further away before the next press counts. More: fewer double presses from a shaky hand.");
    num("switches_fine", "Pause between presses", "switch_cool_ms", 600, 100, 3000, 50, "%.0f ms", "Shortest time between two presses of the same switch.");
    num("switches_fine", "Slowest pushed object", "switch_prop_speed", 50, 0, 500, 5, "%.0f cm/s", "Loose objects moving slower than this don't press a switch, so a box resting next to one leaves it alone. Less: gentle pushes count.");
    tog("switches_fine", "Vibrate", "switch_haptic", 0, "A short buzz in the hand that pressed a switch.");
    pct("switches_fine", "Vibration strength", "switch_haptic_amp", 0.3f, "Strength of the switch buzz.");

    // ---- sliding base doors (slide.hpp / slide_game.hpp): red handle + grip = the game's Open
    page("slide", "Sliding doors", "doors");
    tog("slide", "Grip on handle opens", "slide_on", 1, "On: touch a red handle in the middle of a sliding base door with either hand and press grip + trigger: the door opens (the game's own Open, so power, locks and jams still apply). While on, the hand whose grip is the game's Use only opens a closed sliding door from its handle, not from anywhere you look. Off: use E as in the flat game.");
    num("slide", "Reach", "slide_reach_cm", 5, 1, 30, 1, "%.0f cm", "How close your palm or fingertip must be to the handle. More: works from further away.");
    num("slide", "Handle width", "slide_half_w_cm", 5, 2, 100, 1, "%.0f cm", "How far left and right of the middle of the door counts as the handle.");
    num("slide", "Handle bottom", "slide_low_cm", 115, 0, 250, 5, "%.0f cm", "Lowest point of the handle, measured up from the bottom of the door.");
    num("slide", "Handle top", "slide_high_cm", 130, 0, 250, 5, "%.0f cm", "Highest point of the handle, measured up from the bottom of the door.");
    tog("slide", "Vibrate", "slide_haptic", 0, "A short buzz when your hand reaches a handle.");
    pct("slide", "Vibration strength", "slide_haptic_amp", 0.25f, "Strength of the handle buzz.");
    { Row& r = tog("slide", "Log sliding doors", "slide_log", 1, "Writes handle touches and opens to the log (for bug reports)."); r.dev = true; }

    // ---- eating mod (eat.hpp / eat_game.hpp): food held at the mouth = the game's Use (a bite)
    page("drone", "Delivery drone", "main");
    tog("drone", "Trigger opens the drone", "drone_trigger_open", 1, "On: aim at the delivery drone with empty hands and pull the trigger: its inventory opens (the game's Open action). Off: the trigger is a plain left click, which the game answers with 'error no interface'. With an item in your inventory hand the trigger always loads it into the drone.");
    page("eat", "Eating", "main");
    tog("eat", "Eat at the mouth", "eat_on", 1, "On: hold food in your hand and bring it to your mouth: you take a bite (the game's own eating, same as Use). Off: eat the flat way.");
    num("eat", "Mouth reach", "eat_mouth_cm", 10, 2, 40, 1, "%.0f cm", "How close the food must come to your mouth. More: bites start further from the face.");
    num("eat", "Mouth forward", "eat_fwd_cm", 6, -20, 30, 1, "%.0f cm", "Where your mouth is: this far in front of your eyes.");
    num("eat", "Mouth down", "eat_down_cm", 9, -10, 30, 1, "%.0f cm", "Where your mouth is: this far below your eyes.");
    num("eat", "Wait before bite", "eat_hold_ms", 300, 0, 3000, 50, "%.0f ms", "How long the food must stay at your mouth before the first bite, so passing it by your face does nothing.");
    num("eat", "Time between bites", "eat_bite_ms", 1000, 200, 5000, 100, "%.0f ms", "Keep the food at your mouth and you take another bite this often.");
    tog("eat", "Vibrate", "eat_haptic", 0, "A short buzz in the hand on each bite.");
    pct("eat", "Vibration strength", "eat_haptic_amp", 0.3f, "Strength of the bite buzz.");
    { Row& r = tog("eat", "Log eating", "eat_log", 1, "Writes each bite and the hunger before and after to the log (for bug reports)."); r.dev = true; }
    // ---- tear mod (tear.hpp / tear_game.hpp): packet pulled apart with both hands = the game's Use (open)
    page("broom", "Broom", "main");
    tog("broom", "Sweep by moving", "broom_on", 1, "On: carry a broom (hand pickup) and move its head along the floor: the game sweeps there (trash piles, chip piles, loose bits). Off: no sweeping with the carried broom.");
    tog("broom", "Trigger sweeps too", "broom_click", 0, "On: the trigger of the hand carrying the broom also sweeps under its head (and no longer throws the broom). Off: motion only, the trigger throws as normal.");
    tog("broom", "Sounds on floors and walls", "broom_world_sound", 0, "Off: the broom you hold makes no knock or scrape sound when it touches floors, walls or other fixed things; hitting loose objects still sounds. On: the game's normal sounds. Live.");
    tog("broom", "Hold like a broom", "grab_broom", 1, "On: a picked-up broom sits in your fist by the handle, head down in front of you. Off: held where you took it. Takes effect on the next pick-up.");
    link("broom", "Sweep tuning", "broomsweep", "How close to the floor, how fast and how often the broom sweeps.");
    link("broom", "Broom placement", "broomplace", "Where the broom sits in your hand and which way it faces (live while you hold it).");
    link("broom", "Hand position", "broomhand", "Where the hand holding the broom sits and how it is turned on the controller (live; the broom moves with it).");
    link("broom", "Fingers", "broompose", "How the fingers close around the broom handle, per hand and finger (live).");
    tog("broom", "Pick up trash piles and balls", "grab_piles", 1, "On: grip on a chip or trash pile does the game's pick-up on it (a chip pile puts a garbage ball in your hand), and garbage balls are picked up like other objects. Off: those are left alone.");
    { Row& r = tog("broom", "Log sweeps", "broom_log", 1, "Writes sweeps (where, stroke, speed, what was swept) to the log, at most one line a second."); r.dev = true; }
    page("broomsweep", "Broom sweep tuning", "broom");
    num("broomsweep", "Floor distance", "broom_near_cm", 8, 1, 40, 1, "%.0f cm", "How close the broom head must be to the floor to count as touching it. More = sweeps with the head a little above the floor.");
    num("broomsweep", "Stroke speed", "broom_speed", 40, 5, 300, 5, "%.0f cm/s", "How fast the head must move along the floor to sweep. Less = slow pushes sweep too.");
    num("broomsweep", "Stroke length", "broom_stroke_cm", 15, 2, 100, 1, "%.0f cm", "One sweep per this much stroke along the floor. Less = more sweeps per stroke.");
    num("broomsweep", "Fastest rate", "broom_gap_ms", 250, 0, 2000, 25, "%.0f ms", "At most one sweep per this. Less = faster sweeping.");
    num("broomsweep", "Trigger rate", "broom_click_ms", 400, 100, 2000, 50, "%.0f ms", "Trigger held: one sweep per this.");
    page("broomplace", "Broom placement", "broom");
    tog("broomplace", "Flip 180", "grab_broom_flip", 0, "Turns the broom round on its handle (half turn), head stays where it is. Live.");
    num("broomplace", "Grip height", "grab_broom_grip_cm", 110, 20, 160, 5, "%.0f cm", "Where your hand holds the handle, measured from the head. More = hand higher up the handle (head further from you). Live.");
    num("broomplace", "Head angle", "grab_broom_tilt", 60, 0, 90, 5, "%.0f deg", "How far the head points down from where the controller points. 0 = straight ahead like a sword, 90 = straight down. Live.");
    cm("broomplace", "Forward / back", "grab_broom_x", 0, "Moves the held broom along where the controller points. Live.");
    cm("broomplace", "Right / left", "grab_broom_y", 0, "Moves the held broom to the controller's right (more) or left (less). Live.");
    cm("broomplace", "Up / down", "grab_broom_z", 0, "Moves the held broom towards the controller's top (more) or bottom (less). Live.");
    deg("broomplace", "Tip (pitch)", "grab_broom_pitch", 0, "Tips the broom about its own side axis. Live.");
    deg("broomplace", "Spin on handle (yaw)", "grab_broom_yaw", 0, "Turns the broom about its handle. Live.");
    deg("broomplace", "Lean (roll)", "grab_broom_roll", 0, "Leans the broom about its own front-back axis. Live.");
    page("broomhand", "Broom hand position", "broom");
    cm("broomhand", "Forward / back", "grab_broom_hand_x", 0, "Moves the hand holding the broom forward (more) or back along the controller; the broom moves with it. The other hand in a two-hand hold gets the mirrored values. Live.");
    cm("broomhand", "Right / left", "grab_broom_hand_y", 0, "Moves the broom hand outwards (more) or inwards (mirrored per hand). Live.");
    cm("broomhand", "Up / down", "grab_broom_hand_z", 0, "Moves the broom hand up (more) or down on the controller. Live.");
    deg("broomhand", "Tilt (pitch)", "grab_broom_hand_pitch", 0, "Tips the broom hand (and the broom with it) up or down. Live.");
    deg("broomhand", "Rotation (yaw)", "grab_broom_hand_yaw", 0, "Turns the broom hand (and the broom) left or right (mirrored per hand). Live.");
    deg("broomhand", "Roll / spin", "grab_broom_hand_roll", 0, "Rolls the broom hand (and the broom) around the forearm (mirrored per hand). Live.");
    page("broompose", "Broom fingers", "broom");
    tog("broompose", "Own finger curl", "grab_broom_fingers", 1, "On: the hand(s) holding the broom use the finger values below. Off: the flashlight power grip instead. Live.");
    pct("broompose", "Left Thumb", "grab_broom_curl_l_thumb", 0.7f, "Left hand holding the broom: how far the thumb curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Left Index", "grab_broom_curl_l_index", 0.85f, "Left hand holding the broom: how far the index curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Left Middle", "grab_broom_curl_l_middle", 0.85f, "Left hand holding the broom: how far the middle curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Left Ring", "grab_broom_curl_l_ring", 0.85f, "Left hand holding the broom: how far the ring curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Left Pinky", "grab_broom_curl_l_pinky", 0.85f, "Left hand holding the broom: how far the pinky curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Right Thumb", "grab_broom_curl_r_thumb", 0.7f, "Right hand holding the broom: how far the thumb curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Right Index", "grab_broom_curl_r_index", 0.85f, "Right hand holding the broom: how far the index curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Right Middle", "grab_broom_curl_r_middle", 0.85f, "Right hand holding the broom: how far the middle curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Right Ring", "grab_broom_curl_r_ring", 0.85f, "Right hand holding the broom: how far the ring curls. 100 % = fully closed, 0 = straight. Live.");
    pct("broompose", "Right Pinky", "grab_broom_curl_r_pinky", 0.85f, "Right hand holding the broom: how far the pinky curls. 100 % = fully closed, 0 = straight. Live.");
    page("tear", "Tearing packets", "main");
    tog("tear", "Tear with both hands", "tear_on", 1, "On: hold a packet (MRE, medkit pack) in one hand, grip + trigger it with the other hand and pull your hands apart: it stretches, then rips and the contents fall out. Off: open it the flat way.");
    num("tear", "Second hand reach", "tear_reach_cm", 10, 2, 40, 1, "%.0f cm", "How close your free hand must be to the packet for its grip to take hold of it.");
    num("tear", "Pull distance", "tear_pull_cm", 12, 2, 60, 1, "%.0f cm", "How far further apart your hands must go (from where they were when you took hold) to stretch it fully.");
    num("tear", "Resistance time", "tear_hold_ms", 900, 0, 5000, 50, "%.0f ms", "How long you must keep it fully stretched before it gives way. Easing off makes it build back up.");
    pct("tear", "Stretch look", "tear_stretch", 0.25f, "How much longer the packet looks while you pull it. 0 = it does not stretch.");
    tog("tear", "Vibrate", "tear_haptic", 1, "Both hands buzz harder the more it is stretched, and once when it rips.");
    pct("tear", "Vibration strength", "tear_haptic_amp", 0.4f, "Strength of the stretch and rip buzz.");
    link("tear", "Bite and pull", "tearmouth", "Open a packet with one hand: hold it to your mouth, then pull it away.");
    link("tear", "Sounds", "tearsnd", "The stretch sound while you pull, with buttons to hear each one without tearing a packet.");
    { Row& r = tog("tear", "Log tearing", "tear_log", 1, "Writes each grip, let-go and rip with the hand distances to the log (for bug reports)."); r.dev = true; }
    page("tearsnd", "Tearing sounds", "tear");
    choice("tearsnd", "Stretch sound", "tear_sound", 2, {"Off", "Your own sound file", "String pulled tight", "Cloth bag", "Creak", "Strain"}, "Sound while the packet is stretched. Your own sound file: a .wav named tear_stretch.wav in the mod's profile\\scripts\\sounds folder. The others are the game's own sounds. Pick one, then press Hear stretch sound below.");
    pct("tearsnd", "Stretch volume", "tear_sound_vol", 0.8f, "Loudness of the stretch sound at full stretch; it is quieter while you barely pull.");
    act("tearsnd", "Hear stretch sound", kActTearPreview, "Plays the stretch sound picked above, at full stretch, so you can compare them without tearing a packet.");
    act("tearsnd", "Hear rip sound", kActTearRip, "Plays the game's own packet-open sound, which you hear when it rips.");
    page("tearmouth", "Bite and pull", "tear");
    tog("tearmouth", "Bite and pull", "tear_mouth", 1, "On: hold a packet to your mouth until your teeth take hold, then pull it away with the same hand to rip it open. Never while your hand is in a shoulder backpack spot.");
    num("tearmouth", "Mouth reach", "tear_mouth_cm", 10, 2, 40, 1, "%.0f cm", "How close the packet must come to your mouth (the mouth spot is set in Eating).");
    num("tearmouth", "Wait before bite", "tear_mouth_ms", 500, 0, 3000, 50, "%.0f ms", "How long the packet must stay at your mouth before your teeth take hold, so passing it by your face does nothing.");

    // ---- drive box lid mod (lid.hpp / lid_game.hpp): grip on the lid takes it off, let go on the box puts it back
    page("lid", "Drive box lids", "main");
    tog("lid", "Take lids off by hand", "lid_on", 1, "On: grip + trigger a closed drive box on its lid and the lid comes off into that hand; grip it lower down and you pick up the whole box. Works with the box on the floor or in your other hand. Let go of a lid on top of an open box to put it back. Off: open boxes the flat way.");
    num("lid", "Lid reach", "lid_reach_cm", 13, 0, 30, 1, "%.0f cm", "How far your palm may be outside the box's top (beside or above it) and still grab the lid.");
    num("lid", "Lid depth", "lid_band_cm", 4, 0, 20, 1, "%.0f cm", "How far down from the top of the box a grip still takes the lid. Lower than this, the grip picks up the box.");
    num("lid", "Put-back distance", "lid_put_cm", 10, 0, 40, 1, "%.0f cm", "How close to an open box's top the lid must be when you let go of it to go back on.");
    { Row& r = tog("lid", "Log lids", "lid_log", 1, "Writes each lid taken off or put back, with distances, to the log (for bug reports)."); r.dev = true; }

    // ---- world notes mod (notes.hpp / notes_game.hpp): note text printed on the paper, held or nearby
    page("notes", "Notes", "main");
    tog("notes", "Grab notes (no reading menu)", "notes_pickup", 1, "On: grip + trigger on a one-page note picks it up, also from a wall, and never opens the reading menu. Notes with more pages still open it. Off: as in the flat game.");
    tog("notes", "Text on paper", "notes_on", 1, "On: notes, papers, clipboards and notebooks near you (and the one you hold) show their page printed on the paper. Off: paper looks as in the flat game.");
    num("notes", "Show within", "notes_range_cm", 200, 0, 1000, 25, "%.0f cm", "Notes this close to your head show their text without picking them up. 0: only the note in your hand.");
    num("notes", "Most notes at once", "notes_max", 6, 1, 16, 1, "%.0f", "How many notes show their text at the same time (nearest first, the held one always). Less: lighter on the computer.");
    num("notes", "Letter size", "notes_text_cm", 0.95f, 0.2f, 3, 0.05f, "%.2f cm", "Height of the letters on the paper. More: bigger, easier to read, fewer words fit.");
    tog("notes", "Shrink long pages", "notes_fit", 1, "On: a page too long for the paper gets smaller letters until it fits. Off: the rest is cut off.");
    num("notes", "Smallest letters", "notes_min_cm", 0.3f, 0.1f, 3, 0.05f, "%.2f cm", "Shrinking long pages stops at this letter size.");
    pct("notes", "Ink darkness", "notes_ink", 0.18f, "Brightness of the ink. Less: blacker. More: greyer.");
    link("notes", "Page layout", "notes_layout", "Margins, and turning or mirroring the text if a note shows it the wrong way.");
    { Row& r = tog("notes", "Log notes", "notes_log", 1, "Writes which notes are printed and how, to the log (for bug reports)."); r.dev = true; }

    page("notes_layout", "Notes: page layout", "notes");
    pct("notes_layout", "Side margins", "notes_margin", 0.08f, "Empty space left and right of the text. More: narrower text block.");
    pct("notes_layout", "Top margin", "notes_top", 0.10f, "Empty space above the text (room for a clipboard's clip). More: text starts lower.");
    choice("notes_layout", "Turn text", "notes_turn", 2, {"0 deg", "90 deg", "180 deg", "270 deg"}, "Turns the text on the paper if it reads sideways or upside down.");
    tog("notes_layout", "Mirror text", "notes_mirrored", 0, "On: swaps left and right. Only needed if a note shows its text mirrored.");
    tog("notes_layout", "Other side", "notes_other_side", 0, "On: prints on the other face of the paper. Use it if the text is on the back.");
    tog("notes_layout", "Both faces", "notes_both_faces", 0, "On: the page shows on both faces of the paper. Off: front face only, like real paper.");
    tog("notes_layout", "Upright on walls", "notes_upright", 1, "On: a note hanging on a wall or standing up is printed the right way up even if the level placed it upside down.");

    // ---- hand pickup + pull mod (grab.hpp / grab_game.hpp, votv_hand_aim.lua look-ray lock)
    page("grab", "Hand pickup", "main");
    tog("grab", "Hand pickup", "grab_on", 1, "On: hold grip + trigger with your hand on a loose object to hold it, let go to drop or throw it. Off: grip is the game's E as before.");
    num("grab", "Reach", "grab_reach_cm", 10, 2, 40, 1, "%.0f cm", "How close your palm must be to an object for the grip to pick it up. More grabs from further away.");
    link("grab", "Pull far objects", "grab_pull", "Aim your palm at an object, hold grip + trigger and flick your wrist: it flies to your hand.");
    link("grab", "Held object", "grab_hold", "Move and turn what you hold in your hand, and choose the hand's pose. For every object, live.");
    link("grab", "Shoulder backpack", "grab_stash", "Let go of a held object over either shoulder to put it in your backpack.");
    link("grab", "Both hands", "grab_hands", "Pick up and pull with either hand, hold an object with both hands, swap hands.");
    link("grab", "Heavy objects", "grab_heavy", "Grip + trigger on a big object: its side pushes/pulls and turns it, its top lifts it, a scrap box handle pushes it.");
    tog("grab", "Vibrate", "grab_haptic", 1, "A short buzz when an object is locked for a pull, grabbed and caught.");
    pct("grab", "Vibration strength", "grab_haptic_amp", 0.35f, "Strength of the pickup buzz.");
    { Row& r = num("grab", "Key tap length", "grab_tap_ms", 60, 20, 300, 10, "%.0f ms", "How long the mod holds the game's use key for a pick-up or drop."); r.dev = true; }
    { Row& r = tog("grab", "Log grabs", "grab_log", 1, "Writes what the grip found to the log (for bug reports)."); r.dev = true; }

    page("grab_heavy", "Heavy objects", "grab");
    tog("grab_heavy", "Move heavy objects", "grab_heavy", 1, "On: grip a big object (crates, scrap box) to move it while you hold grip; let go to drop it. Off: grip is the game's E as before.");
    num("grab_heavy", "Top lifts within", "grab_heavy_top_cm", 15, 2, 60, 1, "%.0f cm", "Grab a heavy object this close to its top and you lift it; lower on its side you push/pull and turn it. Cart handles always push.");
    num("grab_heavy", "Lift strength", "grab_heavy_lift", 10000, 500, 50000, 500, "%.0f", "How hard your hand lifts a heavy object (grip + trigger anywhere except a cart handle). 10000 = as strong as carrying a small item. Less = it sags and drags.");
    num("grab_heavy", "Cart handle reach", "grab_cart_reach_cm", 12, 2, 40, 1, "%.0f cm", "How close your palm must be to a scrap box handle to push it. Elsewhere on the box lifts it. More = handles grab from further away.");
    num("grab_heavy", "Handle in from end", "grab_cart_handle_in", 4, -20, 30, 0.5f, "%.1f cm", "Where the handle bar is: how far in from the box's front/back end. More = further in towards the middle.");
    num("grab_heavy", "Handle below top", "grab_cart_handle_down", 4, -20, 40, 0.5f, "%.1f cm", "Where the handle bar is: how far below the box's top. More = lower.");
    num("grab_heavy", "Handle grab height", "grab_cart_handle_up", 10, 0, 40, 1, "%.0f cm", "How far above the handle bar your hand still grabs it; your hand stays at that height. More = grab higher.");
    tog("grab_heavy", "Turn with hands", "grab_cart_steer", 1, "On: a pushed/dragged heavy object turns with your hands (twist one hand, or move both hands like a cart) and with the right stick turn. Off: it keeps facing one way.");
    num("grab_heavy", "One-hand speed", "grab_heavy_one_pct", 80, 10, 100, 5, "%.0f %%", "Walking speed while pushing or pulling a heavy object with one hand, as % of the game's heavy-drag speed. Two hands always get the game's full speed.");
    tog("grab_heavy", "Hands stick to handles", "grab_cart_pin", 1, "On: a hand gripping a scrap box handle stays on the handle (like the ATV handlebars). Off: the hand follows your controller.");
    link("grab_heavy", "Stuck hand position", "grab_heavy_hand", "Fine-tune where a hand sits when it is stuck on a cart handle.");
    page("grab_heavy_hand", "Stuck hand position", "grab_heavy");
    cm("grab_heavy_hand", "Stuck hand forward / back", "grab_cart_hand_x", 0, "Moves a hand stuck on a handle along its fingers (more = forward). Live.");
    cm("grab_heavy_hand", "Stuck hand right / left", "grab_cart_hand_y", 0, "Moves a hand stuck on a handle sideways (more = to the hand's right). Live.");
    cm("grab_heavy_hand", "Stuck hand up / down", "grab_cart_hand_z", 0, "Moves a hand stuck on a handle towards the back of the hand (more) or the palm (less). Live.");

    page("grab_hold", "Held object", "grab");
    num("grab_hold", "Held distance", "grab_hold_cm", 8, 0, 40, 0.5f, "%.1f cm", "How far in front of the controller a held object sits. More holds it further out of the hand.");
    num("grab_hold", "Size offset", "grab_size_k", 0.5f, 0, 2, 0.05f, "%.2f", "Bigger objects sit this much further out (times their size), so they don't sink into the hand.");
    link("grab_hold", "Left hand placement", "grab_hold_l", "Move and turn what you hold in your LEFT hand. Live, for every object.");
    link("grab_hold", "Right hand placement", "grab_hold_r", "Move and turn what you hold in your RIGHT hand. Live, for every object.");
    tog("grab_hold", "Stick to hand", "grab_exact", 1, "On: a held object stays exactly on your hand. Off: it floats after the hand like in the flat game.");
    num("grab_hold", "Hand pose", "grab_hand_pose", 0, 0, 2, 1, "%.0f", "0 = automatic (fingers close by the object's size, a fist on handles), 1 = always a fist, 2 = the curl below.");
    pct("grab_hold", "Finger curl", "grab_hand_curl", 0.8f, "With Hand pose 2: how far the fingers close around a held object. 100 % is a fist.");
    link("grab_hold", "Grab poses", "grab_pose", "How far the fingers close around small and big objects.");

    for (int h = 0; h < 2; ++h) {   // per-hand held-object placement (grab_ctl_l_* / grab_ctl_r_*), the user's "usual" six
        static const char* grp[2] = {"grab_hold_l", "grab_hold_r"};
        static const char* keys[2][6] = {{"grab_ctl_l_x", "grab_ctl_l_y", "grab_ctl_l_z", "grab_ctl_l_pitch", "grab_ctl_l_yaw", "grab_ctl_l_roll"},
                                         {"grab_ctl_r_x", "grab_ctl_r_y", "grab_ctl_r_z", "grab_ctl_r_pitch", "grab_ctl_r_yaw", "grab_ctl_r_roll"}};
        const char* g = grp[h];
        page(g, h ? "Right hand placement" : "Left hand placement", "grab_hold");
        cm(g, "Forward / back", keys[h][0], 0, "Moves a held object the way the controller points (minus = back towards you).");
        cm(g, "Right / left", keys[h][1], 0, "Moves a held object to the controller's right (minus = left).");
        cm(g, "Up / down", keys[h][2], 0, "Moves a held object up, out of the top of the controller (minus = down).");
        deg(g, "Tilt", keys[h][3], 0, "Tips a held object's front up or down, around the controller's left-right line.");
        deg(g, "Rotation", keys[h][4], 0, "Turns a held object left or right, around the controller's up line.");
        deg(g, "Spin", keys[h][5], 0, "Spins a held object around the way the controller points.");
        if (h) tog(g, "Mirror left hand", "grab_ctl_mirror", 0, "On: the right hand uses the left hand's values, mirrored (the rows above are ignored). Off: the right hand uses its own rows.");
    }

    page("grab_hands", "Both hands", "grab");
    tog("grab_hands", "Either hand", "grab_either_hand", 1, "On: both hands pick up and pull objects. Off: only your main hand does; the other grip is just the button layer.");
    tog("grab_hands", "Hold with both hands", "grab_two_hand", 1, "On: while one hand holds an object, grip + trigger it with the other hand too and both hands move and turn it. Let go with the first hand and the other hand keeps it (swap hands).");
    num("grab_hands", "Second hand reach", "grab_two_reach_cm", 12, 2, 40, 1, "%.0f cm", "How close the second palm must be to the held object for its grip to join. More joins from further away.");
    tog("grab_hands", "Second object", "grab_second", 1, "On: while one hand carries something, the other hand can pick up or pull a second object. Put things on a held tray or plate and they rest on it (tilt it and they slide off).");
    tog("grab_hands", "Catch thrown objects", "grab_catch", 1, "On: close your hand (grip + trigger) as something flies at it (one you threw too) and you catch it. Off: only objects already at your palm when you grip are picked up.");
    num("grab_hands", "Catch wait", "grab_catch_ms", 400, 50, 2000, 50, "%.0f ms", "How long a closed hand keeps waiting for a flying object to arrive. More lets you close the hand earlier.");
    { Row& r = num("grab_hands", "Catch reach ahead", "grab_catch_ahead_ms", 30, 0, 200, 5, "%.0f ms", "A fast object this close to your palm in time counts as in your hand (so it can't slip through between frames)."); r.dev = true; }
    tog("grab_hands", "Use from afar", "grab_far_use", 0, "Off: grip only uses what your hand touches (doors, switches, buttons). On: grip uses whatever the hand points at, up to 2 m away (old way).");
    num("grab_hands", "Touch reach", "grab_use_reach_cm", 30, 5, 100, 5, "%.0f cm", "With Use from afar off: how close your hand must be to a thing for grip to use it. More works from further away.");

    // ---- body slots + inventory bag (bag.hpp / bag_game.hpp, votv_bag.lua)
    page("slots", "Body slots and bag", "main");
    tog("slots", "Inventory bag", "bag_on", 1, "On: put an empty hand at the bag's body slot and press grip + trigger: the bag comes out and your inventory opens over it. Grip + trigger with the bag back at its slot to put it away. Letting go of the grip never drops it. Off: no bag (Y still opens the inventory).");
    choice("slots", "Left shoulder", "bslot_lsh", 1, {"Nothing", "Bag"}, "What you take from over your left shoulder. Letting go of a held object over either shoulder still puts it in your inventory, whatever is set here.");
    choice("slots", "Right shoulder", "bslot_rsh", 0, {"Nothing", "Bag"}, "What you take from over your right shoulder. Letting go of a held object over either shoulder still puts it in your inventory, whatever is set here.");
    choice("slots", "Left hip", "bslot_lhip", 0, {"Nothing", "Bag"}, "What you take from your left hip.");
    choice("slots", "Right hip", "bslot_rhip", 0, {"Nothing", "Bag"}, "What you take from your right hip.");
    choice("slots", "Bag look", "bag_look", 0, {"Auto", "Trash bag", "Backpack"}, "Auto: a black trash bag until you wear a backpack (store, 150 points, in your back equipment slot), then the backpack.");
    link("slots", "Shoulder spots", "grab_stash", "Where the shoulder slots are and how close the hand must be (the same spots as the shoulder stash).");
    link("slots", "Hip spots", "slots_hip", "Where the hip slots are and how close the hand must be.");
    link("slots", "Bag in hand", "bag_hold", "Where the trash bag sits in your hand: forward/back, right/left, up/down, tilt, turn, roll, size. Live.");
    link("slots", "Backpack in hand", "bpk_hold", "Where the backpack sits in your hand: forward/back, right/left, up/down, tilt, turn, roll, size. Live.");
    link("slots", "Inventory screen", "bag_screen", "Where the inventory screen sits over the bag, its size, and whether taking the bag out opens it.");

    page("slots_hip", "Hip spots", "slots");
    num("slots_hip", "Forward / back", "bslot_hip_x", 5, -40, 40, 1, "%.0f cm", "Where the hip slots sit, from your eyes: minus is behind you, plus is in front.");
    num("slots_hip", "Out to the side", "bslot_hip_y", 22, 0, 50, 1, "%.0f cm", "How far out to each side the hip slots sit.");
    num("slots_hip", "Up / down", "bslot_hip_z", -65, -100, 0, 1, "%.0f cm", "How far below your eyes the hip slots sit (minus is lower).");
    num("slots_hip", "Zone size", "bslot_hip_r", 15, 5, 40, 1, "%.0f cm", "How close the hand must be to a hip slot. More is easier to hit.");

    page("bag_hold", "Bag in hand", "slots");
    cm("bag_hold", "Forward / back", "bag_x", -5, "Moves the bag the way the controller points (minus = back towards your wrist). The hand holds the bag's top.");
    cm("bag_hold", "Right / left", "bag_y", 0, "Moves the bag to the controller's right (minus = left).");
    cm("bag_hold", "Up / down", "bag_z", 0, "Moves the bag up (minus = down).");
    deg("bag_hold", "Tilt", "bag_pitch", 0, "Tips the bag forward or back.");
    deg("bag_hold", "Turn", "bag_yaw", 0, "Turns the bag left or right.");
    deg("bag_hold", "Roll", "bag_roll", 0, "Rolls the bag sideways.");
    num("bag_hold", "Size", "bag_scale", 1, 0.2f, 3, 0.05f, "%.2fx", "Size of the bag in your hand (1 = the game's size).");

    page("bpk_hold", "Backpack in hand", "slots");
    cm("bpk_hold", "Forward / back", "bpk_x", -5, "Moves the backpack the way the controller points (minus = back towards your wrist). The hand holds the backpack's top.");
    cm("bpk_hold", "Right / left", "bpk_y", 0, "Moves the backpack to the controller's right (minus = left).");
    cm("bpk_hold", "Up / down", "bpk_z", 0, "Moves the backpack up (minus = down).");
    deg("bpk_hold", "Tilt", "bpk_pitch", 0, "Tips the backpack forward or back.");
    deg("bpk_hold", "Turn", "bpk_yaw", 0, "Turns the backpack left or right.");
    deg("bpk_hold", "Roll", "bpk_roll", 0, "Rolls the backpack sideways.");
    num("bpk_hold", "Size", "bpk_scale", 1, 0.2f, 3, 0.05f, "%.2fx", "Size of the backpack in your hand (1 = the game's size).");

    // Haunt (separate UE4SS mod, own folder): this page only edits its settings file and sends test
    // commands (haunt_link.hpp). Same keys as its flat menu (F7). Without the mod installed these do nothing.
    // No spoilers (user 2026-12-02): scare types 5+ and their tests show only numbers; docs/SCARES.md in the Haunt
    // folder says what they are.
    page("haunt", "Haunt", "main");
    tog("haunt", "Haunt mod", "haunt.enabled", 0, "On: scares can happen (random mode and Discord friends). Off: only the test buttons do anything. Needs the Haunt mod installed (r2modman).");
    tog("haunt", "Allow Discord friends", "haunt.allow_discord", 1, "On: friends can scare you through the Discord companion (Haunt mod must be On). Off: Discord scares are refused.");
    tog("haunt", "Random scares", "haunt.random", 0, "On: a random scare every few minutes, no Discord needed (Haunt mod must be On). Off: none.");
    num("haunt", "Random scare every", "haunt.random_min", 12, 1, 60, 1, "%.0f min", "Average time between random scares (each wait is half to 1.5 times this). More: rarer.");
    num("haunt", "Scare volume", "haunt.volume", 1, 0, 2, 0.1f, "%.1f", "How loud scare sounds are. 1 = as the game plays them.");
    tog("haunt", "Surprise mode", "haunt.surprise", 1, "On: the flat F7 menu hides what the newer scares are (numbers only). Off: names shown there.");
    link("haunt", "Limits", "haunt_lim", "Fear budget, refill speed, max scares per minute, sound distances and timings.");
    link("haunt", "Scare types", "haunt_fx", "Turn single scare types on or off, by number.");
    link("haunt", "Flicker, items", "haunt_flick", "How long placed items stay. How the light flicker scare looks: blinks, a blackout of a few seconds, or a dying light.");
    link("haunt", "Test scares", "haunt_test", "Try each scare yourself. Each fires 3 seconds after you press it, so you can close the menu.");
    act("haunt", "PANIC: stop everything", kActHauntPanic, "Stops what is running, puts lights and power back, and turns the Haunt mod and random scares off.");

    page("haunt_lim", "Haunt: limits", "haunt");
    num("haunt_lim", "Fear budget", "haunt.budget_max", 10, 2, 40, 1, "%.0f pts", "Shared points for scares (small ones cost 1, big ones more). More: more scares in a row before it runs out.");
    num("haunt_lim", "Seconds per point", "haunt.budget_refill", 260, 30, 1200, 10, "%.0f s", "How fast the budget refills: one point every this many seconds (260 s = 4 min 20 s). More: slower, fewer scares.");
    link("haunt_lim", "Budget rules", "haunt_rules", "Gap between big scares, sleep refill, nights in a row, quiet debt, scares that wait while you sleep.");
    num("haunt_lim", "Max scares per minute", "haunt.per_minute", 6, 1, 20, 1, "%.0f", "Hard cap on scares in any minute.");
    num("haunt_lim", "Max items at once", "haunt.spawn_max", 20, 1, 50, 1, "%.0f", "Item scares stop while this many placed items are still lying around.");
    num("haunt_lim", "Sounds nearest", "haunt.snd_near", 2, 1, 20, 1, "%.0f m", "Closest a random scare sound can play. Each sound picks a random distance between nearest and farthest.");
    num("haunt_lim", "Sounds farthest", "haunt.snd_far", 25, 2, 60, 1, "%.0f m", "Farthest a random scare sound can play.");
    num("haunt_lim", "Discord sounds volume", "haunt.remote_volume", 0.8, 0, 2, 0.1f, "%.1f", "How loud Discord soundboard sounds and voice clips are (times Scare volume).");
    tog("haunt_lim", "Mute Discord during soundboard", "haunt.mute_discord", 1, "On: while a friend's soundboard sound plays in your game, HauntBot mutes Discord on your PC (voices too, a few seconds), so you hear it only in the game. Off: you also hear it in Discord.");
    num("haunt_lim", "Voice clip longest", "haunt.voice_seconds", 10, 3, 30, 1, "%.0f s", "A friend's /voice clip stops after this long.");

    page("haunt_rules", "Haunt: budget rules", "haunt_lim");
    num("haunt_rules", "Gap between big scares", "haunt.big_gap", 600, 0, 3600, 60, "%.0f s", "After a big scare (6 points or more) no other big scare can happen for this long. 0 = no gap.");
    tog("haunt_rules", "Sleep refills half", "haunt.sleep_refill", 1, "On: going to sleep at night and waking in daytime gives your friends back half of their missing fear points (2/10 becomes 6/10). Off: sleeping does nothing.");
    tog("haunt_rules", "Nights in a row refill more", "haunt.sleep_streak", 1, "On: sleeping through several nights in a row gives back more each time: half of the missing points the first night, 65 % the second, 80 % from the third. A night you stay up starts again at half. Off: always half.");
    num("haunt_rules", "Quiet debt after", "haunt.quiet_min", 60, 0, 240, 10, "%.0f min", "After this long with no scare at all, the fear budget keeps filling past its maximum (see extra points), so friends can chain big scares. 0 = off.");
    num("haunt_rules", "Quiet debt extra points", "haunt.quiet_extra", 4, 1, 20, 1, "%.0f pts", "How far past the fear budget it can fill after a quiet stretch (10 + 4 = 14). Extra points stay until spent.");
    tog("haunt_rules", "Scares wait while asleep/paused", "haunt.queue_on", 1, "On: a friend's scare that comes while you sleep, the game is paused or you use a screen waits and plays when that is over (one every 5-10 s). Off: it is refused.");
    num("haunt_rules", "Waiting scares at most", "haunt.queue_max", 5, 1, 20, 1, "%.0f", "How many friends' scares can wait at once. More are refused.");
    num("haunt_rules", "Waiting scares kept", "haunt.queue_min", 10, 1, 120, 1, "%.0f min", "A waiting scare older than this is dropped instead of played.");

    page("haunt_fx", "Haunt: scare types", "haunt");
    tog("haunt_fx", "Scare 1: sounds", "haunt.fx_sound", 1, "On: whispers, footsteps, screams, laughs from around you. Off: none.");
    tog("haunt_fx", "Scare 2: flicker lights", "haunt.fx_flicker", 1, "On: lights near you flicker. Off: none.");
    tog("haunt_fx", "Scare 3: doors", "haunt.fx_door", 1, "On: a plain door 3-20 m away slams shut or opens. Story and keypad doors are never touched. Off: none.");
    tog("haunt_fx", "Scare 4: items appear", "haunt.fx_spawn", 1, "On: creepy items appear behind you. Off: none.");
    tog("haunt_fx", "Scare 5", "haunt.fx_figure", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx", "Scare 6", "haunt.fx_ghost", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx", "Scare 7", "haunt.fx_sting", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx", "Scare 8", "haunt.fx_breath", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx", "Scare 9", "haunt.fx_stalker", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx", "Scare 10", "haunt.fx_switch", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    link("haunt_fx", "More scare types", "haunt_fx2", "Scare types 11 to 28 (16 and 17: Discord soundboard and voice clips).");
    page("haunt_fx2", "Haunt: more scare types", "haunt_fx");
    tog("haunt_fx2", "Scare 11", "haunt.fx_power", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx2", "Scare 12", "haunt.fx_throw", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx2", "Scare 13", "haunt.fx_knock", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx2", "Scare 14", "haunt.fx_email", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx2", "Scare 15", "haunt.fx_hunt", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    num("haunt_fx2", "Scares 5-6 nearest", "haunt.figure_near", 8, 3, 40, 1, "%.0f m", "Closest scares 5 and 6 can appear. Each time picks a random distance between nearest and farthest, in a random direction.");
    num("haunt_fx2", "Scares 5-6 farthest", "haunt.figure_far", 22, 4, 60, 1, "%.0f m", "Farthest scares 5 and 6 can appear.");
    tog("haunt_fx2", "Scare 16: Discord soundboard", "haunt.fx_soundboard", 1, "On: soundboard sounds your Haunter friends play in a Discord voice channel play in your game from a random spot (needs HauntBot). Off: none.");
    tog("haunt_fx2", "Scare 17: Discord voice clips", "haunt.fx_voice", 1, "On: voice clips friends send with /voice play from a random spot (needs HauntBot). Off: none.");
    link("haunt_fx2", "Scare types 18-28", "haunt_fx3", "Scare types 18 to 28.");
    page("haunt_fx3", "Haunt: scare types 18-28", "haunt_fx2");
    tog("haunt_fx3", "Scare 18", "haunt.fx_lights_out", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 19", "haunt.fx_trip", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 20", "haunt.fx_flashlight_flicker", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 21", "haunt.fx_tip", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 22", "haunt.fx_moved", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 23", "haunt.fx_bang", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 24: cupboard", "haunt.fx_cupboard", 1, "On: a cupboard, locker or fridge door near you can open or slam. Off: never.");
    tog("haunt_fx3", "Scare 25: cupboards", "haunt.fx_cupboards", 1, "On: several cupboards, lockers and fridge doors near you can open and slam. Off: never.");
    tog("haunt_fx3", "Scare 26", "haunt.fx_water", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 27", "haunt.fx_light_on", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx3", "Scare 28", "haunt.fx_doorside", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    link("haunt_fx2", "Scare types 29-38", "haunt_fx4", "Scare types 29 to 38: the big ones (friends only, never random).");
    page("haunt_fx4", "Haunt: scare types 29-38", "haunt_fx2");
    tog("haunt_fx4", "Scare 29", "haunt.fx_chase", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 30", "haunt.fx_false_hunt", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 31", "haunt.fx_lockdown", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 32", "haunt.fx_storm", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 33", "haunt.fx_dont_look", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 34", "haunt.fx_mannequin", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 35", "haunt.fx_ceiling", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 36", "haunt.fx_eyes", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 37", "haunt.fx_presence", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx4", "Scare 38", "haunt.fx_fog_hunt", 1, "On: this scare type can happen. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    link("haunt_fx4", "Scare types 39-43", "haunt_fx5", "Scare types 39 to 43.");

    page("haunt_fx5", "Haunt: scare types 39-43", "haunt_fx4");
    tog("haunt_fx5", "Scare 39", "haunt.fx_atv_light", 1, "On: this ATV scare can happen while you ride. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx5", "Scare 40", "haunt.fx_atv_moved", 1, "On: this ATV scare can happen while you are far from your ATV. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx5", "Scare 41", "haunt.fx_atv_engine", 1, "On: this ATV scare can happen while you ride. Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx5", "Scare 42", "haunt.fx_interference", 1, "On: this scare type can happen (friends only, never random). Off: never. (What it is: docs/SCARES.md in the Haunt folder, spoilers.)");
    tog("haunt_fx5", "Scare 43: Asmongold", "haunt.fx_asmongold", 1, "On: friends can send 1 to 5 roaches near you. Off: never.");
    link("haunt_fx5", "Scare 42 settings", "haunt_s42", "Distances, look times, static volume and progress of scare 42.");

    page("haunt_s42", "Haunt: scare 42", "haunt_fx5");
    num("haunt_s42", "Progress", "haunt.interf_stage", 0, 0, 10, 1, "%.0f", "How far scare 42 has come: 0 = farthest. Goes up by one each time you actually notice it. Set to 0 (or press Reset progress) to start over.");
    act("haunt_s42", "Reset progress", kActHauntTest + 44, "Sets the progress back to 0 now.");
    num("haunt_s42", "Auto reset after", "haunt.interf_reset_h", 2, 0, 24, 1, "%.0f h", "Progress goes back to 0 when scare 42 was not noticed for this many hours (also while the game is closed). 0 = never.");
    num("haunt_s42", "First distance", "haunt.interf_far", 40, 10, 80, 1, "%.0f m", "How far away it starts at progress 0.");
    num("haunt_s42", "Closest distance", "haunt.interf_near", 6, 3, 30, 1, "%.0f m", "The closest it ever gets (last step).");
    num("haunt_s42", "Steps to closest", "haunt.interf_steps", 5, 1, 10, 1, "%.0f", "How many times you must notice it before it reaches the closest distance.");
    num("haunt_s42", "Look time far", "haunt.interf_look_far", 4, 0.5, 15, 0.5f, "%.1f s", "At progress 0: how long you can look at it before it is gone.");
    num("haunt_s42", "Look time close", "haunt.interf_look_near", 2, 0.5, 15, 0.5f, "%.1f s", "At the last step: how long you can look at it before it is gone.");
    link("haunt_s42", "More scare 42 settings", "haunt_s42b", "Static volume, how long it stays unseen, indoors, sting, moving.");

    page("haunt_s42b", "Haunt: scare 42 (more)", "haunt_s42");
    num("haunt_s42b", "Static start volume", "haunt.interf_vol_start", 0.1, 0, 1, 0.05f, "%.2f", "How loud the noise is while you have not looked yet.");
    num("haunt_s42b", "Static max volume", "haunt.interf_vol_max", 1, 0.1, 2, 0.1f, "%.1f", "How loud the noise gets while you keep looking.");
    num("haunt_s42b", "Gone if unseen after", "haunt.interf_unseen", 90, 20, 300, 10, "%.0f s", "If you never notice it, it leaves after this long (progress does not go up).");
    tog("haunt_s42b", "Indoors too", "haunt.interf_indoors", 1, "On: it can also appear inside, in your room or the next one. Off: only when you are outside.");
    tog("haunt_s42b", "Sting when seen close", "haunt.interf_sting", 1, "On: from progress 2, the jump sting plays the moment you first see it (within 15 m). Off: silent apart from the noise.");
    tog("haunt_s42b", "Moves once when unseen", "haunt.interf_move", 1, "On: from progress 3, after you saw it and looked away, it stands somewhere else, a bit closer. Off: it stays put.");
    choice("haunt_s42b", "Look", "haunt.interf_look", 0, {"Model", "Stand-in"}, "Model: the tall figure model, built in the game like a 3D-printed model. Stand-in: the game's own shadow figure, a bit taller (use it if the model looks wrong).");

    page("haunt_flick", "Haunt: flicker, items", "haunt");
    choice("haunt_flick", "Flicker style", "haunt.flicker_mode", 0, {"Random", "Blinks", "Blackout", "Dying light"}, "Random: one of the three each time. Blinks: lights blink a few times, each off for a different length. Blackout: lights go out for a few seconds (sometimes a bulb sparks first). Dying light: blinks, a blackout, then weak blinks back on.");
    num("haunt_flick", "Blackout shortest", "haunt.flicker_off_min", 2, 1, 20, 1, "%.0f s", "Shortest time the lights stay out in a blackout.");
    num("haunt_flick", "Blackout longest", "haunt.flicker_off_max", 10, 1, 30, 1, "%.0f s", "Longest time the lights stay out in a blackout. Each blackout picks a random time between shortest and longest.");
    num("haunt_flick", "Most blinks in a row", "haunt.flicker_blinks", 6, 1, 12, 1, "%.0f", "Most blinks in one flicker. Each flicker picks 2 up to this many.");
    num("haunt_flick", "Flicker reach", "haunt.flicker_radius", 25, 5, 80, 5, "%.0f m", "Lights within this distance flicker. Less: only the room you are in.");
    num("haunt_flick", "Scare 18 reach", "haunt.lightsout_radius", 30, 5, 100, 5, "%.0f m", "How far scare 18 reaches. 30 m covers the base.");
    num("haunt_flick", "Items vanish from", "haunt.items_gone_min", 5, 1, 120, 1, "%.0f min", "Items the item scare placed disappear again after a random time between from and to. Shortest time.");
    num("haunt_flick", "Items vanish to", "haunt.items_gone_max", 60, 0, 240, 5, "%.0f min", "Longest time before a placed item disappears. 0 = placed items stay.");
    num("haunt_flick", "Scare 11 shortest", "haunt.power_min", 5, 2, 60, 1, "%.0f s", "Shortest time scare 11 lasts. Each time picks a random length between shortest and longest.");
    num("haunt_flick", "Scare 11 longest", "haunt.power_max", 20, 2, 120, 1, "%.0f s", "Longest time scare 11 lasts.");
    tog("haunt_flick", "Scare 36 power-off sound", "haunt.eyes_power_snd", 1, "On: when scare 36 puts the lights out, you hear the same sound the base makes when its power goes out. Off: silent.");

    // Tests fire 3 s after the press, with fixed placement (normal scares are random). Ids: haunt_link.hpp kTests.
    page("haunt_test", "Haunt: test scares", "haunt");
    act("haunt_test", "Whisper behind you", kActHauntTest + 0, "Whispers about 4 m behind you, 3 s after pressing.");
    act("haunt_test", "Footsteps on your left", kActHauntTest + 1, "Slow footsteps about 5 m to your left, 3 s after pressing.");
    act("haunt_test", "Laugh on your right", kActHauntTest + 2, "A laugh about 5 m to your right, 3 s after pressing.");
    act("haunt_test", "Far-away scream", kActHauntTest + 3, "A scream about 20 m away in a random direction, 3 s after pressing.");
    act("haunt_test", "Flicker lights", kActHauntTest + 4, "Lights within the flicker reach flicker, 3 s after pressing.");
    act("haunt_test", "Slam or open a door", kActHauntTest + 5, "A plain door 3-20 m away slams shut (or opens), 3 s after pressing.");
    act("haunt_test", "Item behind you", kActHauntTest + 6, "A creepy item appears about 2 m behind you, 3 s after pressing.");
    act("haunt_test", "Random scare", kActHauntTest + 18, "One random scare from the types that are on, 3 s after pressing.");
    link("haunt_test", "Test scares 5 to 15", "haunt_test2", "One button per newer scare type, by number (no spoilers).");
    link("haunt_test", "Test scares 18 to 28", "haunt_test3", "One button per scare type 18-28 (no spoilers).");
    link("haunt_test", "Test scares 29 to 38", "haunt_test4", "One button per big scare type 29-38 (no spoilers).");
    page("haunt_test2", "Haunt: test scares 5-15", "haunt_test");
    act("haunt_test2", "Test scare 5", kActHauntTest + 7, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 6", kActHauntTest + 8, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 7", kActHauntTest + 9, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 8", kActHauntTest + 10, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 9", kActHauntTest + 11, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 10", kActHauntTest + 12, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 11", kActHauntTest + 13, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 12", kActHauntTest + 14, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 13", kActHauntTest + 15, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 14", kActHauntTest + 16, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test2", "Test scare 15", kActHauntTest + 17, "Fires 3 s after pressing, so you can close the menu first.");
    page("haunt_test3", "Haunt: test scares 18-28", "haunt_test");
    act("haunt_test3", "Test scare 18", kActHauntTest + 19, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test3", "Test scare 19", kActHauntTest + 20, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test3", "Test scare 20", kActHauntTest + 21, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test3", "Test scare 21", kActHauntTest + 22, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test3", "Test scare 22", kActHauntTest + 23, "Fires 3 s after pressing. Look away from the room after pressing, then look back.");
    act("haunt_test3", "Test scare 23", kActHauntTest + 24, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test3", "Test cupboard", kActHauntTest + 25, "Opens or slams one cupboard, locker or fridge door within 15 m, 3 s after pressing.");
    act("haunt_test3", "Test cupboards", kActHauntTest + 26, "Opens and slams several cupboards, lockers and fridge doors within 15 m, 3 s after pressing.");
    act("haunt_test3", "Test scare 26", kActHauntTest + 27, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test3", "Test scare 27", kActHauntTest + 28, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test3", "Test scare 28", kActHauntTest + 29, "Fires 3 s after pressing. Stand near a closed door, then go and look behind it.");
    page("haunt_test4", "Haunt: test scares 29-38", "haunt_test");
    act("haunt_test4", "Test scare 29", kActHauntTest + 30, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test4", "Test scare 30", kActHauntTest + 31, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test4", "Test scare 31", kActHauntTest + 32, "Fires 3 s after pressing, so you can close the menu first. Needs a door 2-15 m away.");
    act("haunt_test4", "Test scare 32", kActHauntTest + 33, "Fires 3 s after pressing, so you can close the menu first. Only works during a thunderstorm.");
    act("haunt_test4", "Test scare 33", kActHauntTest + 34, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test4", "Test scare 34", kActHauntTest + 35, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test4", "Test scare 35", kActHauntTest + 36, "Fires 3 s after pressing, so you can close the menu first. Only works indoors.");
    act("haunt_test4", "Test scare 36", kActHauntTest + 37, "Fires 3 s after pressing, so you can close the menu first. Needs lights on near you.");
    act("haunt_test4", "Test scare 37", kActHauntTest + 38, "Fires 3 s after pressing, so you can close the menu first.");
    act("haunt_test4", "Test scare 38", kActHauntTest + 39, "Fires 3 s after pressing, so you can close the menu first. Only works in fog.");
    link("haunt_test4", "Test scares 39 to 43", "haunt_test5", "Scares 39 to 43 (no spoilers).");

    page("haunt_test5", "Haunt: test scares 39-43", "haunt_test4");
    act("haunt_test5", "Test scare 39", kActHauntTest + 40, "Fires 3 s after pressing. Ride the ATV with its headlights on.");
    act("haunt_test5", "Test scare 40", kActHauntTest + 41, "Fires 3 s after pressing. Park the ATV and walk at least 5 m away.");
    act("haunt_test5", "Test scare 41", kActHauntTest + 42, "Fires 3 s after pressing. Ride the ATV; it stops when you stop.");
    act("haunt_test5", "Test scare 42", kActHauntTest + 43, "Fires 3 s after pressing, at the current progress, behind you. Turn around. Testing never changes the progress.");
    act("haunt_test5", "Test scare 43: Asmongold", kActHauntTest + 45, "3 roaches near you, 3 s after pressing.");

    // View overlays on the eyes (view_overlay_game.hpp, docs/VIEW-OVERLAYS.md)
    page("vov", "View overlays", "main");
    tog("vov", "Show on your eyes", "vov_on", 1, "On: damage red and similar effects show right on your view (both eyes), and the flat HUD square no longer shows them. Off: the game's flat version, as before.");
    tog("vov", "Hit flash", "vov_dmg", 1, "On: a red flash at the edge you were hit from. Off: no hit flash.");
    pct("vov", "Hit flash strength", "vov_dmg_k", 1, "How strong the hit flash is. 100 % = as the game draws it.");
    tog("vov", "Low health edges", "vov_tunnel", 1, "On: red edges round your view while your health is low (stronger the lower it is). Off: none.");
    pct("vov", "Low health edges strength", "vov_tunnel_k", 1, "How strong the low health edges are. 100 % = as the game draws it.");
    tog("vov", "Heal flash", "vov_heal", 1, "On: a short flash when you heal. Off: none.");
    pct("vov", "Heal flash strength", "vov_heal_k", 1, "How strong the heal flash is. 100 % = as the game draws it.");
    num("vov", "Distance", "vov_dist", 20, 8, 100, 1, "%.0f cm", "How far in front of your eyes the effects are drawn. Things closer than this (a hand right at your face) cover them.");
    num("vov", "Width", "vov_fov_w", 100, 40, 160, 2, "%.0f deg", "How wide the effects reach across your view. More: the edges sit further out to the sides.");
    num("vov", "Height", "vov_fov_h", 90, 40, 160, 2, "%.0f deg", "How high the effects reach across your view. More: the edges sit further up and down.");

    // 3D HUD (world_ui_game.hpp, docs/HUD-INVENTORY.md): game screens on world panels, clicked with a laser.
    page("hud3d", "3D HUD", "main");
    tog("hud3d", "3D HUD", "hud3d_on", 1, "On: game screens that have a place in the world leave the flat HUD and show there (for now: the inventory over the bag). Off: everything stays on the flat HUD.");
    link("hud3d", "Inventory screen", "bag_screen", "Where the inventory sits over the bag, its size, and whether taking the bag out opens it.");
    link("hud3d", "Look-at text", "hud3d_look", "The name and info of what you look at (wall clock: weekday and day number) on a small card at that thing instead of the flat HUD.");
    link("hud3d", "Wrist watch", "hud3d_watch", "Time, weekday, day number and food / sleep / health on a watch on your wrist instead of the flat HUD.");
    link("hud3d", "Compass", "hud3d_compass", "The game's compass as a needle floating over the back of your hand (same hand as the watch).");
    link("hud3d", "Server mini games", "hud3d_mg", "The server repair mini games on a screen in the world towards the server, clicked with the laser.");
    link("hud3d", "Safe, ATM, alarm clock", "hud3d_pop", "The safe's dial, the ATM and the table alarm clock on a screen at the thing itself, clicked with the laser.");
    link("hud3d", "Way out (hold B)", "hud3d_escape", "Holding B closes any game screen that is open (mini game, safe, inventory...) and unpauses the game, if you get stuck.");
    tog("hud3d", "Hide FPS counter", "hud3d_fps", 1, "On: the game's FPS number on the flat HUD is hidden. Off: it shows when the game's own setting shows it.");
    link("hud3d", "Screens and laser", "hud3d_laser", "How moved game screens look and lay out, and the laser that clicks them.");

    page("hud3d_laser", "Screens and laser", "hud3d");
    choice("hud3d_laser", "Look", "hud3d_blend", 2, {"Solid", "Cut-out", "See-through"}, "How a screen in the world is drawn. See-through: its empty parts are invisible and shaded parts let the world show through. Cut-out: sharp edges, no shading. Solid: a full rectangle. Applies the next time a screen opens.");
    tog("hud3d_laser", "Hide background", "hud3d_bg", 1, "On: the dark see-through shading a screen has behind it on the flat HUD is hidden while it is in the world (e.g. behind the inventory over the bag). Off: it stays. Applies the next time a screen opens.");
    num("hud3d_laser", "Layout width", "hud3d_px_w", 1920, 640, 3840, 80, "%.0f px", "Screen width the game lays a moved screen out at. 1920 = the game's normal layout. Less: everything is bigger and packed closer. Applies the next time a screen opens.");
    num("hud3d_laser", "Layout height", "hud3d_px_h", 1080, 360, 2160, 45, "%.0f px", "Screen height the game lays a moved screen out at. 1080 = the game's normal layout. Applies the next time a screen opens.");
    tog("hud3d_laser", "Laser beam", "hud3d_beam", 1, "On: a blue beam shows where the laser points while a world screen is up. Off: no beam (clicks still work).");
    num("hud3d_laser", "Laser reach", "hud3d_reach", 300, 50, 500, 10, "%.0f cm", "How far the laser reaches. More: you can click screens further away.");
    num("hud3d_laser", "Scroll stick push", "hud3d_wheel_push", 0.6f, 0.2f, 1, 0.05f, "%.2f", "How far to push the laser hand's stick up or down to scroll a world screen. Less: scrolls with a lighter push.");
    num("hud3d_laser", "Double-click time", "hud3d_dbl_ms", 400, 0, 500, 25, "%.0f ms", "Two trigger presses on the same spot within this time are a double-click (in the inventory: use / open the item). 0 = no double-click. The game allows up to 500 ms.");
    num("hud3d_laser", "Scroll repeat", "hud3d_wheel_ms", 200, 80, 600, 20, "%.0f ms", "Time between scroll steps while the stick stays pushed. Less: scrolls faster.");

    page("hud3d_watch", "Wrist watch", "hud3d");
    choice("hud3d_watch", "Watch", "hud3d_watch", 1, {"Off", "Time with the game's watch", "Time always"}, "Time with the game's watch: the time and day show only while you wear the game's watch (as on the flat HUD). Time always: without the watch too. Off: the flat HUD shows the clock and stats as before.");
    tog("hud3d_watch", "Food, sleep, health", "hud3d_watch_stats", 1, "On: food, sleep and health show on the watch and leave the flat HUD. Off: they stay on the flat HUD.");
    choice("hud3d_watch", "Wrist", "hud3d_watch_hand", 0, {"Left", "Right"}, "Which wrist wears the watch.");
    num("hud3d_watch", "Size", "hud3d_watch_size", 7, 3, 20, 0.5f, "%.1f cm", "How wide the watch face is.");
    num("hud3d_watch", "Towards elbow", "hud3d_watch_back", 4, -5, 20, 0.5f, "%.1f cm", "How far from the wrist joint up your arm the watch sits (minus = onto the hand).");
    num("hud3d_watch", "Up / down", "hud3d_watch_lift", 2.5f, 0, 10, 0.5f, "%.1f cm", "How far above the wrist the face floats. More if it sinks into the hand.");
    num("hud3d_watch", "Turn on arm", "hud3d_watch_turn", 0, -180, 180, 5, "%.0f deg", "Turns the watch around your arm. 0 = back of the wrist, 90 = thumb side, 180 = inside of the wrist.");

    page("hud3d_compass", "Compass", "hud3d");
    choice("hud3d_compass", "Compass", "hud3d_compass", 1, {"Off", "With the game's compass", "Always"}, "With the game's compass: the needle shows only while you wear the game's compass (as on the flat HUD). Always: without it too. It points north, or to the radar / console target when one is set, like the game's. Off: the flat HUD shows it.");
    num("hud3d_compass", "Size", "hud3d_compass_size", 5, 2, 15, 0.5f, "%.1f cm", "How wide the compass is.");
    num("hud3d_compass", "Towards fingers", "hud3d_compass_fwd", 3, -15, 15, 0.5f, "%.1f cm", "How far from the wrist joint towards your fingers it floats (minus = up the arm).");
    num("hud3d_compass", "Up / down", "hud3d_compass_lift", 4, 0, 15, 0.5f, "%.1f cm", "How high above the back of your hand it floats.");

    page("hud3d_pop", "Safe, ATM, alarm clock", "hud3d");
    tog("hud3d_pop", "At the object", "hud3d_pop", 1, "On: the safe's dial, the ATM and the alarm clock open on a screen at the thing itself; click with the laser, stick = mouse wheel (turns the safe dial), Escape closes. Off: they show on the flat HUD as before.");
    tog("hud3d_pop", "Every other screen", "hud3d_pop_any", 1, "On: any other game screen that would open on the flat HUD (crowbar, bolt, printer, crafting, radio...) opens on a screen where you look instead, clicked with the laser; Escape or holding B closes it. Off: those stay on the flat HUD.");
    num("hud3d_pop", "Size", "hud3d_pop_size", 50, 20, 150, 5, "%.0f cm", "How wide the screen is.");
    num("hud3d_pop", "Towards you", "hud3d_pop_toward", 35, 0, 150, 5, "%.0f cm", "How far the screen comes out from the thing towards your eyes.");

    page("hud3d_escape", "Way out (hold B)", "hud3d");
    tog("hud3d_escape", "Hold B to close", "hud3d_escape", 1, "On: holding B closes the open game screen the game's way; if the game stays paused or the screen stays, the mod closes it and unpauses. The pause menu is left alone. Off: B only does what the game uses it for.");
    num("hud3d_escape", "Hold time", "hud3d_escape_ms", 1500, 500, 5000, 100, "%.0f ms", "How long to hold B.");

    page("hud3d_mg", "Server mini games", "hud3d");
    tog("hud3d_mg", "Mini games in the world", "hud3d_mg", 1, "On: a server repair mini game opens on a screen in the world towards the server; click it with the laser, Escape quits it. Off: it shows on the flat HUD as before.");
    tog("hud3d_mg", "Mouse follows laser", "hud3d_mg_mouse", 1, "On: in the wires and maze games the real mouse is moved to where the laser points (those two games read the mouse itself). Off: they ignore the laser's movement.");
    num("hud3d_mg", "Size", "hud3d_mg_size", 80, 30, 200, 5, "%.0f cm", "How wide the mini game screen is.");
    num("hud3d_mg", "Distance", "hud3d_mg_dist", 70, 30, 200, 5, "%.0f cm", "How far from your eyes, towards the server, the screen opens.");
    num("hud3d_mg", "Below eyes", "hud3d_mg_down", 15, -50, 80, 5, "%.0f cm", "How far below eye height the screen opens (minus = above).");

    page("hud3d_look", "Look-at text", "hud3d");
    tog("hud3d_look", "Text at the object", "hud3d_look", 1, "On: the name and info of what you look at show on a small card at that thing, and leave the flat HUD. Off: they show on the flat HUD as before.");
    tog("hud3d_look", "Hide the square", "hud3d_look_box", 1, "On: the flat HUD's square around what you look at is hidden too (it can't line up in VR). Off: the square stays.");
    choice("hud3d_look", "Highlight", "hud3d_look_mode", 0, {"Glow", "Vanilla squares", "Both"}, "Glow: what your palm can pull glows (as before). Vanilla squares: the game's corner square around what you look at, drawn in 3D at the object, with its info card on top; no glow. Both: square and glow.");
    num("hud3d_look", "Card size", "hud3d_look_size", 0.2f, 0.05f, 0.6f, 0.01f, "%.2f", "How big the card is for its distance (0.20 = 20 cm wide at 1 m away). More: bigger text.");
    num("hud3d_look", "Up / down", "hud3d_look_up", 10, -30, 60, 1, "%.0f cm", "How far above the point you look at the card sits (minus = below).");
    num("hud3d_look", "Towards you", "hud3d_look_toward", 10, 0, 100, 1, "%.0f cm", "How far the card comes out from the thing towards your eyes, so it isn't hidden inside it.");
    tog("hud3d_look", "Wall clock day", "hud3d_look_clock", 1, "On: looking at the base's digital wall clock always shows the day number and weekday on the card (Day: 12, Friday), worked out the same way the game does. Off: only what the game's HUD text says.");

    page("bag_screen", "Inventory screen", "slots");
    tog("bag_screen", "Open inventory", "bag_open_inv", 1, "On: taking the bag out opens your inventory, putting it back closes it. Off: Y opens it.");
    tog("bag_screen", "Screen over bag", "bag_screen_on", 1, "On: while the bag is out, only the inventory leaves the flat HUD and sits over the bag's opening (the rest of the HUD stays put). Point at it with the other hand: trigger clicks, A/X right-clicks, stick scrolls. Off: it shows on the flat HUD.");
    tog("bag_screen", "Follow the bag", "bag_screen_follow", 1, "On: the screen moves with the bag. Off: it stays where it opened.");
    num("bag_screen", "Up / down", "bag_screen_up", 20, -60, 100, 1, "%.0f cm", "How far above the bag's opening the screen's middle sits.");
    num("bag_screen", "Right / left", "bag_screen_right", 0, -100, 100, 1, "%.0f cm", "Moves the screen right of the bag (minus = left).");
    num("bag_screen", "Away / closer", "bag_screen_away", 0, -50, 100, 1, "%.0f cm", "Moves the screen further from you than the bag (minus = closer).");
    num("bag_screen", "Size", "bag_screen_size", 0.6f, 0.2f, 4, 0.05f, "%.2f m", "Width of the inventory screen over the bag (the whole inventory layout; its empty parts are see-through).");
    tog("bag_screen", "Y opens inventory", "ctl_y_inventory", 1, "On: the Y button opens and closes your inventory, as before. Off: only the bag does (Y is then free; left grip + Y still zooms).");
    num("bag_screen", "Smoothing", "bag_screen_smooth", 0.1f, 0, 1, 0.05f, "%.2f s", "How gently the screen follows the bag. More: steadier, lags behind more. 0: sticks to the bag exactly.");
    tog("bag_screen", "Face my eyes", "bag_screen_tilt", 1, "On: the screen leans back to face your eyes. Off: it stands upright.");
    tog("bag_screen", "Y inventory in the world", "hud3d_inv_y", 1, "On: the inventory opened with Y (bag not in hand) sits on a screen in front of you, used with the laser like the one over the bag; Y or Esc closes it. Off: it stays on the flat HUD.");

    page("grab_stash", "Shoulder backpack", "grab");
    tog("grab_stash", "Shoulder backpack", "stash_on", 1, "On: hold an object, reach over either shoulder (you feel a buzz) and let go: it goes into your backpack. Off: it just drops there.");
    num("grab_stash", "Zone size", "stash_r_cm", 18, 5, 40, 1, "%.0f cm", "How big the area over each shoulder is. More is easier to hit, but may catch objects you meant to drop near your head.");
    num("grab_stash", "Forward / back", "stash_x", -10, -40, 40, 1, "%.0f cm", "Where the zones sit, from your eyes: minus is behind you, plus is in front.");
    num("grab_stash", "Out to the side", "stash_y", 18, 0, 50, 1, "%.0f cm", "How far out to each side of your head the zones sit.");
    num("grab_stash", "Up / down", "stash_z", -15, -60, 20, 1, "%.0f cm", "How far below your eyes the zones sit (minus is lower).");

    page("grab_pull", "Pull far objects", "grab");
    tog("grab_pull", "Pull", "pull_on", 1, "On: grip + trigger while your palm aims at a far object locks it; flick your wrist or pull your hand back and it flies to you. Grip + trigger when it arrives to catch it.");
    choice("grab_pull", "Aim with", "pull_palm", 1, {"Pointing", "Palm"}, "Palm: only the object your open palm faces can be pulled. Pointing: the object the controller points at (old way).");
    num("grab_pull", "Palm aim width", "pull_cone_deg", 12, 2, 40, 1, "%.0f deg", "How far off your palm's line an object may be and still be picked. More is easier to hit, less is more precise.");
    num("grab_pull", "Pull range", "pull_range_cm", 200, 50, 200, 10, "%.0f cm", "The farthest object you can pull. 200 cm is as far as the game itself lets you reach.");
    num("grab_pull", "Palm facing out", "pull_face_deg", 60, 10, 90, 5, "%.0f deg", "How squarely your palm must face away from you before it aims. Less: only a clearly open palm aims, so normal pointing is never taken over.");
    tog("grab_pull", "Highlight target", "pull_highlight", 1, "On: the object your palm aims at glows in the world (the game's own highlight glow), so you see what you'll pull.");
    num("grab_pull", "Highlight size", "pull_highlight_size", 1, 0.2f, 4, 0.1f, "%.1fx", "How big the glow on the pull target is.");
    num("grab_pull", "Flick speed", "pull_flick_dps", 300, 100, 1200, 25, "%.0f deg/s", "How fast you must turn your wrist to pull. Less pulls with a gentler flick.");
    num("grab_pull", "Pull-back speed", "pull_flick_cms", 120, 40, 500, 10, "%.0f cm/s", "How fast you must move your hand towards you to pull. Less pulls with a slower tug.");
    num("grab_pull", "Lock delay", "pull_arm_ms", 120, 0, 1000, 10, "%.0f ms", "Hand movement this soon after the grip press is ignored, so the press itself can't pull.");
    link("grab_pull", "Catch and carry", "grab_catch", "Flight time, catching a pulled object, and what happens when the game picks something up from afar.");

    page("grab_catch", "Catch and carry", "grab_pull");
    num("grab_catch", "Flight time", "pull_time_s", 0.45f, 0.1f, 2, 0.05f, "%.2f s", "How long a pulled object takes to reach your hand. Less is faster.");
    num("grab_catch", "Catch time", "pull_catch_ms", 500, 0, 2000, 50, "%.0f ms", "You can open your hand while it flies. When it arrives you have this long to close the grip and catch it; after that it drops.");
    tog("grab_catch", "Floating carry", "grab_far_carry", 0, "Off: the game may only carry what your hand holds; anything it picks up from afar (floating in front of you) is dropped at once. On: the flat game's floating carry comes back.");
    num("grab_catch", "Take-over distance", "grab_adopt_cm", 25, 5, 60, 5, "%.0f cm", "If the game picks something up this close to your gripping hand, it goes into your hand instead of being dropped.");

    page("grab_pose", "Grab poses", "grab_hold");
    pct("grab_pose", "Small object curl", "grab_curl_small", 0.95f, "How far the fingers close around a small object (a can, a cup). 100 % is a fist.");
    pct("grab_pose", "Big object curl", "grab_curl_large", 0.3f, "How far the fingers close around a big object (a box). Less opens the hand more.");
    num("grab_pose", "Small size", "grab_size_small", 1.5f, 0.5f, 10, 0.5f, "%.1f cm", "Objects this thick or thinner get the small curl (half-size of the object's middle side).");
    num("grab_pose", "Big size", "grab_size_large", 12, 3, 50, 1, "%.0f cm", "Objects this thick or bigger get the big curl; sizes between blend.");
    tog("grab_pose", "Hold by grip spot", "grab_grip", 1, "On: an object stays in your hand where you took it, and the suitcase hangs from its handle. Off: its middle sits in front of the hand (Held distance).");
    { Row& r = num("grab_pose", "Handle depth", "grab_handle_depth", 2, 0, 10, 0.5f, "%.1f cm", "How far below the top of a handle object the hand closes (the bar's middle)."); r.dev = true; }

    // ---- marks mod (votv_marks.dll, its own file scripts\votv_marks.txt)
    page("marks", "Marks", "main");
    tog("marks", "Marks", "marks.mark_enabled", 1, "Off turns the marks mod off.");
    tog("marks", "Controller chord", "marks.mark_chord", 1, "On: left grip + right stick click saves a mark.");
    tog("marks", "Vibrate on mark", "marks.mark_haptic", 1, "One short buzz when a mark is saved, two when it failed.");
    pct("marks", "Vibration strength", "marks.mark_haptic_amp", 0.6f, "Strength of the mark buzz.");
    num("marks", "Vibration length", "marks.mark_haptic_ms", 60, 10, 500, 10, "%.0f ms", "Length of the mark buzz.");
    num("marks", "Shortest gap", "marks.mark_min_interval_ms", 1000, 0, 10000, 250, "%.0f ms", "Marks closer together than this are ignored.");

    // ---- player body (votv_body.lua: offset on the game's body mesh, CharacterMesh0 + mesh_playerVisible)
    page("body", "Player body", "main");
    tog("body", "Body offset", "body_on", 1, "On: the body you see when you look down is moved by the values below. Off: where the game puts it.");
    num("body", "Forward / back", "body_x", 25, -100, 200, 1, "%.0f cm", "More moves the body forward (under you), less moves it back. The game itself puts it 25 cm behind the camera.");
    num("body", "Left / right", "body_y", 0, -40, 40, 1, "%.0f cm", "More moves the body to your right, less to your left.");
    num("body", "Up / down", "body_z", 0, -40, 40, 1, "%.0f cm", "More moves the body up, less moves it down.");

    // ---- turning, moving (mapper + smooth_turn)
    page("turn", "Turning and moving", "main");
    choice("turn", "Turning", "ctl_snap_turn", 0, {"Smooth", "Snap"}, "Smooth turns while the right stick is pushed; snap jumps in steps.");
    num("turn", "Turn speed", "ctl_turn_speed", 120, 20, 400, 10, "%.0f deg/s", "Smooth turn speed with the right stick fully pushed.");
    pct("turn", "Turn dead zone", "ctl_turn_deadzone", 0.2f, "How far the right stick must move before turning starts.");
    pct("turn", "Walk threshold", "ctl_move_threshold", 0.5f, "How far the left stick must move before you walk in that direction.");
    tog("turn", "Run latch", "ctl_run_latch", 1, "On: clicking the left stick keeps you running until you stop walking.");
    choice("turn", "Aim at screens/seat", "ctl_computer_aim", 0, {"Game", "Head", "Off"}, "While the game holds your view on a computer screen or you sit in a chair. Game: the game steers the view (fix for mirrored turning). Head: your head aims. Off: same as everywhere else.");
    tog("turn", "Left handed", "ctl_left_handed", 0, "Swaps the controller sides (aim, use and turning on the left).");
    { Row& r = choice("turn", "Turn method", "ctl_turn_method", 0, {"Game", "UEVR"}, "Game: the game's own turning (default). UEVR: UEVR's view rotation."); r.dev = true; }

    page("buttons", "Buttons and triggers", "main");
    choice("buttons", "Control scheme", "ctl_scheme", 1, {"Old", "New"}, "New: grip alone is the game's interact (E: sit, use, open), grip + trigger is every hands-on grab (pick up, pull, catch, doors, handles, climbing, lids, carts, tearing, flashlight holster, bag). Old: grip does both, as before.");
    num("buttons", "Grip+trigger window", "ctl_phys_window_ms", 150, 0, 500, 10, "%.0f ms", "New scheme: a trigger pulled this soon after the grip still counts as grip + trigger. The game's interact waits this long after a plain grip. Less: faster interact, the trigger must come sooner.");
    pct("buttons", "Trigger press", "ctl_trigger_press", 0.55f, "How far a trigger must be pulled to count as pressed.");
    pct("buttons", "Trigger release", "ctl_trigger_release", 0.35f, "How far a trigger must come back to count as released.");
    num("buttons", "Menu button hold", "ctl_menu_hold_ms", 1000, 300, 3000, 100, "%.0f ms", "Holding the menu button this long recentres the view; a short press opens the pause menu.");
    pct("buttons", "Scroll stick", "ctl_wheel_threshold", 0.7f, "How far the right stick must go up/down (with the grip layer) to scroll.");
    num("buttons", "Scroll repeat", "ctl_wheel_repeat_ms", 250, 50, 1000, 25, "%.0f ms", "Time between scroll steps while the stick stays pushed.");
    num("buttons", "Object rotate speed", "ctl_rotate_speed", 900, 100, 3000, 50, "%.0f", "How fast a held object turns with the stick in rotate mode.");

    // ---- terminal controls (terminals.hpp, mapper.hpp term_keys)
    page("terms", "Terminal controls", "main");
    tog("terms", "Terminal controls", "term_on", 1, "On: while you sit at a computer or panel, the buttons below send keys (for example A = Enter). Off: buttons do what they do when walking around.");
    tog("terms", "Main computer laser", "pc_laser", 1, "On: at the main (middle) computer, while your hands are not on its keyboard, your right hand is a laser on its screen: the game's cursor follows it, trigger = click, stick up/down = scroll. Put the controllers down to type: the laser goes away.");
    num("terms", "Main computer laser reach", "pc_laser_reach", 200, 50, 400, 10, "%.0f cm", "How far from the screen the laser still works.");
    {
        std::vector<std::string> names;
        for (const auto& k : votv::term::kKeys) names.push_back(k.label);
        for (const auto& t : votv::term::kTerminals) {
            const std::string pg = std::string("term_") + t.id;
            link("terms", t.name, pg.c_str(), t.tip);
            page(pg.c_str(), t.name, "terms");
            for (int i = 0; i < (int)votv::term::kSrc.size(); ++i) {
                const auto& src = votv::term::kSrc[i];
                const std::string tip = std::string("What the ") + src.label + " sends at the " + t.name +
                    ". Normal: what it does when walking around. Nothing: it does nothing here. Any key: that key, held as long as you hold the button. " + t.tip;
                choice(pg.c_str(), src.label, votv::term::setting_key(t, src).c_str(), (float)votv::term::key_index(t.defaults[i]), names, tip.c_str());
            }
        }
    }

    // ---- Claude app on an in-game computer screen (claude_screen_game.hpp, docs/CLAUDE-SCREEN.md)
    page("claude", "Claude screen", "main");
    link("claude", "Placement", "claude_place", "Line the picture up with the screen: the usual offsets, width and height.");
    link("claude", "Picture and laser", "claude_pic", "Sharpness, pictures a second, scroll speed, laser reach and beam, close distance.");

    page("claude_place", "Claude screen: placement", "claude");
    page("claude_pic", "Claude screen: picture and laser", "claude");
    tog("claude", "Claude screen", "claude_on", 1, "On: point your right hand at a computer screen and click the right stick: the Claude app shows there. Click the stick on it again to close. Off: the stick click does its normal job.");
    num("claude_place", "Forward / back", "claude_fwd", 0.4f, -10, 20, 0.2f, "%.1f cm", "Moves the picture towards you (plus) or into the screen (minus). Raise it if the screen's own picture shows through.");
    num("claude_place", "Right / left", "claude_right", 0, -30, 30, 0.5f, "%.1f cm", "Moves the picture right (plus) or left (minus) on the screen.");
    num("claude_place", "Up / down", "claude_up", 0, -30, 30, 0.5f, "%.1f cm", "Moves the picture up (plus) or down (minus) on the screen.");
    num("claude_place", "Tilt", "claude_tilt", 0, -45, 45, 1, "%.0f deg", "Leans the top of the picture towards you (plus) or away (minus).");
    num("claude_place", "Rotation", "claude_rot", 0, -45, 45, 1, "%.0f deg", "Turns the picture left or right around its up line.");
    num("claude_place", "Spin", "claude_spin", 0, -45, 45, 1, "%.0f deg", "Spins the picture in the screen's plane (clockwise plus).");
    num("claude_place", "Width", "claude_w", 1, 0.2f, 2, 0.02f, "%.0f %%", "Width of the picture, 100 % = the screen part your laser opened it on. Lower it if the picture covers the monitor's frame.", 100);
    num("claude_place", "Height", "claude_h", 1, 0.2f, 2, 0.02f, "%.0f %%", "Height of the picture, 100 % = the screen part your laser opened it on.", 100);

    num("claude_pic", "Sharpness", "claude_px", 1280, 640, 2560, 160, "%.0f px", "How many pixels wide the Claude window is. More is sharper but makes Claude's text smaller; the window on your desktop is resized to this.");
    num("claude_pic", "Pictures a second", "claude_fps", 15, 5, 30, 1, "%.0f", "How often the picture updates. More is smoother scrolling, a bit more work for the PC (on its own thread).");
    num("claude_pic", "Scroll speed", "claude_scroll", 10, 1, 40, 1, "%.0f", "How fast the right stick scrolls in Claude (wheel notches a second at full stick).");
    num("claude_pic", "Laser reach", "claude_reach", 300, 50, 1000, 25, "%.0f cm", "How far away a screen can be to open Claude on it, and to point at the picture.");
    tog("claude_pic", "Laser beam", "claude_beam", 1, "On: a blue beam from your right hand while it points at the picture. Off: no beam.");
    num("claude_pic", "Close distance", "claude_close_cm", 300, 100, 2000, 50, "%.0f cm", "Walking this far from the screen closes Claude on it.");
    tog("claude", "Any surface", "claude_any", 0, "On: the stick click also opens Claude on things that aren't named like a screen (whatever the laser hits). Off: screens only.");

    // Game window on the desktop (votv_controls.cpp window_apply, run-vr.ps1 -windowed)
    page("window", "Game window", "main");
    tog("window", "Windowed", "win_windowed", 1, "On: the game runs in a normal window on your desktop, so alt-tab to other programs doesn't flicker or switch the screen. The headset view is the same either way. Off: the game's own fullscreen again (next start).");
    tog("window", "Start maximized", "win_max", 1, "On: the window fills your desktop (a normal maximized window, with the taskbar, not fullscreen), so alt-tab stays clean. Off: the window uses Window size below.");
    choice("window", "Window size", "win_size", 0, {"1280 x 720", "1600 x 900", "1920 x 1080", "960 x 540"}, "Size of the game window when Start maximized is Off, and after you un-maximize it. Smaller is a bit lighter on the graphics card. The headset view doesn't change.");

    // ---- developer
    page("dev", "Developer", "main");
    act("dev", "Save as defaults file", kActSaveDefaults, "Writes every current value to votv_controls_defaults.txt in the UEVR profile, for adopting your values as the shipped defaults.");
    act("dev", "Recentre view", kActRecentre, "Recentres the VR view (same as holding the menu button).");
    act("dev", "Reload settings files", kActReloadFiles, "Reads the shipped and your settings files again (after editing them by hand).");
    tog("dev", "Show developer rows", "vrmenu_dev", 0, "Shows extra rows meant for debugging (orange).");
    link("dev", "Performance", "perf", "Frame-time log and switches for the mod's own per-frame work.");
    tog("dev", "Debug squares", "debug_squares", 0, "On: shows the debug boxes on the fingertips and at the hand's aim point. Off hides them.");
    { Row& r = tog("dev", "Hand marker box", "hand_marker_box", 1, "Debug box at the hand aim point."); r.dev = true; }
    { Row& r = tog("dev", "Touch log", "touch_log", 1, "Writes finger touch events to the UEVR log."); r.dev = true; }
    { Row& r = num("dev", "Hand bounds", "hands_bounds", 20, 1, 100, 1, "%.0f", "Bounds scale of the hand meshes (keeps them from being culled per eye)."); r.dev = true; }
    { Row& r = choice("dev", "Triangle sides", "handsp_winding", 2, {"File", "Flipped", "Both"}, "Hand mesh triangle order. Both draws whichever side faces the eye. Next start."); r.dev = true; }

    // ---- performance (2026-11-30): measure stutters, A/B the mod's own per-frame work
    page("perf", "Performance", "dev");
    tog("perf", "Frame-time log", "perf_log", 1, "On: writes a frame-time summary every 30 s and one line per stutter to the UEVR log. Off: nothing.");
    num("perf", "Stutter threshold", "perf_hitch_ms", 30, 15, 200, 5, "%.0f ms", "A frame longer than this counts as a stutter in the log. Lower catches smaller ones.");
    tog("perf", "Camera hook cache", "hand_gpcm_cache", 1, "On: the hand-aim hook does its lookups once per frame instead of ~40 times. Off: old behaviour (for comparing).");
    num("perf", "Hand debug log", "hand_log_s", 0, 0, 30, 1, "%.0f s", "Seconds between the hand-aim and flashlight holster debug lines in the UEVR log. 0 = off (normal play).");
    tog("perf", "Gameplay probes", "diag_probes", 0, "On: debug probes also run in gameplay (they walk every widget and log a lot; can stutter). Off: main menu only.");
}

}  // namespace vmenu

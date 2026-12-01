// Rows and pages of the in-headset settings menu (settings_menu.hpp). Adding a setting is one line here.
// Rules (user's Sims 4 menu): no page over 11 rows + Back (only the first page scrolls), related rows on their own
// sub page, a plain-words tip on every row (what more/less or On/Off does, and "next start" where true).
// Every standalone mod gets its own page (project MOD MENU RULE).
#pragma once

#include "settings_menu.hpp"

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
    link("main", "Hand placement", "hands", "Move and scale the VR hands on the controllers.");
    link("main", "Hand rotation", "handrot", "Turn the VR hands on the controllers.");
    link("main", "Hand poses", "poses", "Finger curl: open hand, buttons, pointing, and the flashlight grip.");
    link("main", "Menu placement", "menu", "Where this menu opens, how big it is, and how you open it.");
    link("main", "Game HUD and pause menu", "hud", "Where the game's flat HUD and pause menu sit in front of you (UEVR UI screen).");
    link("main", "Player body", "body", "Player body mod: move the body you see when you look down (forward/back, left/right, up/down).");
    link("main", "Flashlight", "flash", "Flashlight mod: which hand, where it sits, brightness.");
    link("main", "Finger touch", "touch", "Finger touch mod: pressing keypad buttons with your fingertip.");
    link("main", "Hand pickup", "grab", "Hand pickup mod: pick props up with your hand, and pull far ones to you (Half-Life: Alyx style).");
    link("main", "Doors", "doors", "Door push mod: open swing doors by pushing them with your hand, grip to pull them.");
    link("main", "Eating", "eat", "Eating mod: hold food to your mouth to take a bite.");
    link("main", "Tearing packets", "tear", "Tear mod: hold a packet (MRE, medkit pack) in one hand, grip it with the other and pull apart to rip it open.");
    link("main", "Notes", "notes", "World notes mod: a note's text printed on the paper you hold, no reading menu needed.");
    link("main", "Object actions", "objects", "Objects with several actions (ATV: Sit or Upgrades; crates: Open): hold grip on them for the game's action list.");
    link("main", "Typing hands", "typing", "Typing hands mod: put the controllers down at a computer and the hands type on its keyboard.");
    link("main", "Marks", "marks", "Marks mod: bookmarking a moment for bug reports (left grip + right stick click).");
    link("main", "Turning and moving", "turn", "Smooth or snap turning, turn speed, running.");
    link("main", "Buttons and triggers", "buttons", "How far the triggers go before they count, and button timings.");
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
    link("hud", "Main menu screen", "mainmenu", "Where the main menu sits and its cursor, separate from the HUD.");

    // ---- main menu (UEVR 2D screen): own placement + cursor offset (votv_controls check_main_menu_screen, votv_pointer)
    page("mainmenu", "Main menu screen", "hud");
    num("mainmenu", "Distance", "mm_ui_distance", 2, 0.5f, 6, 0.1f, "%.1f m", "How far away the main menu screen is. Shown next time the main menu is open (this menu can't open there).");
    num("mainmenu", "Size", "mm_ui_size", 2, 0.5f, 6, 0.1f, "%.1f m", "How big the main menu screen is. Shown next time the main menu is open.");
    num("mainmenu", "Sideways", "mm_ui_x", 0, -2, 2, 0.02f, "%.2f m", "More moves the main menu right, less left. Shown next time the main menu is open.");
    num("mainmenu", "Up / down", "mm_ui_y", 0, -2, 2, 0.02f, "%.2f m", "More moves the main menu up, less down. Shown next time the main menu is open.");
    num("mainmenu", "Cursor sideways", "ptr_menu_cursor_x", 0, -50, 50, 0.5f, "%.1f %%", "Main menu only: more moves the cursor right of where you point, less left (percent of the screen width).");
    num("mainmenu", "Cursor up / down", "ptr_menu_cursor_y", 0, -50, 50, 0.5f, "%.1f %%", "Main menu only: more moves the cursor up from where you point, less down (percent of the screen height).");

    // ---- flashlight mod (votv_hands.lua)
    page("flash", "Flashlight", "main");
    tog("flash", "Hand-held light", "flash_on", 1, "Off leaves the flashlight on your head as in the flat game.");
    tog("flash", "Stick click light", "ctl_stick_flashlight", 0, "On: right stick click turns the flashlight on/off (as before the holster). Off: the holding hand's trigger does.");
    choice("flash", "Hand", "flash_hand", 0, {"Left", "Right"}, "Which hand holds the flashlight.");
    tog("flash", "Show the flashlight", "flash_model", 1, "Shows the game's flashlight model in your hand while the light is on.");
    tog("flash", "Hand grips it", "flash_hold", 1, "On: the hand closes around the flashlight (grip pose).");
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
    tog("holster", "Holster", "flash_holster", 1, "On: grab the flashlight from your body with the grip and put it back there. Off: it is always in the hand.");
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

    // ---- door push mod (door.hpp / door_game.hpp): swing doors (prop_swinger_C) moved by the hand
    page("doors", "Doors", "main");
    tog("doors", "Push doors", "door_on", 1, "On: swing doors (not the sliding base doors) move when your hand pushes them, no E needed. Off: doors work as in the flat game.");
    tog("doors", "Grip to pull", "door_grip_pull", 1, "On: hold grip with your hand on a door to hold it and pull it towards you. Off: grip on a door does nothing.");
    num("doors", "Push strength", "door_push_k", 0.5f, 0.05f, 2, 0.05f, "%.2f", "How much of your hand's speed goes into the door. More: doors swing faster and further. Less: gentler.");
    num("doors", "Pull follow", "door_drag_gain", 10, 1, 40, 1, "%.0f", "With grip held: how tightly the door follows your hand. More: snappier. Less: softer, heavier feel.");
    link("doors", "Fine tuning", "doors_fine", "Touch distance, slowest and fastest push, and when a held door lets go.");
    tog("doors", "Locked sound", "door_locked_sound", 1, "On: pushing a locked door plays the game's own locked sound.");
    tog("doors", "Heavy doors", "door_heavy", 1, "On: heavy doors (cremator door, village gate) can be pushed by hand too. Off: those keep the game's E.");
    tog("doors", "Vibrate", "door_haptic", 0, "A short buzz when your hand first touches a door.");
    pct("doors", "Vibration strength", "door_haptic_amp", 0.25f, "Strength of the door touch buzz.");
    link("doors", "Sliding doors", "slide", "Sliding base doors: touch a red handle in the middle of the door and press grip to open it.");
    { Row& r = tog("doors", "Log doors", "door_log", 1, "Writes door touches, pushes and locks to the log (for bug reports)."); r.dev = true; }

    page("doors_fine", "Door fine tuning", "doors");
    num("doors_fine", "Touch distance", "door_touch_cm", 4, 0.5f, 20, 0.5f, "%.1f cm", "How close your palm must be to a door to push it. More pushes from further away.");
    num("doors_fine", "Slowest push", "door_min_speed", 8, 0, 100, 1, "%.0f cm/s", "Hand moves slower than this don't push, so resting a hand on a door leaves it. Less: the gentlest touch moves it.");
    num("doors_fine", "Fastest push", "door_max_speed", 400, 50, 2000, 25, "%.0f cm/s", "Caps how fast a push counts, so a tracking jump can't slam a door. More allows harder shoves.");
    num("doors_fine", "Let go distance", "door_break_cm", 35, 5, 100, 1, "%.0f cm", "With grip held: if the door gets this far from your hand (blocked), it lets go.");

    // ---- sliding base doors (slide.hpp / slide_game.hpp): red handle + grip = the game's Open
    page("slide", "Sliding doors", "doors");
    tog("slide", "Grip on handle opens", "slide_on", 1, "On: touch a red handle in the middle of a sliding base door with either hand and press grip: the door opens (the game's own Open, so power, locks and jams still apply). Off: use E as in the flat game.");
    num("slide", "Reach", "slide_reach_cm", 8, 1, 30, 1, "%.0f cm", "How close your palm or fingertip must be to the handle. More: works from further away.");
    num("slide", "Handle width", "slide_half_w_cm", 20, 2, 100, 1, "%.0f cm", "How far left and right of the middle of the door counts as the handle.");
    num("slide", "Handle bottom", "slide_low_cm", 70, 0, 250, 5, "%.0f cm", "Lowest point of the handle, measured up from the bottom of the door.");
    num("slide", "Handle top", "slide_high_cm", 150, 0, 250, 5, "%.0f cm", "Highest point of the handle, measured up from the bottom of the door.");
    tog("slide", "Vibrate", "slide_haptic", 0, "A short buzz when your hand reaches a handle.");
    pct("slide", "Vibration strength", "slide_haptic_amp", 0.25f, "Strength of the handle buzz.");
    { Row& r = tog("slide", "Log sliding doors", "slide_log", 1, "Writes handle touches and opens to the log (for bug reports)."); r.dev = true; }

    // ---- eating mod (eat.hpp / eat_game.hpp): food held at the mouth = the game's Use (a bite)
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
    page("tear", "Tearing packets", "main");
    tog("tear", "Tear with both hands", "tear_on", 1, "On: hold a packet (MRE, medkit pack) in one hand, grip it with the other hand and pull your hands apart: it stretches, then rips and the contents fall out. Off: open it the flat way.");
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

    // ---- world notes mod (notes.hpp / notes_game.hpp): the held note's page printed on its paper
    page("notes", "Notes", "main");
    tog("notes", "Text on paper", "notes_on", 1, "On: when you hold a note, paper, clipboard or notebook, its page is printed on the paper. Off: paper looks as in the flat game.");
    num("notes", "Letter size", "notes_text_cm", 0.6f, 0.2f, 3, 0.05f, "%.2f cm", "Height of the letters on the paper. More: bigger, easier to read, fewer words fit.");
    tog("notes", "Shrink long pages", "notes_fit", 1, "On: a page too long for the paper gets smaller letters until it fits. Off: the rest is cut off.");
    num("notes", "Smallest letters", "notes_min_cm", 0.3f, 0.1f, 3, 0.05f, "%.2f cm", "Shrinking long pages stops at this letter size.");
    pct("notes", "Side margins", "notes_margin", 0.08f, "Empty space left and right of the text. More: narrower text block.");
    pct("notes", "Top margin", "notes_top", 0.10f, "Empty space above the text (room for a clipboard's clip). More: text starts lower.");
    choice("notes", "Turn text", "notes_turn", 0, {"0 deg", "90 deg", "180 deg", "270 deg"}, "Turns the text on the paper if it reads sideways or upside down.");
    tog("notes", "Mirror text", "notes_mirror", 0, "On: swaps left and right. Use it if the text reads mirrored.");
    tog("notes", "Other side", "notes_flip", 0, "On: prints on the other face of the paper. Use it if the text is on the back.");
    pct("notes", "Ink darkness", "notes_ink", 0.08f, "Brightness of the ink. Less: blacker. More: greyer.");
    { Row& r = tog("notes", "Log notes", "notes_log", 1, "Writes which note you hold and how its page was drawn to the log (for bug reports)."); r.dev = true; }

    // ---- hand pickup + pull mod (grab.hpp / grab_game.hpp, votv_hand_aim.lua look-ray lock)
    page("grab", "Hand pickup", "main");
    tog("grab", "Hand pickup", "grab_on", 1, "On: hold grip with your hand on a loose object to hold it, let go to drop or throw it. Off: grip is the game's E as before.");
    num("grab", "Reach", "grab_reach_cm", 10, 2, 40, 1, "%.0f cm", "How close your palm must be to an object for the grip to pick it up. More grabs from further away.");
    num("grab", "Held distance", "grab_hold_cm", 8, 0, 40, 0.5f, "%.1f cm", "How far in front of the controller a held object sits. More holds it further out of the hand.");
    link("grab", "Pull far objects", "grab_pull", "Aim your palm at an object, hold grip and flick your wrist: it flies to your hand.");
    link("grab", "Held object", "grab_hold", "Move and turn what you hold in your hand, and choose the hand's pose. For every object, live.");
    link("grab", "Shoulder backpack", "grab_stash", "Let go of a held object over either shoulder to put it in your backpack.");
    link("grab", "Both hands", "grab_hands", "Pick up and pull with either hand, hold an object with both hands, swap hands.");
    tog("grab", "Vibrate", "grab_haptic", 1, "A short buzz when an object is locked for a pull, grabbed and caught.");
    pct("grab", "Vibration strength", "grab_haptic_amp", 0.35f, "Strength of the pickup buzz.");
    { Row& r = num("grab", "Key tap length", "grab_tap_ms", 60, 20, 300, 10, "%.0f ms", "How long the mod holds the game's use key for a pick-up or drop."); r.dev = true; }
    { Row& r = tog("grab", "Log grabs", "grab_log", 1, "Writes what the grip found to the log (for bug reports)."); r.dev = true; }

    page("grab_hold", "Held object", "grab");
    num("grab_hold", "Size offset", "grab_size_k", 0.5f, 0, 2, 0.05f, "%.2f", "Bigger objects sit this much further out (times their size), so they don't sink into the hand.");
    num("grab_hold", "Forward", "grab_obj_x", 0, -40, 40, 0.5f, "%.1f cm", "Moves a held object along your fingers (minus = towards the wrist).");
    num("grab_hold", "Right", "grab_obj_y", 0, -40, 40, 0.5f, "%.1f cm", "Moves a held object to the right of your hand (minus = left).");
    num("grab_hold", "Up", "grab_obj_z", 0, -40, 40, 0.5f, "%.1f cm", "Moves a held object out of the back of your hand (minus = out of the palm side).");
    num("grab_hold", "Tilt", "grab_obj_pitch", 0, -180, 180, 5, "%.0f deg", "Tips a held object up or down in your hand.");
    num("grab_hold", "Turn", "grab_obj_yaw", 0, -180, 180, 5, "%.0f deg", "Turns a held object left or right in your hand.");
    num("grab_hold", "Roll", "grab_obj_roll", 0, -180, 180, 5, "%.0f deg", "Rolls a held object around your fingers' direction.");
    num("grab_hold", "Hand pose", "grab_hand_pose", 0, 0, 2, 1, "%.0f", "0 = automatic (fingers close by the object's size, a fist on handles), 1 = always a fist, 2 = the curl below.");
    pct("grab_hold", "Finger curl", "grab_hand_curl", 0.8f, "With Hand pose 2: how far the fingers close around a held object. 100 % is a fist.");
    link("grab_hold", "Grab poses", "grab_pose", "How far the fingers close around small and big objects.");

    page("grab_hands", "Both hands", "grab");
    tog("grab_hands", "Either hand", "grab_either_hand", 1, "On: both hands pick up and pull objects. Off: only your main hand does; the other grip is just the button layer.");
    tog("grab_hands", "Hold with both hands", "grab_two_hand", 1, "On: while one hand holds an object, grip it with the other hand too and both hands move and turn it. Let go with the first hand and the other hand keeps it (swap hands).");
    num("grab_hands", "Second hand reach", "grab_two_reach_cm", 12, 2, 40, 1, "%.0f cm", "How close the second palm must be to the held object for its grip to join. More joins from further away.");

    page("grab_stash", "Shoulder backpack", "grab");
    tog("grab_stash", "Shoulder backpack", "stash_on", 1, "On: hold an object, reach over either shoulder (you feel a buzz) and let go: it goes into your backpack. Off: it just drops there.");
    num("grab_stash", "Zone size", "stash_r_cm", 18, 5, 40, 1, "%.0f cm", "How big the area over each shoulder is. More is easier to hit, but may catch objects you meant to drop near your head.");
    num("grab_stash", "Forward / back", "stash_x", -10, -40, 40, 1, "%.0f cm", "Where the zones sit, from your eyes: minus is behind you, plus is in front.");
    num("grab_stash", "Out to the side", "stash_y", 18, 0, 50, 1, "%.0f cm", "How far out to each side of your head the zones sit.");
    num("grab_stash", "Up / down", "stash_z", -15, -60, 20, 1, "%.0f cm", "How far below your eyes the zones sit (minus is lower).");

    page("grab_pull", "Pull far objects", "grab");
    tog("grab_pull", "Pull", "pull_on", 1, "On: grip while your palm aims at a far object locks it; flick your wrist or pull your hand back and it flies to you. Grip when it arrives to catch it.");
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
    num("body", "Forward / back", "body_x", 25, -60, 80, 1, "%.0f cm", "More moves the body forward (under you), less moves it back. The game itself puts it 25 cm behind the camera.");
    num("body", "Left / right", "body_y", 0, -40, 40, 1, "%.0f cm", "More moves the body to your right, less to your left.");
    num("body", "Up / down", "body_z", 0, -40, 40, 1, "%.0f cm", "More moves the body up, less moves it down.");

    // ---- turning, moving (mapper + smooth_turn)
    page("turn", "Turning and moving", "main");
    choice("turn", "Turning", "ctl_snap_turn", 0, {"Smooth", "Snap"}, "Smooth turns while the right stick is pushed; snap jumps in steps.");
    num("turn", "Turn speed", "ctl_turn_speed", 120, 20, 400, 10, "%.0f deg/s", "Smooth turn speed with the right stick fully pushed.");
    pct("turn", "Turn dead zone", "ctl_turn_deadzone", 0.2f, "How far the right stick must move before turning starts.");
    pct("turn", "Walk threshold", "ctl_move_threshold", 0.5f, "How far the left stick must move before you walk in that direction.");
    tog("turn", "Run latch", "ctl_run_latch", 1, "On: clicking the left stick keeps you running until you stop walking.");
    tog("turn", "Left handed", "ctl_left_handed", 0, "Swaps the controller sides (aim, use and turning on the left).");
    { Row& r = choice("turn", "Turn method", "ctl_turn_method", 0, {"Game", "UEVR"}, "Game: the game's own turning (default). UEVR: UEVR's view rotation."); r.dev = true; }

    page("buttons", "Buttons and triggers", "main");
    pct("buttons", "Trigger press", "ctl_trigger_press", 0.55f, "How far a trigger must be pulled to count as pressed.");
    pct("buttons", "Trigger release", "ctl_trigger_release", 0.35f, "How far a trigger must come back to count as released.");
    num("buttons", "Menu button hold", "ctl_menu_hold_ms", 1000, 300, 3000, 100, "%.0f ms", "Holding the menu button this long recentres the view; a short press opens the pause menu.");
    pct("buttons", "Scroll stick", "ctl_wheel_threshold", 0.7f, "How far the right stick must go up/down (with the grip layer) to scroll.");
    num("buttons", "Scroll repeat", "ctl_wheel_repeat_ms", 250, 50, 1000, 25, "%.0f ms", "Time between scroll steps while the stick stays pushed.");
    num("buttons", "Object rotate speed", "ctl_rotate_speed", 900, 100, 3000, 50, "%.0f", "How fast a held object turns with the stick in rotate mode.");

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
    tog("perf", "Gameplay probes", "diag_probes", 0, "On: debug probes also run in gameplay (they walk every widget and log a lot; can stutter). Off: main menu only.");
}

}  // namespace vmenu

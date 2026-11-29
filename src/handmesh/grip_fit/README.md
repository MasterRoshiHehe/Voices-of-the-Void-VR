# Flashlight grip fit (offline)

Fits the `handsp_hold_*` joint angles in `votv_controls.txt` around the flashlight barrel, using the real
skinning code (`src/votv_controls/hand_mesh.hpp`) and `scripts/votv_hand_mesh.txt`. Distances in hand-mesh cm.

    g++ -std=c++20 -O2 -I stub -I ../../votv_controls fingers.cpp -o fingers
    ./fingers <barrel radius> <tilt deg> <grip x> <palm embed>   # 2026-11-29: ./fingers 3.2 20 6 2  -> cz -3.67
    g++ -std=c++20 -O2 -I stub -I ../../votv_controls thumb.cpp -o thumb
    ./thumb <tilt deg> <grip x> <grip z>                         # 2026-11-29: ./thumb 20 6 -3.67

Barrel radius = flashlight barrel (3.1 cm, measured from the game mesh exported by `scripts/export-hand-mesh.ps1`)
plus 0.1 cm; the model hangs off the hand, so it shares the hand scale. `GRIP` and `flash_hold_tilt` in
`votv_hands.lua` must match the values used here. The thumb fit expects the finger angles already in hand_mesh.hpp.

@echo off
rem Exports the VR hand mesh from the game to hand-mesh\kerfur_hands.glb (for the Blender VR Hand Poses add-on)
rem and builds the add-on zip hand-mesh\vr_hand_poses.zip. Game data stays local: hand-mesh\ is never committed.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\export-hand-mesh.ps1" %*
echo.
pause

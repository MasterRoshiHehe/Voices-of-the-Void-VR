cmake_minimum_required(VERSION 3.20)
project(votv_controls CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# UEVR plugin headers (MIT, uevr/Plugin.hpp, API.h/.hpp) from the UEVR release folder, not copied into the repo.
set(UEVR_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/UEVR/1.05/UEVR/include" CACHE PATH "UEVR include dir")

add_library(votv_controls SHARED votv_controls.cpp)
target_include_directories(votv_controls PRIVATE ${UEVR_INCLUDE})
target_compile_definitions(votv_controls PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(votv_controls PRIVATE user32 xaudio2 ole32)

add_executable(mapper_test mapper_test.cpp)
add_executable(typing_test typing_test.cpp)

# Hand pickup + Alyx pull state machine and math (grab.hpp, no UEVR).
add_executable(grab_test grab_test.cpp)

# Swing doors pushed by hand: impulse math (door.hpp, no UEVR).
add_executable(door_test door_test.cpp)

# World notes: page frame on a note mesh and word wrap (notes.hpp, no UEVR).
add_executable(notes_test notes_test.cpp)

# Eating: mouth point and bite timing (eat.hpp, no UEVR).
add_executable(eat_test eat_test.cpp)

# Tearing packets: stretch and tear timing (tear.hpp, no UEVR).
add_executable(tear_test tear_test.cpp)

# In-headset settings menu logic (no UEVR): rows/pages table, navigation, user override file.
add_executable(settings_menu_test settings_menu_test.cpp)

# Shared head pose (head_pose.hpp): eye-view indices and midpoint.
add_executable(head_pose_test head_pose_test.cpp)
target_include_directories(head_pose_test PRIVATE ${UEVR_INCLUDE})

# Groundwork, not used by the plugin yet: body/hip estimate + holster zones (body.hpp), hold-E radial pick
# (radial.hpp), tool gestures (gestures.hpp).
add_executable(groundwork_test groundwork_test.cpp)

# Sliding base doors: red handle area (slide.hpp, no UEVR).
add_executable(slide_test slide_test.cpp)

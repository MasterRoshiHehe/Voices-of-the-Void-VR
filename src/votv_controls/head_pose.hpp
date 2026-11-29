#pragma once
// Shared head pose for every C++ feature (settings menu now; anything else that needs where the player looks).
// World space, UE units: cm, degrees (pitch, yaw, roll), Z up.
//
// Source: UEVR's post stereo-view-offset callback, which hands over each eye's final world view (game camera + HMD),
// i.e. exactly what is rendered. UEVR 1.05 on this UE 4.27 game passes view indices 1 (left eye) and 2 (right eye),
// never 0 (votv_menu_camera.lua log 2026-11-27 01:10, "menu view 1/2" lines in every run since). The old reader kept
// only indices 0..1, so it stored the left eye in slot 1 and left slot 0 at zero: the "eyes 17.8 m apart" in run
// 2026-11-29_18-56-46 was the head's distance from the world origin, and "view yaw 0" was the unset slot 0.
//
// Not for tracking-space work (typing hands' controller-vs-HMD placement): use API::VR::get_pose there, which is in
// UEVR's tracking space (m, x right, y up, z back) and never mixes with world positions.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>

#include "uevr/API.h"

namespace headpose {

struct Pose {
    float x{}, y{}, z{};             // eye midpoint, world cm
    float pitch{}, yaw{}, roll{};    // view rotation, degrees
    float ipd_cm{};                  // eye distance (sanity: ~5-8 cm at world scale 100)
    double age_ms{1e9};
    // Forward (unit, world): UE FRotator -> vector.
    void forward(float& fx, float& fy, float& fz) const {
        const float p = pitch * 3.14159265f / 180.f, w = yaw * 3.14159265f / 180.f;
        fx = std::cos(p) * std::cos(w); fy = std::cos(p) * std::sin(w); fz = std::sin(p);
    }
};

class HeadPose {
public:
    // Call from Plugin::on_post_calculate_stereo_view_offset.
    void on_view(int view_index, const UEVR_Vector3f* pos, const UEVR_Rotatorf* rot, bool is_double) {
        if (pos == nullptr || rot == nullptr) return;
        // 1 = left, 2 = right (UE4.27 eSSP_LEFT_EYE / eSSP_RIGHT_EYE). 0 would be a mono pass: ignored.
        if (view_index != 1 && view_index != 2) return;
        const int e = view_index - 1;
        float p[3], r[3];
        if (is_double) {   // UE5 games: the pointers really are doubles (API.h); not this game, kept for safety
            const double* pd = reinterpret_cast<const double*>(pos);
            const double* rd = reinterpret_cast<const double*>(rot);
            for (int i = 0; i < 3; ++i) { p[i] = (float)pd[i]; r[i] = (float)rd[i]; }
        } else {
            p[0] = pos->x; p[1] = pos->y; p[2] = pos->z;
            r[0] = rot->pitch; r[1] = rot->yaw; r[2] = rot->roll;
        }
        std::scoped_lock lk(mtx_);
        for (int i = 0; i < 3; ++i) { eye_[e][i] = p[i]; rot_[e][i] = r[i]; }
        t_[e] = now_ms();
    }

    // Latest head pose if both eyes were seen within max_age_ms (stereo rendering running).
    bool get(Pose& out, double max_age_ms = 250) const {
        std::scoped_lock lk(mtx_);
        const double t = now_ms();
        const double age = t - std::min(t_[0], t_[1]);
        if (age > max_age_ms) return false;
        out.x = (eye_[0][0] + eye_[1][0]) * 0.5f;
        out.y = (eye_[0][1] + eye_[1][1]) * 0.5f;
        out.z = (eye_[0][2] + eye_[1][2]) * 0.5f;
        out.pitch = rot_[0][0]; out.yaw = rot_[0][1]; out.roll = rot_[0][2];   // both eyes share one view rotation
        const float dx = eye_[1][0] - eye_[0][0], dy = eye_[1][1] - eye_[0][1], dz = eye_[1][2] - eye_[0][2];
        out.ipd_cm = std::sqrt(dx * dx + dy * dy + dz * dz);
        out.age_ms = age;
        return out.ipd_cm < 50.f;   // eyes metres apart = stale or mixed frames: don't trust
    }

    static double now_ms() {
        using namespace std::chrono;
        return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
    }

private:
    mutable std::mutex mtx_;
    float eye_[2][3]{}, rot_[2][3]{};
    double t_[2]{-1e9, -1e9};
};

}  // namespace headpose

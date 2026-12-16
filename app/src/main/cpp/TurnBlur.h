#ifndef RIFTS_TURNBLUR_H
#define RIFTS_TURNBLUR_H

#include <algorithm>
#include <cmath>

// Fast turns in first person (Cameron, 16 Dec: "there should be some blur moving fast, which will help us
// with the render"). Renderer::render tells it each frame's view; it works out how fast the view is turning
// and how each point of the picture moved since the last frame. The PC (pc_gl_native.cpp) smears the world
// along that movement, your own hands left sharp, and draws it at a lower resolution while it does.
// The phone has no pass over the finished picture, so nothing reads this there.
namespace TurnBlur {
    inline bool on = false;          // first person, and the setting is on
    inline float ramp = 0.0f;        // 0 looking about .. 1 a fast turn
    inline float smear = 0.0f;       // how much of the frame's movement is smeared over
    inline float sceneScale = 1.0f;  // times the world's resolution
    inline float nearPlane = 0.06f, farPlane = 100.0f;
    // Where a point of the picture was last frame: (x, y, 1) in -1..1 -> last frame's (x, y, w). Column-major.
    inline float toLast[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    inline float last[9] = {};
    inline bool lastValid = false;

    // viewProj: this frame's (column-major, a perspective one). lowerRes: the resolution may drop.
    inline void track(bool active, const float* viewProj, float dt, bool lowerRes) {
        on = active;
        float m[9];   // the direction part, row by row: a direction -> its place on the picture (x, y, w)
        const int rows[3] = {0, 1, 3};
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) m[r * 3 + c] = viewProj[c * 4 + rows[r]];
        bool known = active && lastValid && dt > 1e-4f;
        float want = 0.0f;
        smear = 0.0f;
        if (known) {
            // The w row is the way the eye faces.
            float d = 0, a = 0, b = 0;
            for (int i = 6; i < 9; i++) { d += m[i] * last[i]; a += m[i] * m[i]; b += last[i] * last[i]; }
            float angle = std::acos(std::clamp(d / std::sqrt(std::max(1e-12f, a * b)), -1.0f, 1.0f));
            if (angle > 1.0f) known = false;   // a cut, not a turn
            else {
                float k = std::clamp((angle / dt - 1.2f) / 1.5f, 0.0f, 1.0f);   // from 70 degrees a second, in full by 155
                want = k * k * (3 - 2 * k);
            }
        }
        ramp = known ? (want > ramp ? ramp + (want - ramp) * std::min(1.0f, dt * 25.0f) : std::max(want, ramp - dt * 5.0f)) : 0.0f;
        if (known && ramp > 0.01f) {
            double q[9], x[9];
            for (int i = 0; i < 9; i++) q[i] = m[i];
            double det = q[0] * (q[4] * q[8] - q[5] * q[7]) - q[1] * (q[3] * q[8] - q[5] * q[6]) + q[2] * (q[3] * q[7] - q[4] * q[6]);
            if (std::fabs(det) > 1e-9) {
                x[0] = (q[4] * q[8] - q[5] * q[7]) / det; x[1] = (q[2] * q[7] - q[1] * q[8]) / det; x[2] = (q[1] * q[5] - q[2] * q[4]) / det;
                x[3] = (q[5] * q[6] - q[3] * q[8]) / det; x[4] = (q[0] * q[8] - q[2] * q[6]) / det; x[5] = (q[2] * q[3] - q[0] * q[5]) / det;
                x[6] = (q[3] * q[7] - q[4] * q[6]) / det; x[7] = (q[1] * q[6] - q[0] * q[7]) / det; x[8] = (q[0] * q[4] - q[1] * q[3]) / det;
                for (int r = 0; r < 3; r++)
                    for (int c = 0; c < 3; c++) {
                        double s = 0;
                        for (int k = 0; k < 3; k++) s += last[r * 3 + k] * x[k * 3 + c];
                        toLast[c * 3 + r] = (float) s;
                    }
                smear = ramp * std::min(1.0f, (1.0f / 90.0f) / dt);   // a 1/90 s exposure, whatever the frame rate
            }
        }
        sceneScale = lowerRes ? 1.0f - 0.07f * std::floor(ramp * 5.0f + 0.5f) : 1.0f;   // down to 0.65
        for (int i = 0; i < 9; i++) last[i] = m[i];
        lastValid = active;
    }
}

#endif //RIFTS_TURNBLUR_H

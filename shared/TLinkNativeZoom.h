#ifndef TLINK_NATIVE_ZOOM_H
#define TLINK_NATIVE_ZOOM_H

#include <cmath>
#include <cstddef>

namespace TLinkNativeZoom {
struct Plan {
    double centerX, centerY, startRadius, endRadius, angleDegrees;
    int durationMs, fingerCount, steps, baseFinger;
};
struct InvalidPoint { int step, finger; };

// Call after the frontend's finite-number parsing/checks. Error order and text
// are part of the existing task64 contract; do not reorder these checks.
inline const char *parametersError(const Plan &plan) {
    if (plan.durationMs < 50 || plan.durationMs > 5000) return "zoom_duration_out_of_range min=50 max=5000";
    if (plan.fingerCount != 2 && plan.fingerCount != 3) return "zoom_finger_count_unsupported allowed=2,3";
    if (plan.steps < 2 || plan.steps > 120) return "zoom_steps_out_of_range min=2 max=120";
    if (plan.startRadius <= 0.0 || plan.endRadius <= 0.0) return "zoom_radius_invalid positive_required=1";
    if (plan.startRadius == plan.endRadius) return "zoom_radius_unchanged";
    if (plan.angleDegrees < -360.0 || plan.angleDegrees > 360.0) return "zoom_angle_out_of_range min=-360 max=360";
    if (plan.baseFinger < 0 || plan.baseFinger > 20 - plan.fingerCount) return "zoom_finger_range_invalid allowed=0..19";
    return nullptr;
}

// The arithmetic order deliberately matches the preceding root/TrollStore
// implementations, including interpolation of the final radius.
inline double radiusAt(const Plan &plan, int step) {
    const double t = (double)step / (double)(plan.steps - 1);
    return plan.startRadius + (plan.endRadius - plan.startRadius) * t;
}
template<class Point>
void points(Point *output, int fingerCount, double centerX, double centerY,
            double radius, double angleDegrees) {
    const double degreesToRadians = 3.14159265358979323846 / 180.0;
    const double baseAngle = angleDegrees * degreesToRadians;
    for (int finger = 0; finger < fingerCount; finger++) {
        const double angle = baseAngle + (2.0 * 3.14159265358979323846 * (double)finger / (double)fingerCount);
        output[finger] = {static_cast<decltype(output[finger].x)>(centerX + std::cos(angle) * radius),
                          static_cast<decltype(output[finger].y)>(centerY + std::sin(angle) * radius)};
    }
}

template<class Point, std::size_t Capacity>
bool preflight(const Plan &plan, double screenWidth, double screenHeight,
               Point (&scratch)[Capacity], InvalidPoint &invalid) {
    invalid = {-1, -1};
    if (parametersError(plan) || Capacity < (std::size_t)plan.fingerCount) return false;
    for (int step = 0; step < plan.steps; step++) {
        points(scratch, plan.fingerCount, plan.centerX, plan.centerY, radiusAt(plan, step), plan.angleDegrees);
        for (int finger = 0; finger < plan.fingerCount; finger++) {
            if (scratch[finger].x < 0.0 || scratch[finger].x >= screenWidth ||
                scratch[finger].y < 0.0 || scratch[finger].y >= screenHeight) {
                invalid = {step, plan.baseFinger + finger};
                return false;
            }
        }
    }
    return true;
}
}
#endif

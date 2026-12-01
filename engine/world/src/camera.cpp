// SPDX-License-Identifier: MPL-2.0
#include <nk/world/camera.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nk::world {
namespace {

Vec3 normalized(Vec3 value, Vec3 fallback) noexcept {
    const double length = std::hypot(value[0], value[1], value[2]);
    if (length <= 1e-12 || !std::isfinite(length)) return fallback;
    for (double& component : value) component /= length;
    return value;
}

constexpr double max_pitch = 89 * std::numbers::pi / 180;
constexpr double mouse_radians = 0.0025;
constexpr double speed_meters_per_second = 3.0;

}

CameraPose camera_pose(const Matrix& transform) noexcept {
    const auto forward = normalized({-transform[8], -transform[9], -transform[10]}, {0, 0, -1});
    auto up = normalized({transform[4], transform[5], transform[6]}, {0, 1, 0});
    const double overlap = up[0] * forward[0] + up[1] * forward[1] + up[2] * forward[2];
    // Non-uniform scale on ancestors can shear a camera basis.
    if (std::abs(overlap) > 0.99999) up = std::abs(forward[1]) < 0.8 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    return {{transform[12], transform[13], transform[14]}, forward, up};
}

FirstPerson::FirstPerson(const CameraPose& initial) noexcept : eye_(initial.eye) {
    yaw_ = std::atan2(initial.forward[0], -initial.forward[2]);
    pitch_ = std::clamp(std::asin(std::clamp(initial.forward[1], -1.0, 1.0)), -max_pitch, max_pitch);
}

void FirstPerson::update(CameraInput input, double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds < 0 ||
        !std::isfinite(input.mouse_x) || !std::isfinite(input.mouse_y) ||
        !std::isfinite(input.forward) || !std::isfinite(input.right)) return;
    yaw_ = std::remainder(yaw_ + input.mouse_x * mouse_radians, 2 * std::numbers::pi);
    pitch_ = std::clamp(pitch_ - input.mouse_y * mouse_radians, -max_pitch, max_pitch);
    const double forward = std::clamp(input.forward, -1.0, 1.0);
    const double right = std::clamp(input.right, -1.0, 1.0);
    const double distance = speed_meters_per_second * seconds / std::max(1.0, std::hypot(forward, right));
    eye_[0] += (std::sin(yaw_) * forward + std::cos(yaw_) * right) * distance;
    eye_[2] += (-std::cos(yaw_) * forward + std::sin(yaw_) * right) * distance;
}

CameraPose FirstPerson::pose() const noexcept {
    const double cp = std::cos(pitch_);
    return {eye_, {std::sin(yaw_) * cp, std::sin(pitch_), -std::cos(yaw_) * cp}, {0, 1, 0}};
}

}

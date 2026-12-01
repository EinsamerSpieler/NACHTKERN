// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/world.hpp>

namespace nk::world {

struct CameraPose {
    Vec3 eye;
    Vec3 forward;
    Vec3 up;
};

struct CameraInput {
    double forward{};
    double right{};
    double mouse_x{};
    double mouse_y{};
};

[[nodiscard]] CameraPose camera_pose(const Matrix& transform) noexcept;

class FirstPerson final {
public:
    explicit FirstPerson(const CameraPose& initial) noexcept;
    void update(CameraInput input, double seconds) noexcept;
    [[nodiscard]] CameraPose pose() const noexcept;

private:
    Vec3 eye_{};
    double yaw_{};
    double pitch_{};
};

}

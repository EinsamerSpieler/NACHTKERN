// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>

namespace nk::render {

inline constexpr std::uint32_t max_capture_size = 4096;

[[nodiscard]] bool show_triangle(bool smoke_test) noexcept;
[[nodiscard]] bool capture_triangle(const char* path, std::uint32_t width, std::uint32_t height) noexcept;

}

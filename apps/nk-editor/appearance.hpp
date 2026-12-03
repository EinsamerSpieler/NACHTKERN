// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <filesystem>
#include <string>

namespace nk::editor {

struct AppearanceSettings final {
    int ui_scale_percent{100};
    float font_size_px{17.0f};
    unsigned revision{};
};

[[nodiscard]] AppearanceSettings load_appearance(const std::filesystem::path& path,
    std::string* error = nullptr);
[[nodiscard]] bool save_appearance(const std::filesystem::path& path,
    const AppearanceSettings& settings, std::string* error = nullptr);

}

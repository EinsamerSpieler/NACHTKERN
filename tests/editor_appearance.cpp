// SPDX-License-Identifier: MPL-2.0
#include "appearance.hpp"

#include <filesystem>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path directory(argv[1]);
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    const auto path = directory / "appearance.json";
    std::string error;

    const auto defaults = nk::editor::load_appearance(path, &error);
    if (defaults.ui_scale_percent != 100 || defaults.font_size_px != 17.0f || !error.empty()) return 1;

    const nk::editor::AppearanceSettings custom{175, 23.0f, 0};
    if (!nk::editor::save_appearance(path, custom, &error)) {
        std::cerr << error << '\n';
        return 1;
    }
    const auto loaded = nk::editor::load_appearance(path, &error);
    if (loaded.ui_scale_percent != custom.ui_scale_percent || loaded.font_size_px != custom.font_size_px ||
        !error.empty()) return 1;

    const nk::editor::AppearanceSettings invalid{110, 13.0f, 0};
    if (nk::editor::save_appearance(path, invalid, &error) || error.empty()) return 1;
    error.clear();
    std::filesystem::remove_all(directory, ignored);
    std::cout << "appearance defaults, persistence, and validation passed\n";
}

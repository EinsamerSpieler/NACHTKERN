// SPDX-License-Identifier: MPL-2.0
#include "appearance.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <iterator>
#include <ranges>
#include <stdexcept>

namespace nk::editor {
namespace {
using json = nlohmann::json;

bool valid(const AppearanceSettings& settings) {
    constexpr int scales[]{100, 125, 150, 175, 200};
    return std::ranges::find(scales, settings.ui_scale_percent) != std::end(scales) &&
        std::isfinite(settings.font_size_px) && settings.font_size_px >= 14.0f &&
        settings.font_size_px <= 32.0f;
}
}

AppearanceSettings load_appearance(const std::filesystem::path& path, std::string* error) {
    AppearanceSettings result;
    if (!std::filesystem::exists(path)) return result;
    try {
        std::ifstream input(path);
        const auto data = json::parse(input);
        if (data.value("schema_version", 0) != 1)
            throw std::runtime_error("unsupported appearance preferences schema");
        result.ui_scale_percent = data.value("ui_scale_percent", 100);
        result.font_size_px = data.value("font_size_px", 17.0f);
        if (!valid(result)) throw std::runtime_error("appearance preferences are outside supported limits");
    } catch (const std::exception& exception) {
        result = {};
        if (error) *error = exception.what();
    }
    return result;
}

bool save_appearance(const std::filesystem::path& path, const AppearanceSettings& settings,
    std::string* error) {
    if (!valid(settings)) {
        if (error) *error = "appearance preferences are outside supported limits";
        return false;
    }
    auto temporary = path;
    temporary += ".tmp";
    try {
        if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) throw std::runtime_error("could not create appearance preferences file");
        output << json{{"schema_version", 1}, {"ui_scale_percent", settings.ui_scale_percent},
            {"font_size_px", settings.font_size_px}}.dump(2) << '\n';
        output.close();
        if (!output) throw std::runtime_error("could not write appearance preferences file");
        std::filesystem::rename(temporary, path);
        return true;
    } catch (const std::exception& exception) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        if (error) *error = exception.what();
        return false;
    }
}

}

// SPDX-License-Identifier: MPL-2.0
#include <nk/render/triangle.hpp>

#include <charconv>
#include <cstdio>
#include <string_view>

namespace {

void usage(FILE* stream) {
    std::fputs(
        "Usage: nk-render window [--smoke]\n"
        "       nk-render capture <output.png> <width> <height>\n", stream);
}

bool parse_size(std::string_view input, std::uint32_t& result) {
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), result);
    return parsed.ec == std::errc{} && parsed.ptr == input.data() + input.size() &&
        result > 0 && result <= nk::render::max_capture_size;
}

}

int main(int argc, char** argv) {
    const std::string_view mode = argc > 1 ? argv[1] : "--help";
    if (argc <= 2 && mode == "--help") {
        usage(stdout);
        return 0;
    }
    if (mode == "window" && argc == 2) {
        return nk::render::show_triangle(false) ? 0 : 1;
    }
    if (mode == "window" && argc == 3 && std::string_view{argv[2]} == "--smoke") {
        for (int cycle = 0; cycle < 3; ++cycle) {
            if (!nk::render::show_triangle(true)) return 1;
        }
        return 0;
    }
    if (mode == "capture" && argc == 5 && *argv[2] != '\0') {
        std::uint32_t width{}, height{};
        if (parse_size(argv[3], width) && parse_size(argv[4], height)) {
            return nk::render::capture_triangle(argv[2], width, height) ? 0 : 1;
        }
    }
    usage(stderr);
    return 2;
}

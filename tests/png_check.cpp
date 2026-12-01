// SPDX-License-Identifier: MPL-2.0
#include <png.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdio>
#include <string_view>
#include <vector>

namespace {

int fail(const char* reason) {
    std::fprintf(stderr, "PNG verification failed: %s\n", reason);
    return 1;
}

unsigned parse(std::string_view input) {
    unsigned size{};
    const auto result = std::from_chars(input.data(), input.data() + input.size(), size);
    return result.ec == std::errc{} && result.ptr == input.data() + input.size() ? size : 0;
}

struct Image {
    png_image value{};
    Image() { value.version = PNG_IMAGE_VERSION; }
    ~Image() { png_image_free(&value); }
};

}

int main(int argc, char** argv) {
    if (argc != 4 && argc != 5) return fail("expected path, width and height");
    const auto width = parse(argv[2]);
    const auto height = parse(argv[3]);
    if (width < 64 || height < 64) return fail("expected dimensions of at least 64×64");

    Image image;
    if (!png_image_begin_read_from_file(&image.value, argv[1])) return fail(image.value.message);
    if (image.value.width != width || image.value.height != height) return fail("unexpected dimensions");
    if (image.value.format != PNG_FORMAT_RGBA) return fail("expected RGBA8 pixels");

    std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image.value));
    if (!png_image_finish_read(&image.value, nullptr, pixels.data(), 0, nullptr)) return fail(image.value.message);
    const auto pixel = [&](unsigned x, unsigned y) {
        return pixels.data() + (static_cast<std::size_t>(y) * width + x) * 4;
    };
    if (argc == 5 && std::string_view(argv[4]) == "reference") {
        std::array<bool, 4096> palette{};
        std::size_t warm{}, opaque{};
        for (std::size_t i = 0; i < pixels.size(); i += 4) {
            const unsigned r = pixels[i], g = pixels[i + 1], b = pixels[i + 2];
            palette[(r / 16) * 256 + (g / 16) * 16 + b / 16] = true;
            if (r > b + 27 && r > g + 10) ++warm;
            if (pixels[i + 3] == 255) ++opaque;
        }
        const auto colors = std::ranges::count(palette, true);
        if (opaque != pixels.size() / 4 || warm < 400 || colors < 20) {
            return fail("reference render lacks expected opaque textured geometry");
        }
        std::printf("verified %ux%u reference RGBA8, %zu warm pixels, %td quantized colors\n",
            width, height, warm, colors);
        return 0;
    }
    const auto colored = [](const unsigned char* sample) {
        return sample[0] > 4 || sample[1] > 4 || sample[2] > 4;
    };
    if (colored(pixel(0, 0)) || colored(pixel(width - 1, height - 1))) return fail("background must be black");

    const unsigned half_short_side = std::min(width, height) / 2;
    const unsigned offset_x = half_short_side * 60 / 100;
    const unsigned offset_y = half_short_side * 52 / 100;
    const std::array probes{
        pixel(width / 2 - offset_x, height / 2 + offset_y),
        pixel(width / 2 + offset_x, height / 2 + offset_y),
        pixel(width / 2, height / 2 - offset_x),
    };
    for (std::size_t channel = 0; channel < probes.size(); ++channel) {
        const auto* sample = probes[channel];
        if (sample[channel] < 180 || sample[channel] < sample[(channel + 1) % 3] + 35 ||
            sample[channel] < sample[(channel + 2) % 3] + 35) {
            return fail("red, green or blue triangle corner is missing or flipped");
        }
    }

    std::size_t foreground{};
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        if (pixels[i + 3] != 255) return fail("framebuffer alpha must be opaque");
        if (colored(pixels.data() + i)) ++foreground;
    }
    const double area = 1.5 * 1.4 * half_short_side * half_short_side / 2.0;
    const double coverage = static_cast<double>(foreground) / area;
    if (coverage < 0.95 || coverage > 1.05) return fail("unexpected triangle area");

    std::printf("verified %ux%u RGBA8, %zu triangle pixels, RGB corner order and opaque background\n",
        width, height, foreground);
    return 0;
}

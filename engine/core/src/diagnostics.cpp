// SPDX-License-Identifier: MPL-2.0
#include <nk/core/diagnostics.hpp>
#include <cstdlib>
#include <sstream>
#include <thread>
namespace nk::core {
std::string json_string(std::string_view input) {
    constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (const char raw : input) {
        const auto c = static_cast<unsigned char>(raw);
        if (c == '"' || c == '\\') { out += '\\'; out += raw; }
        else if (c < 0x20 || c >= 0x80) {
            // Environment bytes are not guaranteed UTF-8. Preserve each byte as a JSON escape.
            out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15];
        } else { out += raw; }
    }
    out += '"';
    return out;
}
std::string doctor_json() {
#if defined(_WIN32)
    constexpr auto os = "Windows";
#elif defined(__linux__)
    constexpr auto os = "Linux";
#else
    constexpr auto os = "unsupported";
#endif
#if defined(__clang__)
    constexpr auto compiler = "Clang " __clang_version__;
#elif defined(__GNUC__)
    constexpr auto compiler = "GCC " __VERSION__;
#elif defined(_MSC_VER)
    constexpr auto compiler = "MSVC";
#else
    constexpr auto compiler = "unknown";
#endif
#if defined(NK_HAS_RENDERER)
    constexpr auto renderer = "filament_vulkan";
#else
    constexpr auto renderer = "not_integrated";
#endif
    const char* session = std::getenv("XDG_SESSION_TYPE");
    std::ostringstream out;
    out << "{\n  \"schema_version\": 1,\n  \"engine_version\": " << json_string(NK_VERSION)
        << ",\n  \"platform\": " << json_string(os)
        << ",\n  \"compiler\": " << json_string(compiler)
        << ",\n  \"pointer_bits\": " << sizeof(void*) * 8
        << ",\n  \"hardware_threads_hint\": " << std::thread::hardware_concurrency()
        << ",\n  \"session_type\": " << (session ? json_string(session) : "null")
        << ",\n  \"renderer\": " << json_string(renderer)
        << ",\n  \"gpu_probe\": \"not_performed\",\n  \"audio_probe\": \"not_performed\"\n}\n";
    return out.str();
}
}

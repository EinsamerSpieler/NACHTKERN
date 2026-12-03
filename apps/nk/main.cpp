// SPDX-License-Identifier: MPL-2.0
#include <nk/core/diagnostics.hpp>
#include <nk/world/scene_edit.hpp>

#include <nlohmann/json.hpp>

#include <charconv>
#include <cstdio>
#include <iostream>
#include <string_view>

#ifdef NK_GRAPHICS
#include <nk/render/scene_render.hpp>
#include <unistd.h>
#endif

namespace {

using nk::world::Scene;
using nlohmann::json;

int fail(std::string_view message) {
    std::cerr << "nk: " << message << '\n';
    return 1;
}

int usage_error() {
    std::cerr << "nk: unsupported command or arguments; see --help\n";
    return 2;
}

void help() {
    std::cout << "NACHTKERN " NK_VERSION "\n"
        "Usage: nk --version | nk doctor [--json] | nk --help\n"
        "       nk scene new <path>\n"
        "       nk scene erase <source> <uuid> <output>\n"
        "       nk scene validate <path> [--json]\n"
        "       nk scene save <source> <output>\n"
        "       nk scene edit <source> <patch.json> <output>\n"
        "       nk scene commands <source> <commands.json> <output>\n";
#ifdef NK_GRAPHICS
    std::cout << "       nk assets inspect <model>\n"
        "       nk scene assets <path> | nk scene lighting <path>\n"
        "       Graphics overrides: --debug-view lit|base-color|direct --flashlight on|off --light-time <seconds>\n"
        "       nk scene play <path> --camera <uuid> [--smoke|--smoke-interactions] [--controller physics|free] [--sensitivity <radians/pixel>] [--head-bob] [--interact-range <m>]\n"
        "       nk scene render <path> --camera <uuid> --output <png> [--width <pixels>] [--height <pixels>]\n"
        "       nk benchmark <path> --camera <uuid> [--warmup <frames>] [--frames <frames>] [--width <pixels>] [--height <pixels>]\n";
#endif
}

#ifdef NK_GRAPHICS
template<class Number>
bool parse_number(std::string_view value, Number& number) {
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
    return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size();
}

class RenderLogs final {
public:
    RenderLogs() : old_(::dup(STDOUT_FILENO)) {
        std::fflush(stdout);
        if (old_ >= 0 && ::dup2(STDERR_FILENO, STDOUT_FILENO) < 0) {
            ::close(old_);
            old_ = -1;
        }
    }
    ~RenderLogs() {
        if (old_ < 0) return;
        std::fflush(stdout);
        ::dup2(old_, STDOUT_FILENO);
        ::close(old_);
    }
    [[nodiscard]] bool ready() const { return old_ >= 0; }
private:
    int old_;
};

int graphics(Scene& scene, const nk::render::SceneRequest& request) {
    const auto result = [&]() -> nk::world::Result<std::string> {
        RenderLogs logs;
        if (!logs.ready()) return std::unexpected("cannot route renderer diagnostics");
        return nk::render::run_scene(scene, request);
    }();
    if (!result) return fail(result.error());
    std::cout << *result << '\n';
    return 0;
}

int scene_graphics(Scene& scene, nk::render::SceneAction action, int argc, char** argv) {
    using nk::render::SceneAction;
    nk::render::SceneRequest request;
    request.action = action;
    for (int i = 0; i < argc; ++i) {
        const std::string_view flag = argv[i];
        if (action == SceneAction::play && flag == "--smoke") {
            request.smoke = true;
            continue;
        }
        if (action == SceneAction::play && flag == "--smoke-interactions") {
            request.smoke = true;
            request.smoke_interactions = true;
            request.physics_camera = true;
            continue;
        }
        if ((action == SceneAction::render || action == SceneAction::benchmark) && flag == "--descent") {
            request.descent = true;
            continue;
        }
        if (action == SceneAction::play && flag == "--head-bob") {
            request.head_bob = true;
            continue;
        }
        if (++i == argc) return usage_error();
        const std::string_view value = argv[i];
        if (flag == "--camera" && nk::world::valid_uuid(value)) request.camera = value;
        else if (flag == "--output" && action == SceneAction::render) request.output = value;
        else if (flag == "--width" && action != SceneAction::play && parse_number(value, request.width)) {}
        else if (flag == "--height" && action != SceneAction::play && parse_number(value, request.height)) {}
        else if (flag == "--warmup" && action == SceneAction::benchmark && parse_number(value, request.warmup)) {}
        else if (flag == "--frames" && action == SceneAction::benchmark && parse_number(value, request.frames)) {}
        else if (flag == "--flashlight" && (value == "on" || value == "off")) request.flashlight = value == "on";
        else if (flag == "--light-time" && parse_number(value, request.light_time)) {}
        else if (flag == "--debug-view" && (value == "lit" || value == "base-color" || value == "direct"))
            request.debug_view = value;
        else if (flag == "--controller" && action == SceneAction::play && (value == "physics" || value == "free"))
            request.physics_camera = value == "physics";
        else if (flag == "--interact-range" && action == SceneAction::play && parse_number(value, request.interaction_range.emplace())) {}
        else if (flag == "--walk-speed" && action == SceneAction::play && parse_number(value, request.walk_speed.emplace())) {}
        else if (flag == "--sprint-speed" && action == SceneAction::play && parse_number(value, request.sprint_speed.emplace())) {}
        else if (flag == "--crouch-speed" && action == SceneAction::play && parse_number(value, request.crouch_speed.emplace())) {}
        else if (flag == "--max-slope" && action == SceneAction::play && parse_number(value, request.max_slope.emplace())) {}
        else if (flag == "--sensitivity" && action == SceneAction::play && parse_number(value, request.sensitivity.emplace())) {}
        else if (flag == "--fov" && parse_number(value, request.fov_degrees.emplace())) {}
        else return usage_error();
    }
    if (!request.physics_camera && (request.head_bob || request.sensitivity || request.walk_speed ||
        request.sprint_speed || request.crouch_speed || request.max_slope)) return usage_error();
    if (request.camera.empty() || (action == SceneAction::render && request.output.empty())) return usage_error();
    return graphics(scene, request);
}
#endif

int scene_command(int argc, char** argv) {
    if (argc < 2) return usage_error();
    const std::string_view operation = argv[0];
    if (operation == "new" && argc == 2) {
        const auto result = nk::world::save_scene(Scene{}, argv[1], nk::world::SaveMode::create);
        return result ? 0 : fail(result.error());
    }
    auto scene = nk::world::load_scene(argv[1]);
    if (operation == "validate" && (argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--json"))) {
        if (scene) {
            if (const auto assets = nk::world::validate_scene_assets(*scene); !assets) {
                scene = std::unexpected(assets.error());
            }
        }
        if (argc == 3) {
            json report{{"schema_version", 1}, {"valid", scene.has_value()}};
            if (scene) report["entities"] = scene->world.ids().size();
            else report["error"] = scene.error();
            std::cout << report.dump() << '\n';
            return scene ? 0 : 1;
        }
        if (!scene) return fail(scene.error());
        std::cout << "valid scene\n";
        return 0;
    }
    if (operation == "commands" && argc == 4) {
        const auto report = [](const nk::world::Result<void>& result) {
            json output{{"schema_version", 1}, {"ok", result.has_value()}};
            if (!result) output["error"] = result.error();
            std::cout << output.dump() << '\n';
            return result ? 0 : 1;
        };
        if (!scene) return report(std::unexpected(scene.error()));
        auto editor = nk::world::SceneEdit::begin(std::move(*scene));
        if (!editor) return report(std::unexpected(editor.error()));
        if (auto result = editor->apply_file(argv[2]); !result) return report(result);
        return report(editor->save(argv[3]));
    }
    if (!scene) return fail(scene.error());
    if (operation == "save" && argc == 3) {
        auto result = nk::world::save_scene(*scene, argv[2]);
        return result ? 0 : fail(result.error());
    }
    if (operation == "erase" && argc == 4) {
        auto editor = nk::world::SceneEdit::begin(std::move(*scene));
        if (!editor) return fail(editor.error());
        const auto erased = editor->apply(json::array({{{"op", "erase"}, {"id", argv[2]}}}));
        if (!erased) return fail(erased.error());
        auto saved = nk::world::save_scene(editor->scene(), argv[3]);
        return saved ? 0 : fail(saved.error());
    }
    if (operation == "edit" && argc == 4) {
        auto edited = nk::world::edit_scene(*scene, argv[2]);
        if (!edited) return fail(edited.error());
        auto result = nk::world::save_scene(*edited, argv[3]);
        return result ? 0 : fail(result.error());
    }
#ifdef NK_GRAPHICS
    using nk::render::SceneAction;
    if ((operation == "assets" || operation == "lighting") && argc == 2) {
        nk::render::SceneRequest request;
        request.action = SceneAction::inspect;
        return graphics(*scene, request);
    }
    if (operation == "play") return scene_graphics(*scene, SceneAction::play, argc - 2, argv + 2);
    if (operation == "render") return scene_graphics(*scene, SceneAction::render, argc - 2, argv + 2);
#endif
    return usage_error();
}

}

int main(int argc, char** argv) try {
    const std::string_view command = argc > 1 ? argv[1] : "--help";
    if (argc <= 2 && (command == "--help" || command == "-h")) {
        help();
        return 0;
    }
    if (argc == 2 && command == "--version") {
        std::cout << NK_VERSION << '\n';
        return 0;
    }
    if (command == "doctor" && (argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--json"))) {
        std::cout << nk::core::doctor_json();
        return 0;
    }
    if (command == "scene") return scene_command(argc - 2, argv + 2);
#ifdef NK_GRAPHICS
    if (command == "benchmark" && argc >= 3) {
        auto scene = nk::world::load_scene(argv[2]);
        return scene ? scene_graphics(*scene, nk::render::SceneAction::benchmark, argc - 3, argv + 3) : fail(scene.error());
    }
    if (command == "assets" && argc == 4 && std::string_view(argv[2]) == "inspect") {
        const std::filesystem::path path = argv[3];
        Scene scene{nk::world::World{}, std::filesystem::absolute(path).parent_path()};
        nk::world::Entity entity;
        entity.id = "a0000000-0000-4000-8000-000000000001";
        entity.asset = path.filename().generic_string();
        const auto added = scene.world.create(std::move(entity));
        if (!added) return fail(added.error());
        nk::render::SceneRequest request;
        request.action = nk::render::SceneAction::inspect;
        return graphics(scene, request);
    }
#endif
    return usage_error();
} catch (const std::exception& error) {
    return fail(error.what());
}

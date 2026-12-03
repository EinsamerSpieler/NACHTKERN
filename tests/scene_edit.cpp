// SPDX-License-Identifier: MPL-2.0
#include <nk/world/scene_edit.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

using namespace nk::world;
using nlohmann::json;
namespace fs = std::filesystem;

namespace {
void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

void require(const Result<void>& result) {
    if (!result) throw std::runtime_error(result.error());
}

json set(std::string_view id, std::string_view field, json value) {
    return {{"op", "set"}, {"id", id}, {"field", field}, {"value", std::move(value)}};
}
}

int main(int argc, char** argv) try {
    if (argc != 2) return 2;
    const auto root = fs::absolute(argv[1]);
    fs::create_directories(root);
    const auto source = root / "source.json";
    const auto direct = root / "direct.json";
    const auto commands = root / "commands.json";
    const std::string first = "a0000000-0000-4000-8000-000000000001";
    const std::string second = "a0000000-0000-4000-8000-000000000002";
    const std::string third = "a0000000-0000-4000-8000-000000000003";
    const std::string fourth = "a0000000-0000-4000-8000-000000000004";
    require(save_scene(Scene{}, source));
    auto scene = load_scene(source);
    require(scene.has_value(), "cannot load initial scene");
    auto edit = SceneEdit::begin(std::move(*scene));
    require(edit.has_value(), "cannot begin edit");
    const auto group = json::array({
        {{"op", "create"}, {"entity", {{"id", first}, {"name", "Parent"}}}},
        {{"op", "create"}, {"entity", {{"id", second}, {"name", "Child"}}}},
        set(second, "parent", first),
        set(second, "audio_listener", json::object()),
        set(second, "transform", {{"position", {1, 2, 3}}, {"rotation", {0, 0, 0, 1}}, {"scale", {1, 1, 1}}}),
        {{"op", "duplicate"}, {"id", first}, {"ids", {{first, third}, {second, fourth}}}},
        set(third, "name", "Copy"),
        set(fourth, "audio_listener", nullptr),
        {{"op", "bus-gain"}, {"bus", "ambience"}, {"value", 0.35}}
    });
    require(edit->apply(group));
    require(edit->scene().world.find(fourth)->parent == third, "duplicated child refers to original parent");
    require(edit->scene().world.find(second)->audio_listener.has_value(), "component was not added");
    require(!edit->scene().world.find(fourth)->audio_listener, "component was not removed");
    require(edit->scene().world.find(second)->transform.position == Vec3{1, 2, 3}, "wrong transform");
    require(edit->dirty(), "new edits are not dirty");

    auto initial = serialize_scene(edit->scene());
    require(initial.has_value(), "snapshot unavailable");
    require(!edit->apply(json::array({set(first, "name", "Rejected"), set(first, "parent", second)})), "cycle accepted");
    require(!edit->apply(json::array({set(first, "parent", "missing")})), "invalid parent accepted");
    require(!edit->apply(json::array({set(first, "asset", "../outside.gltf")})), "traversal accepted");
    require(!edit->apply(json::array({set(first, "asset", "absent.gltf")})), "missing asset accepted");

    std::ofstream(root / "model.gltf") << "{}";
    fs::create_directories(root / "scenes");
    const auto link = root / "scenes" / "escape.gltf";
    if (!fs::is_symlink(link)) fs::create_symlink(root / "model.gltf", link);
    auto nested_scene = load_scene(source);
    nested_scene->root = root / "scenes";
    auto nested = SceneEdit::begin(std::move(*nested_scene));
    require(nested.has_value(), "cannot begin nested edit");
    require(nested->apply(group));
    require(!nested->apply(json::array({set(first, "asset", "escape.gltf")})), "symlink escape accepted");
    require(serialize_scene(edit->scene()) == initial, "rejected edit mutated scene");

    require(edit->save(direct));
    require(!edit->dirty(), "save left dirty state");
    require(!edit->save(direct, SaveMode::create), "exclusive save overwrote file");
    require(edit->apply(json::array({{{"op", "erase"}, {"id", first}}})));
    require(!edit->scene().world.find(second), "deleted child survived");
    require(edit->dirty(), "delete is not dirty");
    require(edit->undo());
    require(!edit->dirty() && serialize_scene(edit->scene()) == initial, "undo failed to restore saved subtree");
    require(edit->undo());
    require(edit->scene().world.ids().empty(), "group was not undone as one operation");
    require(edit->redo());
    require(edit->redo());
    require(!edit->scene().world.find(first), "redo failed to delete root");
    require(edit->undo());
    require(edit->apply(json::array({set(first, "name", "Parent")})));
    require(edit->can_redo() && !edit->dirty(), "no-op changed history");
    require(edit->apply(json::array({set(first, "name", "Branch")})));
    require(!edit->can_redo(), "new change retained redo branch");
    require(edit->undo());
    require(edit->apply(json::array({set(first, "asset", "model.gltf")})));
    require(edit->scene().world.find(first)->asset == "model.gltf", "asset reference did not change");
    require(edit->undo());
    require(!edit->save(root / "missing-dir" / "scene.json"), "saved to missing directory");
    require(!edit->dirty(), "failed save changed saved state");
    std::ofstream output(commands);
    output << json{{"steps", json::array({group, "undo", "redo"})}}.dump();
    return output ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

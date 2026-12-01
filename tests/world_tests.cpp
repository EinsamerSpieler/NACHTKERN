// SPDX-License-Identifier: MPL-2.0
#include <nk/world/scene.hpp>
#include <nk/world/camera.hpp>

#include <cmath>
#include <fstream>
#include <iostream>

namespace {
int failures{};
void check(bool value, const char* message) {
    if (!value) {
        std::cerr << message << '\n';
        ++failures;
    }
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    using namespace nk::world;
    const std::string first = "a0000000-0000-4000-8000-000000000001";
    const std::string second = "a0000000-0000-4000-8000-000000000002";
    const auto directory = std::filesystem::path(argv[1]);
    std::filesystem::create_directories(directory);
    Scene scene{World{}, directory};
    Entity a;
    a.id = first;
    a.name = "Parent";
    a.transform = {{10, 0, 0}, {0, 0, 1, 0}, {2, 1, 1}};
    Entity b;
    b.id = second;
    b.name = "Child";
    b.parent = first;
    b.transform.position = {2, 3, 0};
    b.camera = Camera{};
    check(!scene.world.create(b), "missing parent accepted");
    check(scene.world.create(a).has_value(), "parent creation failed");
    check(!scene.world.create(a), "duplicate UUID accepted");
    check(scene.world.create(b).has_value(), "child creation failed");
    check(!scene.world.reparent(first, second), "cycle accepted");
    check(!scene.world.reparent(second, second), "self parent accepted");
    const auto matrix = scene.world.world_matrix(second);
    check(matrix && (*matrix)[12] == 6 && (*matrix)[13] == -3, "incorrect world TRS composition");
    auto bad = a.transform;
    bad.scale[0] = 0;
    check(!scene.world.set_transform(first, bad), "invalid transform accepted");
    check(scene.world.find(first) && scene.world.find(first)->transform == a.transform, "failed edit mutated transform");

    const auto file = directory / "scene.json";
    check(save_scene(scene, file).has_value(), "scene save failed");
    auto loaded = load_scene(file);
    check(loaded && serialize_scene(*loaded) == serialize_scene(scene), "scene roundtrip differs");
    check(save_scene(scene, file).has_value(), "atomic replacement failed");
    const auto patch = directory / "patch.json";
    std::ofstream(patch) << R"([{"op":"replace","path":"/entities/0/name","value":"Edited"}])";
    auto edited = edit_scene(scene, patch);
    check(edited && edited->world.find(first)->name == "Edited" && scene.world.find(first)->name == "Parent",
        "transactional patch failed");
    const auto invalid = directory / "invalid.json";
    for (const char* json : {"{", R"({"schema_version":2,"entities":[]})", R"({"schema_version":1,"schema_version":1,"entities":[]})",
            R"({"schema_version":1,"entities":{}})"}) {
        std::ofstream(invalid) << json;
        check(!load_scene(invalid), "invalid document accepted");
    }
    const auto serialized = serialize_scene(scene);
    if (serialized) {
        auto cycle = *serialized;
        const auto key = cycle.find("\"name\": \"Parent\"");
        cycle.insert(key, "\"parent\": \"" + second + "\", ");
        std::ofstream(invalid) << cycle;
        check(!load_scene(invalid), "serialized cycle accepted");
    }
    for (const char* path : {"../secret", "a/../secret", "C:/asset.gltf", "/absolute", "a\\asset", "a/%2e%2e", "a//b", "a/"}) {
        check(!safe_relative_path(path), "unsafe asset path accepted");
    }
    check(scene.world.erase(first).has_value() && scene.world.ids().empty(), "subtree was not deleted");
    check(scene.world.create(a).has_value() && !scene.world.find(second), "deleted child reappeared with reused storage");
    const auto start = camera_pose(local_matrix({}));
    FirstPerson slow(start), fast(start);
    for (int i = 0; i < 10; ++i) slow.update({1, 1, 0, 0}, 0.1);
    for (int i = 0; i < 100; ++i) fast.update({1, 1, 0, 0}, 0.01);
    check(std::abs(slow.pose().eye[0] - fast.pose().eye[0]) < 1e-10 &&
        std::abs(slow.pose().eye[2] - fast.pose().eye[2]) < 1e-10,
        "camera translation depends on frame rate");
    check(std::abs(std::hypot(slow.pose().eye[0], slow.pose().eye[2]) - 3) < 1e-10,
        "diagonal camera speed differs");
    slow.update({0, 0, 200, -50}, 0.1);
    fast.update({0, 0, 200, -50}, 0.01);
    check(slow.pose().forward == fast.pose().forward && slow.pose().forward[0] > 0 &&
        slow.pose().forward[1] > 0, "relative mouse motion was not independent of frame time");
    return failures == 0 ? 0 : 1;
}

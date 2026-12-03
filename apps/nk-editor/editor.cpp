// SPDX-License-Identifier: MPL-2.0
#include "editor.hpp"

#include <nk/platform/window.hpp>

#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <ranges>
#include <array>

namespace nk::editor {
namespace {
namespace fs = std::filesystem;
using nlohmann::json;
using world::Result;

enum class Icon { move, rotate, scale, focus, add, save, undo, redo, play };

void draw_icon(ImDrawList* draw, ImVec2 center, Icon icon, ImU32 tint, float scale) {
    const auto at = [center, scale](float x, float y) {
        return ImVec2{center.x + (x - 8) * scale, center.y + (y - 8) * scale};
    };
    const auto line = [&](float x1, float y1, float x2, float y2) {
        draw->AddLine(at(x1,y1), at(x2,y2), tint, 1.35f * scale);
    };
    const auto triangle = [&](ImVec2 a, ImVec2 b, ImVec2 c) { draw->AddTriangleFilled(a,b,c,tint); };
    switch (icon) {
    case Icon::move:
        line(8,3,8,13); line(3,8,13,8);
        triangle(at(8,1),at(6,4),at(10,4)); triangle(at(15,8),at(12,6),at(12,10));
        triangle(at(8,15),at(6,12),at(10,12)); triangle(at(1,8),at(4,6),at(4,10));
        break;
    case Icon::rotate:
        draw->PathArcTo(center, 5.3f * scale, -2.35f, 1.45f, 18);
        draw->PathStroke(tint, ImDrawFlags_None, 1.35f * scale);
        triangle(at(3,2),at(7,2),at(5,5));
        break;
    case Icon::scale:
        line(3,7,3,3); line(3,3,7,3); line(9,3,13,3); line(13,3,13,7);
        line(13,9,13,13); line(13,13,9,13); line(7,13,3,13); line(3,13,3,9);
        break;
    case Icon::focus:
        line(2,6,2,2); line(2,2,6,2); line(10,2,14,2); line(14,2,14,6);
        line(14,10,14,14); line(14,14,10,14); line(6,14,2,14); line(2,14,2,10);
        draw->AddCircle(center, 2.2f * scale, tint, 12, 1.2f * scale);
        break;
    case Icon::add:
        line(8,3,8,13); line(3,8,13,8);
        break;
    case Icon::save:
        draw->AddRect(at(3,2),at(13,14),tint,1.0f * scale,ImDrawFlags_None,1.25f * scale);
        line(5,2,5,6); line(10,2,10,5); line(5,9,11,9); line(5,11,11,11);
        break;
    case Icon::undo:
        line(3,6,7,3); line(3,6,7,9); line(4,6,10,6); line(10,6,13,9); line(13,9,13,12);
        break;
    case Icon::redo:
        line(13,6,9,3); line(13,6,9,9); line(12,6,6,6); line(6,6,3,9); line(3,9,3,12);
        break;
    case Icon::play:
        triangle(at(5,3),at(13,8),at(5,13));
        break;
    }
}

bool icon_button(const char* label, Icon icon, bool selected = false, float width = 76) {
    const float scale = ImGui::GetStyle().FontScaleMain;
    ImGui::PushID(label);
    if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
    const auto position = ImGui::GetCursorScreenPos();
    const ImVec2 size{width * scale, 34.0f * scale};
    const bool clicked = ImGui::Button("##button", size);
    auto* draw = ImGui::GetWindowDrawList();
    const auto tint = ImGui::GetColorU32(ImGuiCol_Text);
    draw_icon(draw, {position.x + 14.0f * scale, position.y + size.y * 0.5f}, icon, tint, scale);
    draw->AddText({position.x + 27.0f * scale, position.y + (size.y-ImGui::GetFontSize())*0.5f}, tint, label);
    if (selected)
        draw->AddRectFilled({position.x, position.y + size.y - 2.0f * scale},
            {position.x + width * scale, position.y + size.y},
            ImGui::GetColorU32(ImGuiCol_SliderGrab));
    if (selected) ImGui::PopStyleColor();
    ImGui::PopID();
    return clicked;
}

std::string uuid() {
    std::random_device random;
    std::uniform_int_distribution<unsigned> octet(0, 255);
    std::array<unsigned, 16> bytes{};
    for (auto& value : bytes) value = octet(random);
    bytes[6] = (bytes[6] & 15U) | 64U;
    bytes[8] = (bytes[8] & 63U) | 128U;
    std::array<char, 37> text{};
    std::snprintf(text.data(), text.size(),
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
        bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
    return text.data();
}

bool matches(std::string_view name, std::string_view query) {
    return std::ranges::search(name, query, [](unsigned char a, unsigned char b) {
        return std::tolower(a) == std::tolower(b);
    }).begin() != name.end() || query.empty();
}

json command(std::string_view id, std::string_view field, json value) {
    return {{"op","set"}, {"id",id}, {"field",field}, {"value",std::move(value)}};
}

const std::map<std::string, json, std::less<>> components{
    {"acoustic_material", {{"surface","concrete"}, {"absorption",{0.12,0.2,0.3}}, {"transmission",{0.16,0.06,0.02}}}},
    {"asset", ""},
    {"audio_listener", json::object()},
    {"audio_source", {{"asset",""}, {"bus","sfx"}, {"volume",1.0}, {"pitch",1.0}, {"priority",128},
                      {"spatial",true}, {"stream",false}, {"loop",false}, {"autoplay",true}, {"directivity",0.0}}},
    {"camera", {{"projection","perspective"}, {"fov_degrees",60.0}, {"ortho_height",8.0}, {"near",0.05}, {"far",100.0}}},
    {"interactable", {{"kind","generic"}, {"prompt","Interact"}, {"enabled",true}, {"locked",false}, {"travel",1.2}, {"lift",1.0}}},
    {"physics", {{"shape","box"}, {"motion","static"}, {"dimensions",{0.5,0.5,0.5}}, {"mass",1.0}, {"friction",0.2},
                 {"restitution",0.0}, {"damping",0.05}, {"layer",0}, {"mask",255}, {"sensor",false}, {"continuous",false}, {"sleep",true}}},
    {"trigger", {{"events",json::array()}}}
};

std::string label(std::string key) {
    std::ranges::replace(key, '_', ' ');
    if (!key.empty()) key[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(key[0])));
    return key;
}

void property(const char* title, json& value) {
    if (value.is_boolean()) {
        auto check = value.get<bool>();
        if (ImGui::Checkbox(title, &check)) value = check;
    } else if (value.is_string()) {
        auto& text = value.get_ref<std::string&>();
        ImGui::InputText(title, &text);
    } else if (value.is_number_float()) {
        auto number = value.get<double>();
        if (ImGui::InputDouble(title, &number, 0, 0, "%.5g")) value = number;
    } else if (value.is_number_unsigned()) {
        auto number = value.get<std::uint64_t>();
        if (ImGui::InputScalar(title, ImGuiDataType_U64, &number)) value = number;
    } else if (value.is_number_integer()) {
        auto number = value.get<std::int64_t>();
        if (ImGui::InputScalar(title, ImGuiDataType_S64, &number)) value = number;
    } else if (value.is_array() && value.size() >= 2 && value.size() <= 4 &&
               std::ranges::all_of(value, [](const json& item) { return item.is_number_float(); })) {
        std::array<double, 4> numbers{};
        for (std::size_t i = 0; i < value.size(); ++i) numbers[i] = value[i].get<double>();
        if (ImGui::InputScalarN(title, ImGuiDataType_Double, numbers.data(), static_cast<int>(value.size()), nullptr, nullptr, "%.5g"))
            for (std::size_t i = 0; i < value.size(); ++i) value[i] = numbers[i];
    } else if (value.is_object() || value.is_array()) {
        if (!ImGui::TreeNode(title)) return;
        if (value.is_object()) {
            for (auto& [key, item] : value.items()) {
                if (key == "gains" && item.is_array() && item.size() == world::audio_bus_names.size()) {
                    if (ImGui::TreeNode("Bus Gains")) {
                        for (std::size_t bus = 0; bus < item.size(); ++bus)
                            property(label(std::string(world::audio_bus_names[bus])).c_str(), item[bus]);
                        ImGui::TreePop();
                    }
                } else property(label(key).c_str(), item);
            }
        } else if (value.size() < 512) {
            for (std::size_t i = 0; i < value.size(); ++i)
                property(std::to_string(i + 1).c_str(), value[i]);
        } else {
            ImGui::TextDisabled("%zu values. Use a scene command to replace this array.", value.size());
        }
        ImGui::TreePop();
    }
}

void resize_panel(const char* id, float width, float height, float& value, float min, float max, bool reverse, bool horizontal) {
    const float scale = ImGui::GetStyle().FontScaleMain;
    const auto position = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, {width, height});
    if (ImGui::IsItemActive()) {
        const auto delta = ImGui::GetIO().MouseDelta;
        value = std::clamp(value + (horizontal ? delta.x : delta.y) / scale *
            (reverse ? -1.0f : 1.0f), min, max);
    }
    const bool active = ImGui::IsItemActive();
    const bool hovered = ImGui::IsItemHovered();
    const auto tint = ImGui::GetColorU32(active ? ImGuiCol_SeparatorActive :
        hovered ? ImGuiCol_SeparatorHovered : ImGuiCol_Border);
    auto* draw = ImGui::GetWindowDrawList();
    if (horizontal)
        draw->AddRectFilled({position.x + width * 0.5f - (hovered || active ? 1.0f : 0.5f), position.y},
            {position.x + width * 0.5f + (hovered || active ? 1.0f : 0.5f), position.y + height}, tint);
    else
        draw->AddRectFilled({position.x, position.y + height * 0.5f - (hovered || active ? 1.0f : 0.5f)},
            {position.x + width, position.y + height * 0.5f + (hovered || active ? 1.0f : 0.5f)}, tint);
    if (hovered || active)
        ImGui::SetMouseCursor(horizontal ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
}
}

Editor::Editor(SDL_Window* window, render::EditorSurface& surface, ImTextureID brand_image,
    AppearanceSettings appearance, fs::path preferences_path)
    : window_(window), surface_(surface), brand_image_(brand_image), appearance_(appearance),
      preferences_path_(std::move(preferences_path)) {}

void Editor::log(std::string message) {
    if (logs_.size() == 128) logs_.erase(logs_.begin());
    std::cerr << "nk-editor: " << message << '\n';
    status_ = message;
    logs_.push_back(std::move(message));
}

void Editor::append_engine_logs(std::vector<std::string> messages) {
    for (auto& message : messages) {
        if (logs_.size() == 128) logs_.erase(logs_.begin());
        logs_.push_back(std::move(message));
    }
}

bool Editor::open(const fs::path& path) {
    if (path.empty()) return replace(world::Scene{world::World{}, fs::current_path()}, {});
    auto loaded = world::load_scene(path);
    if (!loaded) { log(loaded.error()); return false; }
    return replace(std::move(*loaded), fs::canonical(path));
}

bool Editor::replace(world::Scene source, fs::path path) {
    auto candidate = world::SceneEdit::begin(std::move(source));
    if (!candidate) { log(candidate.error()); return false; }
    const auto viewport = surface_.load(candidate->scene(), debug_view_);
    if (!viewport) {
        log(viewport.error());
        if (edit_) refresh();
        return false;
    }
    edit_ = std::move(*candidate);
    path_ = std::move(path);
    selected_.clear();
    world::CameraPose pose{{0, 1.65, 4}, {0, 0, -1}, {0, 1, 0}};
    camera_settings_ = {};
    for (const auto& id : scene().world.ids()) {
        const auto item = scene().world.find(id);
        if (!item->camera || item->camera->projection != world::Camera::Projection::perspective) continue;
        const auto matrix = scene().world.world_matrix(id);
        if (matrix) {
            pose = world::camera_pose(*matrix);
            camera_settings_ = *item->camera;
            break;
        }
    }
    camera_ = world::FirstPerson(pose);
    scan_assets();
    refresh(false);
    loaded_ = true;
    log(path_.empty() ? "New scene" : "Opened " + path_.string());
    return true;
}

void Editor::refresh(bool reload) {
    const auto bytes = world::serialize_scene(scene());
    if (!bytes) { log(bytes.error()); return; }
    document_ = json::parse(*bytes);
    if (!selected_.empty() && !scene().world.find(selected_)) selected_.clear();
    select(selected_);
    if (reload) {
        const auto result = surface_.load(scene(), debug_view_);
        loaded_ = static_cast<bool>(result);
        if (!result) log(result.error());
        else log("Filament loaded " + std::to_string(surface_.unique_assets()) + " model sources");
    }
    SDL_SetWindowTitle(window_, (std::string("NACHTKERN Editor · ") +
        (path_.empty() ? "Untitled" : path_.filename().string()) + (edit_->dirty() ? " *" : "")).c_str());
}

void Editor::select(std::string id) {
    selected_ = std::move(id);
    draft_ = json::object();
    for (const auto& item : document_.at("entities"))
        if (item.at("id") == selected_) { draft_ = item; break; }
    scene_draft_ = document_;
    scene_draft_.erase("entities");
    scene_draft_.erase("schema_version");
}

bool Editor::apply(json group, bool reload) {
    std::optional<json> rendering_value;
    for (const auto& item : group)
        if (item.is_object() && item.value("op", "") == "settings" && item.value("field", "") == "rendering")
            rendering_value = item.value("value", json::object());
    bool lights_only = false;
    if (rendering_value) {
        auto previous = document_.value("rendering", json::object());
        auto updated = *rendering_value;
        previous.erase("lights");
        updated.erase("lights");
        lights_only = previous == updated;
        if (!lights_only) reload = true;
    }
    const auto result = edit_->apply(group);
    if (!result) { log(result.error()); return false; }
    if (lights_only && loaded_) {
        const auto synchronized = surface_.update_lights(scene());
        if (!synchronized) {
            log("Light update failed: " + synchronized.error());
            reload = true;
        } else reload = false;
    }
    if (!reload && loaded_) {
        const auto updated = surface_.update(scene());
        if (!updated) { log(updated.error()); reload = true; }
    }
    refresh(reload);
    return true;
}

bool Editor::field(std::string_view key, json value, bool reload) {
    if (selected_.empty()) return false;
    return apply(json::array({command(selected_, key, std::move(value))}), reload);
}

void Editor::history(bool redo) {
    const auto result = redo ? edit_->redo() : edit_->undo();
    if (!result) log(result.error());
    else refresh();
}

void Editor::add_entity(std::optional<std::string> asset) {
    auto id = uuid();
    json entity{{"id",id}, {"name", asset ? fs::path(*asset).stem().string() : "Entity"}};
    if (asset) {
        const auto info = surface_.inspect_model(scene().root, *asset);
        if (!info) { log(info.error()); return; }
        log(*info);
        entity["asset"] = *asset;
        auto position = camera_.pose().eye;
        const auto forward = camera_.pose().forward;
        for (std::size_t axis = 0; axis < 3; ++axis) position[axis] += 3 * forward[axis];
        entity["transform"] = {{"position",position}, {"rotation",{0,0,0,1}}, {"scale",{1,1,1}}};
    } else if (!selected_.empty()) entity["parent"] = selected_;
    if (apply(json::array({{{"op","create"}, {"entity",entity}}}))) select(std::move(id));
}

void Editor::duplicate() {
    if (selected_.empty()) return;
    json ids = json::object();
    const auto new_id = uuid();
    ids[selected_] = new_id;
    bool added;
    do {
        added = false;
        for (const auto& entity : document_.at("entities")) {
            const auto id = entity.at("id").get<std::string>();
            if (!ids.contains(id) && entity.contains("parent") && ids.contains(entity.at("parent").get<std::string>())) {
                ids[id] = uuid();
                added = true;
            }
        }
    } while (added);
    if (apply(json::array({{{"op","duplicate"}, {"id",selected_}, {"ids",ids}}}))) select(new_id);
}

void Editor::erase() {
    if (!selected_.empty()) (void)apply(json::array({{{"op","erase"}, {"id",selected_}}}));
}

bool Editor::save(fs::path path) {
    const auto result = edit_->save(path);
    if (!result) { log(result.error()); return false; }
    path_ = fs::absolute(path);
    refresh(false);
    log("Saved " + path_.string());
    return true;
}

void Editor::request(FileAction action, fs::path path) {
    if (dialog_ != FileAction::none || confirm_) return;
    if (edit_->dirty() && action != FileAction::save_as) {
        pending_ = action;
        pending_path_ = path.string();
        confirm_ = true;
        return;
    }
    if (action == FileAction::quit) { running_ = false; return; }
    if (action == FileAction::new_scene) {
        (void)replace(world::Scene{world::World{}, scene().root}, {});
        return;
    }
    if (action == FileAction::open && !path.empty()) { (void)open(path); return; }
    dialog_ = action;
    path_text_ = path_.empty() ? (scene().root / "scene.json").string() : path_.string();
}

void Editor::file_dialogs() {
    if (confirm_) ImGui::OpenPopup("Unsaved Scene");
    if (ImGui::BeginPopupModal("Unsaved Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Save changes before leaving this scene?");
        if (!path_.empty() && ImGui::Button("Save and Continue") && save(path_)) {
            const auto action = std::exchange(pending_, FileAction::none);
            confirm_ = false;
            ImGui::CloseCurrentPopup();
            request(action, pending_path_);
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) {
            const auto action = std::exchange(pending_, FileAction::none);
            confirm_ = false;
            ImGui::CloseCurrentPopup();
            if (action == FileAction::quit) running_ = false;
            else if (action == FileAction::new_scene)
                (void)replace(world::Scene{world::World{}, scene().root}, {});
            else if (!pending_path_.empty()) (void)open(pending_path_);
            else { dialog_ = FileAction::open; path_text_ = path_.string(); }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) { confirm_ = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (dialog_ != FileAction::none) ImGui::OpenPopup("Scene File");
    if (ImGui::BeginPopupModal("Scene File", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(540.0f * ImGui::GetStyle().FontScaleMain);
        const auto enter = ImGui::InputText("Path", &path_text_, ImGuiInputTextFlags_EnterReturnsTrue);
        if ((ImGui::Button(dialog_ == FileAction::open ? "Open" : "Save As") || enter) && !path_text_.empty()) {
            const auto result = dialog_ == FileAction::open ? open(path_text_) : save(path_text_);
            if (result) { dialog_ = FileAction::none; ImGui::CloseCurrentPopup(); }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) { dialog_ = FileAction::none; ImGui::CloseCurrentPopup(); }
        ImGui::TextWrapped("%s", status_.c_str());
        ImGui::EndPopup();
    }
}

bool Editor::take_play_request() { return std::exchange(play_requested_, false); }

bool Editor::play(platform::Window& window, filament::View& interface,
    const std::function<bool(float)>& play_ui,
    const std::function<void(const SDL_Event&)>& event_handler, render::PlayProbe probe) {
    std::string camera;
    const auto selected = scene().world.find(selected_);
    if (selected && selected->camera) camera = selected_;
    else {
        for (const auto& id : scene().world.ids()) {
            const auto entity = scene().world.find(id);
            if (entity->camera && entity->camera->projection == world::Camera::Projection::perspective) {
                camera = id;
                break;
            }
        }
    }
    if (camera.empty()) { log("Add a perspective camera before starting Play"); return false; }
    captured_ = false;
    drag_.reset();
    window.release_mouse();
    ImGui::GetIO().ClearInputKeys();
    ImGui::GetIO().ClearInputMouse();
    log("Play started from camera " + camera);
    const auto report = surface_.play(window, scene(), camera, debug_view_, interface, play_ui, event_handler, probe);
    ImGui::GetIO().ClearInputKeys();
    ImGui::GetIO().ClearInputMouse();
    SDL_SetWindowTitle(window_, (std::string("NACHTKERN Editor · ") +
        (path_.empty() ? "Untitled" : path_.filename().string()) + (edit_->dirty() ? " *" : "")).c_str());
    if (!report) { log(report.error()); return false; }
    auto evidence = json::parse(*report);
    if (probe == render::PlayProbe::none) {
        log("Play stopped · " + std::to_string(evidence.value("presented_frames", 0)) + " presented frames");
        if (evidence.contains("audio")) log("Runtime audio · " + evidence.at("audio").dump());
        return true;
    }
    evidence.erase("assets");
    evidence.erase("rendering");
    log("Play stopped · " + evidence.dump());
    const auto& audio = evidence.at("audio");
    return evidence.value("runtime_scene_changed", false) && evidence.value("mouse_released", false) &&
        evidence.value("presented_frames", 0) > 0 && audio.value("status", "") == "playing" &&
        audio.value("callbacks", 0) > 0 && (probe != render::PlayProbe::interaction ||
            (evidence.value("second_pickup_rejected", false) && evidence.value("final_hands_empty", false) &&
             evidence.value("landing_transitions_checked", 0) == 3));
}

bool Editor::play_smoke(platform::Window& window, unsigned cycle, filament::View& interface) {
    if (cycle == 0) {
        select(scene().world.ids().front());
        if (!field("name", "Unsaved Play smoke edit", false)) return false;
    }
    const auto before = world::serialize_scene(scene());
    const auto selection = selected_;
    if (!before || !edit_->dirty() || !edit_->can_undo()) return false;
    const auto probe = cycle == 0 ? render::PlayProbe::interaction : render::PlayProbe::movement;
    if (!play(window, interface, {}, {}, probe)) return false;
    const auto after = world::serialize_scene(scene());
    if (before != after || selection != selected_ || !edit_->dirty() || !edit_->can_undo()) return false;
    history(false);
    if (edit_->dirty() || !edit_->can_redo()) return false;
    if (cycle == 0) history(true);
    log("Play isolation verified for cycle " + std::to_string(cycle + 1));
    return true;
}

void Editor::menu() {
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Scene", "Ctrl+N")) request(FileAction::new_scene);
        if (ImGui::MenuItem("Open Scene", "Ctrl+O")) request(FileAction::open);
        if (ImGui::MenuItem("Open Tech Demo")) {
            const char* configured = std::getenv("NK_TECH_DEMO_SCENE");
            const auto demo = configured ? fs::path(configured) : fs::current_path() / "artifacts/tech-demo/plant.json";
            request(FileAction::open, demo);
        }
        if (ImGui::MenuItem("Save", "Ctrl+S")) {
            if (path_.empty()) request(FileAction::save_as);
            else (void)save(path_);
        }
        if (ImGui::MenuItem("Save As", "Ctrl+Shift+S")) request(FileAction::save_as);
        ImGui::Separator();
        if (ImGui::MenuItem("Quit")) request(FileAction::quit);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, edit_->can_undo())) history(false);
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, edit_->can_redo())) history(true);
        ImGui::Separator();
        if (ImGui::MenuItem("Create Entity")) add_entity();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, !selected_.empty())) duplicate();
        if (ImGui::MenuItem("Delete", "Delete", false, !selected_.empty())) erase();
        if (ImGui::BeginMenu("Preferences")) {
            if (ImGui::MenuItem("Appearance...")) preferences_open_ = true;
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        for (const auto* mode : {"lit", "base-color", "direct"})
            if (ImGui::MenuItem(mode, nullptr, debug_view_ == mode)) { debug_view_ = mode; refresh(); }
        ImGui::Separator();
        ImGui::MenuItem("Grid", nullptr, &grid_);
        ImGui::MenuItem("Light and Collider Guides", nullptr, &debug_shapes_);
        ImGui::MenuItem("Snapping", nullptr, &snap_);
        const float scale = ImGui::GetStyle().FontScaleMain;
        ImGui::SetNextItemWidth(80.0f * scale);
        ImGui::DragFloat("Grid spacing", &spacing_, 0.1f, 0.1f, 20.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(80.0f * scale);
        ImGui::DragFloat("Translation step", &snap_step_, 0.05f, 0.01f, 20.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(80.0f * scale);
        ImGui::SliderInt("FPS limit", &fps_limit_, 20, 120);
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Play", "F5")) play_requested_ = true;
}

void Editor::apply_appearance(AppearanceSettings settings) {
    settings.revision = appearance_.revision + 1;
    appearance_ = settings;
    appearance_changed_ = true;
    std::string error;
    if (!save_appearance(preferences_path_, appearance_, &error))
        log("Could not save Appearance preferences: " + error);
}

void Editor::preferences() {
    if (!preferences_open_) return;
    const float ui_scale = static_cast<float>(appearance_.ui_scale_percent) / 100.0f;
    ImGui::SetNextWindowSize({420.0f * ui_scale, 250.0f * ui_scale}, ImGuiCond_Always);
    if (!ImGui::Begin("Preferences", &preferences_open_, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTabBar("Preferences tabs")) {
        if (ImGui::BeginTabItem("Appearance")) {
            ImGui::TextUnformatted("Interface");
            ImGui::SetNextItemWidth(190.0f * ui_scale);
            int scale_index = (appearance_.ui_scale_percent / 25) - 4;
            constexpr const char* scales[]{"100%", "125%", "150%", "175%", "200%"};
            if (ImGui::Combo("UI Scale", &scale_index, scales, IM_ARRAYSIZE(scales))) {
                auto next = appearance_;
                next.ui_scale_percent = (scale_index + 4) * 25;
                apply_appearance(next);
            }
            ImGui::SetNextItemWidth(190.0f * ui_scale);
            int font_size = static_cast<int>(std::lround(appearance_.font_size_px));
            if (ImGui::SliderInt("Font Size", &font_size, 14, 32, "%d px")) {
                auto next = appearance_;
                next.font_size_px = static_cast<float>(font_size);
                apply_appearance(next);
            }
            ImGui::TextDisabled("Changes apply immediately and are stored locally.");
            if (ImGui::Button("Reset to Defaults")) apply_appearance({});
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void Editor::panel_header(std::string_view title, std::string_view detail) {
    const auto position = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float scale = ImGui::GetStyle().FontScaleMain;
    const float height = 31.0f * scale;
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(position, {position.x + width, position.y + height},
        ImGui::GetColorU32(ImGuiCol_PopupBg));
    draw->AddLine({position.x, position.y + height - 1}, {position.x + width, position.y + height - 1},
        ImGui::GetColorU32(ImGuiCol_Border));
    ImGui::PushFont(nullptr, 18.0f);
    ImGui::SetCursorScreenPos({position.x + 10.0f * scale, position.y + (height - ImGui::GetFontSize()) * 0.5f});
    ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.*s",
        static_cast<int>(title.size()), title.data());
    ImGui::PopFont();
    if (!detail.empty()) {
        ImGui::PushFont(nullptr, 14.0f);
        const float detail_width = ImGui::CalcTextSize(detail.data(), detail.data() + detail.size()).x;
        ImGui::SetCursorScreenPos({position.x + width - detail_width - 10.0f * scale,
            position.y + (height - ImGui::GetFontSize()) * 0.5f});
        ImGui::TextDisabled("%.*s", static_cast<int>(detail.size()), detail.data());
        ImGui::PopFont();
    }
    ImGui::SetCursorScreenPos({position.x, position.y});
    ImGui::Dummy({width, height});
}

void Editor::toolbar() {
    const float scale = ImGui::GetStyle().FontScaleMain;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f * scale);
    if (icon_button("New", Icon::add)) request(FileAction::new_scene);
    ImGui::SameLine();
    if (icon_button("Open", Icon::focus)) request(FileAction::open);
    ImGui::SameLine();
    ImGui::BeginDisabled(!edit_ || !edit_->dirty());
    if (icon_button("Save", Icon::save)) {
        if (path_.empty()) request(FileAction::save_as);
        else (void)save(path_);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!edit_ || !edit_->can_undo());
    if (icon_button("Undo", Icon::undo)) history(false);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!edit_ || !edit_->can_redo());
    if (icon_button("Redo", Icon::redo)) history(true);
    ImGui::EndDisabled();

    ImGui::SameLine(0, 12.0f * scale);
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    if (icon_button("Move", Icon::move, tool_ == Tool::move)) tool_ = Tool::move;
    ImGui::SameLine();
    if (icon_button("Rotate", Icon::rotate, tool_ == Tool::rotate)) tool_ = Tool::rotate;
    ImGui::SameLine();
    if (icon_button("Scale", Icon::scale, tool_ == Tool::scale)) tool_ = Tool::scale;
    ImGui::SameLine(0, 12.0f * scale);
    ImGui::Checkbox("Local", &local_);
    ImGui::SameLine();
    ImGui::Checkbox("Grid", &grid_);
    ImGui::SameLine();
    ImGui::Checkbox("Snap", &snap_);
    ImGui::SameLine();
    ImGui::BeginDisabled(selected_.empty());
    if (icon_button("Focus", Icon::focus)) focus();
    ImGui::EndDisabled();
    ImGui::SameLine(ImGui::GetWindowWidth() - 96.0f * scale);
    if (icon_button("Play", Icon::play, false, 82.0f)) play_requested_ = true;
    const auto y = ImGui::GetCursorScreenPos().y + 3.0f * scale;
    ImGui::GetWindowDrawList()->AddLine({10.0f * scale,y},{ImGui::GetWindowWidth()-10.0f * scale,y},
        ImGui::GetColorU32(ImGuiCol_Border));
}

void Editor::hierarchy() {
    const float scale = ImGui::GetStyle().FontScaleMain;
    panel_header("HIERARCHY", std::to_string(document_.at("entities").size()));
    ImGui::SetCursorPosX(9.0f * scale);
    ImGui::SetNextItemWidth(-10.0f * scale);
    ImGui::InputTextWithHint("##find-entity", "Search entities", &hierarchy_filter_);
    if (ImGui::Selectable("Scene Root", selected_.empty())) select({});
    std::optional<json> reparent;
    const auto drop = [&](json parent) {
        if (!ImGui::BeginDragDropTarget()) return;
        if (const auto* payload = ImGui::AcceptDragDropPayload("NK_ENTITY");
            payload && payload->DataSize == 37)
            reparent = command(static_cast<const char*>(payload->Data), "parent", std::move(parent));
        ImGui::EndDragDropTarget();
    };
    drop(nullptr);
    std::map<std::string, std::vector<const json*>, std::less<>> children;
    for (const auto& item : document_.at("entities")) {
        if (hierarchy_filter_.empty()) children[item.value("parent", std::string{})].push_back(&item);
        else if (matches(item.at("name").get_ref<const std::string&>(), hierarchy_filter_) ||
                 matches(item.at("id").get_ref<const std::string&>(), hierarchy_filter_)) children[""].push_back(&item);
    }
    const auto node = [&](const auto& visit, const json& item) -> void {
        const auto& id = item.at("id").get_ref<const std::string&>();
        const auto& name = item.at("name").get_ref<const std::string&>();
        const auto branch = children.find(id);
        const bool leaf = branch == children.end();
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow |
            ImGuiTreeNodeFlags_OpenOnDoubleClick;
        if (selected_ == id) flags |= ImGuiTreeNodeFlags_Selected;
        if (leaf) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        const bool opened = ImGui::TreeNodeEx(id.c_str(), flags, "%s", name.c_str());
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) select(id);
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("NK_ENTITY", id.c_str(), id.size() + 1);
            ImGui::TextUnformatted(name.c_str());
            ImGui::EndDragDropSource();
        }
        drop(id);
        if (opened && !leaf) {
            for (const auto* child : branch->second) visit(visit, *child);
            ImGui::TreePop();
        }
    };
    for (const auto* root : children[""]) node(node, *root);
    if (reparent) (void)apply(json::array({*reparent}), false);
}

void Editor::inspector() {
    const float scale = ImGui::GetStyle().FontScaleMain;
    std::string heading = "SCENE ROOT";
    if (!selected_.empty() && !draft_.empty()) heading = draft_.value("name", std::string("INSPECTOR"));
    panel_header("INSPECTOR", heading);
    ImGui::SetCursorPosX(10.0f * scale);
    ImGui::PushItemWidth(-105);
    if (!selected_.empty() && !draft_.empty()) {
        ImGui::TextDisabled("%s", selected_.c_str());
        property("Name", draft_.at("name"));
        if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
            for (auto& [key, value] : draft_.at("transform").items()) property(label(key).c_str(), value);
        if (ImGui::BeginCombo("Add Component", "")) {
            for (const auto& [key, value] : components)
                if (!draft_.contains(key) && ImGui::Selectable(label(key).c_str())) draft_[key] = value;
            ImGui::EndCombo();
        }
        for (const auto& [key, unused] : components) {
            if (!draft_.contains(key) || !ImGui::CollapsingHeader(label(key).c_str())) continue;
            ImGui::PushID(key.c_str());
            auto& data = draft_[key];
            if (key == "asset") {
                property("Model path", data);
                ImGui::TextDisabled("Visual materials are authored in glTF.");
            } else {
                if (key == "camera" && !data.contains("exposure") && ImGui::SmallButton("Add Exposure"))
                    data["exposure"] = {{"aperture",8.0},{"shutter_seconds",0.008},{"iso",100.0}};
                if (key == "interactable" && data.at("kind") == "switch" && !data.contains("target"))
                    data["target"] = "";
                if (key == "interactable" && data.at("kind") != "switch") data.erase("target");
                if (key == "trigger" && data.at("events").size() < 3 && ImGui::SmallButton("Add Event"))
                    data.at("events").push_back("");
                if (key == "trigger" && !data.at("events").empty() && ImGui::SmallButton("Remove Last Event"))
                    data.at("events").erase(data.at("events").size() - 1);
                for (auto& [name, value] : data.items()) property(label(name).c_str(), value);
            }
            if (ImGui::SmallButton("Remove Component")) draft_.erase(key);
            ImGui::PopID();
        }
        if (ImGui::Button("Apply Changes")) {
            auto group = json::array();
            const auto source = std::ranges::find_if(document_.at("entities"), [&](const auto& item) { return item.at("id") == selected_; });
            bool reload = false;
            for (const auto& [key, value] : draft_.items())
                if (key != "id" && (!source->contains(key) || source->at(key) != value)) {
                    group.push_back(command(selected_, key, value));
                    reload |= key == "asset";
                }
            for (const auto& [key, value] : source->items())
                if (!draft_.contains(key)) { group.push_back(command(selected_, key, nullptr)); reload |= key == "asset"; }
            if (reload && draft_.contains("asset")) {
                const auto asset = surface_.inspect_model(scene().root, draft_.at("asset").get<std::string>());
                if (!asset) { log(asset.error()); group.clear(); }
                else log(*asset);
            }
            if (!group.empty()) (void)apply(std::move(group), reload);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset")) select(selected_);
    } else {
        for (auto& [key, value] : scene_draft_.items()) property(label(key).c_str(), value);
        if (!scene_draft_.contains("audio") && ImGui::Button("Add Audio Settings"))
            scene_draft_["audio"] = {{"max_voices",32}, {"quality","stereo"}, {"gains",{1.0,1.0,1.0,1.0,1.0,1.0}}};
        if (!scene_draft_.contains("rendering") && ImGui::Button("Add Rendering Settings"))
            scene_draft_["rendering"] = json::object();
        if (scene_draft_.contains("rendering")) {
            auto& settings = scene_draft_["rendering"];
            if (ImGui::Button("Add Point Light")) {
                if (!settings.contains("lights")) settings["lights"] = json::array();
                settings["lights"].push_back({{"name","Point Light"},{"type","point"},{"position",{0.0,2.0,0.0}},
                    {"color",{1.0,1.0,1.0}},{"intensity",1500.0},{"range",12.0},{"shadows",false}});
            }
            if (settings.contains("lights") && !settings["lights"].empty()) {
                ImGui::SameLine();
                if (ImGui::Button("Remove Last Light")) settings["lights"].erase(settings["lights"].size()-1);
            }
        }
        if (ImGui::Button("Apply Settings")) {
            auto group = json::array();
            for (const auto& [key, value] : scene_draft_.items())
                if (!document_.contains(key) || document_.at(key) != value)
                    group.push_back({{"op","settings"},{"field",key},{"value",value}});
            if (!group.empty()) (void)apply(std::move(group));
        }
    }
    ImGui::PopItemWidth();
}

void Editor::scan_assets() {
    files_.clear();
    std::error_code error;
    fs::recursive_directory_iterator cursor(scene().root, fs::directory_options::skip_permission_denied, error), end;
    std::size_t visited = 0;
    for (; cursor != end && !error && visited < 4096; cursor.increment(error), ++visited) {
        if (cursor->path().filename().string().starts_with('.') || cursor.depth() > 5) {
            cursor.disable_recursion_pending();
            continue;
        }
        if (!cursor->is_regular_file(error) || cursor->is_symlink(error)) continue;
        const auto ext = cursor->path().extension().string();
        std::string kind;
        if (ext == ".gltf" || ext == ".glb") kind = "Model";
        else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".ktx") kind = "Texture";
        else if (ext == ".wav" || ext == ".flac" || ext == ".mp3") kind = "Audio";
        else if (ext == ".json") kind = "JSON";
        else continue;
        const auto path = cursor->path().lexically_relative(scene().root).generic_string();
        const auto bytes = cursor->file_size(error);
        if (!error) files_.push_back({path, std::move(kind), bytes});
    }
    std::ranges::sort(files_, {}, &Asset::path);
    if (error) log(error.message());
    if (visited == 4096) log("Asset Browser reached its 4096-entry scan limit");
}

void Editor::asset_browser() {
    const float scale = ImGui::GetStyle().FontScaleMain;
    panel_header("ASSET BROWSER", std::to_string(files_.size()) + " FILES");
    ImGui::SetCursorPosX(9.0f * scale);
    ImGui::SetNextItemWidth(std::min(260.0f * scale, ImGui::GetContentRegionAvail().x * 0.36f));
    ImGui::InputTextWithHint("##find-asset", "Search project files", &asset_filter_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(112.0f * scale);
    if (ImGui::BeginCombo("##asset-type", asset_kind_.empty() ? "All types" : asset_kind_.c_str())) {
        if (ImGui::Selectable("All types")) asset_kind_.clear();
        for (const auto* type : {"Model","Texture","Audio","JSON"}) if (ImGui::Selectable(type)) asset_kind_ = type;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) scan_assets();
    if (!ImGui::BeginTable("Files", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupColumn("Project path");
    ImGui::TableSetupColumn("Type",ImGuiTableColumnFlags_WidthFixed,75.0f * scale);
    ImGui::TableSetupColumn("Size",ImGuiTableColumnFlags_WidthFixed,90.0f * scale);
    ImGui::TableHeadersRow();
    std::optional<Asset> activated;
    for (const auto& file : files_) {
        if ((!asset_kind_.empty() && file.kind != asset_kind_) || !matches(file.path, asset_filter_)) continue;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(file.path.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) &&
            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) activated = file;
        if (file.kind == "Model" && ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("NK_MODEL", file.path.c_str(), file.path.size() + 1);
            ImGui::TextUnformatted(file.path.c_str());
            ImGui::EndDragDropSource();
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(file.kind.c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%ju KiB", (file.bytes + 1023) / 1024);
    }
    ImGui::EndTable();
    if (activated) {
        if (activated->kind == "Model") add_entity(activated->path);
        if (activated->kind == "JSON") request(FileAction::open, scene().root / activated->path);
    }
}

void Editor::console() {
    const float scale = ImGui::GetStyle().FontScaleMain;
    panel_header("CONSOLE", std::to_string(logs_.size()) + " MESSAGES");
    ImGui::SetCursorPosX(9.0f * scale);
    if (ImGui::Button("Clear")) logs_.clear();
    ImGui::SameLine();
    if (ImGui::Button("GPU Report")) log(surface_.device_report());
    if (ImGui::BeginChild("##console-output", {0,0}, ImGuiChildFlags_None)) {
        for (const auto& entry : logs_) ImGui::TextWrapped("%s", entry.c_str());
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

void Editor::event(const SDL_Event& event) {
    if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) request(FileAction::quit);
    if (event.type == SDL_EVENT_MOUSE_MOTION && captured_) {
        mouse_x_ += event.motion.xrel;
        mouse_y_ += event.motion.yrel;
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && captured_) {
        SDL_SetWindowRelativeMouseMode(window_, false);
        captured_ = false;
    }
}

void Editor::frame(float seconds) {
    const auto& io = ImGui::GetIO();
    const float scale = ImGui::GetStyle().FontScaleMain;
    if (const auto hit = surface_.take_pick(); hit && !captured_) select(*hit);
    if (!io.WantTextInput && !captured_ && dialog_ == FileAction::none && !confirm_) {
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_N)) request(FileAction::new_scene);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O)) request(FileAction::open);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S)) request(FileAction::save_as);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S)) {
            if (path_.empty()) request(FileAction::save_as);
            else (void)save(path_);
        }
        if (edit_->can_undo() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) history(false);
        if (edit_->can_redo() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y)) history(true);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D)) duplicate();
        if (ImGui::Shortcut(ImGuiKey_Delete)) erase();
        if (ImGui::Shortcut(ImGuiKey_F)) focus();
        if (ImGui::Shortcut(ImGuiKey_F5)) play_requested_ = true;
    }
    ImGui::SetNextWindowPos({0,0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##EditorRoot", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_MenuBar);
    if (ImGui::BeginMenuBar()) {
        if (brand_image_.GetTexID() != 0) {
            ImGui::Image(brand_image_, {24.0f * scale,24.0f * scale});
            ImGui::SameLine(0,8.0f * scale);
        }
        ImGui::TextUnformatted("NACHTKERN");
        ImGui::SameLine(0,6.0f * scale);
        ImGui::TextDisabled("EDITOR");
        ImGui::SameLine(0,14.0f * scale);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0,8.0f * scale);
        menu();
        ImGui::EndMenuBar();
    }
    toolbar();
    const auto available = ImGui::GetContentRegionAvail();
    const float status_height = 28.0f * scale;
    const float top = std::max(100.0f * scale, available.y - bottom_ * scale - status_height - 22.0f * scale);
    const float left = std::min(left_ * scale, std::min(400.0f * scale, available.x * 0.28f));
    const float right = std::min(right_ * scale, std::min(480.0f * scale, available.x * 0.29f));
    const float center = std::max(100.0f * scale, available.x - left - right - 14.0f * scale);
    if (ImGui::BeginChild("Hierarchy", {left, top}, ImGuiChildFlags_None)) hierarchy();
    ImGui::EndChild();
    ImGui::SameLine(0,2.0f * scale);
    resize_panel("Hierarchy splitter", 4.0f * scale, top, left_, 220, 460, false, true);
    ImGui::SameLine(0,2.0f * scale);
    if (ImGui::BeginChild("Viewport", {center, top}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar)) viewport(seconds);
    ImGui::EndChild();
    ImGui::SameLine(0,2.0f * scale);
    resize_panel("Inspector splitter", 4.0f * scale, top, right_, 280, 520, true, true);
    ImGui::SameLine(0,2.0f * scale);
    if (ImGui::BeginChild("Inspector", {right, top}, ImGuiChildFlags_None)) inspector();
    ImGui::EndChild();
    resize_panel("Bottom splitter", available.x, 5.0f * scale, bottom_, 145,
        std::max(145.0f, available.y / scale - 180.0f), true, false);
    if (ImGui::BeginChild("Project", {0,bottom_ * scale}, ImGuiChildFlags_None)) {
        panel_header("PROJECT");
        if (ImGui::BeginTabBar("Project Tabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
            if (ImGui::BeginTabItem("ASSET BROWSER")) { asset_browser(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("CONSOLE")) { console(); ImGui::EndTabItem(); }
            ImGui::EndTabBar();
        }
    }
    ImGui::EndChild();
    const auto status_position = ImGui::GetCursorScreenPos();
    ImGui::BeginChild("Editor Status", {0,status_height}, ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::GetWindowDrawList()->AddLine(status_position,
        {status_position.x + available.x, status_position.y}, ImGui::GetColorU32(ImGuiCol_Border));
    ImGui::SetCursorPos({10.0f * scale,3.0f * scale});
    ImGui::TextDisabled("SCENE");
    ImGui::SameLine(0,7.0f * scale);
    const auto scene_name = path_.empty() ? std::string("Untitled") : path_.filename().string();
    ImGui::TextUnformatted(scene_name.c_str());
    if (edit_->dirty()) {
        ImGui::SameLine(0,9.0f * scale);
        ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab), "UNSAVED");
    }
    ImGui::SetCursorPosX(std::max(10.0f * scale, ImGui::GetWindowWidth() - 252.0f * scale));
    ImGui::TextDisabled("%zu ENTITIES  ·  %zu MODELS  ·  %.0f FPS",
        document_.at("entities").size(), surface_.unique_assets(), static_cast<double>(io.Framerate));
    ImGui::EndChild();
    file_dialogs();
    preferences();
    ImGui::End();
    SDL_Delay(static_cast<Uint32>(1000 / fps_limit_));
}

void Editor::load_layout(const fs::path& path) {
    std::ifstream input(path);
    float left{}, right{}, bottom{};
    if (input >> left >> right >> bottom) {
        left_ = std::clamp(left,160.0f,440.0f);
        right_ = std::clamp(right,200.0f,520.0f);
        bottom_ = std::clamp(bottom,105.0f,500.0f);
    }
}

void Editor::save_layout(const fs::path& path) const {
    std::ofstream output(path);
    if (output) output << left_ << ' ' << right_ << ' ' << bottom_ << '\n';
}

}

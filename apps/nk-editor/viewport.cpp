// SPDX-License-Identifier: MPL-2.0
#include "editor.hpp"

#include <math/mat4.h>
#include <math/quat.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace nk::editor {
namespace {
using world::Matrix;
using world::Vec3;
using filament::math::double3;
using filament::math::double4;
using filament::math::mat4;
using filament::math::quat;

constexpr std::array<ImU32, 3> axis_colors{
    IM_COL32(232,95,96,255), IM_COL32(112,201,128,255), IM_COL32(102,154,250,255)
};

double3 vector(Vec3 value) { return {value[0],value[1],value[2]}; }
Vec3 array(double3 value) { return {value.x,value.y,value.z}; }

mat4 matrix(const Matrix& source) {
    mat4 result;
    for (std::size_t column = 0; column < 4; ++column)
        for (std::size_t row = 0; row < 4; ++row) result[column][row] = source[column * 4 + row];
    return result;
}

double dot2(ImVec2 a, ImVec2 b) { return static_cast<double>(a.x*b.x + a.y*b.y); }
}

std::optional<ImVec2> Editor::project(Vec3 point, ImVec2 origin, ImVec2 size) const {
    const auto pose = camera_.pose();
    const auto forward = vector(pose.forward);
    const auto right = normalize(cross(forward, vector(pose.up)));
    const auto up = cross(right, forward);
    const auto ray = vector(point) - vector(pose.eye);
    const double depth = dot(ray, forward);
    if (depth <= camera_settings_.near_plane) return std::nullopt;
    const double focal = size.y / (2 * std::tan(camera_settings_.fov_degrees * std::numbers::pi / 360));
    return ImVec2{origin.x + size.x/2 + static_cast<float>(dot(ray, right) * focal / depth),
        origin.y + size.y/2 - static_cast<float>(dot(ray, up) * focal / depth)};
}

void Editor::focus() {
    if (selected_.empty()) return;
    const auto target = scene().world.world_matrix(selected_);
    if (!target) return;
    auto pose = camera_.pose();
    pose.eye = array(double3{(*target)[12],(*target)[13],(*target)[14]} - vector(pose.forward)*4.0);
    camera_ = world::FirstPerson(pose);
}

bool Editor::transform(const world::TransformComponent& value) {
    return field("transform", {{"position",value.position},{"rotation",value.rotation},{"scale",value.scale}}, false);
}

void Editor::overlays(ImVec2 origin, ImVec2 size) {
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(origin, {origin.x+size.x, origin.y+size.y}, true);
    const auto line = [&](Vec3 a, Vec3 b, ImU32 color, float thickness = 1) {
        const auto first = project(a, origin, size);
        const auto second = project(b, origin, size);
        if (first && second) list->AddLine(*first, *second, color, thickness);
    };
    if (grid_) {
        const auto eye = camera_.pose().eye;
        const double base_x = std::floor(eye[0]/spacing_) * spacing_;
        const double base_z = std::floor(eye[2]/spacing_) * spacing_;
        for (int a=-12; a <= 12; ++a) {
            for (int b=-12; b < 12; ++b) {
                const double x = base_x + static_cast<double>(a)*spacing_, z = base_z + static_cast<double>(b)*spacing_;
                const auto color = a % 5 == 0 ? IM_COL32(151,149,150,71) : IM_COL32(110,108,109,38);
                line({x,0.02,z}, {x,0.02,z+spacing_}, color);
                line({base_x+static_cast<double>(b)*spacing_,0.02,base_z+static_cast<double>(a)*spacing_},
                    {base_x+(b+1)*spacing_,0.02,base_z+static_cast<double>(a)*spacing_}, color);
            }
        }
    }
    const auto selected = scene().world.find(selected_);
    if (debug_shapes_ && scene().rendering && scene().rendering->lights) {
        for (const auto& light : *scene().rendering->lights) {
            if (light.type == world::SceneLight::Type::directional) continue;
            const auto marker = project(light.position, origin, size);
            if (!marker) continue;
            constexpr auto tint = IM_COL32(245,188,94,215);
            list->AddCircle(*marker, 6, tint, 12, 1.5f);
            if (light.type == world::SceneLight::Type::spot)
                line(light.position, array(vector(light.position)+vector(light.direction)), tint);
        }
    }
    if (!selected) { list->PopClipRect(); return; }
    const auto source = scene().world.world_matrix(selected_);
    if (!source) { list->PopClipRect(); return; }
    auto selected_matrix = matrix(*source);
    mat4 parent;
    if (selected->parent) {
        const auto parent_matrix = scene().world.world_matrix(*selected->parent);
        if (parent_matrix) parent = matrix(*parent_matrix);
    }
    const auto local_position = [&](double3 point) {
        return array((selected_matrix * double4{point,1}).xyz);
    };
    if (debug_shapes_ && selected->physics) {
        const auto& body = *selected->physics;
        constexpr auto guide = IM_COL32(99,216,197,210);
        const auto dimensions = vector(body.dimensions);
        if (body.shape == world::PhysicsComponent::Shape::box) {
            for (unsigned index = 0; index < 8; ++index) {
                const double3 corner{index & 1 ? dimensions.x : -dimensions.x,
                    index & 2 ? dimensions.y : -dimensions.y, index & 4 ? dimensions.z : -dimensions.z};
                for (std::size_t axis = 0; axis < 3; ++axis) if (!(index & (1U << axis))) {
                    auto opposite = corner;
                    opposite[axis] *= -1;
                    line(local_position(corner), local_position(opposite), guide);
                }
            }
        } else if (body.shape == world::PhysicsComponent::Shape::mesh) {
            const auto stride = std::max<std::size_t>(3, ((body.triangles.size()/3 + 127)/128)*3);
            for (std::size_t i = 0; i + 2 < body.triangles.size(); i += stride)
                for (std::size_t edge = 0; edge < 3; ++edge)
                    line(local_position(vector(body.triangles[i + edge])),
                        local_position(vector(body.triangles[i + (edge+1)%3])), guide);
        } else {
            const double radius = dimensions.x;
            const double stem = body.shape == world::PhysicsComponent::Shape::capsule ? dimensions.y : 0;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto ring = [&](int sample) {
                    const double angle = sample * std::numbers::pi / 16;
                    double3 point{};
                    point[(axis+1)%3] = radius * std::cos(angle);
                    point[(axis+2)%3] = radius * std::sin(angle);
                    if (axis != 1) point.y += std::copysign(stem, point.y);
                    return local_position(point);
                };
                for (int i = 0; i < 32; ++i) line(ring(i), ring(i+1), guide);
            }
        }
    }

    auto point = selected_matrix[3].xyz;
    if (drag_ && tool_ == Tool::move) point = (parent * double4{vector(drag_->preview.position),1}).xyz;
    const auto center = project(array(point), origin, size);
    if (!center) { list->PopClipRect(); return; }
    list->AddCircle(*center, 10, IM_COL32(250,203,146,240), 24, 1.5f);
    const double eye_distance = std::max(0.5, length(point-vector(camera_.pose().eye)));
    const double extent = 0.13 * eye_distance;
    const auto mouse = ImGui::GetIO().MousePos;
    const auto mouse_from_center = ImVec2{mouse.x-center->x, mouse.y-center->y};
    std::array<ImVec2,3> projected_axes{};
    std::array<double3,3> directions{};
    int nearest = -1;
    double best = 7*7;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        auto& world_axis = directions[axis];
        if (local_) world_axis = normalize(selected_matrix[axis].xyz);
        else world_axis[axis] = 1;
        const auto endpoint = project(array(point + world_axis * extent), origin, size);
        if (!endpoint) continue;
        const ImVec2 delta{endpoint->x-center->x, endpoint->y-center->y};
        projected_axes[axis] = delta;
        const double length_squared = dot2(delta, delta);
        if (length_squared < 8*8) continue;
        const auto t = std::clamp(dot2(mouse_from_center, delta) / length_squared, 0.2, 1.0);
        const double distance = std::pow(mouse_from_center.x-delta.x*t, 2) + std::pow(mouse_from_center.y-delta.y*t, 2);
        if (distance < best) { nearest = static_cast<int>(axis); best = distance; }
        list->AddLine(*center, *endpoint, axis_colors[axis], 2.5f);
        if (tool_ == Tool::scale)
            list->AddRectFilled({endpoint->x-3,endpoint->y-3},{endpoint->x+3,endpoint->y+3},axis_colors[axis]);
        else list->AddCircleFilled(*endpoint, tool_ == Tool::rotate ? 4.5f : 3.5f, axis_colors[axis]);
    }
    if (!captured_ && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && nearest >= 0)
        drag_ = Drag{nearest, mouse, projected_axes[static_cast<std::size_t>(nearest)], selected->transform, selected->transform};

    std::optional<world::TransformComponent> commit;
    if (drag_) {
        auto& gesture = *drag_;
        const auto axis = static_cast<std::size_t>(gesture.axis);
        const auto movement = ImVec2{mouse.x-gesture.origin.x, mouse.y-gesture.origin.y};
        const double projection = dot2(movement, gesture.direction) / std::max(64.0, dot2(gesture.direction, gesture.direction));
        const auto snap = [&](double value, double increment) { return snap_ ? std::round(value / increment) * increment : value; };
        const auto in_parent = (inverse(parent) * double4{directions[axis], 0}).xyz;
        auto& preview = gesture.preview;
        if (tool_ == Tool::move)
            preview.position = array(vector(gesture.original.position) + in_parent * snap(projection * extent, snap_step_));
        else if (tool_ == Tool::rotate) {
            const auto& r = gesture.original.rotation;
            const auto direction = normalize(in_parent);
            const double half_angle = snap(projection, std::numbers::pi / 12) / 2;
            const quat delta{direction * std::sin(half_angle), std::cos(half_angle)};
            const auto rotation = normalize(delta * quat{r[3], r[0], r[1], r[2]});
            preview.rotation = {rotation.x,rotation.y,rotation.z,rotation.w};
        } else {
            const auto basis = matrix(world::local_matrix(gesture.original));
            const auto direction = normalize(in_parent);
            for (std::size_t component = 0; component < 3; ++component) {
                const auto influence = dot(direction, normalize(basis[component].xyz));
                const auto factor = std::clamp(1.0 + snap(projection, 0.1)*influence*influence, 0.01, 100.0);
                preview.scale[component] = gesture.original.scale[component] * factor;
            }
        }
        if (const auto updated = surface_.preview_transform(scene().world, selected_, preview); !updated)
            log("Transform preview failed: " + updated.error());
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            commit = preview;
            drag_.reset();
        }
    } else if (!captured_ && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const auto& io = ImGui::GetIO();
        surface_.pick(static_cast<unsigned>((mouse.x-origin.x) * io.DisplayFramebufferScale.x),
            static_cast<unsigned>((mouse.y-origin.y) * io.DisplayFramebufferScale.y));
    }
    list->PopClipRect();
    if (commit && *commit != selected->transform) (void)transform(*commit);
}

void Editor::viewport(float seconds) {
    const float scale = ImGui::GetStyle().FontScaleMain;
    const std::string mode = debug_view_ == "lit" ? "PERSPECTIVE  ·  LIT" :
        "PERSPECTIVE  ·  " + debug_view_;
    panel_header("VIEWPORT", mode);
    ImGui::SetCursorPosX(10.0f * scale);
    ImGui::TextDisabled("RMB + mouse to look  ·  W A S D to move");
    ImGui::SameLine(ImGui::GetWindowWidth() - 112.0f * scale);
    ImGui::TextDisabled("%.0f FPS", static_cast<double>(ImGui::GetIO().Framerate));
    if (!loaded_) { ImGui::TextWrapped("%s", status_.c_str()); return; }
    const auto size = ImGui::GetContentRegionAvail();
    const auto& io = ImGui::GetIO();
    if (size.x <= 1 || size.y <= 1) return;
    const auto render_width = static_cast<unsigned>(std::lround(size.x * io.DisplayFramebufferScale.x));
    const auto render_height = static_cast<unsigned>(std::lround(size.y * io.DisplayFramebufferScale.y));
    if (!surface_.resize(render_width, render_height)) return;
    if (render_width != last_viewport_width_ || render_height != last_viewport_height_) {
        last_viewport_width_ = render_width;
        last_viewport_height_ = render_height;
        log("Viewport render resolution " + std::to_string(render_width) + "x" +
            std::to_string(render_height) + " pixels");
    }
    const auto origin = ImGui::GetCursorScreenPos();
    ImGui::Image(reinterpret_cast<ImTextureID>(surface_.texture()), size);
    const bool hovered = ImGui::IsItemHovered();
    if (ImGui::BeginDragDropTarget()) {
        if (const auto* payload = ImGui::AcceptDragDropPayload("NK_MODEL"); payload && payload->DataSize > 1)
            add_entity(static_cast<const char*>(payload->Data));
        ImGui::EndDragDropTarget();
    }
    if (!captured_ && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        captured_ = SDL_SetWindowRelativeMouseMode(window_, true);
    if (captured_ && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        SDL_SetWindowRelativeMouseMode(window_, false);
        captured_ = false;
    }
    if (captured_) {
        const auto pressed = [](ImGuiKey a, ImGuiKey b) {
            return static_cast<double>(ImGui::IsKeyDown(a)) - static_cast<double>(ImGui::IsKeyDown(b));
        };
        camera_.update({pressed(ImGuiKey_W,ImGuiKey_S),pressed(ImGuiKey_D,ImGuiKey_A),
            mouse_x_,mouse_y_}, std::min<double>(seconds, 0.1));
    }
    mouse_x_ = mouse_y_ = 0;
    surface_.camera(camera_settings_, camera_.pose());
    if (selected_.empty() && hovered && !captured_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        surface_.pick(static_cast<unsigned>((io.MousePos.x-origin.x)*io.DisplayFramebufferScale.x),
            static_cast<unsigned>((io.MousePos.y-origin.y)*io.DisplayFramebufferScale.y));
    overlays(origin,size);
}

bool Editor::smoke(unsigned frame) {
    if (frame == 4) surface_.pick(300,160);
    if (frame == 16 && !SDL_SetWindowSize(window_,1080,720)) return false;
    if (frame == 32) {
        if (selected_.empty()) { log("Native picking produced no entity"); return false; }
        const auto entity = scene().world.find(selected_);
        if (!entity) return false;
        auto value = entity->transform;
        value.position[0] += 0.25;
        if (!transform(value) || scene().world.find(selected_)->transform != value) return false;
        const char* output = std::getenv("NK_EDITOR_SMOKE_OUTPUT");
        if (output && !save(output)) return false;
        history(false);
        if (scene().world.find(selected_)->transform != entity->transform || edit_->dirty() != (output != nullptr))
            return false;
        log("Native pick, transform and undo verified for " + selected_);
    }
    return true;
}

}

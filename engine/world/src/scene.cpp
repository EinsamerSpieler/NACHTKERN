// SPDX-License-Identifier: MPL-2.0
#include <nk/world/scene_edit.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <cmath>
#include <random>
#include <set>
#include <unordered_map>
#include <stdexcept>

namespace nk::world {
namespace {

using Json = nlohmann::json;
namespace fs = std::filesystem;
constexpr std::size_t max_document = 32 * 1024 * 1024;
constexpr std::size_t max_entities = 65536;

Json parse_document(std::string_view bytes) {
    std::vector<std::set<std::string>> keys;
    return Json::parse(bytes, [&](int depth, Json::parse_event_t event, Json& value) {
        if (depth > 32) throw std::runtime_error("JSON nesting exceeds 32 levels");
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::object_end) keys.pop_back();
        if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second) {
            throw std::runtime_error("duplicate JSON object key");
        }
        return true;
    });
}

void fields(const Json& value, std::initializer_list<std::string_view> allowed) {
    if (!value.is_object()) throw std::runtime_error("expected JSON object");
    for (const auto& entry : value.items()) {
        if (std::ranges::find(allowed, entry.key()) == allowed.end()) {
            throw std::runtime_error("unknown field: " + entry.key());
        }
    }
}

template<std::size_t N>
std::array<double, N> numbers(const Json& data) {
    if (!data.is_array() || data.size() != N ||
        !std::ranges::all_of(data, [](const Json& value) { return value.is_number(); })) {
        throw std::runtime_error("invalid numeric array");
    }
    return data.get<std::array<double, N>>();
}

double bounded(const Json& value, const char* key, double fallback, double min, double max) {
    if (!value.contains(key)) return fallback;
    const auto& item = value.at(key);
    if (!item.is_number()) throw std::runtime_error(std::string("expected number: ") + key);
    const auto number = item.get<double>();
    if (!(number >= min && number <= max)) throw std::runtime_error(std::string("out of range: ") + key);
    return number;
}

const char* light_type(SceneLight::Type type) {
    switch (type) {
        case SceneLight::Type::directional: return "directional";
        case SceneLight::Type::point: return "point";
        case SceneLight::Type::spot: return "spot";
    }
    return "spot";
}

SceneLight parse_light(const Json& value, bool flashlight) {
    fields(value, {"name", "type", "color", "position", "direction", "intensity", "range",
        "inner_degrees", "outer_degrees", "shadows", "pulse_hz", "control_entity"});
    SceneLight light;
    light.name = value.value("name", std::string(flashlight ? "Flashlight" : ""));
    if (light.name.empty() || light.name.size() > 128) throw std::runtime_error("invalid light name");
    const auto type = value.value("type", std::string("spot"));
    if (type == "directional") light.type = SceneLight::Type::directional;
    else if (type == "point") light.type = SceneLight::Type::point;
    else if (type != "spot") throw std::runtime_error("invalid light type");
    if (flashlight && (light.type != SceneLight::Type::spot || value.contains("position") || value.contains("direction")))
        throw std::runtime_error("flashlight must be a camera-bound spot");
    if (value.contains("color")) light.color = numbers<3>(value.at("color"));
    if (value.contains("position")) light.position = numbers<3>(value.at("position"));
    if (value.contains("direction")) light.direction = numbers<3>(value.at("direction"));
    if (!std::ranges::all_of(light.color, [](double x) { return x >= 0 && x <= 1; }) ||
        !std::ranges::all_of(light.position, [](double x) { return std::abs(x) <= 1e5; }) ||
        !std::ranges::all_of(light.direction, [](double x) { return std::abs(x) <= 1e5; }))
        throw std::runtime_error("invalid light vector");
    double length = std::hypot(light.direction[0], light.direction[1], light.direction[2]);
    if (length < 1e-6) throw std::runtime_error("zero light direction");
    light.intensity = bounded(value, "intensity", light.intensity, 0, 200000);
    light.range = bounded(value, "range", light.range, 0.05, 2000);
    light.outer_degrees = bounded(value, "outer_degrees", light.outer_degrees, 1, 89);
    light.inner_degrees = bounded(value, "inner_degrees", light.inner_degrees, 0, light.outer_degrees);
    light.pulse_hz = bounded(value, "pulse_hz", 0, 0, 20);
    light.shadows = value.value("shadows", flashlight);
    if (value.contains("control_entity")) {
        if (flashlight) throw std::runtime_error("flashlight cannot be entity-controlled");
        light.control_entity = value.at("control_entity").get<std::string>();
        if (!valid_uuid(*light.control_entity)) throw std::runtime_error("invalid light control entity UUID");
    }
    return light;
}

Json encode_light(const SceneLight& light, bool flashlight) {
    Json result{{"name", light.name}, {"type", light_type(light.type)}, {"color", light.color},
        {"intensity", light.intensity}, {"range", light.range}, {"inner_degrees", light.inner_degrees},
        {"outer_degrees", light.outer_degrees}, {"shadows", light.shadows}, {"pulse_hz", light.pulse_hz}};
    if (!flashlight) {
        result["position"] = light.position;
        result["direction"] = light.direction;
    }
    if (light.control_entity) result["control_entity"] = *light.control_entity;
    return result;
}

constexpr std::array motions{"static", "dynamic", "kinematic"};
constexpr std::array shapes{"box", "sphere", "capsule", "mesh"};

PhysicsComponent parse_physics(const Json& data) {
    fields(data, {"motion", "shape", "dimensions", "mass", "friction", "restitution", "damping",
        "layer", "mask", "continuous", "sleep", "sensor", "triangles"});
    PhysicsComponent body;
    const auto motion = std::ranges::find(motions, data.at("motion").get<std::string>());
    const auto shape = std::ranges::find(shapes, data.at("shape").get<std::string>());
    if (motion == motions.end() || shape == shapes.end()) throw std::runtime_error("unknown motion or collider");
    body.motion = static_cast<PhysicsComponent::Motion>(motion - motions.begin());
    body.shape = static_cast<PhysicsComponent::Shape>(shape - shapes.begin());
    if (data.contains("dimensions")) body.dimensions = numbers<3>(data.at("dimensions"));
    for (double d : body.dimensions)
        if (!(d >= 0.001 && d <= 1000)) throw std::runtime_error("invalid collider dimensions");
    body.mass = bounded(data, "mass", 1, 0.001, 100000);
    body.friction = bounded(data, "friction", 0.2, 0, 1);
    body.restitution = bounded(data, "restitution", 0, 0, 1);
    body.damping = bounded(data, "damping", 0.05, 0, 1);
    const auto integer = [&](const char* key, unsigned limit, unsigned fallback) {
        if (!data.contains(key)) return static_cast<std::uint8_t>(fallback);
        const auto& item = data.at(key);
        if (!item.is_number_integer() || item < 0 || item > limit)
            throw std::runtime_error(std::string("invalid layer or mask: ") + key);
        return item.get<std::uint8_t>();
    };
    body.layer = integer("layer", 7, 0);
    body.mask = integer("mask", 255, 255);
    body.continuous = data.value("continuous", false);
    body.allow_sleep = data.value("sleep", true);
    body.sensor = data.value("sensor", false);
    if (body.shape == PhysicsComponent::Shape::mesh) {
        if (body.motion != PhysicsComponent::Motion::fixed) throw std::runtime_error("mesh collider must be static");
        const auto& triangles = data.at("triangles");
        if (!triangles.is_array() || triangles.empty() || triangles.size() % 3 || triangles.size() > 300000)
            throw std::runtime_error("invalid mesh triangle list");
        for (const auto& entry : triangles) {
            auto vertex = numbers<3>(entry);
            for (double x : vertex)
                if (!std::isfinite(x) || std::abs(x) > 100000) throw std::runtime_error("invalid mesh vertex");
            body.triangles.push_back(vertex);
        }
    } else if (data.contains("triangles")) {
        throw std::runtime_error("only a mesh collider takes triangles");
    }
    return body;
}

Entity parse_entity(const Json& value) {
    fields(value, {"id", "name", "transform", "parent", "asset", "camera", "physics", "interactable", "trigger", "audio_source", "audio_listener", "acoustic_material"});
    Entity entity;
    entity.id = value.at("id").get<std::string>();
    entity.name = value.at("name").get<std::string>();
    if (entity.name.size() > 256) throw std::runtime_error("entity name exceeds 256 bytes");
    const auto& transform = value.at("transform");
    fields(transform, {"position", "rotation", "scale"});
    entity.transform = {numbers<3>(transform.at("position")), numbers<4>(transform.at("rotation")),
        numbers<3>(transform.at("scale"))};
    if (value.contains("parent")) entity.parent = value.at("parent").get<std::string>();
    if (value.contains("asset")) {
        entity.asset = value.at("asset").get<std::string>();
        if (!safe_relative_path(*entity.asset) ||
            !(entity.asset->ends_with(".gltf") || entity.asset->ends_with(".glb"))) {
            throw std::runtime_error("invalid model path: " + *entity.asset);
        }
    }
    if (value.contains("camera")) {
        const auto& camera = value.at("camera");
        fields(camera, {"projection", "fov_degrees", "ortho_height", "near", "far", "exposure"});
        const auto projection = camera.at("projection").get<std::string>();
        if (projection != "perspective" && projection != "orthographic") {
            throw std::runtime_error("unknown camera projection");
        }
        entity.camera = Camera{
            projection == "perspective" ? Camera::Projection::perspective : Camera::Projection::orthographic,
            camera.at("fov_degrees").get<double>(), camera.at("ortho_height").get<double>(),
            camera.at("near").get<double>(), camera.at("far").get<double>()};
        if (camera.contains("exposure")) {
            const auto& data = camera.at("exposure");
            fields(data, {"aperture", "shutter_seconds", "iso"});
            entity.camera->exposure = Exposure{bounded(data, "aperture", 8, 0.5, 64),
                bounded(data, "shutter_seconds", 1.0/125, 1.0/25000, 60), bounded(data, "iso", 100, 10, 204800)};
        }
    }
    if (value.contains("physics")) {
        if (entity.parent || entity.transform.scale != Vec3{1, 1, 1})
            throw std::runtime_error("physics entities require a root and unit scale");
        entity.physics = parse_physics(value.at("physics"));
    }
    if (value.contains("interactable")) {
        const auto& data = value.at("interactable");
        fields(data, {"kind", "prompt", "target", "travel", "lift", "locked", "enabled"});
        const auto kind = data.at("kind").get<std::string>();
        if (kind != "generic" && kind != "door" && kind != "switch")
            throw std::runtime_error("invalid interactable kind");
        InteractableComponent item;
        item.kind = kind == "door" ? InteractableComponent::Kind::door :
            kind == "switch" ? InteractableComponent::Kind::switch_control : InteractableComponent::Kind::generic;
        item.prompt = data.value("prompt", std::string("Interact"));
        if (data.contains("target")) item.target = data.at("target").get<std::string>();
        item.travel = bounded(data, "travel", 1.2, 0.1, 10);
        item.lift = bounded(data, "lift", 1.0, 0.1, 10);
        item.locked = data.value("locked", false);
        item.enabled = data.value("enabled", true);
        if (item.prompt.empty() || item.prompt.size() > 96 ||
            (item.kind == InteractableComponent::Kind::door && (!entity.physics ||
                entity.physics->motion != PhysicsComponent::Motion::kinematic)) ||
            ((item.kind == InteractableComponent::Kind::switch_control) != item.target.has_value()))
            throw std::runtime_error("invalid interactable configuration");
        entity.interactable = std::move(item);
    }
    if (value.contains("trigger")) {
        const auto& data = value.at("trigger");
        fields(data, {"events"});
        if (!entity.physics || entity.physics->motion != PhysicsComponent::Motion::fixed ||
            entity.physics->shape == PhysicsComponent::Shape::mesh)
            throw std::runtime_error("trigger requires static primitive collider");
        TriggerComponent trigger;
        trigger.events = data.at("events").get<std::vector<std::string>>();
        if (trigger.events.size() > 3) throw std::runtime_error("too many trigger events");
        for (const auto& event : trigger.events)
            if (event.empty() || event.size() > 96) throw std::runtime_error("invalid trigger event");
        entity.trigger = std::move(trigger);
        entity.physics->sensor = true;
    }
    if (value.contains("audio_listener")) {
        fields(value.at("audio_listener"), {});
        entity.audio_listener.emplace();
    }
    if (value.contains("audio_source")) {
        const auto& input = value.at("audio_source");
        fields(input, {"asset", "bus", "volume", "pitch", "priority", "spatial", "stream", "loop", "autoplay", "directivity"});
        AudioSourceComponent source;
        source.asset = input.at("asset").get<std::string>();
        const auto bus = input.value("bus", std::string("sfx"));
        const auto it = std::ranges::find(audio_bus_names, bus);
        if (!safe_relative_path(source.asset) || it == audio_bus_names.end())
            throw std::runtime_error("invalid audio asset path or bus");
        source.bus = static_cast<AudioBus>(it - audio_bus_names.begin());
        source.volume = input.value("volume", 1.0);
        source.pitch = input.value("pitch", 1.0);
        if (input.contains("priority") && !input.at("priority").is_number_integer())
            throw std::runtime_error("invalid audio priority");
        source.priority = input.value("priority", 128U);
        if (!(source.volume >= 0 && source.volume <= 4 && source.pitch >= 0.25 && source.pitch <= 4) ||
            source.priority > 255) throw std::runtime_error("invalid audio source settings");
        source.spatial = input.value("spatial", true);
        source.stream = input.value("stream", false);
        source.loop = input.value("loop", false);
        source.autoplay = input.value("autoplay", true);
        source.directivity = input.value("directivity", 0.0);
        if (!(source.directivity >= 0 && source.directivity <= 1))
            throw std::runtime_error("invalid source directivity");
        entity.audio_source = std::move(source);
    }
    if (value.contains("acoustic_material")) {
        const auto& input = value.at("acoustic_material");
        fields(input, {"absorption", "transmission", "surface"});
        AcousticMaterial material{numbers<3>(input.at("absorption")), numbers<3>(input.at("transmission")), input.value("surface", std::string("concrete"))};
        for (const auto& band : {material.absorption, material.transmission})
            if (!std::ranges::all_of(band, [](double coefficient) { return coefficient >= 0 && coefficient <= 1; }))
                throw std::runtime_error("invalid acoustic material band");
        if (material.surface.empty() || material.surface.size() > 48 ||
            !std::ranges::all_of(material.surface, [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; }))
            throw std::runtime_error("invalid acoustic surface type");
        if (!entity.physics || entity.physics->sensor)
            throw std::runtime_error("acoustic material requires a solid collider");
        entity.acoustic_material = material;
    }
    return entity;
}

Result<Scene> decode(const Json& value, fs::path root) {
    fields(value, {"schema_version", "entities", "rendering", "gravity", "audio"});
    const auto& version = value.at("schema_version");
    if (!version.is_number_integer() || version != 1) return std::unexpected("unsupported scene schema version");
    const auto& entities = value.at("entities");
    if (!entities.is_array() || entities.size() > max_entities) return std::unexpected("invalid entity array");
    Scene scene{World{}, std::move(root)};
    if (value.contains("audio")) {
        const auto& input = value.at("audio");
        fields(input, {"max_voices", "gains", "quality", "event_seed", "zone_fade_seconds", "events", "zones"});
        scene.audio.emplace();
        const auto quality = input.value("quality", std::string("stereo"));
        if (quality == "binaural") scene.audio->quality = AudioQuality::binaural;
        else if (quality == "room") scene.audio->quality = AudioQuality::room;
        else if (quality != "stereo") throw std::runtime_error("invalid audio quality");
        if (input.contains("max_voices") && !input.at("max_voices").is_number_integer())
            throw std::runtime_error("invalid audio voice budget");
        scene.audio->max_voices = input.value("max_voices", 32U);
        if (input.contains("gains")) scene.audio->gains = numbers<6>(input.at("gains"));
        scene.audio->event_seed = input.value("event_seed", std::uint64_t{1});
        scene.audio->zone_fade_seconds = input.value("zone_fade_seconds", 0.5);
        if (!scene.audio->max_voices || scene.audio->max_voices > 256 ||
            !std::ranges::all_of(scene.audio->gains, [](double gain) { return gain >= 0 && gain <= 4; }) ||
            !std::isfinite(scene.audio->zone_fade_seconds) || scene.audio->zone_fade_seconds < 0 || scene.audio->zone_fade_seconds > 30)
            throw std::runtime_error("invalid audio mixer settings");
        if (input.contains("events")) {
            const auto& events = input.at("events");
            if (!events.is_array() || events.size() > 256) throw std::runtime_error("invalid audio event list");
            std::set<std::string> names;
            for (const auto& data : events) {
                fields(data, {"name", "bus", "volume", "pitch", "variants"});
                AudioEventDefinition event;
                event.name = data.at("name").get<std::string>();
                const auto bus_name = data.value("bus", std::string("sfx"));
                const auto bus = std::ranges::find(audio_bus_names, bus_name);
                if (event.name.empty() || event.name.size() > 96 || !names.insert(event.name).second || bus == audio_bus_names.end())
                    throw std::runtime_error("invalid or duplicate audio event");
                event.bus = static_cast<AudioBus>(bus - audio_bus_names.begin());
                event.volume = data.value("volume", 1.0);
                event.pitch = data.value("pitch", 1.0);
                if (!(event.volume >= 0 && event.volume <= 4 && event.pitch >= 0.25 && event.pitch <= 4))
                    throw std::runtime_error("invalid audio event gain or pitch");
                const auto& variants = data.at("variants");
                if (!variants.is_array() || variants.empty() || variants.size() > 32)
                    throw std::runtime_error("audio event requires 1..32 variants");
                for (const auto& item : variants) {
                    fields(item, {"asset", "volume", "pitch"});
                    AudioEventVariant variant{item.at("asset").get<std::string>(), item.value("volume", 1.0), item.value("pitch", 1.0)};
                    if (!safe_relative_path(variant.asset) || !(variant.volume >= 0 && variant.volume <= 4 && variant.pitch >= 0.25 && variant.pitch <= 4))
                        throw std::runtime_error("invalid audio event variant");
                    event.variants.push_back(std::move(variant));
                }
                scene.audio->events.push_back(std::move(event));
            }
        }
        if (input.contains("zones")) {
            const auto& zones = input.at("zones");
            if (!zones.is_array() || zones.size() > 128) throw std::runtime_error("invalid audio zone list");
            std::set<std::string> names;
            for (const auto& data : zones) {
                fields(data, {"name", "center", "half_extents", "bus", "gain", "fade_distance"});
                AudioZone zone;
                zone.name = data.at("name").get<std::string>();
                zone.center = numbers<3>(data.at("center"));
                zone.half_extents = numbers<3>(data.at("half_extents"));
                const auto bus_name = data.value("bus", std::string("ambience"));
                const auto bus = std::ranges::find(audio_bus_names, bus_name);
                zone.gain = data.value("gain", 1.0);
                zone.fade_distance = data.value("fade_distance", 2.0);
                if (zone.name.empty() || zone.name.size() > 96 || !names.insert(zone.name).second || bus == audio_bus_names.end() ||
                    !std::ranges::all_of(zone.center, [](double x) { return std::isfinite(x) && std::abs(x) < 1e6; }) ||
                    !std::ranges::all_of(zone.half_extents, [](double x) { return std::isfinite(x) && x > 0 && x < 1e4; }) ||
                    !(zone.gain >= 0 && zone.gain <= 4 && zone.fade_distance >= 0 && zone.fade_distance <= 1000))
                    throw std::runtime_error("invalid audio zone");
                zone.bus = static_cast<AudioBus>(bus - audio_bus_names.begin());
                scene.audio->zones.push_back(std::move(zone));
            }
        }
    }
    if (value.contains("gravity")) {
        scene.gravity = numbers<3>(value.at("gravity"));
        for (double x : *scene.gravity)
            if (!std::isfinite(x) || std::abs(x) > 100000) return std::unexpected("invalid gravity");
    }
    if (value.contains("rendering")) {
        const auto& input = value.at("rendering");
        fields(input, {"environment", "environment_intensity", "sun_intensity", "shadows", "ssao", "tone_mapping",
            "preset", "aa", "debug_view", "shadow_size", "ao_radius", "ao_intensity", "bloom_strength", "lights", "flashlight"});
        auto& settings = scene.rendering.emplace();
        if (input.contains("environment")) {
            auto path = input.at("environment").get<std::string>();
            if (!safe_relative_path(path) || !path.ends_with(".ktx")) return std::unexpected("invalid environment path");
            settings.environment = std::move(path);
        }
        const auto intensity = [&](const char* key, double& target) {
            if (!input.contains(key)) return true;
            const auto& item = input.at(key);
            if (!item.is_number()) return false;
            target = item.get<double>();
            return target >= 0 && target <= 200000;
        };
        if (!intensity("environment_intensity", settings.environment_intensity) ||
            !intensity("sun_intensity", settings.sun_intensity)) return std::unexpected("invalid lighting intensity");
        settings.preset = input.value("preset", std::string("custom"));
        if (settings.preset == "low") {
            settings.aa = "none";
            settings.shadow_size = 512;
        } else if (settings.preset == "medium") {
            settings.ssao = true;
        } else if (settings.preset == "high" || settings.preset == "ultra") {
            settings.ssao = true;
            settings.bloom_strength = 0.12;
            settings.shadow_size = 2048;
            if (settings.preset == "ultra") settings.aa = "msaa4";
        } else if (settings.preset != "custom") {
            return std::unexpected("unknown graphics preset");
        }
        settings.aa = input.value("aa", settings.aa);
        if (settings.aa != "none" && settings.aa != "fxaa" && settings.aa != "msaa4")
            return std::unexpected("unknown anti-aliasing mode");
        settings.debug_view = input.value("debug_view", settings.debug_view);
        if (settings.debug_view != "lit" && settings.debug_view != "base-color" && settings.debug_view != "direct")
            return std::unexpected("unknown debug view");
        const auto size = bounded(input, "shadow_size", settings.shadow_size, 512, 2048);
        if (size != 512 && size != 1024 && size != 2048) return std::unexpected("invalid shadow map size");
        settings.shadow_size = static_cast<unsigned>(size);
        settings.ao_radius = bounded(input, "ao_radius", settings.ao_radius, 0.01, 2);
        settings.ao_intensity = bounded(input, "ao_intensity", settings.ao_intensity, 0, 4);
        settings.bloom_strength = bounded(input, "bloom_strength", settings.bloom_strength, 0, 1);
        unsigned local_shadow_faces = 0;
        if (input.contains("lights")) {
            const auto& lights = input.at("lights");
            if (!lights.is_array() || lights.size() > 32) return std::unexpected("invalid light array");
            auto& destination = settings.lights.emplace();
            unsigned directional = 0;
            for (const auto& entry : lights) {
                auto light = parse_light(entry, false);
                if (light.type == SceneLight::Type::directional) ++directional;
                else if (light.shadows) local_shadow_faces += light.type == SceneLight::Type::point ? 6 : 1;
                destination.push_back(std::move(light));
            }
            if (directional > 1) return std::unexpected("only one directional light is supported");
        }
        if (input.contains("flashlight")) {
            settings.flashlight = parse_light(input.at("flashlight"), true);
            if (settings.flashlight->shadows) ++local_shadow_faces;
        }
        if (local_shadow_faces > 8) return std::unexpected("local shadow face budget exceeded");
        settings.shadows = input.value("shadows", settings.shadows);
        settings.ssao = input.value("ssao", settings.ssao);
        const auto tone = input.value("tone_mapping", std::string("aces"));
        if (tone == "neutral") settings.tone_mapping = RenderingSettings::ToneMapping::neutral;
        else if (tone != "aces") return std::unexpected("unknown tone mapping");
    }
    std::vector<std::pair<std::string, std::string>> parents;
    for (const auto& item : entities) {
        auto entity = parse_entity(item);
        if (entity.parent) parents.emplace_back(entity.id, std::move(*entity.parent));
        entity.parent.reset();
        if (auto result = scene.world.create(std::move(entity)); !result) return std::unexpected(result.error());
    }
    for (const auto& [id, parent] : parents) {
        if (auto result = scene.world.reparent(id, parent); !result) return std::unexpected(id + ": " + result.error());
    }
    for (const auto& id : scene.world.ids()) {
        const auto entity = scene.world.find(id);
        if (entity && entity->interactable && entity->interactable->target &&
            (!scene.world.find(*entity->interactable->target) ||
             !scene.world.find(*entity->interactable->target)->interactable))
            return std::unexpected(id + ": missing interactable target " + *entity->interactable->target);
    }
    if (scene.rendering && scene.rendering->lights)
        for (const auto& light : *scene.rendering->lights)
            if (light.control_entity && !scene.world.find(*light.control_entity))
                return std::unexpected("missing light control entity " + *light.control_entity);
    for (const auto& id : scene.world.ids()) {
        if (auto matrix = scene.world.world_matrix(id); !matrix) return std::unexpected(id + ": " + matrix.error());
    }
    return scene;
}

Json encode(const Scene& scene) {
    Json entities = Json::array();
    for (const auto& id : scene.world.ids()) {
        const auto entity = scene.world.find(id).value();
        const auto& transform = entity.transform;
        Json value{{"id", id}, {"name", entity.name},
            {"transform", {{"position", transform.position}, {"rotation", transform.rotation}, {"scale", transform.scale}}}};
        if (entity.parent) value["parent"] = *entity.parent;
        if (entity.asset) value["asset"] = *entity.asset;
        if (entity.camera) {
            const auto& camera = *entity.camera;
            value["camera"] = {{"projection", camera.projection == Camera::Projection::perspective ? "perspective" : "orthographic"},
                {"fov_degrees", camera.fov_degrees}, {"ortho_height", camera.ortho_height},
                {"near", camera.near_plane}, {"far", camera.far_plane}};
            if (camera.exposure) value["camera"]["exposure"] = {{"aperture", camera.exposure->aperture},
                {"shutter_seconds", camera.exposure->shutter_seconds}, {"iso", camera.exposure->iso}};
        }
        if (const auto& body = entity.physics) {
            auto& out = value["physics"];
            out = {{"motion", motions.at(static_cast<unsigned>(body->motion))},
                {"shape", shapes.at(static_cast<unsigned>(body->shape))}, {"dimensions", body->dimensions},
                {"mass", body->mass}, {"friction", body->friction}, {"restitution", body->restitution},
                {"damping", body->damping}, {"layer", body->layer}, {"mask", body->mask},
                {"continuous", body->continuous}, {"sleep", body->allow_sleep}, {"sensor", body->sensor}};
            if (!body->triangles.empty()) out["triangles"] = body->triangles;
        }
        if (entity.interactable) {
            const auto& item = *entity.interactable;
            const char* kind = item.kind == InteractableComponent::Kind::door ? "door" :
                item.kind == InteractableComponent::Kind::switch_control ? "switch" : "generic";
            value["interactable"] = {{"kind", kind}, {"prompt", item.prompt}, {"travel", item.travel}, {"lift", item.lift},
                {"locked", item.locked}, {"enabled", item.enabled}};
            if (item.target) value["interactable"]["target"] = *item.target;
        }
        if (entity.trigger) value["trigger"] = {{"events", entity.trigger->events}};
        if (entity.audio_listener) value["audio_listener"] = Json::object();
        if (entity.audio_source) {
            const auto& source = *entity.audio_source;
            value["audio_source"] = {{"asset", source.asset},
                {"bus", audio_bus_names.at(static_cast<unsigned>(source.bus))}, {"volume", source.volume},
                {"pitch", source.pitch}, {"priority", source.priority}, {"spatial", source.spatial},
                {"stream", source.stream}, {"loop", source.loop}, {"autoplay", source.autoplay},
                {"directivity", source.directivity}};
        }
        if (entity.acoustic_material) {
            value["acoustic_material"] = {{"absorption", entity.acoustic_material->absorption}, {"surface", entity.acoustic_material->surface},
                {"transmission", entity.acoustic_material->transmission}};
        }
        entities.push_back(std::move(value));
    }
    Json result{{"schema_version", 1}, {"entities", std::move(entities)}};
    if (scene.gravity) result["gravity"] = *scene.gravity;
    if (scene.audio) {
        const auto quality = scene.audio->quality == AudioQuality::room ? "room" :
            scene.audio->quality == AudioQuality::binaural ? "binaural" : "stereo";
        result["audio"] = {{"max_voices", scene.audio->max_voices}, {"gains", scene.audio->gains}, {"quality", quality},
            {"event_seed", scene.audio->event_seed}, {"zone_fade_seconds", scene.audio->zone_fade_seconds}};
        auto& audio = result["audio"];
        audio["events"] = Json::array();
        for (const auto& event : scene.audio->events) {
            Json variants = Json::array();
            for (const auto& variant : event.variants)
                variants.push_back({{"asset", variant.asset}, {"volume", variant.volume}, {"pitch", variant.pitch}});
            audio["events"].push_back({{"name", event.name}, {"bus", audio_bus_names.at(static_cast<unsigned>(event.bus))},
                {"volume", event.volume}, {"pitch", event.pitch}, {"variants", std::move(variants)}});
        }
        audio["zones"] = Json::array();
        for (const auto& zone : scene.audio->zones)
            audio["zones"].push_back({{"name", zone.name}, {"center", zone.center}, {"half_extents", zone.half_extents},
                {"bus", audio_bus_names.at(static_cast<unsigned>(zone.bus))}, {"gain", zone.gain}, {"fade_distance", zone.fade_distance}});
    }
    if (const auto& settings = scene.rendering) {
        auto& rendering = result["rendering"];
        rendering = {{"environment_intensity", settings->environment_intensity},
            {"sun_intensity", settings->sun_intensity}, {"shadows", settings->shadows},
            {"ssao", settings->ssao}, {"tone_mapping",
                settings->tone_mapping == RenderingSettings::ToneMapping::aces ? "aces" : "neutral"}};
        rendering.update({{"preset", settings->preset}, {"aa", settings->aa},
            {"bloom_strength", settings->bloom_strength}, {"ao_radius", settings->ao_radius},
            {"ao_intensity", settings->ao_intensity}, {"debug_view", settings->debug_view},
            {"shadow_size", settings->shadow_size}});
        if (settings->lights) {
            rendering["lights"] = Json::array();
            for (const auto& light : *settings->lights) rendering["lights"].push_back(encode_light(light, false));
        }
        if (settings->flashlight) rendering["flashlight"] = encode_light(*settings->flashlight, true);
        if (settings->environment) rendering["environment"] = *settings->environment;
    }
    return result;
}

// Keep commands independent of array ordering. Legacy patches retain their index semantics.
auto find_entity(Json& entities, const std::string& id) {
    return std::ranges::find_if(entities, [&](const Json& entity) { return entity.at("id") == id; });
}

std::set<std::string> subtree(const Json& entities, const std::string& root) {
    std::unordered_multimap<std::string, std::string> children;
    for (const auto& entity : entities)
        if (entity.contains("parent"))
            children.emplace(entity.at("parent").get<std::string>(), entity.at("id").get<std::string>());
    std::set<std::string> ids{root};
    std::vector<std::string> pending{root};
    while (!pending.empty()) {
        auto parent = std::move(pending.back());
        pending.pop_back();
        const auto [first, last] = children.equal_range(parent);
        for (auto child = first; child != last; ++child)
            if (ids.insert(child->second).second) pending.push_back(child->second);
    }
    return ids;
}

Json apply_patch(const Json& document, const Json& changes) {
    if (!changes.is_array() || changes.size() > 256) throw std::runtime_error("invalid scene patch size");
    for (const auto& change : changes) {
        const auto op = change.at("op").get<std::string>();
        if (op != "add" && op != "remove" && op != "replace" && op != "test" && op != "move")
            throw std::runtime_error("unsupported scene patch operation: " + op);
    }
    return document.patch(changes);
}

void set_field(Json& object, const std::string& field, const Json& value) {
    if (value.is_null()) object.erase(field);
    else object[field] = value;
}

void apply_command(Json& document, const Json& command) {
    const auto op = command.at("op").get<std::string>();
    if (op == "patch") {
        fields(command, {"op", "value"});
        document = apply_patch(document, command.at("value"));
        return;
    }
    if (op == "settings") {
        fields(command, {"op", "field", "value"});
        const auto field = command.at("field").get<std::string>();
        if (field != "rendering" && field != "gravity" && field != "audio")
            throw std::runtime_error("unknown settings field: " + field);
        set_field(document, field, command.at("value"));
        return;
    }
    if (op == "bus-gain") {
        fields(command, {"op", "bus", "value"});
        const auto bus = command.at("bus").get<std::string>();
        const auto found = std::ranges::find(audio_bus_names, bus);
        if (found == audio_bus_names.end()) throw std::runtime_error("unknown audio bus: " + bus);
        auto& audio = document["audio"];
        if (!audio.contains("gains")) audio["gains"] = AudioSettings{}.gains;
        audio.at("gains").at(static_cast<std::size_t>(found - audio_bus_names.begin())) = command.at("value");
        return;
    }
    auto& entities = document.at("entities");
    if (op == "create") {
        fields(command, {"op", "entity"});
        auto entity = command.at("entity");
        if (!entity.contains("transform")) {
            const TransformComponent transform;
            entity["transform"] = {{"position", transform.position}, {"rotation", transform.rotation}, {"scale", transform.scale}};
        }
        entities.push_back(std::move(entity));
        return;
    }

    const auto id = command.at("id").get<std::string>();
    const auto entity = find_entity(entities, id);
    if (entity == entities.end()) throw std::runtime_error("unknown entity: " + id);
    if (op == "set") {
        fields(command, {"op", "id", "field", "value"});
        const auto field = command.at("field").get<std::string>();
        if (field == "id") throw std::runtime_error("entity ID is immutable");
        set_field(*entity, field, command.at("value"));
        return;
    }
    if (op != "erase" && op != "duplicate") throw std::runtime_error("unknown edit command: " + op);

    const auto ids = subtree(entities, id);
    if (op == "erase") {
        fields(command, {"op", "id"});
        entities.erase(std::remove_if(entities.begin(), entities.end(), [&](const Json& item) {
            return ids.contains(item.at("id").get<std::string>());
        }), entities.end());
        return;
    }
    fields(command, {"op", "id", "ids"});
    const auto& replacements = command.at("ids");
    if (!replacements.is_object() || replacements.size() != ids.size())
        throw std::runtime_error("duplicate requires a new UUID for every entity in the subtree");
    Json copies = Json::array();
    const auto remap = [&](Json& item, const char* field) {
        if (item.contains(field) && replacements.contains(item.at(field).get<std::string>()))
            item[field] = replacements.at(item.at(field).get<std::string>());
    };
    for (const auto& item : entities) {
        const auto source = item.at("id").get<std::string>();
        if (!ids.contains(source)) continue;
        auto copy = item;
        copy["id"] = replacements.at(source);
        remap(copy, "parent");
        if (copy.contains("interactable")) remap(copy.at("interactable"), "target");
        copies.push_back(std::move(copy));
    }
    for (auto& copy : copies) entities.push_back(std::move(copy));
}

// Only editor history snapshots are bounded here. The current and saved documents
// are retained independently so dirty state still works when old history is evicted.
void trim_history(std::deque<std::string>& history) {
    constexpr std::size_t budget = 64 * 1024 * 1024;
    std::size_t bytes{};
    for (auto item = history.rbegin(); item != history.rend(); ++item) {
        bytes += item->size();
        if (bytes <= budget) continue;
        history.erase(history.begin(), item.base());
        break;
    }
}

struct TemporaryDirectory {
    fs::path path;
    ~TemporaryDirectory() {
        std::error_code error;
        fs::remove(path / "scene", error);
        fs::remove(path, error);
    }
};

}

bool safe_relative_path(std::string_view path) noexcept {
    if (path.empty() || path.size() > 1024 || path.back() == '/') return false;
    while (!path.empty()) {
        const auto slash = path.find('/');
        const auto part = path.substr(0, slash);
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ') return false;
        for (const char raw : part) {
            const auto c = static_cast<unsigned char>(raw);
            if (c < 32 || c >= 127 || std::string_view("\\:%?#<>|\"*").find(static_cast<char>(c)) != std::string_view::npos) return false;
        }
        if (slash == std::string_view::npos) return true;
        path.remove_prefix(slash + 1);
    }
    return false;
}

Result<fs::path> resolve_asset(const fs::path& root, std::string_view path) try {
    if (!safe_relative_path(path)) return std::unexpected("unsafe asset path: " + std::string(path));
    const auto base = fs::canonical(root);
    const auto candidate = fs::canonical(base / fs::path(path));
    const auto [root_end, candidate_end] = std::mismatch(base.begin(), base.end(), candidate.begin(), candidate.end());
    if (root_end != base.end() || candidate_end == candidate.end() || !fs::is_regular_file(candidate)) {
        return std::unexpected("asset is outside the scene root or not a regular file: " + std::string(path));
    }
    return candidate;
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<std::string> read_file(const fs::path& file, std::size_t limit) try {
    if (!fs::is_regular_file(file)) return std::unexpected("expected a regular file: " + file.string());
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (length < 0 || static_cast<std::uintmax_t>(length) > limit) {
        return std::unexpected("unreadable file or size limit exceeded: " + file.string());
    }
    std::string data(static_cast<std::size_t>(length), '\0');
    input.seekg(0);
    if (!input.read(data.data(), static_cast<std::streamsize>(data.size())) || input.peek() != std::char_traits<char>::eof()) {
        return std::unexpected("file changed while reading: " + file.string());
    }
    return data;
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<Scene> clone_scene(const Scene& scene) try {
    return decode(encode(scene), scene.root);
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<Scene> load_scene(const fs::path& file) try {
    auto bytes = read_file(file, max_document);
    if (!bytes) return std::unexpected(bytes.error());
    return decode(parse_document(*bytes), fs::canonical(file).parent_path());
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<void> validate_scene_assets(const Scene& scene) try {
    if (scene.audio) for (const auto& event : scene.audio->events) for (const auto& variant : event.variants) {
        auto file = resolve_asset(scene.root, variant.asset);
        if (!file) return std::unexpected("audio event " + event.name + ": " + file.error());
    }
    if (scene.rendering && scene.rendering->environment) {
        auto file = resolve_asset(scene.root, *scene.rendering->environment);
        if (!file) return std::unexpected("environment: " + file.error());
    }
    for (const auto& id : scene.world.ids()) {
        const auto entity = scene.world.find(id);
        if (entity->audio_source) {
            auto audio_file = resolve_asset(scene.root, entity->audio_source->asset);
            if (!audio_file) return std::unexpected(id + ": " + audio_file.error());
        }
        if (!entity->asset) continue;
        auto file = resolve_asset(scene.root, *entity->asset);
        if (!file) return std::unexpected(id + ": " + file.error());
    }
    return {};
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<std::string> serialize_scene(const Scene& scene) try {
    auto json = encode(scene);
    if (auto valid = decode(json, scene.root); !valid) return std::unexpected(valid.error());
    auto bytes = json.dump(2) + '\n';
    if (bytes.size() > max_document) return std::unexpected("serialized scene exceeds the file size limit");
    return bytes;
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<void> save_scene(const Scene& scene, const fs::path& file, SaveMode mode) try {
    if (file.filename().empty()) return std::unexpected("missing scene filename");
    const auto output_directory = fs::absolute(file).parent_path();
    auto data = serialize_scene(scene);
    if (!data) return std::unexpected(data.error());
    std::random_device random;
    for (int attempt = 0; attempt < 8; ++attempt) {
        auto temporary = output_directory / (".nk-scene-" + std::to_string(random()));
        if (!fs::create_directory(temporary)) continue;
        TemporaryDirectory cleanup{std::move(temporary)};
        const auto path = cleanup.path / "scene";
        std::ofstream output(path, std::ios::binary);
        output.write(data->data(), static_cast<std::streamsize>(data->size()));
        output.close();
        if (!output) return std::unexpected("could not write scene");
        if (mode == SaveMode::create) fs::create_hard_link(path, file);
        else fs::rename(path, file);
        return {};
    }
    return std::unexpected("could not reserve a temporary directory");
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<Scene> edit_scene(const Scene& scene, const fs::path& patch) try {
    auto bytes = read_file(patch, max_document);
    if (!bytes) return std::unexpected(bytes.error());
    auto document = encode(scene);
    apply_command(document, {{"op", "patch"}, {"value", parse_document(*bytes)}});
    auto edited = decode(document, scene.root);
    if (!edited) return edited;
    if (auto assets = validate_scene_assets(*edited); !assets) return std::unexpected(assets.error());
    return edited;
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

SceneEdit::SceneEdit(Scene scene, std::string bytes)
    : scene_(std::move(scene)), current_(std::move(bytes)), saved_(current_) {}

Result<SceneEdit> SceneEdit::begin(Scene scene) try {
    auto bytes = serialize_scene(scene);
    if (!bytes) return std::unexpected(bytes.error());
    return SceneEdit(std::move(scene), std::move(*bytes));
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<void> SceneEdit::apply(const Json& group) try {
    if (!group.is_array() || group.size() > 256) return std::unexpected("invalid command group size");
    auto document = parse_document(current_);
    for (const auto& command : group) apply_command(document, command);
    auto candidate = decode(document, scene_.root);
    if (!candidate) return std::unexpected(candidate.error());
    if (auto assets = validate_scene_assets(*candidate); !assets) return assets;
    auto bytes = serialize_scene(*candidate);
    if (!bytes) return std::unexpected(bytes.error());
    if (*bytes == current_) return {};
    undo_.push_back(current_);
    trim_history(undo_);
    redo_.clear();
    current_ = std::move(*bytes);
    scene_ = std::move(*candidate);
    return {};
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<void> SceneEdit::apply_file(const fs::path& file) try {
    auto bytes = read_file(file, max_document);
    if (!bytes) return std::unexpected(bytes.error());
    const auto document = parse_document(*bytes);
    if (document.is_array()) return apply(document);
    fields(document, {"steps"});
    const auto& steps = document.at("steps");
    if (!steps.is_array() || steps.size() > 256) return std::unexpected("invalid edit workflow size");
    // Run the workflow on a private copy, including its history, so a failed
    // step has the same rollback semantics as a failed command group.
    auto snapshot = decode(parse_document(current_), scene_.root);
    if (!snapshot) return std::unexpected(snapshot.error());
    SceneEdit candidate(std::move(*snapshot), current_);
    candidate.saved_ = saved_;
    candidate.undo_ = undo_;
    candidate.redo_ = redo_;
    for (const auto& step : steps) {
        auto result = step == "undo" ? candidate.undo() :
            step == "redo" ? candidate.redo() : candidate.apply(step);
        if (!result) return result;
    }
    *this = std::move(candidate);
    return {};
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<void> SceneEdit::restore(std::deque<std::string>& from, std::deque<std::string>& to) try {
    if (from.empty()) return std::unexpected("edit history is empty");
    auto candidate = decode(parse_document(from.back()), scene_.root);
    if (!candidate) return std::unexpected(candidate.error());
    if (auto assets = validate_scene_assets(*candidate); !assets) return assets;
    to.push_back(current_);
    trim_history(to);
    current_ = std::move(from.back());
    from.pop_back();
    scene_ = std::move(*candidate);
    return {};
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

Result<void> SceneEdit::undo() { return restore(undo_, redo_); }
Result<void> SceneEdit::redo() { return restore(redo_, undo_); }

Result<void> SceneEdit::save(const fs::path& file, SaveMode mode) try {
    // Relative asset paths belong to their scene directory. Moving a document
    // requires an explicit asset migration, including references in undo history.
    auto directory = fs::canonical(fs::absolute(file).parent_path());
    const auto has_assets = [](const Scene& scene) {
        if ((scene.audio && !scene.audio->events.empty()) || (scene.rendering && scene.rendering->environment))
            return true;
        return std::ranges::any_of(scene.world.ids(), [&](const auto& id) {
            const auto entity = scene.world.find(id);
            return entity->asset || entity->audio_source;
        });
    };
    if (!scene_.root.empty() && directory != fs::canonical(scene_.root)) {
        const auto references_assets = [&](const std::string& bytes) {
            const auto snapshot = decode(parse_document(bytes), scene_.root);
            return !snapshot || has_assets(*snapshot);
        };
        if (has_assets(scene_) || std::ranges::any_of(undo_, references_assets) ||
            std::ranges::any_of(redo_, references_assets))
            return std::unexpected("save in the current scene directory to preserve relative assets and history");
    }
    // Reserve the clean snapshot before replacing the destination.
    auto clean = current_;
    if (auto assets = validate_scene_assets(scene_); !assets) return assets;
    if (auto result = save_scene(scene_, file, mode); !result) return result;
    saved_ = std::move(clean);
    scene_.root = std::move(directory);
    return {};
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

}

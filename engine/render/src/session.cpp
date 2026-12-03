// SPDX-License-Identifier: MPL-2.0
#ifdef NK_AUDIO
#include <nk/audio/audio.hpp>
#ifdef NK_PHYSICS
#include <nk/audio/physics_trace.hpp>
#endif
#endif
#include <nk/render/triangle.hpp>
#include <nk/render/editor_surface.hpp>
#include <nk/render/scene_render.hpp>
#include <nk/world/camera.hpp>
#ifdef NK_PHYSICS
#include <nk/physics/physics.hpp>
#include <nk/interaction/interaction.hpp>
#include <nk/core/fixed_step.hpp>
#endif

#include "asset_manager.hpp"
#include <nlohmann/json.hpp>
#include <nk/platform/window.hpp>

#include <backend/PixelBufferDescriptor.h>
#include <backend/platforms/VulkanPlatform.h>
#include <filament/Camera.h>
#include <filament/ColorGrading.h>
#include <filament/Texture.h>
#include <filament/ToneMapper.h>
#include <ktxreader/Ktx1Reader.h>
#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Skybox.h>
#include <filament/Material.h>
#include <filament/RenderableManager.h>
#include <filament/RenderTarget.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/SwapChain.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <utils/EntityManager.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_vulkan.h>
#include <png.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <numeric>
#include <numbers>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <ctime>
#include <map>
#include <vector>

namespace nk::render {
namespace {

using nk::platform::Extent;
using namespace std::chrono_literals;

constexpr std::uint64_t gpu_timeout_ns = 5'000'000'000;
constexpr std::uint8_t triangle_material[] = {
#include "triangle_material.inc"
};

struct Vertex {
    float x, y, z;
    std::array<std::uint8_t, 4> color;
};

// Immutable data outlives Filament's asynchronous geometry upload.
constexpr Vertex vertices[] = {
    {-0.75f, -0.65f, -2.0f, {255, 0, 0, 255}},
    { 0.75f, -0.65f, -2.0f, {0, 255, 0, 255}},
    { 0.00f,  0.75f, -2.0f, {0, 0, 255, 255}},
};
constexpr std::uint16_t indices[] = {0, 1, 2};

bool report_error(const char* message) {
    std::fprintf(stderr, "nk-render: %s\n", message);
    return false;
}

class VulkanPlatform final : public filament::backend::VulkanPlatform {
public:
    struct Surface {
        VkSurfaceKHR handle{VK_NULL_HANDLE};
        VkExtent2D extent{};
    };

    explicit VulkanPlatform(bool windowed) : windowed_(windowed) {}

    VkInstance instance() const { return instance_; }
    unsigned presented_frames() const { return presented_frames_.load(std::memory_order_relaxed); }

private:
    ExtensionSet getSwapchainInstanceExtensions() const override {
        if (windowed_) return {"VK_KHR_wayland_surface"};
        return {};
    }

    VkInstance createVkInstance(const VkInstanceCreateInfo& info) noexcept override {
        instance_ = filament::backend::VulkanPlatform::createVkInstance(info);
        return instance_;
    }

    SurfaceBundle createVkSurfaceKHR(void* handle, VkInstance, std::uint64_t) const noexcept override {
        // Filament's driver thread takes ownership of the surface supplied by the main thread.
        const auto& surface = *static_cast<const Surface*>(handle);
        return {surface.handle, surface.extent};
    }

    VkResult present(SwapChainPtr handle, std::uint32_t index, VkSemaphore finished) override {
        const VkResult result = filament::backend::VulkanPlatform::present(handle, index, finished);
        if (windowed_ && (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR)) {
            presented_frames_.fetch_add(1, std::memory_order_relaxed);
        }
        return result;
    }

    bool windowed_;
    VkInstance instance_{VK_NULL_HANDLE};
    std::atomic<unsigned> presented_frames_{};
};

struct DestroyEngine {
    void operator()(filament::Engine* engine) const { filament::Engine::destroy(engine); }
};

class RenderSession final {
public:
    explicit RenderSession(bool windowed) : platform_(windowed) {}
    ~RenderSession();

    [[nodiscard]] bool open(bool debug_triangle = true, bool descent = false);
    [[nodiscard]] world::Result<std::vector<asset::AssetInfo>> attach(const world::Scene& scene, const SceneRequest& request, bool track = false, bool picking = false);
    void clear_scene();
    filament::Engine& engine() { return *engine_; }
    filament::View& view() { return *view_; }
    std::string_view owner(utils::Entity entity) const { return assets_ ? assets_->owner(entity) : std::string_view{}; }
    world::Result<void> update_transforms(const world::World& world) { return assets_->update_transforms(world); }
    world::Result<void> preview_transform(const world::World& world, std::string_view id,
        const world::TransformComponent& value) { return assets_->preview_transform(world, id, value); }
    void update_lights(const world::World& world, const world::CameraPose& pose, double seconds, bool flashlight);
    world::Result<void> sync_lights(const world::Scene& source);
    nlohmann::json lighting_info() const;
    void set_camera(const world::Camera& settings, const world::CameraPose& pose);
    world::Result<void> set_interaction_prompt(SDL_Window* window, std::string_view prompt, bool editor_play);
    [[nodiscard]] bool set_output(SDL_Window* window, Extent extent);
    [[nodiscard]] bool draw(filament::backend::PixelBufferDescriptor* readback = nullptr, filament::View* interface = nullptr);
    [[nodiscard]] bool wait();
    [[nodiscard]] unsigned presented_frames() const { return platform_.presented_frames(); }
    [[nodiscard]] nlohmann::json device_info() const { return device_; }

    auto frame_history() const { return renderer_->getFrameInfoHistory(renderer_->getMaxFrameHistorySize()); }
    nlohmann::json memory_budget() const;

private:
    VulkanPlatform platform_;
    std::unique_ptr<filament::Engine, DestroyEngine> engine_;
    VulkanPlatform::Surface surface_;
    filament::SwapChain* swapchain_{};
    filament::Renderer* renderer_{};
    filament::Scene* scene_{};
    std::unique_ptr<asset::AssetManager> assets_;
    world::Result<void> load_environment(const world::Scene& source);
    filament::Texture* reflections_{};
    filament::ColorGrading* grading_{};
    filament::IndirectLight* ambient_{};
    filament::Skybox* sky_{};
    struct ActiveLight {
        utils::Entity entity;
        world::SceneLight settings;
        bool camera_bound{};
    };
    std::vector<ActiveLight> lights_;
    std::string interaction_title_;
    world::RenderingSettings render_settings_;
    world::Exposure exposure_;
    bool flashlight_enabled_{};
    double light_time_{};
    bool add_light(const world::SceneLight& settings, bool camera_bound = false);
    void clear_lights();
    filament::View* view_{};
    filament::Camera* camera_{};
    filament::Material* material_{};
    filament::VertexBuffer* vertices_{};
    filament::IndexBuffer* indices_{};
    utils::Entity camera_entity_{};
    utils::Entity mesh_entity_{};
    Extent extent_{};
    bool debug_triangle_{true};
    nlohmann::json device_;
};

void RenderSession::clear_scene() {
    assets_.reset();
    scene_->setIndirectLight(nullptr);
    scene_->setSkybox(nullptr);
    view_->setColorGrading(nullptr);
    if (ambient_) engine_->destroy(std::exchange(ambient_, nullptr));
    if (sky_) engine_->destroy(std::exchange(sky_, nullptr));
    if (reflections_) engine_->destroy(std::exchange(reflections_, nullptr));
    if (grading_) engine_->destroy(std::exchange(grading_, nullptr));
    for (const auto& light : lights_) {
        scene_->remove(light.entity);
        engine_->destroy(light.entity);
        utils::EntityManager::get().destroy(light.entity);
    }
    lights_.clear();
    view_->setAmbientOcclusionOptions({});
    view_->setBloomOptions({});
    view_->setAntiAliasing(filament::View::AntiAliasing::FXAA);
    view_->setMultiSampleAntiAliasingOptions({});
}

RenderSession::~RenderSession() {
    if (!engine_) return;
    if (scene_ && view_) clear_scene();
    if (view_) engine_->destroy(view_);
    if (scene_) engine_->destroy(scene_);
    if (mesh_entity_) {
        engine_->destroy(mesh_entity_);
        utils::EntityManager::get().destroy(mesh_entity_);
    }
    if (camera_entity_) {
        engine_->destroyCameraComponent(camera_entity_);
        utils::EntityManager::get().destroy(camera_entity_);
    }
    if (indices_) engine_->destroy(indices_);
    if (vertices_) engine_->destroy(vertices_);
    if (material_) engine_->destroy(material_);
    if (renderer_) engine_->destroy(renderer_);
    if (swapchain_) engine_->destroy(swapchain_);
    // Join the driver and retire the swapchain before the SDL window or surface record dies.
    engine_.reset();
}

bool RenderSession::open(bool debug_triangle, bool descent) {
    filament::Engine::Config config;
    if (descent) {
        config.commandBufferSizeMB = 192;
        config.minCommandBufferSizeMB = 32;
        config.perRenderPassArenaSizeMB = 64;
        config.perFrameCommandsSizeMB = 24;
        config.driverHandleArenaSizeMB = 64;
    }
    debug_triangle_ = debug_triangle;
    engine_.reset(filament::Engine::Builder()
        .backend(filament::Engine::Backend::VULKAN)
        .platform(&platform_)
        .config(descent ? &config : nullptr)
        .build());
    if (!engine_ || engine_->getBackend() != filament::Engine::Backend::VULKAN) {
        return report_error("Filament Vulkan initialization failed");
    }

    VkPhysicalDeviceProperties gpu{};
    bluevk::vkGetPhysicalDeviceProperties(platform_.getPhysicalDevice(), &gpu);
    if (gpu.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU &&
        gpu.deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
        return report_error("Filament requires a hardware Vulkan device");
    }
    device_ = {{"backend", "Vulkan"}, {"device", gpu.deviceName}, {"vendor_id", gpu.vendorID},
        {"device_id", gpu.deviceID}, {"driver_version_raw", gpu.driverVersion}, {"vulkan_api_raw", gpu.apiVersion}};
    if (gpu.apiVersion >= VK_API_VERSION_1_2 && bluevk::vkGetPhysicalDeviceProperties2) {
        VkPhysicalDeviceDriverProperties driver{};
        driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        VkPhysicalDeviceProperties2 properties{};
        properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        properties.pNext = &driver;
        bluevk::vkGetPhysicalDeviceProperties2(platform_.getPhysicalDevice(), &properties);
        device_["driver_name"] = driver.driverName;
        device_["driver_info"] = driver.driverInfo;
    }
    std::printf("backend=Vulkan device=%s vendor=%04x device_id=%04x api=%u.%u.%u\n",
        gpu.deviceName, gpu.vendorID, gpu.deviceID, VK_API_VERSION_MAJOR(gpu.apiVersion),
        VK_API_VERSION_MINOR(gpu.apiVersion), VK_API_VERSION_PATCH(gpu.apiVersion));

    auto& entities = utils::EntityManager::get();
    renderer_ = engine_->createRenderer();
    scene_ = engine_->createScene();
    view_ = engine_->createView();
    camera_entity_ = entities.create();
    camera_ = engine_->createCamera(camera_entity_);
    view_->setScene(scene_);
    view_->setCamera(camera_);
    renderer_->setClearOptions({.clearColor = {0.0, 0.0, 0.0, 1.0}, .clear = true});
    if (!debug_triangle_) return true;
    material_ = filament::Material::Builder().package(triangle_material, sizeof(triangle_material)).build(*engine_);
    if (!material_) return report_error("debug triangle material could not be loaded");

    using AttributeType = filament::VertexBuffer::AttributeType;
    vertices_ = filament::VertexBuffer::Builder()
        .vertexCount(std::size(vertices)).bufferCount(1)
        .attribute(filament::VertexAttribute::POSITION, 0, AttributeType::FLOAT3, 0, sizeof(Vertex))
        .attribute(filament::VertexAttribute::COLOR, 0, AttributeType::UBYTE4, offsetof(Vertex, color), sizeof(Vertex))
        .normalized(filament::VertexAttribute::COLOR)
        .build(*engine_);
    indices_ = filament::IndexBuffer::Builder().indexCount(std::size(indices))
        .bufferType(filament::IndexBuffer::IndexType::USHORT).build(*engine_);
    using filament::backend::BufferDescriptor;
    vertices_->setBufferAt(*engine_, 0, BufferDescriptor(vertices, sizeof(vertices)));
    indices_->setBuffer(*engine_, BufferDescriptor(indices, sizeof(indices)));

    mesh_entity_ = entities.create();
    const auto built = filament::RenderableManager::Builder(1)
        .boundingBox({{0.0f, 0.05f, -2.0f}, {0.75f, 0.70f, 0.01f}})
        .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES, vertices_, indices_)
        .material(0, material_->getDefaultInstance())
        .castShadows(false).receiveShadows(false)
        .build(*engine_, mesh_entity_);
    if (built != filament::RenderableManager::Builder::Success) {
        return report_error("Filament could not create the debug triangle");
    }

    scene_->addEntity(mesh_entity_);
    view_->setPostProcessingEnabled(false);
    return true;
}

// Accept the bounded cmgen KTX1 packed-float cubemap profile before invoking the SDK.
bool valid_environment(std::string_view bytes) {
    constexpr std::string_view signature{"\xabKTX 11\xbb\r\n\x1a\n\x01\x02\x03\x04", 16};
    if (bytes.size() < 64 || !bytes.starts_with(signature)) return false;
    const auto word = [&](std::size_t offset) {
        std::uint32_t value{};
        for (unsigned i = 0; i != 4; ++i)
            value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + i])) << (8 * i);
        return value;
    };
    constexpr std::uint32_t packed_float = 0x8c3a;
    const auto side = word(36);
    const auto levels = word(56);
    if (word(16) != packed_float || word(20) != 1 || word(24) != 0x1907 ||
        word(28) != packed_float || word(32) != packed_float ||
        !std::has_single_bit(side) || side > 1024 || word(40) != side ||
        word(44) != 0 || word(48) != 0 || word(52) != 6 ||
        levels < 2 || levels > static_cast<unsigned>(std::bit_width(side))) return false;
    std::size_t offset = 64;
    const std::size_t end = offset + word(60);
    if (end > bytes.size() || end - offset > 4096) return false;
    while (offset != end) {
        if (end - offset < 4) return false;
        const std::size_t size = word(offset);
        offset += 4;
        const auto padded = (size + 3) & ~std::size_t{3};
        if (padded > end - offset || bytes.substr(offset, size).find('\0') == std::string_view::npos)
            return false;
        offset += padded;
    }
    for (unsigned level = 0; level < levels; ++level) {
        const std::size_t width = side >> level;
        const auto face = 4 * width * width;
        if (bytes.size() - offset < 4 + 6 * face || word(offset) != face) return false;
        offset += 4 + 6 * face;
    }
    return offset == bytes.size();
}

world::Result<void> RenderSession::load_environment(const world::Scene& source) {
    const auto& settings = *source.rendering;
    auto path = world::resolve_asset(source.root, *settings.environment);
    if (!path) return std::unexpected(path.error());
    auto bytes = world::read_file(*path, 32 * 1024 * 1024);
    if (!bytes) return std::unexpected(bytes.error());
    if (!valid_environment(*bytes)) return std::unexpected("invalid cmgen KTX1 environment");
    auto bundle = std::make_unique<image::Ktx1Bundle>(
        reinterpret_cast<const std::uint8_t*>(bytes->data()), static_cast<std::uint32_t>(bytes->size()));
    std::array<filament::math::float3, 9> sh{};
    if (!bundle->getSphericalHarmonics(sh.data()) || !std::ranges::all_of(sh, [](const auto& coeff) {
        return std::isfinite(coeff.x) && std::isfinite(coeff.y) && std::isfinite(coeff.z) &&
            std::abs(coeff.x) <= 65504 && std::abs(coeff.y) <= 65504 && std::abs(coeff.z) <= 65504;
    })) return std::unexpected("environment requires nine finite SH coefficients");
    reflections_ = ktxreader::Ktx1Reader::createTexture(engine_.get(), bundle.release(), false);
    if (!reflections_) return std::unexpected("could not upload environment cubemap");
    ambient_ = filament::IndirectLight::Builder().irradiance(3, sh.data()).reflections(reflections_)
        .intensity(static_cast<float>(settings.environment_intensity)).build(*engine_);
    if (!ambient_) return std::unexpected("could not create environment light");
    return {};
}

world::Result<std::vector<asset::AssetInfo>> RenderSession::attach(const world::Scene& source, const SceneRequest& request, bool track, bool picking) {
    render_settings_ = source.rendering.value_or(world::RenderingSettings{});
    if (request.debug_view) render_settings_.debug_view = *request.debug_view;
    const auto& settings = render_settings_;
    assets_ = std::make_unique<asset::AssetManager>(*engine_, *scene_);
    auto loaded = assets_->populate(source, settings.debug_view == "base-color", track, picking);
    if (!loaded) return loaded;

    if (settings.environment) {
        if (auto result = load_environment(source); !result) return std::unexpected(result.error());
    } else {
        constexpr filament::math::float3 ambient_color{0.6f, 0.64f, 0.75f};
        ambient_ = filament::IndirectLight::Builder().irradiance(1, &ambient_color)
            .intensity(static_cast<float>(settings.environment_intensity)).build(*engine_);
    }
    if (source.rendering || request.debug_view) {
        const filament::ACESToneMapper aces;
        const filament::PBRNeutralToneMapper neutral;
        const filament::ToneMapper* tone = settings.tone_mapping == world::RenderingSettings::ToneMapping::aces
            ? static_cast<const filament::ToneMapper*>(&aces) : &neutral;
        grading_ = filament::ColorGrading::Builder().toneMapper(tone).build(*engine_);
        if (!grading_) return std::unexpected("could not create color grading");
        view_->setColorGrading(grading_);
        auto ao = view_->getAmbientOcclusionOptions();
        ao.enabled = settings.ssao && settings.debug_view != "base-color";
        ao.radius = static_cast<float>(settings.ao_radius);
        ao.intensity = static_cast<float>(settings.ao_intensity);
        view_->setAmbientOcclusionOptions(ao);
        auto bloom = view_->getBloomOptions();
        bloom.enabled = settings.bloom_strength > 0 && settings.debug_view == "lit";
        bloom.strength = static_cast<float>(settings.bloom_strength);
        view_->setBloomOptions(bloom);
        view_->setAntiAliasing(settings.aa == "fxaa" ? filament::View::AntiAliasing::FXAA :
            filament::View::AntiAliasing::NONE);
        auto msaa = view_->getMultiSampleAntiAliasingOptions();
        msaa.enabled = settings.aa == "msaa4";
        msaa.sampleCount = 4;
        view_->setMultiSampleAntiAliasingOptions(msaa);
    }
    sky_ = filament::Skybox::Builder().color({0.055f, 0.08f, 0.12f, 1.0f}).build(*engine_);
    if (settings.debug_view == "direct") ambient_->setIntensity(0);
    scene_->setIndirectLight(ambient_);
    scene_->setSkybox(sky_);
    if (settings.lights) {
        for (const auto& light : *settings.lights)
            if (!add_light(light)) return std::unexpected("could not create scene light: " + light.name);
    } else {
        world::SceneLight sun;
        sun.name = "Reference sun";
        sun.type = world::SceneLight::Type::directional;
        sun.direction = {0.35, -0.8, -0.55};
        sun.color = {1, 0.88, 0.72};
        sun.intensity = settings.sun_intensity;
        sun.shadows = true;
        if (!add_light(sun)) return std::unexpected("could not create reference light");
    }
    if (settings.flashlight && !add_light(*settings.flashlight, true))
        return std::unexpected("could not create flashlight");
    return loaded;
}

filament::math::float3 light_vector(const world::Vec3& v) {
    return {static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])};
}

bool RenderSession::add_light(const world::SceneLight& settings, bool camera_bound) {
    using Manager = filament::LightManager;
    using Type = world::SceneLight::Type;
    const auto type = settings.type == Type::directional ? Manager::Type::DIRECTIONAL :
        settings.type == Type::point ? Manager::Type::POINT : Manager::Type::FOCUSED_SPOT;
    const auto entity = utils::EntityManager::get().create();
    lights_.push_back({entity, settings, camera_bound});
    Manager::ShadowOptions shadows;
    shadows.mapSize = render_settings_.shadow_size;
    auto builder = Manager::Builder(type);
    builder.color(light_vector(settings.color)).position(light_vector(settings.position))
        .direction(light_vector(settings.direction)).falloff(static_cast<float>(settings.range))
        .intensity(camera_bound ? 0 : static_cast<float>(settings.intensity))
        .castShadows(!camera_bound && render_settings_.shadows && settings.shadows).shadowOptions(shadows);
    if (settings.type == Type::spot) {
        constexpr auto to_radians = std::numbers::pi_v<double> / 180;
        builder.spotLightCone(static_cast<float>(settings.inner_degrees * to_radians),
            static_cast<float>(settings.outer_degrees * to_radians));
    }
    if (builder.build(*engine_, entity) != Manager::Builder::Success) return false;
    scene_->addEntity(entity);
    return true;
}

void RenderSession::clear_lights() {
    auto& entities = utils::EntityManager::get();
    for (const auto& light : lights_) {
        scene_->remove(light.entity);
        engine_->destroy(light.entity);
        entities.destroy(light.entity);
    }
    lights_.clear();
}

world::Result<void> RenderSession::sync_lights(const world::Scene& source) {
    if (!source.rendering) return std::unexpected("scene has no rendering settings");
    if (!wait()) return std::unexpected("could not retire the previous viewport frame");
    clear_lights();
    const auto& settings = *source.rendering;
    if (settings.lights) {
        for (const auto& light : *settings.lights)
            if (!add_light(light)) return std::unexpected("could not create scene light: " + light.name);
    } else {
        world::SceneLight sun;
        sun.name = "Reference sun";
        sun.type = world::SceneLight::Type::directional;
        sun.direction = {0.35, -0.8, -0.55};
        sun.color = {1, 0.88, 0.72};
        sun.intensity = settings.sun_intensity;
        sun.shadows = true;
        if (!add_light(sun)) return std::unexpected("could not restore the reference sun");
    }
    if (settings.flashlight && !add_light(*settings.flashlight, true))
        return std::unexpected("could not recreate the camera flashlight");
    return {};
}

double light_power(const world::SceneLight& light, double seconds) {
    if (light.pulse_hz == 0) return light.intensity;
    return light.intensity * (0.625 + 0.375 * std::cos(2 * std::numbers::pi * light.pulse_hz * seconds));
}

world::Result<void> RenderSession::set_interaction_prompt(SDL_Window* window, std::string_view prompt, bool editor_play) {
    if (prompt.size() > 96) return std::unexpected("interaction prompt is too long");
    std::string title = prompt.empty() ? std::string("NACHTKERN — Workshop | E interact · G drop · Esc quit") :
        std::string("NACHTKERN — ") + std::string(prompt) + " [E]";
    if (editor_play) {
        title = "NACHTKERN Editor · Playing · Esc to Stop";
        if (!prompt.empty()) title += " | " + std::string(prompt);
    }
    if (title == interaction_title_) return {};
    if (!SDL_SetWindowTitle(window, title.c_str())) return std::unexpected(SDL_GetError());
    interaction_title_ = std::move(title);
    return {};
}

void RenderSession::update_lights(const world::World& world, const world::CameraPose& pose, double seconds, bool flashlight) {
    auto& manager = engine_->getLightManager();
    for (const auto& light : lights_) {
        const auto instance = manager.getInstance(light.entity);
        bool controlled = true;
        if (light.settings.control_entity) {
            const auto target = world.find(*light.settings.control_entity);
            controlled = target && target->interactable && target->interactable->enabled;
        }
        if (light.camera_bound) {
            manager.setPosition(instance, light_vector(pose.eye));
            manager.setDirection(instance, light_vector(pose.forward));
            if (flashlight != flashlight_enabled_)
                manager.setShadowCaster(instance, flashlight && render_settings_.shadows && light.settings.shadows);
            manager.setIntensity(instance, flashlight ? static_cast<float>(light_power(light.settings, seconds)) : 0);
        } else if (light.settings.control_entity) {
            manager.setIntensity(instance, controlled ? static_cast<float>(light_power(light.settings, seconds)) : 0);
        } else if (light.settings.pulse_hz > 0) {
            manager.setIntensity(instance, static_cast<float>(light_power(light.settings, seconds)));
        }
    }
    flashlight_enabled_ = flashlight;
    light_time_ = seconds;
}

nlohmann::json RenderSession::lighting_info() const {
    using nlohmann::json;
    using Type = world::SceneLight::Type;
    auto lights = json::array();
    const auto& manager = engine_->getLightManager();
    for (const auto& light : lights_) {
        const auto& settings = light.settings;
        const auto instance = manager.getInstance(light.entity);
        const auto pos = manager.getPosition(instance);
        const auto dir = manager.getDirection(instance);
        lights.push_back({{"name", settings.name}, {"type", settings.type == Type::directional ? "directional" :
            settings.type == Type::point ? "point" : "spot"},
            {"unit", settings.type == Type::directional ? "lux" : "lm"},
            {"intensity", light.camera_bound && !flashlight_enabled_ ? 0 : light_power(settings, light_time_)},
            {"color_linear", settings.color}, {"position", {pos.x, pos.y, pos.z}},
            {"direction", {dir.x, dir.y, dir.z}}, {"range_m", settings.range},
            {"spot_half_angles_degrees", {settings.inner_degrees, settings.outer_degrees}},
            {"shadow_caster", manager.isShadowCaster(instance)}, {"camera_bound", light.camera_bound},
            {"pulse_hz", settings.pulse_hz}});
    }
    return {{"lights", lights}, {"preset", render_settings_.preset}, {"aa", render_settings_.aa},
        {"debug_view", render_settings_.debug_view}, {"shadows", render_settings_.shadows},
        {"shadow_size", render_settings_.shadow_size}, {"ssao", view_->getAmbientOcclusionOptions().enabled},
        {"ao_radius", view_->getAmbientOcclusionOptions().radius},
        {"ao_intensity", view_->getAmbientOcclusionOptions().intensity},
        {"bloom_strength", view_->getBloomOptions().enabled ? view_->getBloomOptions().strength : 0},
        {"tone_mapping", grading_ ? (render_settings_.tone_mapping == world::RenderingSettings::ToneMapping::aces ?
            "aces" : "neutral") : "filament-default"}, {"environment_intensity", ambient_->getIntensity()},
        {"light_time", light_time_}, {"flashlight_enabled", flashlight_enabled_},
        {"exposure", {{"aperture", exposure_.aperture}, {"shutter_seconds", exposure_.shutter_seconds}, {"iso", exposure_.iso}}}};
}

void RenderSession::set_camera(const world::Camera& settings, const world::CameraPose& pose) {
    exposure_ = settings.exposure.value_or(world::Exposure{});
    camera_->setExposure(static_cast<float>(exposure_.aperture), static_cast<float>(exposure_.shutter_seconds),
        static_cast<float>(exposure_.iso));
    const auto [x, y, z] = pose.eye;
    camera_->lookAt({x, y, z}, {x + pose.forward[0], y + pose.forward[1], z + pose.forward[2]},
        {pose.up[0], pose.up[1], pose.up[2]});
    const auto viewport = view_->getViewport();
    const double aspect = static_cast<double>(viewport.width) / viewport.height;
    if (settings.projection == world::Camera::Projection::perspective) {
        camera_->setProjection(settings.fov_degrees, aspect, settings.near_plane, settings.far_plane);
    } else {
        const double half_height = settings.ortho_height / 2;
        const double half_width = half_height * aspect;
        camera_->setProjection(filament::Camera::Projection::ORTHO, -half_width, half_width,
            -half_height, half_height, settings.near_plane, settings.far_plane);
    }
}

nlohmann::json RenderSession::memory_budget() const {
    // The extension reports an implementation estimate for this process, by heap.
    const auto physical = platform_.getPhysicalDevice();
    std::uint32_t count{};
    if (bluevk::vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr) != VK_SUCCESS) return nullptr;
    std::vector<VkExtensionProperties> extensions(count);
    if (bluevk::vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()) != VK_SUCCESS ||
        !std::ranges::any_of(extensions, [](const auto& extension) {
            return std::strcmp(extension.extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME) == 0;
        }) || !bluevk::vkGetPhysicalDeviceMemoryProperties2) return nullptr;
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{};
    budget.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT;
    VkPhysicalDeviceMemoryProperties2 properties{};
    properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2;
    properties.pNext = &budget;
    bluevk::vkGetPhysicalDeviceMemoryProperties2(physical, &properties);
    auto heaps = nlohmann::json::array();
    for (std::uint32_t i = 0; i < properties.memoryProperties.memoryHeapCount; ++i) {
        if (properties.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            heaps.push_back({{"heap", i}, {"estimated_usage_bytes", budget.heapUsage[i]},
                {"estimated_budget_bytes", budget.heapBudget[i]}});
        }
    }
    return heaps.empty() ? nlohmann::json(nullptr) : heaps;
}

std::int64_t thread_cpu_ns() {
    timespec stamp{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &stamp) != 0) return -1;
    return static_cast<std::int64_t>(stamp.tv_sec) * 1'000'000'000 + stamp.tv_nsec;
}

bool RenderSession::wait() {
    return engine_->flushAndWait(gpu_timeout_ns) || report_error("Vulkan work did not complete");
}

bool RenderSession::set_output(SDL_Window* window, Extent extent) {
    if (swapchain_) {
        engine_->destroy(swapchain_);
        swapchain_ = nullptr;
        if (!wait()) return false;
    }

    constexpr auto srgb = filament::SwapChain::CONFIG_SRGB_COLORSPACE;
    if (window) {
        surface_ = {.extent = {extent.width, extent.height}};
        if (!SDL_Vulkan_CreateSurface(window, platform_.instance(), nullptr, &surface_.handle)) {
            std::fprintf(stderr, "nk-render: SDL Vulkan surface creation failed: %s\n", SDL_GetError());
            return false;
        }
        swapchain_ = engine_->createSwapChain(&surface_, srgb);
    } else {
        swapchain_ = engine_->createSwapChain(extent.width, extent.height, srgb | filament::SwapChain::CONFIG_READABLE);
    }
    extent_ = extent;
    view_->setViewport({0, 0, extent.width, extent.height});
    if (!debug_triangle_) return true;
    const double aspect = static_cast<double>(extent.width) / extent.height;
    const double half_width = aspect >= 1.0 ? aspect : 1.0;
    const double half_height = aspect >= 1.0 ? 1.0 : 1.0 / aspect;
    camera_->setProjection(filament::Camera::Projection::ORTHO,
        -half_width, half_width, -half_height, half_height, 0.1, 10.0);
    return true;
}

bool RenderSession::draw(filament::backend::PixelBufferDescriptor* readback, filament::View* interface) {
    if (!renderer_->beginFrame(swapchain_)) return false;
    renderer_->render(view_);
    if (interface) renderer_->render(interface);
    if (readback) {
        renderer_->readPixels(0, 0, extent_.width, extent_.height, std::move(*readback));
    }
    renderer_->endFrame();
    return true;
}

bool write_png(const char* path, Extent extent, const std::uint8_t* pixels) {
    std::string temporary = std::string{path} + ".XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd < 0) {
        std::fprintf(stderr, "nk-render: cannot create PNG at %s: %s\n", path, std::strerror(errno));
        return false;
    }
    FILE* file = fdopen(fd, "wb");
    if (!file) {
        const int error = errno;
        close(fd);
        unlink(temporary.c_str());
        std::fprintf(stderr, "nk-render: cannot open PNG stream: %s\n", std::strerror(error));
        return false;
    }

    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = extent.width;
    image.height = extent.height;
    image.format = PNG_FORMAT_RGBA;
    const bool encoded = png_image_write_to_stdio(&image, file, 0, pixels, 0, nullptr) != 0;
    if (!encoded) std::fprintf(stderr, "nk-render: PNG encoding failed: %s\n", image.message);
    png_image_free(&image);
    const bool closed = std::fclose(file) == 0;
    if (!closed) std::fprintf(stderr, "nk-render: PNG close failed: %s\n", std::strerror(errno));
    if (encoded && closed && std::rename(temporary.c_str(), path) == 0) return true;
    if (encoded && closed) {
        std::fprintf(stderr, "nk-render: cannot replace PNG at %s: %s\n", path, std::strerror(errno));
    }
    unlink(temporary.c_str());
    return false;
}

}

bool show_triangle(bool smoke_test) noexcept try {
    platform::Window window;
    if (!window.open()) return false;

    RenderSession triangle{true};
    if (!triangle.open()) return false;

    std::puts("window=wayland");
    Extent current{};
    const auto deadline = std::chrono::steady_clock::now() + 8s;
    Extent initial{};
    bool close_requested = false;
    while (window.poll()) {
        if (smoke_test && std::chrono::steady_clock::now() >= deadline) {
            return report_error("Wayland smoke test timed out");
        }

        Extent extent{};
        if (!window.pixel_extent(extent)) return false;
        if (extent.width == 0 || extent.height == 0) {
            std::this_thread::sleep_for(16ms);
            continue;
        }
        if (extent != current) {
            if (!triangle.set_output(window.native_window(), extent)) return false;
            current = extent;
        }
        const unsigned before = triangle.presented_frames();
        if (!triangle.draw()) {
            std::this_thread::sleep_for(1ms);
            continue;
        }
        if (!smoke_test) continue;
        if (!triangle.wait()) return false;
        if (triangle.presented_frames() == before) return report_error("Wayland presentation failed");

        if (initial == Extent{}) {
            std::printf("presented initial=%ux%u\n", extent.width, extent.height);
            if (!window.resize(800, 520)) return false;
            initial = extent;
        } else if (extent != initial) {
            std::printf("presented resized=%ux%u\n", extent.width, extent.height);
            if (!window.request_close()) return false;
            close_requested = true;
        }
    }
    if (smoke_test && !close_requested) return report_error("window closed before the smoke test completed");
    std::puts("window closed");
    return true;
} catch (const std::exception& error) {
    return report_error(error.what());
}

bool capture_triangle(const char* path, std::uint32_t width, std::uint32_t height) noexcept try {
    if (!path || *path == '\0' || width == 0 || height == 0 ||
        width > max_capture_size || height > max_capture_size) {
        return report_error("invalid capture path or dimensions");
    }
    const Extent extent{width, height};
    // Keep transfer storage and callback state alive until after the engine has joined its driver.
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
    bool released = false;
    RenderSession triangle{false};
    if (!triangle.open() || !triangle.set_output(nullptr, extent)) return false;

    using Descriptor = filament::backend::PixelBufferDescriptor;
    Descriptor readback{pixels.data(), pixels.size(), Descriptor::PixelDataFormat::RGBA,
        Descriptor::PixelDataType::UBYTE, [](void*, std::size_t, void* state) {
            *static_cast<bool*>(state) = true;
        }, &released};
    if (!triangle.draw(&readback)) return report_error("offscreen frame was skipped");
    if (!triangle.wait()) return false;
    if (!released || pixels[3] != 255) return report_error("offscreen framebuffer readback was incomplete");

    if (!write_png(path, extent, pixels.data())) return false;
    std::printf("capture=%s extent=%ux%u format=RGBA8-sRGB\n", path, width, height);
    return true;
} catch (const std::exception& error) {
    return report_error(error.what());
}

struct EditorSurface::State {
    RenderSession session{true};
    SDL_Window* window{};
    Extent output{};
    Extent viewport{};
    filament::RenderTarget* target{};
    filament::Texture* color{};
    std::optional<std::string> hit;
    std::size_t assets{};

    void release_target() {
        session.view().setRenderTarget(nullptr);
        if (target) session.engine().destroy(std::exchange(target, nullptr));
        if (color) session.engine().destroy(std::exchange(color, nullptr));
    }
    void picked(const filament::View::PickingQueryResult& result) {
        hit = session.owner(result.renderable);
    }
};

EditorSurface::EditorSurface() : state_(std::make_unique<State>()) {}
EditorSurface::~EditorSurface() {
    if (state_->target) {
        (void)wait();
        state_->release_target();
    }
}

world::Result<void> EditorSurface::open(SDL_Window* window) {
    if (!window || !state_->session.open(false)) return std::unexpected("could not initialize editor Vulkan surface");
    state_->window = window;
    return {};
}

world::Result<void> EditorSurface::load(const world::Scene& scene, std::string_view debug_view) {
    auto& session = state_->session;
    if (!session.wait()) return std::unexpected("scene upload did not complete");
    session.clear_scene();
    state_->hit.reset();
    state_->assets = 0;
    SceneRequest request;
    request.debug_view = debug_view;
    const auto assets = session.attach(scene, request, true, true);
    if (!assets) return std::unexpected(assets.error());
    state_->assets = assets->size();
    return {};
}

world::Result<std::string> EditorSurface::inspect_model(const std::filesystem::path& root, std::string_view path) const {
    const auto asset = nk::asset::inspect(root, path);
    if (!asset) return std::unexpected(asset.error());
    return asset->path + " · " + std::to_string(asset->meshes) + " meshes · " +
        std::to_string(asset->materials) + " materials · " + std::to_string(asset->textures) + " textures";
}

world::Result<void> EditorSurface::update(const world::Scene& scene) {
    return state_->session.update_transforms(scene.world);
}

world::Result<void> EditorSurface::preview_transform(const world::World& world, std::string_view id,
    const world::TransformComponent& value) {
    return state_->session.preview_transform(world, id, value);
}

world::Result<void> EditorSurface::update_lights(const world::Scene& scene) {
    return state_->session.sync_lights(scene);
}

bool EditorSurface::resize(std::uint32_t width, std::uint32_t height) {
    auto& state = *state_;
    const Extent extent{width, height};
    if (state.viewport == extent) return state.target != nullptr;
    if (width == 0 || height == 0 || width > max_capture_size || height > max_capture_size || !wait()) return false;
    auto& engine = state.session.engine();
    auto* color = filament::Texture::Builder().width(width).height(height).levels(1)
        .format(filament::Texture::InternalFormat::SRGB8_A8)
        .usage(filament::Texture::Usage::COLOR_ATTACHMENT | filament::Texture::Usage::SAMPLEABLE)
        .build(engine);
    if (!color) return false;
    auto* target = filament::RenderTarget::Builder()
        .texture(filament::RenderTarget::AttachmentPoint::COLOR, color).build(engine);
    if (!target) {
        engine.destroy(color);
        return false;
    }
    state.release_target();
    state.target = target;
    state.color = color;
    state.viewport = extent;
    state.session.view().setRenderTarget(target);
    state.session.view().setViewport({0, 0, width, height});
    return true;
}

void EditorSurface::camera(const world::Camera& settings, const world::CameraPose& pose) {
    state_->session.set_camera(settings, pose);
}

void EditorSurface::pick(std::uint32_t x, std::uint32_t y) {
    if (x < state_->viewport.width && y < state_->viewport.height)
        state_->session.view().pick(x, state_->viewport.height - 1 - y,
            [state = state_.get()](const filament::View::PickingQueryResult& result) { state->picked(result); });
}

std::optional<std::string> EditorSurface::take_pick() {
    return std::exchange(state_->hit, std::nullopt);
}

bool EditorSurface::present(filament::View& interface) {
    auto& state = *state_;
    int width{}, height{};
    if (!SDL_GetWindowSizeInPixels(state.window, &width, &height) || width <= 0 || height <= 0) return false;
    const Extent extent{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
    if (extent != state.output) {
        if (!state.session.set_output(state.window, extent)) return false;
        state.output = extent;
        state.session.view().setViewport({0, 0, state.viewport.width, state.viewport.height});
        interface.setViewport({0, 0, extent.width, extent.height});
    }
    (void)state.session.draw(nullptr, &interface);
    return true;
}

bool EditorSurface::wait() { return state_->session.wait(); }
filament::Engine& EditorSurface::engine() { return state_->session.engine(); }
filament::Texture* EditorSurface::texture() const { return state_->color; }
unsigned EditorSurface::presented_frames() const { return state_->session.presented_frames(); }
std::size_t EditorSurface::unique_assets() const { return state_->assets; }
std::string EditorSurface::device_report() const {
    auto device = state_->session.device_info();
    device["vram"] = state_->session.memory_budget();
    return device.dump();
}

static world::Result<std::string> run_scene_impl(world::Scene& source, const SceneRequest& request,
    platform::Window* editor_window = nullptr, RenderSession* editor_session = nullptr,
    filament::View* editor_interface = nullptr,
    const std::function<bool(float)>& editor_play_ui = {},
    const std::function<void(const SDL_Event&)>& editor_event = {}) try {
    using nlohmann::json;
    const bool interactive = request.action == SceneAction::play;
    const bool capture = request.action == SceneAction::render;
    const bool benchmark = request.action == SceneAction::benchmark;
    const bool inspect = request.action == SceneAction::inspect;
#if !defined(NK_PHYSICS) || !defined(NK_AUDIO)
    if (request.smoke_interactions) return std::unexpected("interaction smoke requires NK_PHYSICS and NK_AUDIO");
#else
    if (request.smoke_interactions && !request.physics_camera)
        return std::unexpected("interaction smoke requires the physics controller");
#endif

    world::Camera settings;
    world::CameraPose pose{};
    if (!inspect) {
        const auto entity = source.world.find(request.camera);
        if (!entity || !entity->camera) return std::unexpected("camera UUID not found in scene");
        const auto matrix = source.world.world_matrix(entity->id);
        if (!matrix) return std::unexpected(matrix.error());
        settings = *entity->camera;
        if (request.fov_degrees) settings.fov_degrees = *request.fov_degrees;
        if (!world::valid_camera(settings)) return std::unexpected("invalid camera parameters");
        pose = world::camera_pose(*matrix);
    }
    const Extent requested{request.width, request.height};
    if (!inspect && !interactive && (requested.width == 0 || requested.height == 0 ||
            requested.width > max_capture_size || requested.height > max_capture_size)) {
        return std::unexpected("invalid framebuffer dimensions");
    }
    if (capture && request.output.empty()) return std::unexpected("missing output PNG");
    if (benchmark && (request.frames == 0 || request.frames > 10000 || request.warmup > 10000)) {
        return std::unexpected("benchmark frame count outside supported bounds");
    }

    platform::Window owned_window;
    auto& window = editor_window ? *editor_window : owned_window;
    if (interactive && ((!editor_window && !window.open("NACHTKERN — World & Assets")) || !window.capture_mouse())) {
        return std::unexpected("could not initialize the native camera window");
    }
    if (editor_window) {
        SDL_PumpEvents();
        SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
    }
    std::vector<std::uint8_t> pixels;
    bool released = false;
    if (capture) pixels.resize(static_cast<std::size_t>(requested.width) * requested.height * 4);
    std::optional<RenderSession> owned_session;
    if (!editor_session) {
        owned_session.emplace(interactive);
        if (!owned_session->open(false, request.descent)) return std::unexpected("could not initialize Filament");
    }
    auto& session = editor_session ? *editor_session : *owned_session;
    const auto presented_at_start = session.presented_frames();
    if (!(request.light_time >= 0 && request.light_time <= 86400))
        return std::unexpected("light time outside supported range");
    const bool has_flashlight = source.rendering && source.rendering->flashlight;
    if (request.flashlight && !has_flashlight) return std::unexpected("scene has no camera flashlight");
    bool track_physics = false;
#ifdef NK_PHYSICS
    std::unique_ptr<physics::PhysicsWorld> simulation;
    if (interactive) {
        if (request.smoke_interactions) {
            std::optional<world::Entity> carryable;
            for (const auto& id : source.world.ids()) {
                const auto entity = source.world.find(id);
                if (entity && entity->interactable && entity->physics &&
                    entity->physics->motion == world::PhysicsComponent::Motion::dynamic) {
                    carryable = *entity;
                    break;
                }
            }
            if (!carryable) return std::unexpected("interaction smoke requires a dynamic interactable entity");
            const auto matrix = source.world.world_matrix(carryable->id);
            if (!matrix) return std::unexpected(matrix.error());
            const world::Vec3 target{(*matrix)[12],(*matrix)[13],(*matrix)[14]};
            pose.eye = {target[0],target[1]+1.65,target[2]+1.35};
            pose.forward = {0,-0.7071067811865475,-0.7071067811865475};
            pose.up = {0,0.7071067811865475,-0.7071067811865475};
        }
        track_physics = request.physics_camera;
        for (const auto& id : source.world.ids()) {
            if (source.world.find(id)->physics) { track_physics = true; break; }
        }
        if (track_physics) {
            auto result = physics::PhysicsWorld::from_scene(source);
            if (!result) return std::unexpected(result.error());
            simulation = std::move(*result);
            if (request.physics_camera) {
                if (settings.projection != world::Camera::Projection::perspective)
                    return std::unexpected("physics controller requires a perspective camera");
                physics::CharacterSettings character;
                character.head_bob = request.head_bob;
                character.sensitivity = request.sensitivity.value_or(character.sensitivity);
                character.walk_speed = request.walk_speed.value_or(character.walk_speed);
                character.sprint_speed = request.sprint_speed.value_or(character.sprint_speed);
                character.crouch_speed = request.crouch_speed.value_or(character.crouch_speed);
                character.max_slope_degrees = request.max_slope.value_or(character.max_slope_degrees);
                auto created = simulation->create_character(pose, character);
                if (!created) return std::unexpected(created.error());
            }
        }
    }
#else
    if (request.physics_camera) return std::unexpected("rebuild with NK_PHYSICS=ON");
#endif
    auto assets = session.attach(source, request, track_physics);
    if (!assets) return std::unexpected(assets.error());
    json report{{"schema_version", 1}, {"gpu", session.device_info()},
        {"unique_assets", assets->size()}, {"assets", json::array()}};
    for (const auto& asset : *assets) {
        report["assets"].push_back({{"path", asset.path}, {"instances", asset.instances},
            {"meshes", asset.meshes}, {"materials", asset.materials}, {"textures", asset.textures}});
    }
    if (inspect) {
        if (!session.wait()) return std::unexpected("asset upload did not complete");
        report["rendering"] = session.lighting_info();
        return report.dump();
    }

    report["camera"] = request.camera;
    if (interactive) {
        world::FirstPerson camera(pose);
#ifdef NK_AUDIO
        std::unique_ptr<audio::Mixer> audio_mixer;
        std::unique_ptr<audio::EventSystem> audio_events;
#ifdef NK_PHYSICS
        std::optional<world::Vec3> previous_audio_feet;
#endif
        audio::AcousticTrace acoustic_trace;
        auto next_audio_update = std::chrono::steady_clock::time_point{};
        if (source.audio) {
            auto created = audio::Mixer::create(*source.audio);
            if (!created) {
                report["audio"] = {{"status", "unavailable"}, {"reason", created.error()}};
            } else {
                audio_mixer = std::move(*created);
                    audio_events = std::make_unique<audio::EventSystem>(*audio_mixer, source);
                const auto loaded = audio::load_scene(*audio_mixer, source);
                if (!loaded) {
                    report["audio"] = {{"status", "unavailable"}, {"reason", loaded.error()}};
                    audio_events.reset();
                    audio_mixer.reset();
                } else {
#ifdef NK_PHYSICS
                    if (simulation) {
                        acoustic_trace = audio::physics_trace(source, *simulation);
                        simulation->set_collision_events_enabled(true);
                    }
#endif
                    audio_mixer->update_acoustics(source, pose, acoustic_trace);
                    const auto started = audio_mixer->start_device();
                    if (!started) {
                        report["audio"] = {{"status", "unavailable"}, {"reason", started.error()}};
                        audio_events.reset();
                        audio_mixer.reset();
                    }
                }
            }
        }
#endif
#ifdef NK_PHYSICS
        interaction::EventSink on_interaction;
#ifdef NK_AUDIO
        std::vector<interaction::Event> interaction_events;
        std::map<std::string, std::uint64_t, std::less<>> interaction_audio_cooldown;
        on_interaction = [&](const interaction::Event& event) {
            interaction_events.push_back(event);
            if (audio_events && !event.name.empty() && source.audio &&
                std::ranges::any_of(source.audio->events, [&](const auto& configured) { return configured.name == event.name; })) {
                const auto entity = source.world.find(event.entity);
                const auto matrix = source.world.world_matrix(event.entity);
                const auto surface = entity && entity->acoustic_material ? entity->acoustic_material->surface : std::string("concrete");
                if (matrix) (void)audio_events->emit(event.name, surface,
                    {(*matrix)[12],(*matrix)[13],(*matrix)[14]}, event.tick);
            }
        };
#endif
        std::unique_ptr<interaction::System> interactions;
        if (simulation) interactions = std::make_unique<interaction::System>(source, *simulation, std::move(on_interaction));
#endif
        auto last_frame = std::chrono::steady_clock::now();
        const auto deadline = last_frame + (request.smoke_interactions ? 20s : 8s);
        Extent previous{};
        bool confirmed_present = false;
        bool probe_requested = false;
        bool probe_applied = false;
        bool probe_moved = false, probe_turned = false;
        bool flashlight = request.flashlight;
        bool flashlight_probe = !has_flashlight;
#ifdef NK_PHYSICS
        std::uint64_t interaction_tick{};
        std::string action_feedback;
        auto action_feedback_expiry = std::chrono::steady_clock::time_point{};
#endif
#if defined(NK_PHYSICS) && defined(NK_AUDIO)
        std::uint64_t audio_physics_tick{};
        std::map<std::string, std::uint64_t, std::less<>> collision_audio_cooldown;
        bool interaction_probe_requested = false;
        unsigned interaction_probe_stage = 0;
        interaction::Outcome last_interaction_outcome = interaction::Outcome::none;
        bool interaction_probe_rejected = false;
        bool jump_probe_saw_airborne = false;
        bool jump_probe_was_airborne = false;
        unsigned jump_probe_airborne_frames = 0;
        unsigned jump_probe_landings = 0;
        std::size_t jump_phase_land_baseline = 0;
        std::size_t jump_phase_footstep_baseline = 0;
        std::uint64_t jump_walk_start_tick{};
        std::size_t jump_probe_presteps{};
#endif
        const auto start = last_frame;
        const auto stop_probe = [&] { return editor_window ? window.request_escape() : window.request_close(); };
        while (window.poll(editor_window ? editor_event : std::function<void(const SDL_Event&)>{})) {
            const auto now = std::chrono::steady_clock::now();
#if defined(NK_PHYSICS) && defined(NK_AUDIO)
            unsigned physics_ticks_this_frame{};
#endif
            if (request.smoke && now >= deadline) return std::unexpected("reference window timed out");
            const double seconds = std::min(0.1, std::chrono::duration<double>(now - last_frame).count());
            last_frame = now;
            const auto input = window.first_person_input();
            const auto before = pose;
            if (!request.physics_camera) {
                camera.update({input.forward, input.right, input.mouse_x, input.mouse_y}, seconds);
                pose = camera.pose();
            }
#ifdef NK_PHYSICS
            if (simulation) {
                if (request.physics_camera) {
                    auto applied = simulation->character_input({input.forward, input.right, input.mouse_x,
                        input.mouse_y, input.jump, input.sprint, input.crouch});
                    if (!applied) return std::unexpected(applied.error());
                }
                auto frame = simulation->advance(seconds);
                if (!frame) return std::unexpected(frame.error());
#ifdef NK_AUDIO
                physics_ticks_this_frame = frame->ticks;
                audio_physics_tick += frame->ticks;
                if (audio_events) {
                    auto collisions = simulation->drain_collision_events();
                    if (!collisions) return std::unexpected(collisions.error());
                    for (const auto& collision : *collisions) {
                        const auto pair = collision.body_a + "/" + collision.body_b;
                        const auto last = collision_audio_cooldown.find(pair);
                        if (last != collision_audio_cooldown.end() && audio_physics_tick - last->second < 8) continue;
                        collision_audio_cooldown[pair] = audio_physics_tick;
                        const auto a = source.world.find(collision.body_a);
                        const auto b = source.world.find(collision.body_b);
                        const auto surface = a && a->physics && a->physics->motion == world::PhysicsComponent::Motion::dynamic && a->acoustic_material ?
                            a->acoustic_material->surface : b && b->acoustic_material ? b->acoustic_material->surface : std::string("concrete");
                        (void)audio_events->emit("impact", surface, collision.position, audio_physics_tick, collision.intensity);
                    }
                }
#endif
                if (request.physics_camera) {
                    auto view = simulation->character_camera(frame->alpha);
                    if (!view) return std::unexpected(view.error());
                    pose = *view;
                }
                auto sync = simulation->sync_transforms(source.world, frame->alpha);
                if (!sync) return std::unexpected(sync.error());
                auto update = session.update_transforms(source.world);
                if (!update) return std::unexpected(update.error());
            }
#endif
#ifdef NK_AUDIO
            if (audio_events) audio_events->update_listener(pose, acoustic_trace);
#endif
            if (request.smoke && probe_requested && input.forward > 0) {
                probe_moved = probe_moved || pose.eye != before.eye;
                probe_turned = probe_turned || (input.mouse_x != 0 && pose.forward != before.forward);
                probe_applied = probe_moved && probe_turned;
            }
#ifdef NK_PHYSICS
            if (interactions && request.physics_camera) {
#ifdef NK_AUDIO
                const auto old_event_count = interaction_events.size();
#endif
                auto focus = interactions->focus(pose, request.interaction_range.value_or(2.5));
                if (!focus) return std::unexpected(focus.error());
                const std::string contextual_prompt = focus->target ?
                    focus->prompt + (focus->locked ? " (locked)" : "") : std::string{};
                const auto title_prompt = now < action_feedback_expiry ? action_feedback : contextual_prompt;
                auto focused_title = session.set_interaction_prompt(window.native_window(), title_prompt, editor_window != nullptr);
                if (!focused_title) return std::unexpected(focused_title.error());
                if (input.interact) {
                    auto result = interactions->interact(pose, request.interaction_range.value_or(2.5));
                    if (!result) return std::unexpected(result.error());
#ifdef NK_AUDIO
                    last_interaction_outcome = result->outcome;
#endif
                    if (result->outcome == interaction::Outcome::rejected) {
                        action_feedback = result->feedback;
                        action_feedback_expiry = now + 1500ms;
                    }
                }
                if (input.drop) {
                    auto result = interactions->drop();
                    if (!result) return std::unexpected(result.error());
#ifdef NK_AUDIO
                    last_interaction_outcome = result->accepted ? interaction::Outcome::accepted : interaction::Outcome::rejected;
#endif
                    if (!result->accepted) {
                        action_feedback = result->feedback;
                        action_feedback_expiry = now + 1500ms;
                    } else { action_feedback.clear(); action_feedback_expiry = {}; }
                }
                auto result = interactions->update(1.0/60, ++interaction_tick, pose);
                if (!result) return std::unexpected(result.error());
#ifdef NK_AUDIO
                if (audio_events) for (std::size_t event_index = old_event_count; event_index < interaction_events.size(); ++event_index) {
                    const auto& event = interaction_events[event_index];
                    if (event.type == interaction::EventType::blocked) {
                        const auto last = interaction_audio_cooldown.find(event.entity);
                        if (last != interaction_audio_cooldown.end() && event.tick - last->second < 30) continue;
                        interaction_audio_cooldown[event.entity] = event.tick;
                    }
                    const auto name = event.type == interaction::EventType::door_opened || event.type == interaction::EventType::door_closed ? "door" :
                        event.type == interaction::EventType::switch_changed ? "switch" :
                        event.type == interaction::EventType::blocked ? "impact" : "";
                    if (*name) {
                        const auto matrix = source.world.world_matrix(event.entity);
                        if (matrix) (void)audio_events->emit(name, "metal", {(*matrix)[12],(*matrix)[13],(*matrix)[14]},
                            event.tick, event.type == interaction::EventType::blocked ? 0.45F : 1.0F);
                    }
                }
#endif
            }
#endif
#if defined(NK_PHYSICS) && defined(NK_AUDIO)
            if (audio_events && request.physics_camera && simulation && physics_ticks_this_frame > 0) {
                const auto character = simulation->character_state();
                if (character) {
                    const auto feet = character->feet;
                    const double audio_seconds = static_cast<double>(physics_ticks_this_frame) * core::FixedStep::step_seconds;
                    const auto previous_feet = previous_audio_feet;
                    world::Vec3 velocity = character->velocity;
                    if (previous_feet && audio_seconds > 0) {
                        velocity[0] = (feet[0] - (*previous_feet)[0]) / audio_seconds;
                        velocity[2] = (feet[2] - (*previous_feet)[2]) / audio_seconds;
                    }
                    previous_audio_feet = feet;
                    const bool audio_grounded = character->grounded && !character->jumping;
                    std::string surface = "concrete";
                    auto floor = simulation->raycast({feet[0], feet[1] + 0.1, feet[2]}, {0, -0.5, 0}, 255, false);
                    if (floor && *floor) if (const auto entity = source.world.find((**floor).id); entity && entity->acoustic_material)
                        surface = entity->acoustic_material->surface;
                    const auto moving = std::hypot(velocity[0],velocity[2]) >= 0.15;
                    const auto movement = !moving ? audio::Movement::idle : input.crouch ? audio::Movement::crouch :
                        input.sprint ? audio::Movement::sprint : audio::Movement::walk;
                    auto landing_speed = simulation->consume_character_landing_speed();
                    if (!landing_speed) return std::unexpected(landing_speed.error());
                    const auto audio_record_count = audio_events->records().size();
                    auto audio_update = audio_events->update_player(audio_seconds, audio_physics_tick, feet, velocity,
                        audio_grounded, movement, surface, *landing_speed);
                    if (!audio_update) return std::unexpected(audio_update.error());
                    const bool airborne = !character->grounded || character->jumping;
                    if (request.smoke_interactions && (interaction_probe_stage == 7 || interaction_probe_stage == 8) && airborne) {
                        jump_probe_saw_airborne = true;
                        jump_probe_was_airborne = true;
                        ++jump_probe_airborne_frames;
                        const auto& records = audio_events->records();
                        for (std::size_t record = audio_record_count; record < records.size(); ++record)
                            if (records[record].event.starts_with("footstep."))
                                return std::unexpected("footstep emitted during the native Wayland jump probe");
                    } else if (request.smoke_interactions && (interaction_probe_stage == 7 || interaction_probe_stage == 8) && jump_probe_was_airborne) {
                        jump_probe_was_airborne = false;
                        ++jump_probe_landings;
                        if (jump_probe_landings < 3 && !window.request_jump_pulse())
                            return std::unexpected("could not enqueue next native jump pulse");
                    }
                    (void)audio_events->update_zones(seconds, pose.eye);
                }
            }
#endif
#ifdef NK_AUDIO
            if (audio_mixer && now >= next_audio_update) {
                audio_mixer->update_acoustics(source, pose, acoustic_trace);
                next_audio_update = now + 50ms;
            }
#endif
            Extent extent{};
            if (!window.pixel_extent(extent)) return std::unexpected("window pixel query failed");
            if (extent.width == 0 || extent.height == 0) {
                std::this_thread::sleep_for(16ms);
                continue;
            }
            if (extent != previous) {
                if (!session.set_output(window.native_window(), extent)) return std::unexpected("could not resize scene output");
                previous = extent;
            }
            if (has_flashlight && input.flashlight_toggle) {
                flashlight = !flashlight;
                if (probe_requested) flashlight_probe = true;
            }
            session.set_camera(settings, pose);
            session.update_lights(source.world, pose, request.light_time + std::chrono::duration<double>(now - start).count(), flashlight);
            if (editor_window && editor_play_ui && editor_play_ui(static_cast<float>(seconds))) break;
            if (!session.draw(nullptr, editor_window && editor_play_ui ? editor_interface : nullptr)) {
                std::this_thread::sleep_for(1ms);
                continue;
            }
            if (request.smoke) {
                if (!session.wait() || session.presented_frames() == presented_at_start)
                    return std::unexpected("reference frame was not presented");
                confirmed_present = true;
#if defined(NK_PHYSICS) && defined(NK_AUDIO)
                if (request.smoke_interactions) {
                    if (interaction_probe_stage == 0) {
                        if (!window.request_interaction_probe(true)) return std::unexpected("could not enqueue first pickup probe");
                        interaction_probe_requested = true;
                        interaction_probe_stage = 1;
                    } else if (input.interact || input.drop) {
                        const bool should_hold = interaction_probe_stage == 1 || interaction_probe_stage == 2 || interaction_probe_stage == 4;
                        if (interactions->held().has_value() != should_hold)
                            return std::unexpected("native interaction probe held-item state mismatch at step " +
                                std::to_string(interaction_probe_stage) + " (expected " +
                                (should_hold ? "held" : "empty") + ", feedback: " + action_feedback + ")");
                        if (interaction_probe_stage == 2) {
                            if (last_interaction_outcome != interaction::Outcome::rejected || !action_feedback.starts_with("Hands occupied"))
                                return std::unexpected("second native pickup was not rejected safely");
                            interaction_probe_rejected = true;
                        }
                        ++interaction_probe_stage;
                        if (interaction_probe_stage <= 5) {
                            const bool next_is_interact = interaction_probe_stage == 2 || interaction_probe_stage == 4;
                            if (!window.request_interaction_probe(next_is_interact)) return std::unexpected("could not enqueue next interaction probe");
                        }
                    } else if (interaction_probe_stage == 6) {
                        if (!audio_events) return std::unexpected("native jump probe requires an available audio device");
                        jump_phase_footstep_baseline = audio_events->records().size();
                        if (!window.request_forward_probe()) return std::unexpected("could not enqueue native pre-jump walk");
                        jump_walk_start_tick = audio_physics_tick;
                        interaction_probe_stage = 10;
                    } else if (interaction_probe_stage == 10) {
                        const auto walked_ticks = audio_physics_tick - jump_walk_start_tick;
                        if (!audio_events) return std::unexpected("native audio diagnostics require the scene audio system");
                        const auto& records = audio_events->records();
                        const auto steps = std::count_if(records.begin() + static_cast<std::ptrdiff_t>(jump_phase_footstep_baseline),
                            records.end(), [](const auto& event) { return event.event.starts_with("footstep."); });
                        if (walked_ticks >= 45 && steps == 0)
                            return std::unexpected("native jump probe did not create a pre-jump grounded footstep");
                        if (walked_ticks >= 45 && steps > 0) {
                            jump_phase_land_baseline = records.size();
                            jump_probe_presteps = static_cast<std::size_t>(steps);
                            if (!window.request_jump_probe()) return std::unexpected("could not enqueue native jump probe");
                            interaction_probe_stage = 7;
                        }
                    } else if (interaction_probe_stage == 7 || interaction_probe_stage == 8) {
                        const auto character = simulation->character_state();
                        if (!character) return std::unexpected(character.error());
                        if (jump_probe_landings >= 3 && jump_probe_airborne_frames >= 30 && character->grounded) {
                            if (interaction_probe_stage == 7) {
                                const auto& records = audio_events->records();
                                const auto landings = std::count_if(records.begin() + static_cast<std::ptrdiff_t>(jump_phase_land_baseline),
                                    records.end(), [](const auto& event) { return event.event.starts_with("land."); });
                                if (landings != 3) return std::unexpected("native walking jump probe did not emit exactly three landing events");
                                if (!window.request_jump_release() || !window.request_jump_probe(true))
                                    return std::unexpected("could not start native sprint-jump probe");
                                jump_phase_land_baseline = records.size();
                                jump_probe_landings = 0;
                                jump_probe_airborne_frames = 0;
                                jump_probe_was_airborne = false;
                                interaction_probe_stage = 8;
                            } else {
                                const auto& records = audio_events->records();
                                const auto landings = std::count_if(records.begin() + static_cast<std::ptrdiff_t>(jump_phase_land_baseline),
                                    records.end(), [](const auto& event) { return event.event.starts_with("land."); });
                                if (landings != 3) return std::unexpected("native sprint-jump probe did not emit exactly three landing events");
                                if (!window.request_jump_release(true)) return std::unexpected("could not release native sprint-jump probe");
                                interaction_probe_stage = 9;
                            }
                        }
                    } else if (interaction_probe_stage == 9 && !stop_probe()) {
                        return std::unexpected("could not close interaction smoke window");
                    }
                } else
#endif
                if (!probe_requested) {
                    if (!window.request_input_probe(has_flashlight)) return std::unexpected("could not enqueue SDL input probe");
                    probe_requested = true;
                } else if (probe_applied && flashlight_probe && !stop_probe()) {
                    return std::unexpected("could not close smoke window");
                }
            }
        }
#if defined(NK_PHYSICS) && defined(NK_AUDIO)
        if (request.smoke && request.smoke_interactions &&
            (!confirmed_present || !interaction_probe_requested || interaction_probe_stage != 9 || !interaction_probe_rejected ||
                !jump_probe_saw_airborne || jump_probe_airborne_frames < 30 || jump_probe_landings != 3))
            return std::unexpected("native interaction and airborne-audio smoke incomplete");
#endif
        if (request.smoke && !request.smoke_interactions && (!confirmed_present || !probe_applied || !flashlight_probe))
            return std::unexpected("reference presentation or input probe incomplete");
        if (request.smoke) {
            if (!request.smoke_interactions) report["input_probe"] = probe_applied;
#if defined(NK_PHYSICS) && defined(NK_AUDIO)
            if (request.smoke_interactions) {
                report["interaction_probe"] = true;
                report["interaction_probe_actions"] = 5;
                report["second_pickup_rejected"] = interaction_probe_rejected;
                report["final_hands_empty"] = !interactions->held();
                report["jump_airborne_audio_checked"] = jump_probe_saw_airborne;
                report["airborne_frames_checked"] = jump_probe_airborne_frames;
                report["landing_transitions_checked"] = jump_probe_landings;
                report["pre_jump_footstep_events"] = jump_probe_presteps;
            }
#endif
            if (has_flashlight && !request.smoke_interactions) report["flashlight_probe"] = flashlight_probe;
        }
        report["rendering"] = session.lighting_info();
        report["window"] = "wayland";
        if (editor_window) report["vram"] = session.memory_budget();
#ifdef NK_AUDIO
        if (audio_mixer) {
            const auto actual = audio_mixer->quality();
            const auto stats = audio_mixer->device_report();
            report["audio"] = {{"status", "playing"}, {"backend", stats.backend},
                {"profile", actual == world::AudioQuality::room ? "room" :
                    actual == world::AudioQuality::binaural ? "binaural" : "stereo"},
                {"callbacks", stats.callbacks}, {"ring_underrun_frames", stats.underrun_frames}};
        }
#endif
        if (request.physics_camera) report["controller"] = "physics";
        report["presented_frames"] = session.presented_frames() - presented_at_start;
        return report.dump();
    }

    if (!session.set_output(nullptr, requested)) return std::unexpected("could not create offscreen output");
    session.set_camera(settings, pose);
    session.update_lights(source.world, pose, request.light_time, request.flashlight);
    report["rendering"] = session.lighting_info();
    report["width"] = requested.width;
    report["height"] = requested.height;
    if (capture) {
        // Prime deferred Filament shader pipelines before the framebuffer transfer.
        if (!session.draw() || !session.wait()) return std::unexpected("could not prime the reference frame");
        using Descriptor = filament::backend::PixelBufferDescriptor;
        Descriptor readback{pixels.data(), pixels.size(), Descriptor::PixelDataFormat::RGBA,
            Descriptor::PixelDataType::UBYTE, [](void*, std::size_t, void* state) {
                *static_cast<bool*>(state) = true;
            }, &released};
        if (!session.draw(&readback) || !session.wait() || !released || pixels[3] != 255) {
            return std::unexpected("reference framebuffer readback failed");
        }
        if (!write_png(request.output.string().c_str(), requested, pixels.data())) {
            return std::unexpected("cannot write reference PNG");
        }
        report["output"] = request.output.generic_string();
    } else {
        for (std::uint32_t i = 0; i < request.warmup; ++i) {
            if (!session.draw() || !session.wait()) return std::unexpected("benchmark warmup frame failed");
        }
        using Clock = std::chrono::steady_clock;
        using Ms = std::chrono::duration<double, std::milli>;
        std::vector<double> samples;
        std::vector<std::pair<Clock::time_point, Clock::time_point>> submission;
        std::map<std::int64_t, double> gpu_reports;
        auto cpu = json::array();
        auto latency = json::array();
        auto collect_gpu = [&] {
            for (const auto& frame : session.frame_history()) {
                if (frame.gpuFrameDuration > 0) {
                    gpu_reports[frame.beginFrame] = static_cast<double>(frame.gpuFrameDuration) / 1e6;
                }
            }
        };
        for (std::uint32_t i = 0; i < request.frames; ++i) {
            const auto start = Clock::now();
            const auto cpu_start = thread_cpu_ns();
            if (!session.draw()) return std::unexpected("benchmark frame submission failed");
            const auto cpu_end = thread_cpu_ns();
            const auto submitted = Clock::now();
            if (!session.wait()) return std::unexpected("benchmark frame completion failed");
            const auto completed = Clock::now();
            samples.push_back(Ms(completed - start).count());
            latency.push_back(Ms(completed - submitted).count());
            cpu.push_back(cpu_start < 0 || cpu_end < cpu_start ? json(nullptr) :
                json(static_cast<double>(cpu_end - cpu_start) / 1e6));
            submission.emplace_back(start, submitted);
            collect_gpu();
        }
        report["device_local_heap_estimates"] = session.memory_budget();
        // Drain timing history and measure throughput separately with up to eight frames in flight.
        const auto throughput_start = Clock::now();
        for (std::uint32_t i = 0; i < request.frames; ++i) {
            if (!session.draw() && (!session.wait() || !session.draw()))
                return std::unexpected("benchmark throughput frame failed");
            if ((i + 1) % 8 == 0 && !session.wait())
                return std::unexpected("benchmark throughput batch failed");
        }
        if (!session.wait()) return std::unexpected("benchmark throughput completion failed");
        report["throughput_fps"] = 1000.0 * request.frames / Ms(Clock::now() - throughput_start).count();
        collect_gpu();
        auto gpu = json::array();
        for (const auto& [start, submitted] : submission) {
            const auto stamp = std::chrono::duration_cast<std::chrono::nanoseconds>(start.time_since_epoch()).count();
            const auto end = std::chrono::duration_cast<std::chrono::nanoseconds>(submitted.time_since_epoch()).count();
            const auto match = gpu_reports.lower_bound(stamp);
            gpu.push_back(match != gpu_reports.end() && match->first <= end ? json(match->second) : json(nullptr));
        }
        report["caller_cpu_ms"] = std::move(cpu);
        report["after_end_frame_until_completion_ms"] = std::move(latency);
        report["gpu_execution_ms"] = std::move(gpu);
        auto sorted = samples;
        std::ranges::sort(sorted);
        const auto rank = [&](std::size_t percentage) {
            return sorted[((sorted.size() * percentage + 99) / 100) - 1];
        };
        report["measurement"] = "cpu_wall_ms_submit_and_wait";
        report["warmup_frames"] = request.warmup;
        report["frames"] = request.frames;
        report["frametimes_ms"] = samples;
        report["mean_ms"] = std::accumulate(samples.begin(), samples.end(), 0.0) / static_cast<double>(samples.size());
        report["min_ms"] = sorted.front();
        report["max_ms"] = sorted.back();
        report["p50_ms"] = rank(50);
        report["p95_ms"] = rank(95);
        report["p99_ms"] = rank(99);
    }
    return report.dump();
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

world::Result<std::string> run_scene(world::Scene& source, const SceneRequest& request) {
    return run_scene_impl(source, request);
}

world::Result<std::string> EditorSurface::play(platform::Window& window, const world::Scene& source,
    std::string_view camera_id, std::string_view editor_debug_view,
    filament::View& interface, const std::function<bool(float)>& play_ui,
    const std::function<void(const SDL_Event&)>& event_handler, PlayProbe probe) try {
    if (window.native_window() != state_->window || !state_->target)
        return std::unexpected("Play requires an active editor viewport");
    const auto physics = std::ranges::any_of(source.world.ids(), [&](const auto& id) {
        return source.world.find(id)->physics.has_value();
    });
#ifndef NK_PHYSICS
    if (physics) return std::unexpected("Rebuild with NK_PHYSICS=ON to play physics scenes");
#endif
#ifndef NK_AUDIO
    if (source.audio) return std::unexpected("Rebuild with NK_AUDIO=ON to play audio scenes");
#endif
    auto runtime = world::clone_scene(source);
    if (!runtime) return std::unexpected(runtime.error());
    SceneRequest request;
    request.action = SceneAction::play;
    request.camera = camera_id;
    request.physics_camera = physics;
    request.smoke = probe != PlayProbe::none;
    request.smoke_interactions = probe == PlayProbe::interaction;
    if (!wait()) return std::unexpected("Could not retire the edit frame");

    auto& session = state_->session;
    session.clear_scene();
    session.view().setRenderTarget(nullptr);
    SDL_SetWindowTitle(state_->window, "NACHTKERN Editor · Playing · Esc to Stop");
    const auto result = run_scene_impl(*runtime, request, &window, &session, &interface, play_ui, event_handler);
    window.release_mouse();
    const auto restored = load(source, editor_debug_view);
    session.view().setRenderTarget(state_->target);
    session.view().setViewport({0, 0, state_->viewport.width, state_->viewport.height});
    if (!restored) return std::unexpected("Could not restore edit viewport: " + restored.error());
    if (!result || probe == PlayProbe::none) return result;
    auto report = nlohmann::json::parse(*result);
    const auto original = world::serialize_scene(source);
    const auto mutated = world::serialize_scene(*runtime);
    if (!original || !mutated) return std::unexpected("Could not verify Play snapshot isolation");
    report["runtime_scene_changed"] = *original != *mutated;
    report["mouse_released"] = !SDL_GetWindowRelativeMouseMode(state_->window);
    return report.dump();
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

}

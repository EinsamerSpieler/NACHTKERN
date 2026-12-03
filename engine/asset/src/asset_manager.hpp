// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nk/world/scene.hpp>

#include <filesystem>
#include <utils/Entity.h>
#include <map>
#include <memory>
#include <string_view>

namespace filament {
class Engine;
class Scene;
class Texture;
namespace gltfio {
class AssetLoader;
class FilamentAsset;
class MaterialProvider;
class TextureProvider;
}
}

namespace nk::asset {

struct AssetInfo {
    std::string path;
    std::size_t instances{};
    std::size_t meshes{};
    std::size_t materials{};
    std::size_t textures{};
};

[[nodiscard]] world::Result<AssetInfo> inspect(const std::filesystem::path& root, std::string_view path);

class AssetManager final {
public:
    AssetManager(filament::Engine& engine, filament::Scene& scene);
    ~AssetManager();
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    [[nodiscard]] world::Result<std::vector<AssetInfo>> populate(const world::Scene& source, bool base_color_only = false, bool track_transforms = false, bool track_picking = false);
    [[nodiscard]] std::string_view owner(utils::Entity entity) const;
    world::Result<void> update_transforms(const world::World& world);
    world::Result<void> preview_transform(const world::World& world, std::string_view id,
        const world::TransformComponent& value);

private:
    struct DestroyAsset {
        filament::gltfio::AssetLoader* loader;
        void operator()(const filament::gltfio::FilamentAsset* asset) const;
    };
    filament::Engine& engine_;
    filament::Scene& scene_;
    std::unique_ptr<filament::gltfio::MaterialProvider> materials_;
    std::unique_ptr<filament::gltfio::TextureProvider> decoder_;
    filament::gltfio::AssetLoader* loader_{};
    filament::Texture* neutral_sampler_{};
    bool populated_{};
    std::map<std::string, utils::Entity> roots_;
    std::map<utils::Entity, std::string> pick_owners_;
    std::map<std::filesystem::path, std::unique_ptr<filament::gltfio::FilamentAsset, DestroyAsset>> assets_;
};

}

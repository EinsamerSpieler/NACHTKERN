// SPDX-License-Identifier: MPL-2.0
#include "asset_manager.hpp"

#include <nlohmann/json.hpp>

#include <backend/PixelBufferDescriptor.h>
#include <filament/Engine.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/Scene.h>
#include <filament/TransformManager.h>
#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/FilamentInstance.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/materials/uberarchive.h>

#include <cgltf.h>
#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <charconv>
#include <cstring>
#include <stdexcept>
#include <set>

namespace nk::asset {
namespace {

using world::Result;
namespace fs = std::filesystem;
using namespace filament::gltfio;
constexpr std::size_t max_file = 32 * 1024 * 1024;
constexpr std::size_t max_model_bytes = 96 * 1024 * 1024;

struct Source {
    std::string model;
    std::map<std::string, std::string> files;
    AssetInfo info;
};

Result<std::string> uri_path(std::string_view value) {
    std::string result;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '%') {
            result += value[i];
            continue;
        }
        if (value.size() - i < 3) return std::unexpected("invalid percent escape");
        unsigned byte{};
        const auto first = value.data() + i + 1;
        const auto parsed = std::from_chars(first, first + 2, byte, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != first + 2) return std::unexpected("invalid percent escape");
        result += static_cast<char>(byte);
        i += 2;
    }
    if (!world::safe_relative_path(result)) return std::unexpected("unsafe glTF resource URI: " + std::string(value));
    return result;
}

Result<std::size_t> data_length(std::string_view uri) {
    const auto comma = uri.find(',');
    if (comma == std::string_view::npos || !uri.substr(0, comma).ends_with(";base64")) {
        return std::unexpected("unsupported glTF data URI");
    }
    auto base64 = uri.substr(comma + 1);
    if (base64.empty() || base64.size() % 4 != 0) return std::unexpected("invalid glTF base64 length");
    const auto bytes = base64.size() / 4 * 3;
    std::size_t padding{};
    if (base64.ends_with('=')) { base64.remove_suffix(1); ++padding; }
    if (base64.ends_with('=')) { base64.remove_suffix(1); ++padding; }
    if (!std::ranges::all_of(base64, [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/';
    })) return std::unexpected("invalid glTF base64 character");
    return bytes - padding;
}

std::string buffer_uri(std::string_view bytes) {
    constexpr std::string_view encoding = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string uri = "data:application/octet-stream;base64,";
    uri.reserve(uri.size() + ((bytes.size() + 2) / 3) * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const auto first = static_cast<unsigned char>(bytes[i]);
        const unsigned second = i + 1 < bytes.size() ? static_cast<unsigned char>(bytes[i + 1]) : 0;
        const unsigned third = i + 2 < bytes.size() ? static_cast<unsigned char>(bytes[i + 2]) : 0;
        uri += encoding[first >> 2];
        uri += encoding[((first & 3u) << 4) | (second >> 4)];
        uri += i + 1 < bytes.size() ? encoding[((second & 15u) << 2) | (third >> 6)] : '=';
        uri += i + 2 < bytes.size() ? encoding[third & 63u] : '=';
    }
    return uri;
}

std::string serialize_model(const nlohmann::json& document, const cgltf_data& source) {
    auto json = document.dump();
    if (source.file_type != cgltf_file_type_glb) return json;
    json.append((4 - json.size() % 4) % 4, ' ');
    const std::string_view bin = source.bin
        ? std::string_view(static_cast<const char*>(source.bin), source.bin_size) : std::string_view{};
    std::string output("glTF");
    const auto append_uint = [&](std::size_t value) {
        for (unsigned shift = 0; shift < 32; shift += 8)
            output.push_back(static_cast<char>((value >> shift) & 255));
    };
    append_uint(2);
    append_uint(20 + json.size() + (bin.empty() ? 0 : 8 + bin.size()));
    append_uint(json.size());
    output += "JSON";
    output += json;
    if (!bin.empty()) {
        append_uint(bin.size());
        output.append("BIN\0", 4);
        output += bin;
    }
    return output;
}

bool valid_image(const unsigned char* data, std::size_t size, std::size_t& decoded_total) {
    constexpr unsigned char png_signature[]{137, 80, 78, 71, 13, 10, 26, 10};
    if (!data || size < 8 || size > max_file ||
        (std::memcmp(data, png_signature, sizeof(png_signature)) != 0 && !(data[0] == 255 && data[1] == 216))) return false;
    int x{}, y{}, channels{};
    if (!stbi_info_from_memory(data, static_cast<int>(size), &x, &y, &channels) ||
        x < 1 || y < 1 || x > 4096 || y > 4096) return false;
    const auto decoded_bytes = static_cast<std::size_t>(x) * static_cast<std::size_t>(y) * 4;
    if (decoded_total + decoded_bytes > 128 * 1024 * 1024) return false;
    decoded_total += decoded_bytes;
    const std::unique_ptr<unsigned char, decltype(&stbi_image_free)> image(
        stbi_load_from_memory(data, static_cast<int>(size), &x, &y, &channels, 0), stbi_image_free);
    return static_cast<bool>(image);
}

Result<Source> preflight(const fs::path& path, bool base_color_only) {
    auto bytes = world::read_file(path, max_file);
    if (!bytes) return std::unexpected(bytes.error());
    Source source{std::move(*bytes), {}, {}};
    cgltf_options options{};
    cgltf_data* parsed{};
    if (cgltf_parse(&options, source.model.data(), source.model.size(), &parsed) != cgltf_result_success) {
        return std::unexpected("malformed glTF or GLB");
    }
    const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> model(parsed, cgltf_free);
    std::vector<std::set<std::string>> keys;
    auto document = nlohmann::json::parse(std::string_view(model->json, model->json_size),
        [&](int depth, nlohmann::json::parse_event_t event, nlohmann::json& value) {
            using Event = nlohmann::json::parse_event_t;
            if (depth > 64) throw std::runtime_error("glTF JSON nesting exceeds 64 levels");
            if (event == Event::object_start) keys.emplace_back();
            if (event == Event::object_end) keys.pop_back();
            if (event == Event::key && !keys.back().insert(value.get<std::string>()).second)
                throw std::runtime_error("duplicate glTF JSON key");
            return true;
        });
    if (!model->asset.version || std::string_view(model->asset.version) != "2.0" ||
        (model->asset.min_version && std::string_view(model->asset.min_version) != "2.0") ||
        model->nodes_count > 4096 || model->meshes_count == 0 || model->meshes_count > 4096 ||
        model->buffers_count > 256 || model->images_count > 256) {
        return std::unexpected("unsupported glTF version, empty mesh list or model limit exceeded");
    }
    for (std::size_t i = 0; i < model->extensions_required_count; ++i) {
        const std::string_view extension = model->extensions_required[i];
        if (extension != "KHR_materials_unlit" && extension != "KHR_texture_transform") {
            return std::unexpected("unsupported required glTF extension: " + std::string(extension));
        }
    }
    for (std::size_t i = 0; i < model->nodes_count; ++i) {
        const cgltf_node* node = &model->nodes[i];
        for (std::size_t depth = 0; node; ++depth, node = node->parent) {
            if (depth >= 256) return std::unexpected("glTF hierarchy exceeds depth limit or contains a cycle");
        }
    }

    std::size_t total_bytes = source.model.size();
    const auto external = [&](const char* uri) -> Result<const std::string*> {
        if (const auto cached = source.files.find(uri); cached != source.files.end()) return &cached->second;
        auto relative = uri_path(uri);
        if (!relative) return std::unexpected(relative.error());
        auto file = world::resolve_asset(path.parent_path(), *relative);
        if (!file) return std::unexpected(file.error());
        auto data = world::read_file(*file, max_file);
        if (!data) return std::unexpected(data.error());
        total_bytes += data->size();
        if (total_bytes > max_model_bytes) return std::unexpected("model resources exceed size limit");
        return &source.files.emplace(uri, std::move(*data)).first->second;
    };

    bool normalize_buffers = false;
    for (std::size_t i = 0; i < model->buffers_count; ++i) {
        auto& buffer = model->buffers[i];
        if (buffer.size == 0 || buffer.size > max_file) return std::unexpected("invalid glTF buffer size");
        if (!buffer.uri) {
            if (i != 0 || model->bin_size < buffer.size) return std::unexpected("missing GLB buffer");
            continue;
        }
        const std::string_view uri = buffer.uri;
        if (uri.starts_with("data:")) {
            auto size = data_length(uri);
            if (!size || *size != buffer.size) return std::unexpected("invalid glTF embedded buffer length");
        } else {
            auto data = external(buffer.uri);
            if (!data) return std::unexpected(data.error());
            if ((*data)->size() != buffer.size) return std::unexpected("external buffer length differs from glTF");
            buffer.data = const_cast<char*>((*data)->data());
            // The desktop SDK opens external buffers directly. Embed the already
            // verified bytes before handing over the model to prevent another read.
            document.at("buffers").at(i)["uri"] = buffer_uri(**data);
            normalize_buffers = true;
        }
    }
    for (std::size_t i = 0; i < model->buffer_views_count; ++i) {
        const auto& view = model->buffer_views[i];
        if (view.has_meshopt_compression || !view.buffer || view.offset > view.buffer->size ||
            view.size > view.buffer->size - view.offset) return std::unexpected("invalid or compressed glTF buffer view");
    }
    for (std::size_t i = 0; i < model->accessors_count; ++i) {
        const auto& accessor = model->accessors[i];
        if (accessor.count == 0 || accessor.count > max_file || accessor.offset > max_file || accessor.stride > max_file ||
            (accessor.is_sparse && (accessor.sparse.count > accessor.count ||
                accessor.sparse.indices_byte_offset > max_file || accessor.sparse.values_byte_offset > max_file))) {
            return std::unexpected("glTF accessor outside supported bounds");
        }
    }
    for (std::size_t i = 0; i < model->meshes_count; ++i) {
        const auto& mesh = model->meshes[i];
        for (std::size_t j = 0; j < mesh.primitives_count; ++j) {
            if (mesh.primitives[j].has_draco_mesh_compression) return std::unexpected("Draco compression is unsupported");
        }
    }
    if (cgltf_load_buffers(&options, model.get(), nullptr) != cgltf_result_success ||
        cgltf_validate(model.get()) != cgltf_result_success) {
        return std::unexpected("invalid glTF buffer, accessor or hierarchy");
    }
    std::size_t decoded_total{};
    for (std::size_t i = 0; i < model->images_count; ++i) {
        const auto& image = model->images[i];
        bool valid{};
        if (image.buffer_view) {
            valid = valid_image(cgltf_buffer_view_data(image.buffer_view), image.buffer_view->size, decoded_total);
        } else if (image.uri && std::string_view(image.uri).starts_with("data:")) {
            auto size = data_length(image.uri);
            if (!size || *size > max_file) return std::unexpected("invalid embedded glTF image");
            void* buffer{};
            if (cgltf_load_buffer_base64(&options, *size, std::strchr(image.uri, ',') + 1, &buffer) == cgltf_result_success) {
                const std::unique_ptr<void, decltype(&std::free)> decoded(buffer, std::free);
                valid = valid_image(static_cast<const unsigned char*>(buffer), *size, decoded_total);
            }
        } else if (image.uri) {
            auto data = external(image.uri);
            if (!data) return std::unexpected(data.error());
            valid = valid_image(reinterpret_cast<const unsigned char*>((*data)->data()), (*data)->size(), decoded_total);
        }
        if (!valid) return std::unexpected("corrupt or unsupported glTF image");
    }
    if (base_color_only) {
        auto& materials = document["materials"];
        for (auto& material : materials) {
            material["extensions"]["KHR_materials_unlit"] = nlohmann::json::object();
            material.erase("emissiveFactor");
            material.erase("emissiveTexture");
        }
        auto& extensions = document["extensionsUsed"];
        if (std::ranges::find(extensions, "KHR_materials_unlit") == extensions.end())
            extensions.push_back("KHR_materials_unlit");
    }
    if (normalize_buffers || base_color_only) source.model = serialize_model(document, *model);
    source.info.meshes = model->meshes_count;
    source.info.materials = model->materials_count;
    source.info.textures = model->textures_count;
    return source;
}

}

Result<AssetInfo> inspect(const fs::path& root, std::string_view path) try {
    const auto resolved = world::resolve_asset(root, path);
    if (!resolved) return std::unexpected(resolved.error());
    auto source = preflight(*resolved, false);
    if (!source) return std::unexpected(std::string(path) + ": " + source.error());
    source->info.path = path;
    return std::move(source->info);
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

AssetManager::AssetManager(filament::Engine& engine, filament::Scene& scene)
    : engine_(engine), scene_(scene),
      materials_(createUbershaderProvider(&engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE)),
      decoder_(createStbProvider(&engine)) {
    if (materials_ && decoder_) loader_ = AssetLoader::create({&engine, materials_.get()});
}

AssetManager::~AssetManager() {
    for (const auto& entry : assets_) {
        const auto& asset = entry.second;
        scene_.removeEntities(asset->getEntities(), asset->getEntityCount());
    }
    assets_.clear();
    if (neutral_sampler_) engine_.destroy(neutral_sampler_);
    if (loader_) AssetLoader::destroy(&loader_);
    if (materials_) materials_->destroyMaterials();
}

void AssetManager::DestroyAsset::operator()(const FilamentAsset* asset) const {
    loader->destroyAsset(asset);
}

world::Result<void> AssetManager::update_transforms(const world::World& world) {
    auto& transforms = engine_.getTransformManager();
    for (const auto& [id, root] : roots_) {
        auto source = world.world_matrix(id);
        if (!source) return std::unexpected(source.error());
        filament::math::mat4 matrix;
        for (std::size_t col = 0; col < 4; ++col)
            for (std::size_t row = 0; row < 4; ++row)
                matrix[col][row] = (*source)[col * 4 + row];
        transforms.setTransform(transforms.getInstance(root), matrix);
    }
    return {};
}

world::Result<void> AssetManager::preview_transform(const world::World& world, std::string_view id,
    const world::TransformComponent& value) {
    const auto found = roots_.find(std::string(id));
    if (found == roots_.end()) return {};
    const auto entity = world.find(id);
    if (!entity) return std::unexpected("transform preview entity no longer exists");
    world::Matrix composed = world::local_matrix(value);
    if (entity->parent) {
        const auto parent = world.world_matrix(*entity->parent);
        if (!parent) return std::unexpected(parent.error());
        world::Matrix result{};
        for (std::size_t column = 0; column < 4; ++column)
            for (std::size_t row = 0; row < 4; ++row)
                for (std::size_t k = 0; k < 4; ++k)
                    result[column * 4 + row] += (*parent)[k * 4 + row] * composed[column * 4 + k];
        composed = result;
    }
    filament::math::mat4 matrix;
    for (std::size_t column = 0; column < 4; ++column)
        for (std::size_t row = 0; row < 4; ++row)
            matrix[column][row] = composed[column * 4 + row];
    auto& transforms = engine_.getTransformManager();
    transforms.setTransform(transforms.getInstance(found->second), matrix);
    return {};
}

std::string_view AssetManager::owner(utils::Entity entity) const {
    const auto found = pick_owners_.find(entity);
    return found == pick_owners_.end() ? std::string_view{} : found->second;
}

Result<std::vector<AssetInfo>> AssetManager::populate(const world::Scene& source, bool base_color_only, bool track_transforms, bool track_picking) try {
    if (!loader_ || populated_) return std::unexpected("asset manager cannot populate this scene");
    populated_ = true;
    struct Placement {
        std::string label;
        std::vector<world::Matrix> matrices;
        std::vector<std::string> ids;
    };
    std::map<fs::path, Placement> plan;
    for (const auto& id : source.world.ids()) {
        const auto entity = source.world.find(id);
        if (!entity->asset) continue;
        auto file = world::resolve_asset(source.root, *entity->asset);
        if (!file) return std::unexpected(file.error());
        auto matrix = source.world.world_matrix(id);
        if (!matrix) return std::unexpected(matrix.error());
        auto& placement = plan[*file];
        if (placement.label.empty()) placement.label = *entity->asset;
        placement.matrices.push_back(*matrix);
        if (track_transforms || track_picking) placement.ids.push_back(id);
    }

    if (!plan.empty()) {
        // The v1.81.0 archive declares these descriptors on its no-coat
        // variants, but its provider leaves them unbound.
        using Texture = filament::Texture;
        neutral_sampler_ = Texture::Builder().width(1).height(1).levels(1)
            .sampler(Texture::Sampler::SAMPLER_2D).format(Texture::InternalFormat::RGBA8).build(engine_);
        static constexpr std::array<std::uint8_t, 4> normal{128, 128, 255, 255};
        neutral_sampler_->setImage(engine_, 0, Texture::PixelBufferDescriptor{
            normal.data(), normal.size(), Texture::Format::RGBA, Texture::Type::UBYTE});
    }

    std::vector<AssetInfo> report;
    auto& transforms = engine_.getTransformManager();
    for (const auto& [path, placement] : plan) {
        auto data = preflight(path, base_color_only);
        if (!data) return std::unexpected(placement.label + ": " + data.error());
        std::vector<FilamentInstance*> instances(placement.matrices.size());
        std::unique_ptr<FilamentAsset, DestroyAsset> asset(
            loader_->createInstancedAsset(reinterpret_cast<const std::uint8_t*>(data->model.data()),
                static_cast<std::uint32_t>(data->model.size()), instances.data(), instances.size()),
            DestroyAsset{loader_});
        if (!asset || asset->getRenderableEntityCount() == 0) return std::unexpected("model has no renderables: " + placement.label);

        for (auto* instance : instances) {
            for (std::size_t i = 0; i < instance->getMaterialInstanceCount(); ++i) {
                auto* material = instance->getMaterialInstances()[i];
                for (const char* name : {"clearCoatMap", "clearCoatRoughnessMap", "clearCoatNormalMap"}) {
                    if (material->getMaterial()->hasParameter(name))
                        material->setParameter(name, neutral_sampler_, filament::TextureSampler{});
                }
            }
        }

        ResourceConfiguration configuration{};
        configuration.engine = &engine_;
        configuration.normalizeSkinningWeights = true;
        ResourceLoader resources(configuration);
        resources.addTextureProvider("image/png", decoder_.get());
        resources.addTextureProvider("image/jpeg", decoder_.get());
        for (auto& [uri, contents] : data->files) {
            auto buffer = std::make_unique<std::string>(std::move(contents));
            ResourceLoader::BufferDescriptor descriptor(buffer->data(), buffer->size(),
                [](void*, std::size_t, void* storage) { delete static_cast<std::string*>(storage); }, buffer.get());
            buffer.release();
            resources.addResourceData(uri.c_str(), std::move(descriptor));
        }
        if (!resources.loadResources(asset.get())) return std::unexpected("Filament resource load failed: " + placement.label);
        for (std::size_t i = 0; i < instances.size(); ++i) {
            const auto root = transforms.getInstance(instances[i]->getRoot());
            filament::math::mat4 matrix;
            for (std::size_t col = 0; col < 4; ++col)
                for (std::size_t row = 0; row < 4; ++row)
                    matrix[col][row] = placement.matrices[i][col * 4 + row];
            transforms.setTransform(root, matrix);
            if (track_transforms) roots_.emplace(placement.ids[i], instances[i]->getRoot());
            if (track_picking) {
                const auto* nodes = instances[i]->getEntities();
                for (std::size_t node = 0; node < instances[i]->getEntityCount(); ++node)
                    pick_owners_.emplace(nodes[node], placement.ids[i]);
            }
        }
        asset->releaseSourceData();
        auto& stored = assets_.emplace(path, std::move(asset)).first->second;
        scene_.addEntities(stored->getEntities(), stored->getEntityCount());
        data->info.path = placement.label;
        data->info.instances = instances.size();
        report.push_back(std::move(data->info));
    }
    return report;
} catch (const std::exception& error) {
    return std::unexpected(error.what());
}

}

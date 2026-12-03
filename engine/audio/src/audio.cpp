// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/audio.hpp>

#include <miniaudio.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

#ifdef NK_STEAM_AUDIO
#include "steam_effect.hpp"
#endif

namespace nk::audio {
namespace {
constexpr unsigned block_frames = 256;
constexpr unsigned queue_frames = 2048;
constexpr std::array backends{ma_backend_pulseaudio, ma_backend_alsa, ma_backend_jack,
    ma_backend_oss, ma_backend_sndio};
static_assert(std::atomic<unsigned>::is_always_lock_free);

std::string error(ma_result result) { return ma_result_description(result); }

ma_result open_context(ma_context& context, std::string_view backend) {
    if (backend.empty()) {
#ifdef __linux__
        auto candidates = backends;
        return ma_context_init(candidates.data(), candidates.size(), nullptr, &context);
#else
        return ma_context_init(nullptr, 0, nullptr, &context);
#endif
    }
    const auto match = std::ranges::find_if(backends, [&](auto value) {
        return backend == ma_get_backend_name(value);
    });
    if (match == backends.end()) return MA_INVALID_ARGS;
    auto selected = *match;
    return ma_context_init(&selected, 1, nullptr, &context);
}

struct Voice {
    ma_sound sound{};
    bool initialized{};
    ma_decoder decoder{};
    bool decoder_initialized{};
    bool playing{};
    bool audible{};
    bool loop{};
    bool spatial{};
    bool transient{};
    unsigned priority{};
    std::string id;
    float volume{1};
    float pitch{1};
    double virtual_cursor{};
    ma_uint64 length{};
    world::Vec3 position{};
#ifdef NK_STEAM_AUDIO
    std::unique_ptr<SteamEffect> spatial_effect;
    unsigned tail_frames{};
#endif
    ~Voice() {
        if (initialized) ma_sound_uninit(&sound);
        if (decoder_initialized) ma_decoder_uninit(&decoder);
    }
};

bool valid_vector(world::Vec3 value) {
    return std::ranges::all_of(value, [](double x) { return std::isfinite(x) && std::abs(x) <= 1e9; });
}
}

struct Mixer::State {
    ma_engine engine{};
    bool initialized{};
    std::array<ma_sound_group, 6> groups{};
    unsigned group_count{};
    std::map<std::string, std::unique_ptr<Voice>, std::less<>> voices;
    unsigned max_voices{32};
    world::AudioQuality quality{world::AudioQuality::stereo};
#ifdef NK_STEAM_AUDIO
    SteamSpatial steam;
#endif
    world::Vec3 listener{};
    mutable std::mutex control;
    std::mutex lifecycle;
    ma_context context{};
    ma_device device{};
    ma_pcm_rb queue{};
    bool live{};
    std::jthread producer;
    std::atomic<unsigned> underruns{}, callbacks{}, max_ns{};

    ~State() {
        voices.clear();
        while (group_count) ma_sound_group_uninit(&groups[--group_count]);
        if (initialized) ma_engine_uninit(&engine);
    }

    static void callback(ma_device* device, void* output, const void*, ma_uint32 frames) noexcept {
        const auto begin = std::chrono::steady_clock::now();
        auto& self = *static_cast<State*>(device->pUserData);
        auto* samples = static_cast<float*>(output);
        ma_uint32 done = 0;
        while (done < frames) {
            ma_uint32 available = frames - done;
            void* ptr{};
            if (ma_pcm_rb_acquire_read(&self.queue, &available, &ptr) != MA_SUCCESS || !available) break;
            std::memcpy(samples + 2 * done, ptr, 2 * available * sizeof(float));
            ma_pcm_rb_commit_read(&self.queue, available);
            done += available;
        }
        if (done < frames) {
            std::fill_n(samples + 2 * done, 2 * (frames - done), 0.0F);
            self.underruns.fetch_add(frames - done, std::memory_order_relaxed);
        }
        self.callbacks.fetch_add(1, std::memory_order_relaxed);
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - begin).count();
        if (ns > self.max_ns.load(std::memory_order_relaxed))
            self.max_ns.store(static_cast<unsigned>(std::min<long long>(ns, UINT32_MAX)), std::memory_order_relaxed);
    }

    void mix(float* out, unsigned frames) {
        std::array<Voice*, 256> candidates{};
        unsigned count = 0;
        for (auto& [id, voice] : voices) {
            if (voice->audible && ma_sound_at_end(&voice->sound) && !voice->loop) {
                voice->playing = false;
                voice->audible = false;
#ifdef NK_STEAM_AUDIO
                if (voice->spatial_effect) voice->tail_frames = sample_rate * 3 / 2;
#endif
            }
            if (voice->playing
#ifdef NK_STEAM_AUDIO
                || voice->tail_frames
#endif
            ) candidates[count++] = voice.get();
        }
        const auto score = [this](const Voice* voice) {
            double square_distance = 0;
            if (voice->spatial) for (unsigned i = 0; i < 3; ++i) {
                const auto offset = voice->position[i] - listener[i];
                square_distance += offset * offset;
            }
            return static_cast<double>(voice->volume) / std::max(1.0, std::sqrt(square_distance));
        };
        std::sort(candidates.begin(), candidates.begin() + count, [&](const Voice* left, const Voice* right) {
            if (left->playing != right->playing) return left->playing;
            if (left->priority != right->priority) return left->priority > right->priority;
            const auto left_score = score(left), right_score = score(right);
            return left_score != right_score ? left_score > right_score : left->id < right->id;
        });
        for (unsigned i = 0; i < count; ++i) {
            auto& voice = *candidates[i];
#ifdef NK_STEAM_AUDIO
            if (auto* effect = voice.spatial_effect.get()) {
                const bool enabled = i < std::min(max_voices, 16U);
                if (effect->enabled != enabled) effect->reset();
                effect->enabled = enabled;
                effect->wet_enabled = i < 4U;
                if (!voice.playing) {
                    if (voice.tail_frames <= frames || !enabled) {
                        voice.tail_frames = 0;
                        effect->enabled = false;
                    } else {
                        voice.tail_frames -= frames;
                    }
                    continue;
                }
            }
#endif
            if (i < max_voices
#ifdef NK_STEAM_AUDIO
                && (!voice.spatial_effect || voice.spatial_effect->enabled)
#endif
            ) {
                if (!voice.audible) {
                    if (voice.virtual_cursor > 0) ma_sound_seek_to_pcm_frame(&voice.sound, static_cast<ma_uint64>(voice.virtual_cursor));
                    ma_sound_start(&voice.sound);
                    voice.audible = true;
                }
            } else {
                if (voice.audible) {
                    ma_uint64 cursor{};
                    ma_sound_stop(&voice.sound);
                    ma_sound_get_cursor_in_pcm_frames(&voice.sound, &cursor);
                    voice.virtual_cursor = static_cast<double>(cursor);
                    voice.audible = false;
                }
                voice.virtual_cursor += static_cast<double>(frames) * voice.pitch;
                const auto length = static_cast<double>(voice.length);
                if (length > 0 && voice.virtual_cursor >= length) {
                    if (voice.loop) voice.virtual_cursor = std::fmod(voice.virtual_cursor, length);
                    else voice.playing = false;
                }
            }
        }
        ma_uint64 read{};
        std::fill_n(out, 2 * frames, 0.0F);
        ma_engine_read_pcm_frames(&engine, out, frames, &read);
        std::fill(out + 2 * read, out + 2 * frames, 0.0F);
        for (unsigned i = 0; i < 2 * frames; ++i)
            out[i] = std::isfinite(out[i]) ? std::clamp(out[i], -1.0F, 1.0F) : 0.0F;
        std::erase_if(voices, [](const auto& entry) {
            const auto& voice = *entry.second;
            if (!voice.transient || voice.playing || voice.audible) return false;
#ifdef NK_STEAM_AUDIO
            if (voice.tail_frames) return false;
#endif
            return true;
        });
    }

    bool fill_queue() {
        if (ma_pcm_rb_available_write(&queue) < block_frames) return false;
        ma_uint32 frames = block_frames;
        void* output{};
        if (ma_pcm_rb_acquire_write(&queue, &frames, &output) != MA_SUCCESS || !frames) return false;
        mix(static_cast<float*>(output), frames);
        ma_pcm_rb_commit_write(&queue, frames);
        return true;
    }
};

Mixer::Mixer(std::unique_ptr<State> state) : state_(std::move(state)) {}
Mixer::~Mixer() { stop_device(); }

world::Result<std::unique_ptr<Mixer>> Mixer::create(const world::AudioSettings& settings) try {
    if (!settings.max_voices || settings.max_voices > 256)
        return std::unexpected("invalid mixer voice budget");
    auto state = std::make_unique<State>();
    auto config = ma_engine_config_init();
    config.noDevice = MA_TRUE;
    config.channels = 2;
    config.sampleRate = sample_rate;
    const auto result = ma_engine_init(&config, &state->engine);
    if (result != MA_SUCCESS) return std::unexpected(error(result));
    state->initialized = true;
    state->max_voices = settings.max_voices;
#ifdef NK_STEAM_AUDIO
    if (settings.quality != world::AudioQuality::stereo && state->steam.initialize())
        state->quality = settings.quality;
#endif
    for (unsigned i = 0; i < state->groups.size(); ++i) {
        const auto gain = settings.gains[i];
        if (!(gain >= 0 && gain <= 4)) return std::unexpected("invalid mixer gain");
        auto* parent = i == 0 ? nullptr : &state->groups.front();
        const auto status = ma_sound_group_init(&state->engine, MA_SOUND_FLAG_NO_SPATIALIZATION, parent, &state->groups[i]);
        if (status != MA_SUCCESS) return std::unexpected(error(status));
        ++state->group_count;
        ma_sound_group_set_volume(&state->groups[i], static_cast<float>(gain));
    }
    return std::unique_ptr<Mixer>(new Mixer(std::move(state)));
} catch (const std::exception& ex) { return std::unexpected(ex.what()); }

world::Result<void> Mixer::add(std::string id, const std::filesystem::path& path,
    const world::AudioSourceComponent& source) try {
    std::lock_guard lock(state_->control);
    if (state_->voices.size() >= 256 || state_->voices.contains(id))
        return std::unexpected("duplicate source or source limit exceeded");
    const auto channel = static_cast<unsigned>(source.bus);
    if (channel >= state_->groups.size() || !(source.volume >= 0 && source.volume <= 4) ||
        !(source.pitch >= 0.25 && source.pitch <= 4) || source.priority > 255)
        return std::unexpected("invalid audio source settings");
    const auto extension = path.extension();
    if (extension != ".wav" && extension != ".flac" && extension != ".mp3")
        return std::unexpected("unsupported audio asset extension");
    const auto filename = std::filesystem::canonical(path).string();
    auto voice = std::make_unique<Voice>();
    const bool native_spatial = source.spatial && state_->quality == world::AudioQuality::stereo;
    const unsigned flags = native_spatial ? 0U : static_cast<unsigned>(MA_SOUND_FLAG_NO_SPATIALIZATION);
    ma_result status;
    if (source.stream) {
        auto decoder_config = ma_decoder_config_init(ma_format_f32, 0, sample_rate);
        status = ma_decoder_init_file(filename.c_str(), &decoder_config, &voice->decoder);
        if (status != MA_SUCCESS) return std::unexpected(filename + ": " + error(status));
        voice->decoder_initialized = true;
        status = ma_sound_init_from_data_source(&state_->engine, &voice->decoder, flags,
            &state_->groups[channel], &voice->sound);
    } else {
        status = ma_sound_init_from_file(&state_->engine, filename.c_str(), flags | MA_SOUND_FLAG_DECODE,
            &state_->groups[channel], nullptr, &voice->sound);
    }
    if (status != MA_SUCCESS) return std::unexpected(filename + ": " + error(status));
    voice->initialized = true;
#ifdef NK_STEAM_AUDIO
    if (source.spatial && !native_spatial) {
        voice->spatial_effect = std::make_unique<SteamEffect>();
        if (!voice->spatial_effect->initialize(state_->steam, state_->engine, state_->groups[channel],
                state_->quality == world::AudioQuality::room) ||
            ma_node_attach_output_bus(&voice->sound, 0, &voice->spatial_effect->node, 0) != MA_SUCCESS)
            return std::unexpected("could not initialize Steam Audio source DSP");
    }
#endif
    ma_sound_get_length_in_pcm_frames(&voice->sound, &voice->length);
    voice->id = id;
    voice->playing = source.autoplay;
    voice->spatial = source.spatial;
    voice->loop = source.loop;
    voice->priority = source.priority;
    voice->volume = static_cast<float>(source.volume);
    voice->pitch = static_cast<float>(source.pitch);
    ma_sound_set_volume(&voice->sound, voice->volume);
    ma_sound_set_pitch(&voice->sound, voice->pitch);
    ma_sound_set_looping(&voice->sound, source.loop);
    ma_sound_set_doppler_factor(&voice->sound, 0);
    state_->voices.emplace(std::move(id), std::move(voice));
    return {};
} catch (const std::exception& ex) { return std::unexpected(ex.what()); }

world::Result<void> Mixer::trigger(std::string id, const std::filesystem::path& path,
    const world::AudioSourceComponent& source, world::Vec3 position) {
    if (source.loop || !source.autoplay) return std::unexpected("event voices must autoplay without looping");
    if (auto result = add(id, path, source); !result) return result;
    {
        std::lock_guard lock(state_->control);
        auto& voice = *state_->voices.at(id);
        voice.transient = true;
    }
    if (auto result = set_source(id, position, static_cast<float>(source.volume), static_cast<float>(source.pitch)); !result) {
        (void)remove(id);
        return result;
    }
    return {};
}

world::Result<void> Mixer::set_event_position(std::string_view id, world::Vec3 position,
    const world::CameraPose& listener, const std::optional<AcousticHit>& obstacle) {
    if (!valid_vector(position)) return std::unexpected("invalid event source position");
    std::lock_guard lock(state_->control);
    const auto found = state_->voices.find(id);
    if (found == state_->voices.end()) return std::unexpected("unknown event voice");
    found->second->position = position;
    ma_sound_set_position(&found->second->sound, static_cast<float>(position[0]),
        static_cast<float>(position[1]), static_cast<float>(position[2]));
#ifdef NK_STEAM_AUDIO
    if (found != state_->voices.end() && found->second->spatial_effect) {
        const auto vector = [](world::Vec3 p) { return IPLVector3{static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])}; };
        IPLDistanceAttenuationModel model{};
        model.type = IPL_DISTANCEATTENUATIONTYPE_INVERSEDISTANCE;
        model.minDistance = 1;
        auto& effect = *found->second->spatial_effect;
        effect.direction = iplCalculateRelativeDirection(state_->steam.context, vector(position), vector(listener.eye),
            vector(listener.forward), vector(listener.up));
        effect.distance_gain = iplDistanceAttenuationCalculate(state_->steam.context, vector(position), vector(listener.eye), &model);
        effect.radiation = 1;
        effect.blocked = obstacle.has_value() && obstacle->fraction < 0.99;
        if (effect.blocked) for (unsigned band=0; band<3; ++band)
            effect.transmission[band] = static_cast<float>(obstacle->material.transmission[band]);
        else effect.transmission = {1,1,1};
    }
#else
    (void)listener; (void)obstacle;
#endif
    return {};
}

world::Result<void> Mixer::remove(std::string_view id) {
    std::lock_guard lock(state_->control);
    const auto entry = state_->voices.find(id);
    if (entry == state_->voices.end()) return std::unexpected("unknown audio source");
    state_->voices.erase(entry);
    return {};
}

world::Result<void> Mixer::transport(std::string_view id, Transport command) {
    std::lock_guard lock(state_->control);
    const auto entry = state_->voices.find(id);
    if (entry == state_->voices.end()) return std::unexpected("unknown audio source");
    auto& voice = *entry->second;
    if (command == Transport::play) {
        if (ma_sound_at_end(&voice.sound) ||
            (voice.length && voice.virtual_cursor >= static_cast<double>(voice.length))) {
            ma_sound_seek_to_pcm_frame(&voice.sound, 0);
            voice.virtual_cursor = 0;
        }
        voice.playing = true;
        return {};
    }
    if (voice.audible) {
        ma_uint64 cursor{};
        ma_sound_stop(&voice.sound);
        ma_sound_get_cursor_in_pcm_frames(&voice.sound, &cursor);
        voice.virtual_cursor = static_cast<double>(cursor);
    }
    voice.playing = voice.audible = false;
#ifdef NK_STEAM_AUDIO
    voice.tail_frames = 0;
    if (voice.spatial_effect) {
        voice.spatial_effect->reset();
        voice.spatial_effect->enabled = false;
    }
#endif
    if (command == Transport::stop) {
        voice.virtual_cursor = 0;
        return ma_sound_seek_to_pcm_frame(&voice.sound, 0) == MA_SUCCESS ?
            world::Result<void>{} : std::unexpected("audio rewind failed");
    }
    return {};
}

world::Result<void> Mixer::set_source(std::string_view id, world::Vec3 position, float volume, float pitch) {
    std::lock_guard lock(state_->control);
    const auto entry = state_->voices.find(id);
    if (entry == state_->voices.end()) return std::unexpected("unknown audio source");
    if (!valid_vector(position) || !(volume >= 0 && volume <= 4) || !(pitch >= 0.25F && pitch <= 4))
        return std::unexpected("invalid audio source adjustment");
    auto& voice = *entry->second;
    voice.position = position;
    voice.volume = volume;
    voice.pitch = pitch;
    ma_sound_set_position(&voice.sound, static_cast<float>(position[0]),
        static_cast<float>(position[1]), static_cast<float>(position[2]));
    ma_sound_set_volume(&voice.sound, volume);
    ma_sound_set_pitch(&voice.sound, pitch);
    return {};
}

void Mixer::set_listener(world::Vec3 position, world::Vec3 forward, world::Vec3 up) {
    if (!valid_vector(position) || !valid_vector(forward) || !valid_vector(up)) return;
    std::lock_guard lock(state_->control);
    state_->listener = position;
    const auto apply = [this](auto fn, const world::Vec3& v) {
        fn(&state_->engine, 0, static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2]));
    };
    apply(ma_engine_listener_set_position, position);
    apply(ma_engine_listener_set_direction, forward);
    apply(ma_engine_listener_set_world_up, up);
}

world::AudioQuality Mixer::quality() const noexcept { return state_->quality; }

void Mixer::update_acoustics(const world::Scene& scene, const world::CameraPose& pose, const AcousticTrace& trace) {
    set_listener(pose.eye, pose.forward, pose.up);
    unsigned considered = 0;
#ifdef NK_STEAM_AUDIO
    const auto vector = [](world::Vec3 p) {
        return IPLVector3{static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])};
    };
    float wet = 0;
    std::array<float, 3> decay{0.25F, 0.2F, 0.15F};
    if (trace && quality() == world::AudioQuality::room) {
        constexpr std::array<world::Vec3, 6> rays{{
            {12,0,0}, {-12,0,0}, {0,12,0}, {0,-12,0}, {0,0,12}, {0,0,-12}
        }};
        std::array<double, 3> absorption{};
        unsigned hits = 0;
        double distance = 0;
        for (const auto& ray : rays) if (const auto hit = trace(pose.eye, ray)) {
            ++hits;
            distance += 12 * hit->fraction;
            for (unsigned band = 0; band < 3; ++band) absorption[band] += hit->material.absorption[band];
        }
        if (hits) {
            wet = static_cast<float>(hits) * 0.035F;
            for (unsigned band = 0; band < 3; ++band) {
                const double mean_absorption = absorption[band] / hits;
                decay[band] = static_cast<float>(std::clamp(
                    0.08 + 0.085 * (distance / hits) / (0.18 + mean_absorption), 0.1, 1.4));
            }
        }
    }
#else
    (void)trace;
#endif
    for (const auto& id : scene.world.ids()) {
        const auto entity = scene.world.find(id);
        if (!entity || !entity->audio_source || !entity->audio_source->spatial) continue;
        if (++considered > 256) break;
        const auto matrix = scene.world.world_matrix(id);
        if (!matrix) continue;
        const auto source = world::camera_pose(*matrix);
#ifdef NK_STEAM_AUDIO
        if (quality() != world::AudioQuality::stereo) {
            world::Vec3 ray{};
            for (unsigned i = 0; i < 3; ++i) ray[i] = source.eye[i] - pose.eye[i];
            const auto obstacle = trace && ray != world::Vec3{} ? trace(pose.eye, ray) : std::nullopt;
            const auto origin = vector(source.eye);
            const auto listener = vector(pose.eye);
            const auto direction = ray == world::Vec3{} ? IPLVector3{0, 0, -1} :
                iplCalculateRelativeDirection(state_->steam.context, origin, listener, vector(pose.forward), vector(pose.up));
            IPLDistanceAttenuationModel model{};
            model.type = IPL_DISTANCEATTENUATIONTYPE_INVERSEDISTANCE;
            model.minDistance = 1;
            const float distance_gain = iplDistanceAttenuationCalculate(state_->steam.context, origin, listener, &model);
            IPLCoordinateSpace3 space{};
            space.ahead = vector(source.forward);
            space.up = vector(source.up);
            space.origin = origin;
            IPLDirectivity polar{};
            polar.dipoleWeight = static_cast<float>(entity->audio_source->directivity);
            polar.dipolePower = 1;
            const float radiation = iplDirectivityCalculate(state_->steam.context, space, listener, &polar);
            std::lock_guard lock(state_->control);
            const auto found = state_->voices.find(id);
            if (found == state_->voices.end() || !found->second->spatial_effect) continue;
            auto& effect = *found->second->spatial_effect;
            effect.direction = direction;
            effect.distance_gain = distance_gain;
            effect.radiation = radiation;
            effect.blocked = obstacle && obstacle->fraction < 0.99;
            effect.wet = wet;
            effect.decay = decay;
            found->second->position = source.eye;
            if (effect.blocked) for (unsigned i = 0; i < 3; ++i)
                effect.transmission[i] = static_cast<float>(obstacle->material.transmission[i]);
            continue;
        }
#endif
        const auto& settings = *entity->audio_source;
        (void)set_source(id, source.eye, static_cast<float>(settings.volume), static_cast<float>(settings.pitch));
    }
}

world::Result<void> Mixer::set_bus(world::AudioBus bus, float gain) {
    const auto index = static_cast<unsigned>(bus);
    if (index >= state_->groups.size() || !(gain >= 0 && gain <= 4))
        return std::unexpected("invalid audio bus or gain");
    std::lock_guard lock(state_->control);
    ma_sound_group_set_volume(&state_->groups[index], gain);
    return {};
}

EventSystem::EventSystem(Mixer& mixer, const world::Scene& scene, AcousticTrace trace)
    : mixer_(mixer), scene_(scene), trace_(std::move(trace)) {
    random_ = scene.audio ? scene.audio->event_seed : 1;
    if (!random_) random_ = 0x9e3779b97f4a7c15ULL;
    zone_gain_.fill(1);
    for (const auto& id : scene_.world.ids()) if (const auto entity = scene_.world.find(id); entity && entity->audio_listener) {
        if (const auto matrix = scene_.world.world_matrix(id); matrix) listener_ = world::camera_pose(*matrix);
        break;
    }
}

void EventSystem::update_listener(const world::CameraPose& pose, AcousticTrace trace) {
    listener_ = pose;
    if (trace) trace_ = std::move(trace);
    mixer_.set_listener(pose.eye, pose.forward, pose.up);
}

void EventSystem::update_listener_position(world::Vec3 position) {
    if (!valid_vector(position)) return;
    listener_.eye = position;
    mixer_.set_listener(listener_.eye, listener_.forward, listener_.up);
}

world::Result<void> EventSystem::emit(std::string_view event, std::string_view surface,
    world::Vec3 position, std::uint64_t tick, float intensity) {
    if (!std::isfinite(intensity) || intensity < 0 || intensity > 4) return std::unexpected("event intensity must be in [0,4]");
    if (event == "footstep") return emit_named("footstep." + std::string(surface), surface, position, tick, intensity);
    if (event == "land") return emit_named("land." + std::string(surface), surface, position, tick, intensity);
    if (event == "impact") {
        auto result = emit_named("impact." + std::string(surface), surface, position, tick, intensity);
        if (!result && result.error().find("not configured") != std::string::npos)
            return emit_named("impact", surface, position, tick, intensity);
        return result;
    }
    return emit_named(event, surface, position, tick, intensity);
}

world::Result<void> EventSystem::emit_named(std::string_view requested, std::string_view surface,
    world::Vec3 position, std::uint64_t tick, float intensity) {
    if (!scene_.audio) return std::unexpected("scene has no audio event configuration");
    const world::AudioEventDefinition* definition{};
    for (const auto& item : scene_.audio->events) if (item.name == requested) { definition = &item; break; }
    if (!definition && requested.starts_with("footstep.")) {
        const auto movement = requested.substr(requested.rfind('.') + 1);
        const auto fallback = std::string("footstep.") + std::string(movement);
        for (const auto& item : scene_.audio->events) if (item.name == fallback) { definition = &item; break; }
    }
    if (!definition) return std::unexpected("audio event is not configured: " + std::string(requested));
    random_ ^= random_ << 13; random_ ^= random_ >> 7; random_ ^= random_ << 17;
    const auto& variant = definition->variants[static_cast<std::size_t>(random_ % definition->variants.size())];
    const auto path = world::resolve_asset(scene_.root, variant.asset);
    if (!path) return std::unexpected(path.error());
    world::AudioSourceComponent source;
    source.asset = variant.asset;
    source.bus = definition->bus;
    source.volume = std::min(4.0, definition->volume * variant.volume * intensity);
    source.pitch = static_cast<float>(std::clamp(definition->pitch * variant.pitch, 0.25, 4.0));
    source.priority = 160;
    source.spatial = true;
    source.autoplay = true;
    const auto voice_id = "event-" + std::to_string(++serial_);
    if (auto result = mixer_.trigger(voice_id, *path, source, position); !result) return result;
    const world::Vec3 ray{position[0]-listener_.eye[0], position[1]-listener_.eye[1], position[2]-listener_.eye[2]};
    const auto obstacle = trace_ && ray != world::Vec3{} ? trace_(listener_.eye, ray) : std::nullopt;
    if (auto result = mixer_.set_event_position(voice_id, position, listener_, obstacle); !result) {
        (void)mixer_.remove(voice_id);
        return result;
    }
    records_.push_back({tick, std::string(requested), std::string(surface), variant.asset, position, intensity});
    return {};
}

world::Result<void> EventSystem::update_player(double dt, std::uint64_t tick, world::Vec3 position,
    world::Vec3 velocity, bool grounded, Movement movement, std::string_view surface, double landing_speed) {
    if (!(dt > 0 && dt <= 0.1) || !std::isfinite(dt) || !std::ranges::all_of(position, [](double v){return std::isfinite(v);}) ||
        !std::ranges::all_of(velocity, [](double v){return std::isfinite(v);})) return std::unexpected("invalid audio movement sample");
    if (!std::isfinite(landing_speed) || landing_speed < 0) return std::unexpected("invalid landing speed");
    if (grounded && landing_speed > 0.25) {
        const auto impact = static_cast<float>(std::clamp(landing_speed / 3.0, 0.25, 2.0));
        if (auto result = emit("land", surface, position, tick, impact); !result && result.error().find("not configured") == std::string::npos) return result;
        step_distance_ = 0;
        previous_movement_ = Movement::idle;
        previous_surface_.clear();
        return {};
    }
    if (!grounded || movement == Movement::idle) {
        step_distance_ = 0;
        previous_movement_ = Movement::idle;
        previous_surface_.clear();
        return {};
    }
    if (movement != previous_movement_ || surface != previous_surface_) step_distance_ = 0;
    previous_movement_ = movement;
    previous_surface_ = surface;
    const double speed = std::hypot(velocity[0], velocity[2]);
    if (speed < 0.15) { step_distance_ = 0; return {}; }
    step_distance_ += speed * dt;
    const double cadence = movement == Movement::sprint ? 1.65 : movement == Movement::crouch ? 1.2 : 1.35;
    if (step_distance_ < cadence) return {};
    step_distance_ = std::fmod(step_distance_, cadence);
    const std::string suffix = movement == Movement::sprint ? ".sprint" : movement == Movement::crouch ? ".crouch" : ".walk";
    auto result = emit_named("footstep." + std::string(surface) + suffix, surface, position, tick, 1);
    if (!result && result.error().find("not configured") != std::string::npos)
        result = emit_named("footstep" + suffix, surface, position, tick, 1);
    if (!result && result.error().find("not configured") != std::string::npos) return {};
    return result;
}

world::Result<void> EventSystem::update_zones(double dt, world::Vec3 listener) {
    if (!(dt >= 0 && dt <= 1) || !std::isfinite(dt)) return std::unexpected("invalid audio zone timestep");
    if (!scene_.audio || scene_.audio->zones.empty()) return {};
    std::array<double, 6> target{};
    for (const auto& zone : scene_.audio->zones) {
        double outside2 = 0;
        for (unsigned axis=0; axis<3; ++axis) {
            const double outside = std::max(0.0, std::abs(listener[axis]-zone.center[axis])-zone.half_extents[axis]);
            outside2 += outside*outside;
        }
        const double outside = std::sqrt(outside2);
        double weight = outside == 0 ? 1.0 : 0.0;
        if (outside > 0 && zone.fade_distance > 0 && outside < zone.fade_distance) {
            const double t = 1.0 - outside / zone.fade_distance;
            weight = t*t*(3-2*t);
        }
        auto& bus = target[static_cast<unsigned>(zone.bus)];
        bus = std::max(bus, zone.gain * weight);
    }
    const auto fade = scene_.audio->zone_fade_seconds;
    const double alpha = fade == 0 ? 1 : std::clamp(dt / fade, 0.0, 1.0);
    for (unsigned i=0; i<target.size(); ++i) {
        const auto bus = static_cast<world::AudioBus>(i);
        if (std::ranges::none_of(scene_.audio->zones, [bus](const auto& z){return z.bus==bus;})) continue;
        zone_gain_[i] += (target[i] - zone_gain_[i]) * alpha;
        const double base = scene_.audio->gains[i];
        if (auto result = mixer_.set_bus(bus, static_cast<float>(base * zone_gain_[i])); !result) return result;
    }
    return {};
}

world::Result<void> Mixer::render(std::span<float> output) {
    std::lock_guard lock(state_->control);
    if (state_->live || output.size() % 2) return std::unexpected("expected offline stereo PCM buffer");
    while (!output.empty()) {
        const auto frames = static_cast<unsigned>(std::min<std::size_t>(block_frames, output.size() / 2));
        state_->mix(output.data(), frames);
        output = output.subspan(2 * frames);
    }
    return {};
}

world::Result<void> Mixer::start_device(std::string_view backend, std::string_view name) {
    std::lock_guard lifecycle(state_->lifecycle);
    std::lock_guard lock(state_->control);
    if (state_->live) return std::unexpected("audio device already running");
    auto status = open_context(state_->context, backend);
    if (status != MA_SUCCESS) return std::unexpected(error(status));
    auto config = ma_device_config_init(ma_device_type_playback);
    ma_device_id selected{};
    if (!name.empty()) {
        ma_device_info* list{};
        ma_uint32 count{};
        status = ma_context_get_devices(&state_->context, &list, &count, nullptr, nullptr);
        if (status != MA_SUCCESS) {
            ma_context_uninit(&state_->context);
            return std::unexpected(error(status));
        }
        const auto devices = std::span(list, count);
        const auto match = std::ranges::find_if(devices, [&](const auto& entry) { return name == entry.name; });
        if (match == devices.end()) {
            ma_context_uninit(&state_->context);
            return std::unexpected("unknown playback device");
        }
        selected = match->id;
        config.playback.pDeviceID = &selected;
    }
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = sample_rate;
    config.periodSizeInFrames = block_frames;
    config.dataCallback = State::callback;
    config.pUserData = state_.get();
    status = ma_pcm_rb_init(ma_format_f32, 2, queue_frames, nullptr, nullptr, &state_->queue);
    if (status != MA_SUCCESS) {
        ma_context_uninit(&state_->context);
        return std::unexpected(error(status));
    }
    status = ma_device_init(&state_->context, &config, &state_->device);
    if (status != MA_SUCCESS) {
        ma_pcm_rb_uninit(&state_->queue);
        ma_context_uninit(&state_->context);
        return std::unexpected(error(status));
    }
    state_->underruns = state_->callbacks = state_->max_ns = 0;
    while (state_->fill_queue()) {}
    status = ma_device_start(&state_->device);
    if (status != MA_SUCCESS) {
        ma_device_uninit(&state_->device);
        ma_pcm_rb_uninit(&state_->queue);
        ma_context_uninit(&state_->context);
        return std::unexpected(error(status));
    }
    try {
        state_->producer = std::jthread([state = state_.get()](std::stop_token stop) {
            while (!stop.stop_requested()) {
                {
                    std::lock_guard mixer_lock(state->control);
                    state->fill_queue();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });
    } catch (const std::exception& ex) {
        ma_device_uninit(&state_->device);
        ma_pcm_rb_uninit(&state_->queue);
        ma_context_uninit(&state_->context);
        return std::unexpected(ex.what());
    }
    state_->live = true;
    return {};
}

void Mixer::stop_device() {
    std::lock_guard lifecycle(state_->lifecycle);
    {
        std::lock_guard lock(state_->control);
        if (!state_->live) return;
        state_->producer.request_stop();
    }
    state_->producer.join();
    std::lock_guard lock(state_->control);
    ma_device_uninit(&state_->device);
    ma_pcm_rb_uninit(&state_->queue);
    ma_context_uninit(&state_->context);
    state_->live = false;
}

DeviceReport Mixer::device_report() const {
    std::lock_guard lock(state_->control);
    if (!state_->live) return {};
    return {ma_get_backend_name(state_->context.backend), state_->device.playback.name,
        state_->device.playback.internalPeriodSizeInFrames, queue_frames,
        state_->callbacks.load(), state_->underruns.load(), state_->max_ns.load()};
}

std::size_t Mixer::source_count() const {
    std::lock_guard lock(state_->control);
    return state_->voices.size();
}

world::Result<std::vector<std::string>> Mixer::devices(std::string_view backend) try {
    struct Context {
        ma_context value{};
        bool initialized{};
        ~Context() { if (initialized) ma_context_uninit(&value); }
    } context;
    auto status = open_context(context.value, backend);
    if (status != MA_SUCCESS) return std::unexpected(error(status));
    context.initialized = true;
    ma_device_info* list{};
    ma_uint32 count{};
    status = ma_context_get_devices(&context.value, &list, &count, nullptr, nullptr);
    if (status != MA_SUCCESS) return std::unexpected(error(status));
    std::vector<std::string> result;
    for (const auto& device : std::span(list, count)) result.emplace_back(device.name);
    return result;
} catch (const std::exception& ex) { return std::unexpected(ex.what()); }

world::Result<void> load_scene(Mixer& mixer, const world::Scene& scene) {
    std::optional<world::CameraPose> listener;
    std::vector<std::string> added;
    const auto fail = [&](std::string message) -> world::Result<void> {
        for (const auto& source : added) (void)mixer.remove(source);
        return std::unexpected(std::move(message));
    };
    for (const auto& id : scene.world.ids()) {
        const auto entity = scene.world.find(id);
        if (!entity->audio_source && !entity->audio_listener) continue;
        const auto matrix = scene.world.world_matrix(id);
        if (!matrix) return fail(matrix.error());
        const world::Vec3 position{(*matrix)[12], (*matrix)[13], (*matrix)[14]};
        if (entity->audio_listener) {
            if (listener) return fail("multiple audio listeners in one scene");
            listener = world::camera_pose(*matrix);
        }
        if (const auto& source = entity->audio_source) {
            const auto path = world::resolve_asset(scene.root, source->asset);
            if (!path) return fail(path.error());
            if (auto result = mixer.add(id, *path, *source); !result) return fail(result.error());
            added.push_back(id);
            if (auto result = mixer.set_source(id, position, static_cast<float>(source->volume),
                static_cast<float>(source->pitch)); !result) return fail(result.error());
        }
    }
    mixer.update_acoustics(scene, listener.value_or(world::CameraPose{{}, {0, 0, -1}, {0, 1, 0}}));
    return {};
}

world::Result<void> write_wav(Mixer& mixer, const std::filesystem::path& path, unsigned frames) {
    struct Encoder {
        ma_encoder value{};
        bool initialized{};
        ~Encoder() { if (initialized) ma_encoder_uninit(&value); }
    } encoder;
    auto config = ma_encoder_config_init(ma_encoding_format_wav, ma_format_f32, 2, sample_rate);
    const auto status = ma_encoder_init_file(path.string().c_str(), &config, &encoder.value);
    if (status != MA_SUCCESS) return std::unexpected(error(status));
    encoder.initialized = true;
    std::array<float, 2 * block_frames> pcm{};
    while (frames) {
        const auto count = std::min(frames, block_frames);
        if (auto result = mixer.render(std::span(pcm).first(2 * count)); !result) return result;
        ma_uint64 written{};
        if (ma_encoder_write_pcm_frames(&encoder.value, pcm.data(), count, &written) != MA_SUCCESS ||
            written != count) return std::unexpected("WAV write failed");
        frames -= count;
    }
    return {};
}

world::Result<void> write_event_replay(Mixer& mixer, EventSystem& events, const std::vector<ReplayEvent>& replay,
    const std::filesystem::path& path, unsigned frames) {
    for (std::size_t i=0; i<replay.size(); ++i) {
        if (!std::isfinite(replay[i].time_seconds) || replay[i].time_seconds < 0 ||
            replay[i].time_seconds * sample_rate >= frames || (i && replay[i].time_seconds < replay[i-1].time_seconds))
            return std::unexpected("event replay times must be finite, ordered, and within the WAV duration");
    }
    struct Encoder { ma_encoder value{}; bool initialized{}; ~Encoder(){if(initialized)ma_encoder_uninit(&value);} } encoder;
    auto config = ma_encoder_config_init(ma_encoding_format_wav, ma_format_f32, 2, sample_rate);
    auto status = ma_encoder_init_file(path.string().c_str(), &config, &encoder.value);
    if (status != MA_SUCCESS) return std::unexpected(error(status));
    encoder.initialized = true;
    std::array<float, 2 * block_frames> pcm{};
    unsigned frame = 0;
    std::size_t event_index = 0;
    world::Vec3 listener_position{};
    while (frame < frames) {
        while (event_index < replay.size() && static_cast<unsigned>(replay[event_index].time_seconds * sample_rate) <= frame) {
            const auto& event = replay[event_index++];
            listener_position = event.listener_position;
            events.update_listener_position(listener_position);
            if (auto result = events.emit(event.event, event.surface, event.position, event.tick, event.intensity); !result) return result;
        }
        unsigned count = std::min(block_frames, frames - frame);
        if (event_index < replay.size()) {
            const auto due = static_cast<unsigned>(replay[event_index].time_seconds * sample_rate);
            if (due > frame) count = std::min(count, due - frame);
        }
        if (!count) continue;
        if (auto result = events.update_zones(static_cast<double>(count) / sample_rate, listener_position); !result) return result;
        if (auto result = mixer.render(std::span(pcm).first(2 * count)); !result) return result;
        ma_uint64 written{};
        status = ma_encoder_write_pcm_frames(&encoder.value, pcm.data(), count, &written);
        if (status != MA_SUCCESS || written != count) return std::unexpected("event replay WAV write failed");
        frame += count;
    }
    return {};
}

}

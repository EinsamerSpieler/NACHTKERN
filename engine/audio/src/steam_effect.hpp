// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <phonon.h>

namespace nk::audio {
struct SteamSpatial {
    IPLContext context{};
    IPLHRTF hrtf{};
    IPLAudioSettings settings{48000, 256};

    bool initialize() {
        IPLContextSettings config{};
        config.version = STEAMAUDIO_VERSION;
        config.simdLevel = IPL_SIMDLEVEL_SSE4;
        if (iplContextCreate(&config, &context) != IPL_STATUS_SUCCESS) return false;
        IPLHRTFSettings options{};
        options.type = IPL_HRTFTYPE_DEFAULT;
        options.volume = 1;
        options.normType = IPL_HRTFNORMTYPE_RMS;
        return iplHRTFCreate(context, &settings, &options, &hrtf) == IPL_STATUS_SUCCESS;
    }
    ~SteamSpatial() {
        if (hrtf) iplHRTFRelease(&hrtf);
        if (context) iplContextRelease(&context);
    }
};

struct SteamEffect;

struct SteamNode {
    ma_node_base base{};
    SteamEffect* effect{};
};

struct SteamEffect {
    SteamNode node{};
    bool initialized{};
    bool enabled{};
    bool wet_enabled{};
    bool bilinear{};
    bool blocked{};
    IPLHRTF hrtf{};
    IPLBinauralEffect binaural{};
    IPLDirectEffect direct{};
    IPLReflectionEffect reflection{};
    IPLVector3 direction{0, 0, -1};
    float distance_gain{1};
    float radiation{1};
    float wet{};
    std::array<float, 3> decay{0.4F, 0.3F, 0.2F}, transmission{};
    std::array<float, 256> mono{}, filtered{}, reverb{}, left{}, right{};
    unsigned index{};

    ~SteamEffect() {
        if (initialized) ma_node_uninit(&node, nullptr);
        if (reflection) iplReflectionEffectRelease(&reflection);
        if (direct) iplDirectEffectRelease(&direct);
        if (binaural) iplBinauralEffectRelease(&binaural);
    }

    bool initialize(SteamSpatial& spatial, ma_engine& engine, ma_sound_group& bus, bool room) {
        node.effect = this;
        hrtf = spatial.hrtf;
        bilinear = room;
        IPLBinauralEffectSettings binaural_config{hrtf};
        IPLDirectEffectSettings direct_config{1};
        if (iplBinauralEffectCreate(spatial.context, &spatial.settings, &binaural_config, &binaural) ||
            iplDirectEffectCreate(spatial.context, &spatial.settings, &direct_config, &direct)) return false;
        if (room) {
            IPLReflectionEffectSettings config{IPL_REFLECTIONEFFECTTYPE_PARAMETRIC, 0, 1};
            if (iplReflectionEffectCreate(spatial.context, &spatial.settings, &config, &reflection)) return false;
        }
        static const ma_node_vtable vtable{process, nullptr, 1, 1,
            MA_NODE_FLAG_CONTINUOUS_PROCESSING | MA_NODE_FLAG_ALLOW_NULL_INPUT};
        const ma_uint32 channels[]{2};
        auto config = ma_node_config_init();
        config.vtable = &vtable;
        config.pInputChannels = config.pOutputChannels = channels;
        if (ma_node_init(ma_engine_get_node_graph(&engine), &config, nullptr, &node) != MA_SUCCESS) return false;
        initialized = true;
        return ma_node_attach_output_bus(&node, 0, &bus, 0) == MA_SUCCESS;
    }

    void reset() {
        index = 0;
        mono.fill(0);
        left.fill(0);
        right.fill(0);
        iplBinauralEffectReset(binaural);
        iplDirectEffectReset(direct);
        if (reflection) iplReflectionEffectReset(reflection);
    }

    static void process(ma_node* node, const float** in, ma_uint32*, float** out, ma_uint32* frames) {
        auto& self = *reinterpret_cast<SteamNode*>(node)->effect;
        if (!self.enabled) {
            std::fill_n(out[0], 2 * *frames, 0.0F);
            return;
        }
        for (unsigned i = 0; i < *frames; ++i) {
            const unsigned sample = self.index++;
            self.mono[sample] = in && in[0] ? (in[0][2 * i] + in[0][2 * i + 1]) * 0.5F : 0;
            out[0][2 * i] = self.left[sample];
            out[0][2 * i + 1] = self.right[sample];
            if (self.index == self.mono.size()) {
                self.index = 0;
                self.apply();
            }
        }
    }

    void apply() {
        float* input[]{mono.data()};
        float* direct_channel[]{filtered.data()};
        float* stereo[]{left.data(), right.data()};
        IPLAudioBuffer in{1, 256, input};
        IPLAudioBuffer dry{1, 256, direct_channel};
        IPLAudioBuffer out{2, 256, stereo};
        IPLDirectEffectParams params{};
        params.flags = static_cast<IPLDirectEffectFlags>(IPL_DIRECTEFFECTFLAGS_APPLYDISTANCEATTENUATION |
            IPL_DIRECTEFFECTFLAGS_APPLYDIRECTIVITY | IPL_DIRECTEFFECTFLAGS_APPLYOCCLUSION |
            IPL_DIRECTEFFECTFLAGS_APPLYTRANSMISSION);
        params.transmissionType = IPL_TRANSMISSIONTYPE_FREQDEPENDENT;
        params.distanceAttenuation = distance_gain;
        params.directivity = radiation;
        params.occlusion = blocked ? 0.0F : 1.0F;
        std::ranges::copy(transmission, params.transmission);
        iplDirectEffectApply(direct, &params, &in, &dry);
        IPLBinauralEffectParams p{direction, bilinear ? IPL_HRTFINTERPOLATION_BILINEAR :
            IPL_HRTFINTERPOLATION_NEAREST, 1, hrtf, nullptr};
        iplBinauralEffectApply(binaural, &p, &dry, &out);
        if (reflection && wet_enabled) {
            float* wet_channel[]{reverb.data()};
            IPLAudioBuffer wet_buffer{1, 256, wet_channel};
            IPLReflectionEffectParams config{};
            config.type = IPL_REFLECTIONEFFECTTYPE_PARAMETRIC;
            config.numChannels = 1;
            std::ranges::copy(decay, config.reverbTimes);
            iplReflectionEffectApply(reflection, &config, &dry, &wet_buffer, nullptr);
            for (unsigned i = 0; i < left.size(); ++i) {
                left[i] += wet * reverb[i];
                right[i] += wet * reverb[i];
            }
        }
    }
};
}

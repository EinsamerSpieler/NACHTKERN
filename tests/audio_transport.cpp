// SPDX-License-Identifier: MPL-2.0
#include <nk/audio/audio.hpp>

#include <cmath>
#include <iostream>

int main(int argc, char** argv) {
    using namespace nk;
    if (argc != 2) return 2;
    auto mixer = audio::Mixer::create({});
    if (!mixer) return 1;
    world::AudioSourceComponent source;
    source.spatial = false;
    source.autoplay = false;
    source.loop = true;
    std::array<float, 4096> pcm{};
    const auto energy = [&] {
        if (!(*mixer)->render(pcm)) return -1.0F;
        float sum = 0;
        for (auto sample : pcm) sum += sample * sample;
        return sum;
    };
    if (!(*mixer)->add("tone", argv[1], source) || (*mixer)->add("tone", argv[1], source) ||
        energy() != 0) return 3;
    if ((*mixer)->start_device("invalid-backend") || energy() != 0) return 4;
    if (!(*mixer)->transport("tone", audio::Transport::play) || !(energy() > 1)) return 5;
    const auto first = pcm;
    if (!(*mixer)->transport("tone", audio::Transport::pause)) return 6;
    if (const auto paused = energy(); paused > 0.2F || energy() != 0) { std::cerr << "paused energy=" << paused << "\n"; return 6; }
    if (!(*mixer)->transport("tone", audio::Transport::play) || !(energy() > 1) || first == pcm) return 7;
    if (!(*mixer)->transport("tone", audio::Transport::stop) || energy() > 0.2F || energy() != 0 ||
        !(*mixer)->transport("tone", audio::Transport::play) || !(energy() > 1) || std::abs(pcm[200] - first[200]) > 0.02F) return 8;
    if (!(*mixer)->remove("tone") || (*mixer)->remove("tone") || energy() > 0.2F || energy() != 0) return 9;
    if (!(*mixer)->add("tone", argv[1], source) || !(*mixer)->remove("tone")) return 10;
    std::cout << "verified transport, rewind, device failure and source teardown\n";
}

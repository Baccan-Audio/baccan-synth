// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// A sampling program: the immutable set of zones the engine plays. Part of the Baccan sampling
// engine (host independent): any instrument (the sampler, a preset player) builds a Program from its
// own data and publishes it to a SamplerEngine.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace baccan::sampler {

enum class LoopMode : std::uint8_t {
    Off = 0,
    Forward = 1,      ///< repeats the loop for as long as the voice sounds
    UntilRelease = 2, ///< repeats while the note is held, then plays on to the end
};

struct EnvelopeSettings {
    float attack_s = 0.0F;
    float decay_s = 0.0F;
    float sustain = 1.0F; ///< level in [0, 1]
    float release_s = 0.03F;
    float hold_s = 0.0F; ///< at full level between the attack and the decay
};

/// One zone: a region of one sample and the notes that play it. Positions are frames of the sample.
struct Zone {
    std::uint32_t id = 0;
    const float* left = nullptr; ///< `frames` samples, kept alive by `Program::owners`
    const float* right = nullptr; ///< equal to `left` for mono audio
    std::uint64_t frames = 0;
    double sample_rate = 48000.0;

    std::uint8_t key_low = 0;
    std::uint8_t key_high = 127;
    std::uint8_t root_key = 60;
    std::uint8_t velocity_low = 1;
    std::uint8_t velocity_high = 127;
    bool key_track = true; ///< false: every key plays at the root pitch

    float tune_cents = 0.0F;
    float gain = 1.0F; ///< linear
    float pan = 0.0F;  ///< -1 left .. +1 right (balance)

    std::uint64_t start = 0;
    std::uint64_t end = 0; ///< one past the last frame played; 0 = `frames`
    LoopMode loop = LoopMode::Off;
    std::uint64_t loop_start = 0;
    std::uint64_t loop_end = 0;  ///< 0 = `end`
    std::uint64_t crossfade = 0; ///< frames blended at the loop point
    bool one_shot = false;       ///< plays to the end whatever the note length (and never loops)
    bool reverse = false;

    std::uint32_t group = 0;  ///< the exclusive group this zone belongs to (0: none)
    std::uint32_t off_by = 0; ///< non-zero: a new note of that group silences this zone's voices
    bool off_release = false; ///< silenced voices run their release instead of fading out at once
    std::uint8_t rr_group = 0; ///< non-zero: matching zones of the group take turns, one per note
    /// Round robin by count: of every `sequence_length` matching notes the zone plays number
    /// `sequence_position` (from 1).
    std::uint16_t sequence_length = 1;
    std::uint16_t sequence_position = 1;
    /// Random layers: the zone plays when the number drawn for the note is in [low, high).
    float random_low = 0.0F;
    float random_high = 1.0F;

    /// An envelope of its own (instruments made of many different sounds) instead of the
    /// instrument's; `Settings::attack_add_s`, `decay_scale` and `release_scale` shape it.
    bool own_envelope = false;
    EnvelopeSettings amp;
    /// How much velocity changes the level of this zone, 0 .. 1; negative: the instrument's setting.
    float velocity_track = -1.0F;

    [[nodiscard]] bool matches(int key, int velocity) const noexcept {
        return key >= key_low && key <= key_high && velocity >= velocity_low && velocity <= velocity_high;
    }
};

/// Brings every point of a zone into a playable range. Returns false when the zone cannot play (no
/// audio). Call it before publishing; the engine relies on its guarantees:
/// `start < end <= frames`, `start <= loop_start < loop_end <= end`.
[[nodiscard]] inline bool normalize_zone(Zone& z) noexcept {
    if (z.left == nullptr || z.frames == 0) {
        return false;
    }
    if (z.right == nullptr) {
        z.right = z.left;
    }
    if (z.end == 0 || z.end > z.frames) {
        z.end = z.frames;
    }
    if (z.start >= z.end) {
        z.start = z.end - 1;
    }
    if (z.loop_end == 0 || z.loop_end > z.end) {
        z.loop_end = z.end;
    }
    z.loop_end = std::max(z.loop_end, z.start + 1);
    z.loop_start = std::clamp(z.loop_start, z.start, z.loop_end - 1);
    z.sample_rate = z.sample_rate > 1000.0 ? z.sample_rate : 48000.0;
    z.sequence_length = std::max<std::uint16_t>(z.sequence_length, 1);
    z.sequence_position = std::clamp<std::uint16_t>(z.sequence_position, 1, z.sequence_length);
    z.velocity_track = std::min(z.velocity_track, 1.0F);
    return true;
}

/// An immutable set of zones with the owners of their audio. Built off the audio thread.
struct Program {
    std::vector<Zone> zones;
    std::vector<std::shared_ptr<const void>> owners; ///< keep the sample data alive
    /// Matching notes counted per zone, for `sequence_position`; the audio thread's once published.
    mutable std::vector<std::uint32_t> counters;

    /// Adds a zone if it can play (after `normalize_zone`).
    bool add(Zone zone) {
        if (!normalize_zone(zone)) {
            return false;
        }
        zones.push_back(zone);
        counters.resize(zones.size(), 0U);
        return true;
    }
};

} // namespace baccan::sampler

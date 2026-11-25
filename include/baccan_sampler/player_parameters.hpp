// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// Self-describing parameters and factory presets of the preset player (`baccan.player`), and their
// mapping to the engine's settings. A few macros over an instrument that brings its own zones and
// envelopes. Host independent. Parameter ids are stable: append only.

#pragma once

#include "baccan_sampler/parameters.hpp"

namespace baccan::sampler::player {

// NOLINTBEGIN(readability-identifier-naming)
enum ParamId : std::uint8_t {
    kVolume = 0,
    kPan = 1,
    kTranspose = 2,
    kFineTune = 3,
    kAttack = 4,   ///< added to the instrument's attack
    kDecay = 5,    ///< scales the instrument's decay
    kRelease = 6,  ///< scales the instrument's release
    kTone = 7,     ///< low pass; fully open: no filter
    kResonance = 8,
    kContour = 9,      ///< how far the tone opens (or closes) at the start of a note
    kContourTime = 10, ///< how long that takes to settle
    kVelocity = 11,    ///< how much of the instrument's velocity response is kept
    kVelocityTone = 12,
    kVibrato = 13,
    kVibratoRate = 14,
    kVibratoFade = 15,
    kDrive = 16,
    kVoiceMode = 17,
    kGlide = 18,
    kBendRange = 19,
    kPolyphony = 20,
    kParamCount = 21,
};
// NOLINTEND(readability-identifier-naming)

inline constexpr std::array<ParamDescriptor, kParamCount> kParams{{
    {kVolume, "Volume", "dB", kDefaultGain, "SOUND"},
    {kPan, "Pan", "", 0.5F, "SOUND"},
    {kTranspose, "Transpose", "st", 0.5F, "PITCH"},
    {kFineTune, "Fine Tune", "ct", 0.5F, "PITCH"},
    {kAttack, "Attack", "s", 0.0F, "SHAPE"},
    {kDecay, "Decay", "x", 0.5F, "SHAPE"},
    {kRelease, "Release", "x", 0.5F, "SHAPE"},
    {kTone, "Tone", "Hz", 1.0F, "TONE"},
    {kResonance, "Resonance", "%", 0.0F, "TONE"},
    {kContour, "Contour", "oct", 0.5F, "TONE"},
    {kContourTime, "Contour Time", "s", 0.4F, "TONE"},
    {kVelocity, "Velocity", "%", 1.0F, "TOUCH"},
    {kVelocityTone, "Velocity to Tone", "oct", 0.0F, "TOUCH"},
    {kVibrato, "Vibrato", "ct", 0.0F, "MOTION"},
    {kVibratoRate, "Vibrato Rate", "Hz", kDefaultLfoRate, "MOTION"},
    {kVibratoFade, "Vibrato Fade In", "s", 0.0F, "MOTION"},
    {kDrive, "Drive", "%", 0.0F, "SOUND"},
    {kVoiceMode, "Voice Mode", "", 0.0F, "VOICES"},
    {kGlide, "Glide", "ms", 0.0F, "VOICES"},
    {kBendRange, "Bend Range", "st", kDefaultBendRange, "PITCH"},
    {kPolyphony, "Polyphony", "v", 1.0F, "VOICES"},
}};

using Values = std::array<float, kParamCount>;

struct Preset {
    const char* name;
    Values values;
};

namespace detail {

inline constexpr Values kDefaults = [] {
    Values v{};
    for (std::size_t i = 0; i < kParamCount; ++i) {
        v[i] = kParams[i].default_norm;
    }
    return v;
}();

struct Change {
    ParamId id;
    float value;
};

template <std::size_t N>
constexpr Preset preset(const char* name, const Change (&changes)[N]) {
    Preset p{name, kDefaults};
    for (const Change& c : changes) {
        p.values[c.id] = c.value;
    }
    return p;
}

} // namespace detail

/// Factory presets shape the sound only: the loaded instrument stays as it is.
inline constexpr std::array<Preset, 12> kPresets{{
    {"As Recorded", detail::kDefaults},
    detail::preset("Soft Touch", {{kAttack, 0.16F}, {kTone, 0.74F}, {kVelocityTone, 0.4F}, {kRelease, 0.6F}}),
    detail::preset("Warm", {{kTone, 0.66F}, {kDrive, 0.12F}, {kRelease, 0.56F}}),
    detail::preset("Bright Pluck", {{kTone, 0.5F}, {kContour, 0.88F}, {kContourTime, 0.32F}, {kDecay, 0.2F},
                                    {kRelease, 0.4F}}),
    detail::preset("Swell Pad", {{kAttack, 0.46F}, {kRelease, 0.8F}, {kTone, 0.7F}, {kVibrato, 0.05F},
                                 {kVelocity, 0.35F}}),
    detail::preset("Muted", {{kTone, 0.42F}, {kVelocityTone, 0.5F}, {kRelease, 0.32F}}),
    detail::preset("Mono Lead", {{kVoiceMode, 1.0F}, {kGlide, 0.26F}, {kVibrato, 0.2F}, {kVibratoFade, 0.35F},
                                 {kTone, 0.82F}, {kResonance, 0.15F}}),
    detail::preset("Slow Vibrato", {{kVibrato, 0.22F}, {kVibratoRate, 0.68F}, {kVibratoFade, 0.5F}}),
    detail::preset("Gritty", {{kDrive, 0.62F}, {kTone, 0.76F}, {kResonance, 0.2F}, {kVolume, 0.66F}}),
    detail::preset("Tight", {{kRelease, 0.15F}, {kDecay, 0.3F}}),
    detail::preset("Long Tail", {{kRelease, 0.88F}}),
    detail::preset("Even Velocity", {{kVelocity, 0.0F}}),
}};

[[nodiscard]] inline float time_scale(float n, float range) noexcept { return std::pow(range, n * 2.0F - 1.0F); }
inline constexpr float kDecayRange = 4.0F;
inline constexpr float kReleaseRange = 10.0F;
[[nodiscard]] inline float contour_octaves(float n) noexcept { return n * 8.0F - 4.0F; }

[[nodiscard]] inline Settings settings_from(const Values& p) noexcept {
    Settings s;
    s.gain = gain_linear(p[kVolume]);
    s.pan = p[kPan] * 2.0F - 1.0F;
    s.transpose = static_cast<float>(transpose_semitones(p[kTranspose]));
    s.fine_cents = fine_cents(p[kFineTune]);
    s.attack_add_s = envelope_seconds(p[kAttack]);
    s.decay_scale = time_scale(p[kDecay], kDecayRange);
    s.release_scale = time_scale(p[kRelease], kReleaseRange);
    // Zones without an envelope of their own take these, shaped the same way.
    s.amp = {s.attack_add_s, 0.0F, 1.0F, 0.03F * s.release_scale, 0.0F};
    s.velocity_scale = p[kVelocity];
    s.velocity_amount = p[kVelocity];
    const float octaves = contour_octaves(p[kContour]);
    const bool open = p[kTone] >= 0.999F && p[kResonance] <= 0.001F && p[kVelocityTone] <= 0.001F &&
                      std::fabs(octaves) < 0.02F;
    s.filter = open ? FilterType::Off : FilterType::LowPass12;
    s.cutoff_hz = cutoff_hz(p[kTone]);
    s.resonance = p[kResonance];
    s.env_octaves = std::fabs(octaves) < 0.02F ? 0.0F : octaves;
    s.velocity_octaves = p[kVelocityTone] * 4.0F;
    s.filter_env = {0.0F, envelope_seconds(p[kContourTime]), 0.0F, 0.3F, 0.0F};
    s.vibrato_cents = p[kVibrato] * 100.0F;
    s.lfo1 = {lfo_hz(p[kVibratoRate]), LfoShape::Sine, lfo_fade_seconds(p[kVibratoFade])};
    s.drive = p[kDrive];
    s.voice_mode = voice_mode(p[kVoiceMode]);
    s.glide_s = glide_seconds(p[kGlide]);
    s.bend_range = static_cast<float>(bend_semitones(p[kBendRange]));
    s.polyphony = polyphony_voices(p[kPolyphony]);
    return s;
}

/// The text of a parameter value, without allocating.
inline void format_value(std::uint32_t id, float normalized, char* buf, std::size_t size) noexcept {
    if (buf == nullptr || size == 0U) {
        return;
    }
    const float n = std::clamp(normalized, 0.0F, 1.0F);
    const auto d = [](float v) { return static_cast<double>(v); };
    const auto seconds = [&](float s) {
        if (s < 1.0F) {
            std::snprintf(buf, size, "%.0f ms", d(s * 1000.0F));
        } else {
            std::snprintf(buf, size, "%.2f s", d(s));
        }
    };
    // Values shared with the sampler print the same way.
    const auto as = [&](std::uint32_t sampler_id) { sampler::format_value(sampler_id, n, buf, size); };
    switch (id) {
    case kVolume: as(sampler::kGain); break;
    case kPan: as(sampler::kPan); break;
    case kTranspose: as(sampler::kTranspose); break;
    case kFineTune: as(sampler::kFineTune); break;
    case kAttack:
        if (n <= 0.0F) {
            std::snprintf(buf, size, "as recorded");
        } else {
            seconds(envelope_seconds(n));
        }
        break;
    case kDecay: std::snprintf(buf, size, "x %.2f", d(time_scale(n, kDecayRange))); break;
    case kRelease: std::snprintf(buf, size, "x %.2f", d(time_scale(n, kReleaseRange))); break;
    case kTone:
        if (n >= 0.999F) {
            std::snprintf(buf, size, "open");
        } else {
            as(sampler::kCutoff);
        }
        break;
    case kContour: std::snprintf(buf, size, "%+.2f oct", d(contour_octaves(n)) + 0.0); break;
    case kContourTime: seconds(envelope_seconds(n)); break;
    case kVelocityTone: std::snprintf(buf, size, "%.2f oct", d(n * 4.0F)); break;
    case kVibrato: as(sampler::kVibrato); break;
    case kVibratoRate: as(sampler::kLfoRate); break;
    case kVibratoFade: as(sampler::kLfoFade); break;
    case kVoiceMode: as(sampler::kVoiceMode); break;
    case kGlide: as(sampler::kGlide); break;
    case kBendRange: as(sampler::kBendRange); break;
    case kPolyphony: as(sampler::kPolyphony); break;
    default: std::snprintf(buf, size, "%.0f %%", d(n * 100.0F)); break;
    }
}

} // namespace baccan::sampler::player

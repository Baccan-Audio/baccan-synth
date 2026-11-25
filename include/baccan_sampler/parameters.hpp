// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// Self-describing parameters and factory presets of Baccan Sampler, and their mapping to the
// engine's settings. Host independent. Parameter ids are stable: append only.

#pragma once

#include "baccan_sampler/engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace baccan::sampler {

// NOLINTBEGIN(readability-identifier-naming)
enum SamplerParamId : std::uint8_t {
    kGain = 0,
    kVelocityAmount = 1,
    kTranspose = 2,
    kFineTune = 3,
    kVoiceMode = 4,
    kPolyphony = 5,
    kGlide = 6,
    kBendRange = 7,
    kAmpAttack = 8,
    kAmpDecay = 9,
    kAmpSustain = 10,
    kAmpRelease = 11,
    kFilterType = 12,
    kCutoff = 13,
    kResonance = 14,
    kFilterEnvAmount = 15,
    kFilterKeyTrack = 16,
    kFilterVelocity = 17,
    kFilterAttack = 18,
    kFilterDecay = 19,
    kFilterSustain = 20,
    kFilterRelease = 21,
    kLfoRate = 22,
    kVibrato = 23,
    kLfoFilter = 24,
    kPan = 25,
    // M30 sound shaping (appended)
    kDrive = 26,
    kLfoShape = 27,
    kLfoFade = 28,
    kLfo2Rate = 29,
    kLfo2Shape = 30,
    kLfo2Fade = 31,
    kModFirst = 32, ///< four slots of source, destination, amount: `mod_param`
    kSamplerParamCount = 44,
};
// NOLINTEND(readability-identifier-naming)

enum class ModField : std::uint8_t { Source = 0, Dest = 1, Amount = 2 };
[[nodiscard]] constexpr std::uint32_t mod_param(std::size_t slot, ModField field) noexcept {
    return static_cast<std::uint32_t>(kModFirst + slot * 3U) + static_cast<std::uint32_t>(field);
}
static_assert(kSamplerParamCount == kModFirst + kModSlots * 3);

struct ParamDescriptor {
    std::uint32_t id;
    const char* name;
    const char* unit;
    float default_norm;
    const char* group;
};

inline constexpr float kDefaultGain = 0.75F;
inline constexpr float kDefaultPolyphony = 31.0F / 63.0F;   // 32 voices
inline constexpr float kDefaultBendRange = 2.0F / 24.0F;    // 2 semitones
inline constexpr float kDefaultRelease = 0.1442F;           // 30 ms
inline constexpr float kDefaultFilterDecay = 0.4F;
inline constexpr float kDefaultFilterRelease = 0.3F;
inline constexpr float kDefaultLfoRate = 0.7384F;           // 5 Hz

inline constexpr std::array<ParamDescriptor, kSamplerParamCount> kParamDescriptors{{
    {kGain, "Gain", "dB", kDefaultGain, "MASTER"},
    {kVelocityAmount, "Vel Sens", "%", 0.6F, "MASTER"},
    {kTranspose, "Transpose", "st", 0.5F, "PITCH"},
    {kFineTune, "Fine Tune", "ct", 0.5F, "PITCH"},
    {kVoiceMode, "Voice Mode", "", 0.0F, "VOICES"},
    {kPolyphony, "Polyphony", "v", kDefaultPolyphony, "VOICES"},
    {kGlide, "Glide", "ms", 0.0F, "VOICES"},
    {kBendRange, "Bend Range", "st", kDefaultBendRange, "PITCH"},
    {kAmpAttack, "Attack", "s", 0.0F, "AMP ENV"},
    {kAmpDecay, "Decay", "s", 0.5F, "AMP ENV"},
    {kAmpSustain, "Sustain", "%", 1.0F, "AMP ENV"},
    {kAmpRelease, "Release", "s", kDefaultRelease, "AMP ENV"},
    {kFilterType, "Filter Type", "", 0.0F, "FILTER"},
    {kCutoff, "Cutoff", "Hz", 1.0F, "FILTER"},
    {kResonance, "Resonance", "%", 0.0F, "FILTER"},
    {kFilterEnvAmount, "Env Amount", "oct", 0.5F, "FILTER"},
    {kFilterKeyTrack, "Key Track", "%", 0.0F, "FILTER"},
    {kFilterVelocity, "Vel to Cutoff", "oct", 0.0F, "FILTER"},
    {kFilterAttack, "Filter Attack", "s", 0.0F, "FILTER ENV"},
    {kFilterDecay, "Filter Decay", "s", kDefaultFilterDecay, "FILTER ENV"},
    {kFilterSustain, "Filter Sustain", "%", 0.0F, "FILTER ENV"},
    {kFilterRelease, "Filter Release", "s", kDefaultFilterRelease, "FILTER ENV"},
    {kLfoRate, "LFO Rate", "Hz", kDefaultLfoRate, "LFO"},
    {kVibrato, "Vibrato", "ct", 0.0F, "LFO"},
    {kLfoFilter, "LFO to Cutoff", "oct", 0.0F, "LFO"},
    {kPan, "Pan", "", 0.5F, "MASTER"},
    {kDrive, "Drive", "%", 0.0F, "FILTER"},
    {kLfoShape, "LFO Shape", "", 0.0F, "LFO"},
    {kLfoFade, "LFO Fade In", "s", 0.0F, "LFO"},
    {kLfo2Rate, "LFO 2 Rate", "Hz", 0.5648F, "LFO 2"},
    {kLfo2Shape, "LFO 2 Shape", "", 0.0F, "LFO 2"},
    {kLfo2Fade, "LFO 2 Fade In", "s", 0.0F, "LFO 2"},
    {mod_param(0, ModField::Source), "Mod 1 Source", "", 0.0F, "MODULATION"},
    {mod_param(0, ModField::Dest), "Mod 1 Target", "", 0.0F, "MODULATION"},
    {mod_param(0, ModField::Amount), "Mod 1 Amount", "%", 0.5F, "MODULATION"},
    {mod_param(1, ModField::Source), "Mod 2 Source", "", 0.0F, "MODULATION"},
    {mod_param(1, ModField::Dest), "Mod 2 Target", "", 0.0F, "MODULATION"},
    {mod_param(1, ModField::Amount), "Mod 2 Amount", "%", 0.5F, "MODULATION"},
    {mod_param(2, ModField::Source), "Mod 3 Source", "", 0.0F, "MODULATION"},
    {mod_param(2, ModField::Dest), "Mod 3 Target", "", 0.0F, "MODULATION"},
    {mod_param(2, ModField::Amount), "Mod 3 Amount", "%", 0.5F, "MODULATION"},
    {mod_param(3, ModField::Source), "Mod 4 Source", "", 0.0F, "MODULATION"},
    {mod_param(3, ModField::Dest), "Mod 4 Target", "", 0.0F, "MODULATION"},
    {mod_param(3, ModField::Amount), "Mod 4 Amount", "%", 0.5F, "MODULATION"},
}};

using ParamValues = std::array<float, kSamplerParamCount>;

struct FactoryPreset {
    const char* name;
    ParamValues values;
};

namespace detail {

inline constexpr ParamValues kDefaultValues = [] {
    ParamValues v{};
    for (std::size_t i = 0; i < kSamplerParamCount; ++i) {
        v[i] = kParamDescriptors[i].default_norm;
    }
    return v;
}();

struct Change {
    SamplerParamId id;
    float value;
};

template <std::size_t N>
constexpr FactoryPreset preset(const char* name, const Change (&changes)[N]) {
    FactoryPreset p{name, kDefaultValues};
    for (const Change& c : changes) {
        p.values[c.id] = c.value;
    }
    return p;
}

} // namespace detail

// Choice parameters: the normalized value of choice `index` of `count`.
[[nodiscard]] constexpr float choice(int index, int count) noexcept {
    return static_cast<float>(index) / static_cast<float>(count - 1);
}
[[nodiscard]] constexpr float source_value_of(ModSource s) noexcept {
    return choice(static_cast<int>(s), kModSourceCount);
}
[[nodiscard]] constexpr float dest_value_of(ModDest d) noexcept {
    return choice(static_cast<int>(d), kModDestCount);
}

/// Factory presets shape the sound only: the zones (the samples) stay as they are.
inline constexpr std::array<FactoryPreset, 12> kFactoryPresets{{
    {"Default", detail::kDefaultValues},
    detail::preset("Soft Keys", {{kAmpAttack, 0.12F},
                                 {kAmpRelease, 0.33F},
                                 {kFilterType, 0.2F},
                                 {kCutoff, 0.82F},
                                 {kFilterVelocity, 0.5F},
                                 {kVelocityAmount, 0.75F}}),
    detail::preset("Slow Pad", {{kAmpAttack, 0.42F},
                                {kAmpRelease, 0.55F},
                                {kFilterType, 0.4F},
                                {kCutoff, 0.68F},
                                {kVibrato, 0.06F},
                                {kVelocityAmount, 0.3F}}),
    detail::preset("Pluck", {{kAmpDecay, 0.38F},
                             {kAmpSustain, 0.0F},
                             {kAmpRelease, 0.28F},
                             {kFilterType, 0.4F},
                             {kCutoff, 0.45F},
                             {kFilterEnvAmount, 0.85F},
                             {kFilterDecay, 0.32F}}),
    detail::preset("Mono Bass", {{kVoiceMode, 1.0F},
                                 {kGlide, 0.26F},
                                 {kFilterType, 0.4F},
                                 {kCutoff, 0.50F},
                                 {kResonance, 0.25F},
                                 {kFilterEnvAmount, 0.70F},
                                 {kFilterKeyTrack, 0.4F},
                                 {kAmpRelease, 0.2F}}),
    detail::preset("Lo-Fi Dark", {{kFilterType, 0.2F},
                                  {kCutoff, 0.72F},
                                  {kResonance, 0.15F},
                                  {kVibrato, 0.08F},
                                  {kLfoRate, 0.35F}}),
    detail::preset("Vibrato Lead", {{kVoiceMode, 0.5F},
                                    {kGlide, 0.2F},
                                    {kVibrato, 0.25F},
                                    {kAmpAttack, 0.1F},
                                    {kAmpRelease, 0.25F}}),
    detail::preset("Full Velocity Hits", {{kVelocityAmount, 0.0F}, {kAmpRelease, 0.22F}, {kPolyphony, 1.0F}}),
    detail::preset("Wobble", {{kFilterType, 0.4F},
                              {kCutoff, 0.50F},
                              {kResonance, 0.55F},
                              {kLfo2Rate, 0.52F},
                              {static_cast<SamplerParamId>(mod_param(0, ModField::Source)), source_value_of(ModSource::Lfo2)},
                              {static_cast<SamplerParamId>(mod_param(0, ModField::Dest)), dest_value_of(ModDest::Cutoff)},
                              {static_cast<SamplerParamId>(mod_param(0, ModField::Amount)), 0.82F}}),
    detail::preset("Warped Tape", {{kFilterType, 0.2F},
                                   {kCutoff, 0.74F},
                                   {kDrive, 0.28F},
                                   {kLfo2Rate, 0.22F},
                                   {kLfo2Shape, 1.0F},
                                   {static_cast<SamplerParamId>(mod_param(0, ModField::Source)), source_value_of(ModSource::Lfo2)},
                                   {static_cast<SamplerParamId>(mod_param(0, ModField::Dest)), dest_value_of(ModDest::Pitch)},
                                   {static_cast<SamplerParamId>(mod_param(0, ModField::Amount)), 0.58F}}),
    detail::preset("Overdriven", {{kDrive, 0.75F},
                                  {kFilterType, 0.4F},
                                  {kCutoff, 0.72F},
                                  {kResonance, 0.2F},
                                  {kGain, 0.65F}}),
    detail::preset("Scattered Grains", {{kAmpAttack, 0.12F},
                                        {kAmpDecay, 0.30F},
                                        {kAmpSustain, 0.0F},
                                        {static_cast<SamplerParamId>(mod_param(0, ModField::Source)), source_value_of(ModSource::Random)},
                                        {static_cast<SamplerParamId>(mod_param(0, ModField::Dest)), dest_value_of(ModDest::Start)},
                                        {static_cast<SamplerParamId>(mod_param(0, ModField::Amount)), 1.0F},
                                        {static_cast<SamplerParamId>(mod_param(1, ModField::Source)), source_value_of(ModSource::Random)},
                                        {static_cast<SamplerParamId>(mod_param(1, ModField::Dest)), dest_value_of(ModDest::Pan)},
                                        {static_cast<SamplerParamId>(mod_param(1, ModField::Amount)), 0.9F}}),
}};

// ---- Mappings (normalized [0, 1] to engine units) ----------------------------------------------

/// Envelope times: 0 .. 10 s on a cubic curve (fine control of short times).
[[nodiscard]] inline float envelope_seconds(float n) noexcept { return 10.0F * n * n * n; }
[[nodiscard]] inline float gain_linear(float n) noexcept {
    const float x = n / kDefaultGain;
    return x * x * x; // silent at 0, 0 dB at 0.75, +7.5 dB at 1
}
[[nodiscard]] inline int transpose_semitones(float n) noexcept {
    return static_cast<int>(std::lround(n * 48.0F)) - 24;
}
[[nodiscard]] inline float fine_cents(float n) noexcept { return n * 200.0F - 100.0F; }
[[nodiscard]] inline VoiceMode voice_mode(float n) noexcept {
    return static_cast<VoiceMode>(std::clamp(static_cast<int>(std::lround(n * 2.0F)), 0, 2));
}
[[nodiscard]] inline int polyphony_voices(float n) noexcept {
    return 1 + static_cast<int>(std::lround(n * 63.0F));
}
[[nodiscard]] inline float glide_seconds(float n) noexcept { return n * n; }
[[nodiscard]] inline int bend_semitones(float n) noexcept { return static_cast<int>(std::lround(n * 24.0F)); }
[[nodiscard]] inline FilterType filter_type(float n) noexcept {
    return static_cast<FilterType>(std::clamp(static_cast<int>(std::lround(n * 5.0F)), 0, 5));
}
[[nodiscard]] inline float cutoff_hz(float n) noexcept { return 20.0F * std::pow(1000.0F, n); }
[[nodiscard]] inline float env_amount_octaves(float n) noexcept { return n * 12.0F - 6.0F; }
[[nodiscard]] inline float lfo_hz(float n) noexcept { return 0.1F * std::pow(200.0F, n); }
[[nodiscard]] inline int choice_index(float n, int count) noexcept {
    return std::clamp(static_cast<int>(std::lround(n * static_cast<float>(count - 1))), 0, count - 1);
}
[[nodiscard]] inline LfoShape lfo_shape(float n) noexcept { return static_cast<LfoShape>(choice_index(n, 6)); }
[[nodiscard]] inline float lfo_fade_seconds(float n) noexcept { return 5.0F * n * n; }
[[nodiscard]] inline ModSource mod_source(float n) noexcept {
    return static_cast<ModSource>(choice_index(n, kModSourceCount));
}
[[nodiscard]] inline ModDest mod_dest(float n) noexcept {
    return static_cast<ModDest>(choice_index(n, kModDestCount));
}

[[nodiscard]] inline Settings settings_from(const ParamValues& p) noexcept {
    Settings s;
    s.gain = gain_linear(p[kGain]);
    s.pan = p[kPan] * 2.0F - 1.0F;
    s.velocity_amount = p[kVelocityAmount];
    s.transpose = static_cast<float>(transpose_semitones(p[kTranspose]));
    s.fine_cents = fine_cents(p[kFineTune]);
    s.voice_mode = voice_mode(p[kVoiceMode]);
    s.polyphony = polyphony_voices(p[kPolyphony]);
    s.glide_s = glide_seconds(p[kGlide]);
    s.bend_range = static_cast<float>(bend_semitones(p[kBendRange]));
    s.amp = {envelope_seconds(p[kAmpAttack]), envelope_seconds(p[kAmpDecay]), p[kAmpSustain],
             envelope_seconds(p[kAmpRelease]), 0.0F};
    s.filter = filter_type(p[kFilterType]);
    s.cutoff_hz = cutoff_hz(p[kCutoff]);
    s.resonance = p[kResonance];
    s.env_octaves = env_amount_octaves(p[kFilterEnvAmount]);
    s.key_track = p[kFilterKeyTrack];
    s.velocity_octaves = p[kFilterVelocity] * 4.0F;
    s.filter_env = {envelope_seconds(p[kFilterAttack]), envelope_seconds(p[kFilterDecay]), p[kFilterSustain],
                    envelope_seconds(p[kFilterRelease]), 0.0F};
    s.lfo1 = {lfo_hz(p[kLfoRate]), lfo_shape(p[kLfoShape]), lfo_fade_seconds(p[kLfoFade])};
    s.lfo2 = {lfo_hz(p[kLfo2Rate]), lfo_shape(p[kLfo2Shape]), lfo_fade_seconds(p[kLfo2Fade])};
    s.vibrato_cents = p[kVibrato] * 100.0F;
    s.lfo_filter_octaves = p[kLfoFilter] * 4.0F;
    s.drive = p[kDrive];
    for (std::size_t slot = 0; slot < kModSlots; ++slot) {
        s.mods[slot] = {mod_source(p[mod_param(slot, ModField::Source)]),
                        mod_dest(p[mod_param(slot, ModField::Dest)]),
                        p[mod_param(slot, ModField::Amount)] * 2.0F - 1.0F};
    }
    return s;
}

[[nodiscard]] inline const char* voice_mode_name(VoiceMode mode) noexcept {
    switch (mode) {
    case VoiceMode::Poly: return "Poly";
    case VoiceMode::Mono: return "Mono";
    case VoiceMode::Legato: return "Legato";
    }
    return "";
}

[[nodiscard]] inline const char* lfo_shape_name(LfoShape shape) noexcept {
    constexpr const char* kNames[] = {"Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random"};
    return kNames[static_cast<std::size_t>(shape)];
}

[[nodiscard]] inline const char* mod_source_name(ModSource source) noexcept {
    constexpr const char* kNames[] = {"Off",   "Velocity", "Key",       "Amp Env",  "Filter Env",
                                      "LFO 1", "LFO 2",    "Mod Wheel", "Pressure", "Random"};
    return kNames[static_cast<std::size_t>(source)];
}

[[nodiscard]] inline const char* mod_dest_name(ModDest dest) noexcept {
    constexpr const char* kNames[] = {"Off",   "Pitch",        "Cutoff",     "Resonance",  "Level",
                                      "Pan",   "Sample Start", "LFO 1 Rate", "LFO 2 Rate", "Drive"};
    return kNames[static_cast<std::size_t>(dest)];
}

[[nodiscard]] inline const char* filter_type_name(FilterType type) noexcept {
    switch (type) {
    case FilterType::Off: return "Off";
    case FilterType::LowPass12: return "Low Pass 12";
    case FilterType::LowPass24: return "Low Pass 24";
    case FilterType::HighPass12: return "High Pass";
    case FilterType::BandPass: return "Band Pass";
    case FilterType::Notch: return "Notch";
    }
    return "";
}

/// The text of a parameter value, without allocating.
inline void format_value(std::uint32_t id, float normalized, char* buf, std::size_t size) noexcept {
    if (buf == nullptr || size == 0U) {
        return;
    }
    const float n = std::clamp(normalized, 0.0F, 1.0F);
    const auto d = [](float v) { return static_cast<double>(v); };
    if (id >= kModFirst && id < kSamplerParamCount) {
        switch (static_cast<ModField>((id - kModFirst) % 3U)) {
        case ModField::Source: std::snprintf(buf, size, "%s", mod_source_name(mod_source(n))); break;
        case ModField::Dest: std::snprintf(buf, size, "%s", mod_dest_name(mod_dest(n))); break;
        case ModField::Amount: std::snprintf(buf, size, "%+.0f %%", d(n * 200.0F - 100.0F) + 0.0); break;
        }
        return;
    }
    switch (id) {
    case kGain:
        if (n <= 0.0F) {
            std::snprintf(buf, size, "-inf dB");
        } else {
            std::snprintf(buf, size, "%+.1f dB", 20.0 * std::log10(d(gain_linear(n))));
        }
        break;
    case kTranspose:
        std::snprintf(buf, size, "%+d st", transpose_semitones(n));
        break;
    case kFineTune:
        std::snprintf(buf, size, "%+.0f ct", d(fine_cents(n)));
        break;
    case kVoiceMode:
        std::snprintf(buf, size, "%s", voice_mode_name(voice_mode(n)));
        break;
    case kPolyphony:
        std::snprintf(buf, size, "%d v", polyphony_voices(n));
        break;
    case kGlide:
        std::snprintf(buf, size, "%.0f ms", d(glide_seconds(n) * 1000.0F));
        break;
    case kBendRange:
        std::snprintf(buf, size, "%d st", bend_semitones(n));
        break;
    case kAmpAttack:
    case kAmpDecay:
    case kAmpRelease:
    case kFilterAttack:
    case kFilterDecay:
    case kFilterRelease: {
        const float s = envelope_seconds(n);
        if (s < 1.0F) {
            std::snprintf(buf, size, "%.1f ms", d(s * 1000.0F));
        } else {
            std::snprintf(buf, size, "%.2f s", d(s));
        }
        break;
    }
    case kFilterType:
        std::snprintf(buf, size, "%s", filter_type_name(filter_type(n)));
        break;
    case kCutoff: {
        const float hz = cutoff_hz(n);
        if (hz < 1000.0F) {
            std::snprintf(buf, size, "%.0f Hz", d(hz));
        } else {
            std::snprintf(buf, size, "%.2f kHz", d(hz / 1000.0F));
        }
        break;
    }
    case kFilterEnvAmount:
        std::snprintf(buf, size, "%+.2f oct", d(env_amount_octaves(n)));
        break;
    case kFilterVelocity:
    case kLfoFilter:
        std::snprintf(buf, size, "%.2f oct", d(n * 4.0F));
        break;
    case kLfoRate:
    case kLfo2Rate:
        std::snprintf(buf, size, "%.2f Hz", d(lfo_hz(n)));
        break;
    case kLfoShape:
    case kLfo2Shape:
        std::snprintf(buf, size, "%s", lfo_shape_name(lfo_shape(n)));
        break;
    case kLfoFade:
    case kLfo2Fade:
        std::snprintf(buf, size, "%.2f s", d(lfo_fade_seconds(n)));
        break;
    case kVibrato:
        std::snprintf(buf, size, "%.0f ct", d(n * 100.0F));
        break;
    case kPan: {
        const float pan = n * 200.0F - 100.0F;
        if (std::fabs(pan) < 0.5F) {
            std::snprintf(buf, size, "C");
        } else {
            std::snprintf(buf, size, "%c %.0f", pan < 0.0F ? 'L' : 'R', d(std::fabs(pan)));
        }
        break;
    }
    default:
        std::snprintf(buf, size, "%.0f %%", d(n * 100.0F));
        break;
    }
}

} // namespace baccan::sampler

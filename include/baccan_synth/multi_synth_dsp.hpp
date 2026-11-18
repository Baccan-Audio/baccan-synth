#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace baccan::synth {

// NOLINTBEGIN(readability-identifier-naming)
enum SynthParamId : std::uint8_t {
    // Backwards-compatible indices 0..11 (OSC 1, Filter, Amp Env, Master)
    kOsc1Waveform    = 0,
    kOsc1Octave      = 1,
    kOsc1FineTune    = 2,
    kFilterCutoff    = 3,
    kFilterResonance = 4,
    kFilterEnvAmount = 5,
    kAmpAttack       = 6,
    kAmpDecay        = 7,
    kAmpSustain      = 8,
    kAmpRelease      = 9,
    kMasterGain      = 10,
    kVelocitySens    = 11,

    // Multi-Oscillator, PWM, Unison/SuperSaw, Sub, Noise, Multi-Mode Filter, LFO, Glide (12..26)
    kOsc1PulseWidth  = 12,
    kOsc2Waveform    = 13,
    kOsc2Octave      = 14,
    kOsc2Detune      = 15,
    kOsc2Mix         = 16,
    kUnisonVoices    = 17,
    kUnisonDetune    = 18,
    kStereoSpread    = 19,
    kSubLevel        = 20,
    kNoiseLevel      = 21,
    kFilterMode      = 22,
    kFilterDrive     = 23,
    kLfoRate         = 24,
    kLfoDepth        = 25,
    kGlideTime       = 26,
    kSynthParamCount = 27,
};
// NOLINTEND(readability-identifier-naming)

struct SynthParamDescriptor {
    std::uint32_t id;
    const char*   name;
    const char*   unit;
    float         default_norm;
    const char*   group;
};

inline constexpr std::array<SynthParamDescriptor, kSynthParamCount> kSynthParamDescriptors{{
    {kOsc1Waveform,    "Osc1 Wave",       "",      1.0F / 3.0F, "OSC 1"},
    {kOsc1Octave,      "Osc1 Octave",     "oct",   0.5F,        "OSC 1"},
    {kOsc1FineTune,    "Osc1 Fine",       "ct",    0.5F,        "OSC 1"},
    {kFilterCutoff,    "Cutoff",          "Hz",    0.65F,       "FILTER"},
    {kFilterResonance, "Resonance",       "",      0.20F,       "FILTER"},
    {kFilterEnvAmount, "Env Amount",      "",      0.65F,       "FILTER"},
    {kAmpAttack,       "Attack",          "s",     0.05F,       "AMP ENV"},
    {kAmpDecay,        "Decay",           "s",     0.35F,       "AMP ENV"},
    {kAmpSustain,      "Sustain",         "",      0.70F,       "AMP ENV"},
    {kAmpRelease,      "Release",         "s",     0.30F,       "AMP ENV"},
    {kMasterGain,      "Gain",            "dB",    0.75F,       "MASTER"},
    {kVelocitySens,    "Vel Sens",        "%",     0.75F,       "MASTER"},
    {kOsc1PulseWidth,  "Osc1 PWM",        "%",     0.50F,       "OSC 1"},
    {kOsc2Waveform,    "Osc2 Wave",       "",      1.0F / 3.0F, "OSC 2"},
    {kOsc2Octave,      "Osc2 Octave",     "oct",   0.5F,        "OSC 2"},
    {kOsc2Detune,      "Osc2 Detune",     "ct",    0.58F,       "OSC 2"},
    {kOsc2Mix,         "Osc2 Mix",        "%",     0.0F,        "OSC 2"},
    {kUnisonVoices,    "Unison Voices",   "v",     0.0F,        "UNISON & SUB"},
    {kUnisonDetune,    "Unison Detune",   "ct",    0.35F,       "UNISON & SUB"},
    {kStereoSpread,    "Stereo Spread",   "%",     0.60F,       "UNISON & SUB"},
    {kSubLevel,        "Sub Osc",         "%",     0.0F,        "UNISON & SUB"},
    {kNoiseLevel,      "Noise",           "%",     0.0F,        "UNISON & SUB"},
    {kFilterMode,      "Filter Mode",     "",      0.0F,        "FILTER"},
    {kFilterDrive,     "Filter Drive",    "%",     0.10F,       "FILTER"},
    {kLfoRate,         "LFO Rate",        "Hz",    0.25F,       "MOD & GLIDE"},
    {kLfoDepth,        "LFO Depth",       "%",     0.0F,        "MOD & GLIDE"},
    {kGlideTime,       "Glide",           "ms",    0.0F,        "MOD & GLIDE"},
}};

struct SynthPreset {
    const char*                           name;
    std::array<float, kSynthParamCount>   values;
};

inline constexpr std::array<SynthPreset, 8> kSynthFactoryPresets{{
    {
        "Init Classic Saw",
        {1.0F / 3.0F, 0.5F, 0.5F, 0.65F, 0.20F, 0.65F, 0.05F, 0.35F, 0.70F, 0.30F, 0.75F, 0.75F,
         0.50F, 1.0F / 3.0F, 0.5F, 0.58F, 0.0F, 0.0F, 0.35F, 0.60F, 0.0F, 0.0F, 0.0F, 0.10F,
         0.25F, 0.0F, 0.0F},
    },
    {
        "Wide SuperSaw Lead",
        {1.0F / 3.0F, 0.5F, 0.5F, 0.78F, 0.25F, 0.70F, 0.03F, 0.40F, 0.82F, 0.35F, 0.78F, 0.70F,
         0.50F, 1.0F / 3.0F, 0.75F, 0.62F, 0.55F, 0.67F, 0.50F, 0.90F, 0.25F, 0.05F, 0.0F, 0.30F,
         0.30F, 0.12F, 0.10F},
    },
    {
        "Warm Analog Pad",
        {1.0F / 3.0F, 0.5F, 0.48F, 0.52F, 0.18F, 0.58F, 0.48F, 0.60F, 0.85F, 0.62F, 0.74F, 0.60F,
         0.45F, 1.0F, 0.5F, 0.59F, 0.60F, 0.34F, 0.38F, 0.80F, 0.30F, 0.02F, 0.0F, 0.15F,
         0.18F, 0.25F, 0.15F},
    },
    {
        "Reese Sub Bass",
        {1.0F / 3.0F, 0.25F, 0.46F, 0.38F, 0.32F, 0.72F, 0.04F, 0.45F, 0.78F, 0.22F, 0.82F, 0.50F,
         0.50F, 2.0F / 3.0F, 0.25F, 0.64F, 0.65F, 0.34F, 0.48F, 0.45F, 0.80F, 0.03F, 0.0F, 0.55F,
         0.15F, 0.18F, 0.25F},
    },
    {
        "Pluck Arp",
        {2.0F / 3.0F, 0.5F, 0.5F, 0.32F, 0.35F, 0.88F, 0.01F, 0.24F, 0.12F, 0.20F, 0.78F, 0.85F,
         0.35F, 1.0F / 3.0F, 0.75F, 0.56F, 0.45F, 0.34F, 0.25F, 0.65F, 0.20F, 0.08F, 0.0F, 0.20F,
         0.35F, 0.05F, 0.0F},
    },
    {
        "80s Synth Brass",
        {1.0F / 3.0F, 0.5F, 0.49F, 0.46F, 0.28F, 0.82F, 0.18F, 0.42F, 0.76F, 0.32F, 0.76F, 0.80F,
         0.50F, 1.0F / 3.0F, 0.5F, 0.61F, 0.75F, 0.34F, 0.32F, 0.70F, 0.15F, 0.0F, 0.0F, 0.25F,
         0.42F, 0.15F, 0.08F},
    },
    {
        "PWM Hollow Strings",
        {2.0F / 3.0F, 0.5F, 0.5F, 0.58F, 0.15F, 0.55F, 0.38F, 0.50F, 0.88F, 0.55F, 0.74F, 0.65F,
         0.25F, 2.0F / 3.0F, 0.75F, 0.57F, 0.50F, 0.67F, 0.30F, 0.85F, 0.10F, 0.0F, 0.0F, 0.12F,
         0.22F, 0.35F, 0.10F},
    },
    {
        "Crystal Bell Keys",
        {0.0F, 0.5F, 0.5F, 0.74F, 0.22F, 0.68F, 0.01F, 0.52F, 0.25F, 0.58F, 0.75F, 0.90F,
         0.50F, 1.0F, 1.0F, 0.53F, 0.50F, 0.34F, 0.18F, 0.70F, 0.0F, 0.02F, 0.0F, 0.05F,
         0.38F, 0.12F, 0.0F},
    },
}};

} // namespace baccan::synth

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// The Baccan sampling engine: plays a Program (zones) with polyphonic voices. Host independent: it
// takes plain descriptors, float buffers and note events, so that every instrument built on it (the
// sampler, later a preset player) shares one implementation. See docs/SAMPLER.md.
//
// Real-time rules: everything except `publish()`, `collect_retired()` and the destructor is meant for
// the audio thread and never allocates, frees or locks. Programs are handed over through one atomic
// pointer and handed back through a lock-free ring that the publishing thread empties.

#pragma once

#include "baccan_sampler/interpolator.hpp"
#include "baccan_sampler/program.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>

namespace baccan::sampler {

enum class FilterType : std::uint8_t { Off = 0, LowPass12, LowPass24, HighPass12, BandPass, Notch };
enum class VoiceMode : std::uint8_t { Poly = 0, Mono, Legato };
enum class LfoShape : std::uint8_t { Sine = 0, Triangle, SawUp, SawDown, Square, Random };

/// What can move a destination of the modulation matrix.
enum class ModSource : std::uint8_t {
    Off = 0,
    Velocity,  ///< 0 .. 1
    Key,       ///< -1 .. +1 around C4 (C-1 .. about E9)
    AmpEnv,    ///< 0 .. 1
    FilterEnv, ///< 0 .. 1
    Lfo1,      ///< -1 .. +1
    Lfo2,      ///< -1 .. +1
    ModWheel,  ///< 0 .. 1
    Pressure,  ///< channel pressure, 0 .. 1
    Random,    ///< -1 .. +1, drawn for every note
};
inline constexpr int kModSourceCount = 10;

/// What a modulation slot moves. The ranges are what an amount of 1 does with a source at 1.
enum class ModDest : std::uint8_t {
    Off = 0,
    Pitch,     ///< 48 semitones (the amount is squared, keeping its sign, for fine control)
    Cutoff,    ///< 6 octaves
    Resonance, ///< the whole range
    Level,     ///< gain times 1 + value (0 .. 2)
    Pan,       ///< hard left to hard right
    Start,     ///< where playback begins, a fraction of the region (read at note-on)
    Lfo1Rate,  ///< 4 octaves
    Lfo2Rate,  ///< 4 octaves
    Drive,     ///< the whole range
};
inline constexpr int kModDestCount = 10;

inline constexpr std::size_t kModSlots = 4;

struct ModSlot {
    ModSource source = ModSource::Off;
    ModDest dest = ModDest::Off;
    float amount = 0.0F; ///< -1 .. +1
};

struct LfoSettings {
    float hz = 5.0F;
    LfoShape shape = LfoShape::Sine;
    float fade_s = 0.0F; ///< time after the note starts to reach full depth
};

/// Instrument-wide sound settings, in engine units. Set once per block.
struct Settings {
    float gain = 1.0F;            ///< linear
    float pan = 0.0F;             ///< -1 .. +1, added to the zone's
    float velocity_amount = 0.6F; ///< 0: velocity does not change the level
    float transpose = 0.0F;       ///< semitones
    float fine_cents = 0.0F;

    VoiceMode voice_mode = VoiceMode::Poly;
    int polyphony = 32;
    float glide_s = 0.0F;
    float bend_range = 2.0F; ///< semitones at full bend

    EnvelopeSettings amp;

    FilterType filter = FilterType::Off;
    float cutoff_hz = 20000.0F;
    float resonance = 0.0F;          ///< 0 .. 1
    float env_octaves = 0.0F;        ///< filter envelope amount, -6 .. +6 octaves
    float key_track = 0.0F;          ///< 0 .. 1: how much the cutoff follows the note (around C4)
    float velocity_octaves = 0.0F;   ///< softer notes close the filter by up to this much
    EnvelopeSettings filter_env;

    /// LFO 1 has two fixed routings (vibrato, cutoff); both LFOs feed the matrix. Every voice runs
    /// its own, from the start of its note.
    LfoSettings lfo1;
    LfoSettings lfo2{2.0F, LfoShape::Sine, 0.0F};
    float vibrato_cents = 0.0F;
    float lfo_filter_octaves = 0.0F;

    // Shaping of the zones that bring their own amplitude envelope.
    float attack_add_s = 0.0F;
    float decay_scale = 1.0F;
    float release_scale = 1.0F;
    /// Multiplies the velocity sensitivity of the zones that bring their own.
    float velocity_scale = 1.0F;

    float drive = 0.0F; ///< 0 .. 1: saturation before the filter (0: untouched)
    std::array<ModSlot, kModSlots> mods{};
};

class SamplerEngine {
public:
    static constexpr std::size_t kMaxVoices = 96; ///< includes voices that are fading out
    static constexpr int kMaxPolyphony = 64;
    static constexpr std::uint32_t kControlFrames = 32; ///< pitch and filter update period
    static constexpr double kMaxRatio = 64.0;
    static constexpr float kStealFadeMs = 3.0F;
    static constexpr float kSwapFadeMs = 5.0F;
    static constexpr float kStopFadeMs = 10.0F;
    static constexpr double kStartFadeMs = 0.5; ///< declick when playback starts inside the sample
    static constexpr double kEndFadeMs = 1.0;   ///< declick when playback ends inside the sample

    SamplerEngine() noexcept : tables_(&SincTables::get()) {}
    SamplerEngine(const SamplerEngine&) = delete;
    SamplerEngine& operator=(const SamplerEngine&) = delete;
    SamplerEngine(SamplerEngine&&) = delete;
    SamplerEngine& operator=(SamplerEngine&&) = delete;
    ~SamplerEngine() {
        collect_retired();
        delete pending_.exchange(nullptr, std::memory_order_acq_rel);
        delete current_;
        delete retiring_;
    }

    // ---- Publishing thread ---------------------------------------------------------------------

    /// Hands a new program to the engine; it takes effect at the next `begin_block()`. Safe while
    /// the audio thread runs. One publishing thread at a time.
    void publish(std::unique_ptr<Program> program) noexcept {
        collect_retired();
        // A program still pending was never seen by the audio thread: it is ours to delete.
        delete pending_.exchange(program.release(), std::memory_order_acq_rel);
    }

    /// Frees the programs the audio thread has let go of (also done by `publish`).
    void collect_retired() noexcept {
        std::size_t tail = retired_tail_.load(std::memory_order_relaxed);
        while (tail != retired_head_.load(std::memory_order_acquire)) {
            delete retired_[tail % kRetiredCapacity];
            ++tail;
            retired_tail_.store(tail, std::memory_order_release);
        }
    }

    // ---- Audio thread --------------------------------------------------------------------------

    /// Adopts a newly published program and takes the settings for the coming block.
    void begin_block(const Settings& settings, double sample_rate) noexcept {
        sample_rate_ = sample_rate > 1000.0 ? sample_rate : 48000.0;
        settings_ = settings;
        settings_.polyphony = std::clamp(settings_.polyphony, 1, kMaxPolyphony);
        adopt_pending();
    }

    /// Silences everything and forgets controllers and round-robin positions.
    void reset() noexcept {
        for (Voice& v : voices_) {
            v = Voice{};
        }
        held_count_ = 0;
        pedal_.fill(false);
        bend_.fill(0.0F);
        mod_.fill(0.0F);
        pressure_.fill(0.0F);
        last_key_.fill(-1);
        rr_counter_.fill(0);
        random_state_ = 0;
        if (current_ != nullptr) {
            std::fill(current_->counters.begin(), current_->counters.end(), 0U);
        }
        smoothed_cutoff_ = -1.0F;
    }

    void note_on(std::uint8_t channel, std::uint8_t key, float velocity) noexcept {
        const std::uint8_t ch = channel & 0x0FU;
        const int note = std::min<int>(key, 127);
        const float vel = std::clamp(velocity, 0.0F, 1.0F);
        const bool overlapping = holds_other_key(ch, note);
        hold_push(ch, note, vel);
        const int previous = last_key_[ch];
        last_key_[ch] = note;
        if (current_ == nullptr) {
            return;
        }
        if (settings_.voice_mode == VoiceMode::Legato && overlapping && retune(ch, note)) {
            return;
        }
        float glide_from = 0.0F;
        const bool glides = settings_.voice_mode == VoiceMode::Mono ||
                            (settings_.voice_mode == VoiceMode::Legato && overlapping);
        if (glides && settings_.glide_s > 0.0F && previous >= 0) {
            glide_from = static_cast<float>(previous - note);
        }
        if (settings_.voice_mode != VoiceMode::Poly) {
            for (Voice& v : voices_) {
                if (v.active && v.channel == ch) {
                    start_fade(v, kStealFadeMs);
                }
            }
        }
        start_note(ch, note, vel, glide_from);
    }

    void note_off(std::uint8_t channel, std::uint8_t key) noexcept {
        const std::uint8_t ch = channel & 0x0FU;
        const int note = std::min<int>(key, 127);
        hold_remove(ch, note);
        if (settings_.voice_mode != VoiceMode::Poly) {
            // Last-note priority: releasing the sounding key returns to the key still held before it.
            const Held* back = newest_held(ch);
            if (back != nullptr && sounds_key(ch, note)) {
                const int target = back->key;
                const float vel = back->velocity;
                last_key_[ch] = target;
                if (settings_.voice_mode == VoiceMode::Legato && retune(ch, target)) {
                    return;
                }
                for (Voice& v : voices_) {
                    if (v.active && v.channel == ch) {
                        start_fade(v, kStealFadeMs);
                    }
                }
                start_note(ch, target, vel,
                           settings_.glide_s > 0.0F ? static_cast<float>(note - target) : 0.0F);
                return;
            }
        }
        for (Voice& v : voices_) {
            if (!v.active || v.channel != ch || v.key != note || !v.key_down) {
                continue;
            }
            v.key_down = false;
            if (v.zone->one_shot) {
                continue;
            }
            if (pedal_[ch]) {
                v.pedal_held = true;
            } else {
                release(v);
            }
        }
    }

    /// Releases every voice and fades out the one-shots.
    void all_notes_off() noexcept {
        held_count_ = 0;
        pedal_.fill(false);
        for (Voice& v : voices_) {
            if (!v.active) {
                continue;
            }
            v.key_down = false;
            v.pedal_held = false;
            if (v.zone->one_shot) {
                start_fade(v, kStopFadeMs);
            } else {
                release(v);
            }
        }
    }

    void pitch_bend(std::uint8_t channel, float value) noexcept {
        bend_[channel & 0x0FU] = std::isfinite(value) ? std::clamp(value, -1.0F, 1.0F) : 0.0F;
    }

    /// MIDI controllers: 1 mod wheel (adds vibrato), 64 sustain pedal, 120 / 123 all notes off.
    void controller(std::uint8_t channel, std::uint8_t number, float value) noexcept {
        const std::uint8_t ch = channel & 0x0FU;
        const float safe = std::isfinite(value) ? value : 0.0F;
        if (number == 1) {
            mod_[ch] = std::clamp(safe, 0.0F, 1.0F);
        } else if (number == 64) {
            const bool down = safe >= 0.5F;
            if (pedal_[ch] && !down) {
                for (Voice& v : voices_) {
                    if (v.active && v.channel == ch && v.pedal_held && !v.key_down) {
                        v.pedal_held = false;
                        release(v);
                    }
                }
            }
            pedal_[ch] = down;
        } else if (number == 120 || number == 123) {
            all_notes_off();
        }
    }

    void channel_pressure(std::uint8_t channel, float value) noexcept {
        pressure_[channel & 0x0FU] = std::isfinite(value) ? std::clamp(value, 0.0F, 1.0F) : 0.0F;
    }

    /// Per-note tuning (glide notes, D-015) of the voices playing `key`.
    void note_tuning(std::uint8_t channel, std::uint8_t key, float semitones) noexcept {
        const float safe = std::isfinite(semitones) ? std::clamp(semitones, -48.0F, 48.0F) : 0.0F;
        for (Voice& v : voices_) {
            if (v.active && v.channel == (channel & 0x0FU) && v.key == key) {
                v.tuning = safe;
            }
        }
    }

    /// Adds `frames` frames of every voice to the buffers.
    void render(float* out_l, float* out_r, std::uint32_t frames) noexcept {
        std::uint32_t done = 0;
        while (done < frames) {
            const std::uint32_t n = std::min(kControlFrames, frames - done);
            smooth_cutoff();
            for (Voice& v : voices_) {
                if (v.active) {
                    render_voice(v, out_l + done, out_r + done, n);
                }
            }
            done += n;
        }
        if (retiring_ != nullptr && !uses(retiring_)) {
            retire(retiring_);
            retiring_ = nullptr;
        }
    }

    // ---- Observation (audio thread, or any thread while it is stopped) -------------------------

    [[nodiscard]] std::size_t active_voice_count() const noexcept {
        return static_cast<std::size_t>(
            std::count_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.active; }));
    }
    /// Voices that count against the polyphony (not fading out).
    [[nodiscard]] std::size_t sounding_voice_count() const noexcept {
        return static_cast<std::size_t>(std::count_if(voices_.begin(), voices_.end(), [](const Voice& v) {
            return v.active && v.fade_step <= 0.0F;
        }));
    }
    /// Where the most recently started voice is reading: its zone and the sample frame.
    [[nodiscard]] bool newest_voice(std::uint32_t& zone_id, double& frame) const noexcept {
        const Voice* newest = nullptr;
        for (const Voice& v : voices_) {
            if (v.active && (newest == nullptr || v.serial > newest->serial)) {
                newest = &v;
            }
        }
        if (newest == nullptr) {
            return false;
        }
        zone_id = newest->zone->id;
        frame = source_position(*newest->zone, newest->pos);
        return true;
    }

private:
    enum class Stage : std::uint8_t { Idle, Attack, Hold, Decay, Sustain, Release };

    struct Env {
        Stage stage = Stage::Idle;
        float level = 0.0F;
        std::uint32_t held = 0; ///< samples spent in the hold stage
    };

    struct EnvCoefficients {
        float attack_step = 1.0F;
        float decay = 0.0F;
        float sustain = 1.0F;
        float release = 0.0F;
        std::uint32_t hold = 0; ///< samples
    };

    struct Voice {
        bool active = false;
        const Program* owner = nullptr;
        const Zone* zone = nullptr;
        std::uint64_t serial = 0;
        std::uint8_t channel = 0;
        int key = 60;
        float velocity = 1.0F;
        bool key_down = false;
        bool pedal_held = false;
        bool released = false;

        double pos = 0.0; ///< playback frames from the start of the region (reverse: from its end)
        bool looping = false;
        bool wrapped = false; ///< the loop has repeated at least once

        Env amp;
        Env filter_env;
        float fade = 1.0F;
        float fade_step = 0.0F; ///< per sample; > 0 while fading out
        std::uint32_t fade_in_left = 0;
        std::uint32_t fade_in_frames = 0;

        struct Lfo {
            double phase = 0.0;
            std::uint32_t cycle = 0;
            float value = 0.0F; ///< of the current control period
        };
        std::array<Lfo, 2> lfo{};
        double age_s = 0.0;   ///< since the note started (LFO fade)
        float random = 0.0F;  ///< -1 .. +1, the matrix's per-note source

        float glide = 0.0F;      ///< semitones still to travel
        float glide_step = 0.0F; ///< per sample, towards zero
        float tuning = 0.0F;

        bool gain_valid = false;
        float gain_l = 0.0F;
        float gain_r = 0.0F;
        std::array<float, 8> svf{}; ///< two stages x two channels x two integrators
    };

    struct Held {
        std::uint8_t channel = 0;
        int key = 60;
        float velocity = 1.0F;
    };

    /// The region of a zone in playback coordinates.
    struct Region {
        std::int64_t length = 1;
        std::int64_t loop_a = 0;
        std::int64_t loop_b = 1; ///< one past the loop
        std::int64_t crossfade = 0;
    };

    static constexpr std::size_t kRetiredCapacity = 16;
    /// An envelope this close to its target has arrived (-80 dB; closer steps vanish in float).
    static constexpr float kSettled = 1.0e-4F;
    static constexpr std::size_t kMaxHeld = 32;

    [[nodiscard]] static Region region_of(const Zone& z) noexcept {
        Region r;
        r.length = static_cast<std::int64_t>(z.end - z.start);
        if (z.reverse) {
            r.loop_a = static_cast<std::int64_t>(z.end - z.loop_end);
            r.loop_b = static_cast<std::int64_t>(z.end - z.loop_start);
        } else {
            r.loop_a = static_cast<std::int64_t>(z.loop_start - z.start);
            r.loop_b = static_cast<std::int64_t>(z.loop_end - z.start);
        }
        // The blend reads the audio before the loop, so it can be no longer than that, nor than the loop.
        r.crossfade = std::min({static_cast<std::int64_t>(z.crossfade), r.loop_a, r.loop_b - r.loop_a});
        return r;
    }

    [[nodiscard]] static double source_position(const Zone& z, double pos) noexcept {
        return z.reverse ? static_cast<double>(z.end) - 1.0 - pos : static_cast<double>(z.start) + pos;
    }

    // ---- Notes ---------------------------------------------------------------------------------

    [[nodiscard]] bool holds_other_key(std::uint8_t ch, int key) const noexcept {
        for (std::size_t i = 0; i < held_count_; ++i) {
            if (held_[i].channel == ch && held_[i].key != key) {
                return true;
            }
        }
        return false;
    }

    void hold_push(std::uint8_t ch, int key, float velocity) noexcept {
        hold_remove(ch, key);
        if (held_count_ == kMaxHeld) { // forget the oldest
            std::copy(held_.begin() + 1, held_.end(), held_.begin());
            --held_count_;
        }
        held_[held_count_++] = Held{ch, key, velocity};
    }

    void hold_remove(std::uint8_t ch, int key) noexcept {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < held_count_; ++i) {
            if (held_[i].channel != ch || held_[i].key != key) {
                held_[kept++] = held_[i];
            }
        }
        held_count_ = kept;
    }

    [[nodiscard]] const Held* newest_held(std::uint8_t ch) const noexcept {
        for (std::size_t i = held_count_; i > 0; --i) {
            if (held_[i - 1].channel == ch) {
                return &held_[i - 1];
            }
        }
        return nullptr;
    }

    [[nodiscard]] bool sounds_key(std::uint8_t ch, int key) const noexcept {
        return std::any_of(voices_.begin(), voices_.end(), [ch, key](const Voice& v) {
            return v.active && v.channel == ch && v.key == key && v.key_down;
        });
    }

    /// Legato: moves the held voices to `key` when their zones can play it. False when none can.
    [[nodiscard]] bool retune(std::uint8_t ch, int key) noexcept {
        bool moved = false;
        for (Voice& v : voices_) {
            if (!v.active || v.channel != ch || v.released || v.fade_step > 0.0F) {
                continue;
            }
            const int velocity = velocity_127(v.velocity);
            if (!v.zone->matches(key, velocity)) {
                continue;
            }
            const float distance = v.zone->key_track ? static_cast<float>(v.key - key) : 0.0F;
            v.key = key;
            v.key_down = true;
            v.pedal_held = false;
            v.tuning = 0.0F;
            if (settings_.glide_s > 0.0F) {
                set_glide(v, v.glide + distance);
            } else {
                v.glide = 0.0F;
            }
            moved = true;
        }
        if (moved) { // voices that could not follow stop
            for (Voice& v : voices_) {
                if (v.active && v.channel == ch && v.key != key) {
                    start_fade(v, kStealFadeMs);
                }
            }
        }
        return moved;
    }

    [[nodiscard]] static int velocity_127(float velocity) noexcept {
        return std::clamp(static_cast<int>(std::lround(velocity * 127.0F)), 1, 127);
    }

    void set_glide(Voice& v, float semitones) const noexcept {
        v.glide = semitones;
        v.glide_step = static_cast<float>(std::fabs(semitones) /
                                          std::max(1.0, static_cast<double>(settings_.glide_s) * sample_rate_));
    }

    void start_note(std::uint8_t ch, int key, float velocity, float glide_from) noexcept {
        const int vel = velocity_127(velocity);
        // One number per note chooses among the random layers.
        const float draw = 0.5F * (noise(++random_state_, 0x51ED270BU) + 1.0F);
        const auto chosen = [draw](const Zone& z) noexcept {
            return draw >= z.random_low && (draw < z.random_high || z.random_high >= 1.0F);
        };
        // Round robin by count: whether a zone's turn has come is decided before the counters move.
        const auto in_turn = [this](const Zone& z, std::size_t index) noexcept {
            return z.sequence_length <= 1 || index >= current_->counters.size() ||
                   current_->counters[index] % z.sequence_length == z.sequence_position - 1U;
        };
        const std::vector<Zone>& zones = current_->zones;
        // Round robin by group: of the matching zones of a group, one plays per note, in turn.
        std::array<std::uint16_t, 256> members{};
        bool any = false;
        for (const Zone& z : zones) {
            if (z.matches(key, vel)) {
                any = true;
                if (z.rr_group != 0) {
                    ++members[z.rr_group];
                }
            }
        }
        if (!any) {
            return;
        }
        std::array<std::uint16_t, 256> seen{};
        const auto plays = [&](std::size_t index) noexcept {
            const Zone& z = zones[index];
            if (!z.matches(key, vel)) {
                return false;
            }
            if (z.rr_group != 0 && seen[z.rr_group]++ != rr_counter_[z.rr_group] % members[z.rr_group]) {
                return false;
            }
            return chosen(z) && in_turn(z, index);
        };
        const std::uint64_t first_serial = next_serial_ + 1;
        // Choke first, so that zones of this note do not silence each other.
        for (std::size_t i = 0; i < zones.size(); ++i) {
            if (!plays(i) || zones[i].group == 0) {
                continue;
            }
            for (Voice& v : voices_) {
                if (v.active && v.zone->off_by == zones[i].group) {
                    if (v.zone->off_release) {
                        v.key_down = false;
                        v.pedal_held = false;
                        release(v);
                    } else {
                        start_fade(v, kStealFadeMs);
                    }
                }
            }
        }
        seen.fill(0);
        for (std::size_t i = 0; i < zones.size(); ++i) {
            if (plays(i)) {
                start_voice(zones[i], ch, key, velocity, glide_from, first_serial);
            }
        }
        for (std::size_t group = 1; group < members.size(); ++group) {
            if (members[group] != 0) {
                ++rr_counter_[group];
            }
        }
        for (std::size_t i = 0; i < zones.size() && i < current_->counters.size(); ++i) {
            if (zones[i].sequence_length > 1 && zones[i].matches(key, vel)) {
                ++current_->counters[i];
            }
        }
    }

    /// A free voice, stealing within the polyphony limit. `first_serial`: voices of the note being
    /// started are never stolen.
    [[nodiscard]] Voice& allocate(std::uint64_t first_serial) noexcept {
        for (;;) {
            int sounding = 0;
            Voice* victim = nullptr;
            for (Voice& v : voices_) {
                if (!v.active || v.fade_step > 0.0F) {
                    continue;
                }
                ++sounding;
                if (v.serial >= first_serial) {
                    continue;
                }
                // Released voices go first, then the oldest.
                if (victim == nullptr || (v.released && !victim->released) ||
                    (v.released == victim->released && v.serial < victim->serial)) {
                    victim = &v;
                }
            }
            if (sounding < settings_.polyphony || victim == nullptr) {
                break;
            }
            start_fade(*victim, kStealFadeMs);
        }
        Voice* reuse = &voices_[0];
        for (Voice& v : voices_) {
            if (!v.active) {
                return v;
            }
            // Every slot busy so far: prefer the fading voice closest to silence, else the oldest.
            const bool fading = v.fade_step > 0.0F;
            const bool reuse_fading = reuse->fade_step > 0.0F;
            if (fading != reuse_fading ? fading : (fading ? v.fade < reuse->fade : v.serial < reuse->serial)) {
                reuse = &v;
            }
        }
        return *reuse;
    }

    void start_voice(const Zone& z, std::uint8_t ch, int key, float velocity, float glide_from,
                     std::uint64_t first_serial) noexcept {
        Voice& v = allocate(first_serial);
        v = Voice{};
        v.active = true;
        v.owner = current_;
        v.zone = &z;
        v.serial = ++next_serial_;
        v.channel = ch;
        v.key = key;
        v.velocity = velocity;
        v.key_down = true;
        v.looping = z.loop != LoopMode::Off && !z.one_shot;
        const EnvelopeSettings amp = amp_envelope(z);
        begin_envelope(v.amp, amp.attack_s, amp.hold_s);
        begin_envelope(v.filter_env, settings_.filter_env.attack_s, 0.0F);
        v.random = noise(static_cast<std::uint32_t>(v.serial), 0x9E3779B9U);
        // Sample start modulation is read once, as the note begins.
        float start = 0.0F;
        for (const ModSlot& slot : settings_.mods) {
            if (slot.dest == ModDest::Start) {
                start += slot.amount * source_value(v, slot.source);
            }
        }
        if (start > 0.0F) {
            const Region region = region_of(z);
            v.pos = std::floor(std::min(start, 1.0F) * static_cast<float>(region.length - 1));
            v.looping = v.looping && v.pos < static_cast<double>(region.loop_b);
        }
        const bool starts_inside = (z.reverse ? z.end < z.frames : z.start > 0) || v.pos > 0.0;
        if (starts_inside) {
            v.fade_in_frames = static_cast<std::uint32_t>(kStartFadeMs * 0.001 * sample_rate_);
            v.fade_in_left = v.fade_in_frames;
        }
        if (z.key_track && glide_from != 0.0F) {
            set_glide(v, glide_from);
        }
    }

    /// The amplitude envelope of a voice playing `z`.
    [[nodiscard]] EnvelopeSettings amp_envelope(const Zone& z) const noexcept {
        if (!z.own_envelope) {
            return settings_.amp;
        }
        EnvelopeSettings e = z.amp;
        e.attack_s += settings_.attack_add_s;
        e.decay_s *= settings_.decay_scale;
        e.release_s *= settings_.release_scale;
        return e;
    }

    static void begin_envelope(Env& e, float attack_s, float hold_s) noexcept {
        e.held = 0;
        if (attack_s > 0.0F) {
            e.stage = Stage::Attack;
            e.level = 0.0F;
        } else {
            e.stage = hold_s > 0.0F ? Stage::Hold : Stage::Decay;
            e.level = 1.0F;
        }
    }

    static void release(Voice& v) noexcept {
        if (v.released) {
            return;
        }
        v.released = true;
        v.amp.stage = Stage::Release;
        v.filter_env.stage = Stage::Release;
    }

    void start_fade(Voice& v, float ms) const noexcept {
        if (!v.active) {
            return;
        }
        const float samples = std::max(1.0F, ms * 0.001F * static_cast<float>(sample_rate_));
        v.fade_step = std::max(v.fade_step, v.fade / samples);
        v.key_down = false;
        v.pedal_held = false;
    }

    // ---- Modulation ----------------------------------------------------------------------------

    /// A repeatable value in [-1, 1) from two numbers (no state, safe on the audio thread).
    [[nodiscard]] static float noise(std::uint32_t a, std::uint32_t b) noexcept {
        std::uint32_t x = a * 0x2545F491U ^ (b + 0x6C8E9CF5U);
        x ^= x >> 15U;
        x *= 0x2C1B3C6DU;
        x ^= x >> 12U;
        x *= 0x297A2D39U;
        x ^= x >> 15U;
        return static_cast<float>(x >> 8U) / 8388608.0F - 1.0F;
    }

    [[nodiscard]] static float lfo_wave(LfoShape shape, double phase, std::uint32_t cycle, std::uint32_t seed) noexcept {
        const auto p = static_cast<float>(phase);
        switch (shape) {
        case LfoShape::Sine: return static_cast<float>(std::sin(2.0 * std::numbers::pi * phase));
        case LfoShape::Triangle: return p < 0.25F ? 4.0F * p : p < 0.75F ? 2.0F - 4.0F * p : 4.0F * p - 4.0F;
        case LfoShape::SawUp: return 2.0F * p - 1.0F;
        case LfoShape::SawDown: return 1.0F - 2.0F * p;
        case LfoShape::Square: return p < 0.5F ? 1.0F : -1.0F;
        case LfoShape::Random: return noise(seed, cycle);
        }
        return 0.0F;
    }

    [[nodiscard]] float source_value(const Voice& v, ModSource source) const noexcept {
        switch (source) {
        case ModSource::Off: break;
        case ModSource::Velocity: return v.velocity;
        case ModSource::Key: return std::clamp(static_cast<float>(v.key - 60) / 64.0F, -1.0F, 1.0F);
        case ModSource::AmpEnv: return v.amp.level;
        case ModSource::FilterEnv: return v.filter_env.level;
        case ModSource::Lfo1: return v.lfo[0].value;
        case ModSource::Lfo2: return v.lfo[1].value;
        case ModSource::ModWheel: return mod_[v.channel];
        case ModSource::Pressure: return pressure_[v.channel];
        case ModSource::Random: return v.random;
        }
        return 0.0F;
    }

    /// The total of the matrix for each destination, from the current source values.
    [[nodiscard]] std::array<float, kModDestCount> modulation(const Voice& v) const noexcept {
        std::array<float, kModDestCount> sum{};
        for (const ModSlot& slot : settings_.mods) {
            if (slot.source == ModSource::Off || slot.dest == ModDest::Off || slot.amount == 0.0F) {
                continue;
            }
            float value = slot.amount * source_value(v, slot.source);
            if (slot.dest == ModDest::Pitch) {
                value *= std::fabs(slot.amount);
            }
            sum[static_cast<std::size_t>(slot.dest)] += value;
        }
        return sum;
    }

    /// Runs a voice's LFOs over the next `frames`: their values for this period, rates modulated by
    /// the matrix (from the values of the period before).
    void advance_lfos(Voice& v, std::uint32_t frames) noexcept {
        const std::array<float, kModDestCount> before = modulation(v);
        const std::array<const LfoSettings*, 2> settings{&settings_.lfo1, &settings_.lfo2};
        for (std::size_t i = 0; i < 2; ++i) {
            const LfoSettings& s = *settings[i];
            Voice::Lfo& lfo = v.lfo[i];
            const float depth = s.fade_s > 0.0F ? std::min(1.0F, static_cast<float>(v.age_s) / s.fade_s) : 1.0F;
            const auto seed = static_cast<std::uint32_t>(v.serial * 2U + i);
            lfo.value = depth * lfo_wave(s.shape, lfo.phase, lfo.cycle, seed);
            const float bend = before[static_cast<std::size_t>(i == 0 ? ModDest::Lfo1Rate : ModDest::Lfo2Rate)];
            const double hz = std::clamp(s.hz * std::exp2(bend * 4.0F), 0.01F, 200.0F);
            lfo.phase += hz * frames / sample_rate_;
            const double whole = std::floor(lfo.phase);
            lfo.cycle += static_cast<std::uint32_t>(whole);
            lfo.phase -= whole;
        }
        v.age_s += frames / sample_rate_;
    }

    // ---- Rendering -----------------------------------------------------------------------------

    [[nodiscard]] EnvCoefficients coefficients(const EnvelopeSettings& e) const noexcept {
        const auto sr = static_cast<float>(sample_rate_);
        constexpr float kSixtyDb = -6.9077553F; // ln(0.001)
        EnvCoefficients c;
        c.attack_step = e.attack_s > 0.0F ? 1.0F / std::max(1.0F, e.attack_s * sr) : 1.0F;
        c.decay = e.decay_s > 0.0F ? std::exp(kSixtyDb / (e.decay_s * sr)) : 0.0F;
        c.sustain = std::clamp(e.sustain, 0.0F, 1.0F);
        c.release = std::exp(kSixtyDb / (std::max(0.001F, e.release_s) * sr));
        c.hold = static_cast<std::uint32_t>(std::clamp(e.hold_s, 0.0F, 120.0F) * sr);
        return c;
    }

    static float advance(Env& e, const EnvCoefficients& c) noexcept {
        switch (e.stage) {
        case Stage::Attack:
            e.level += c.attack_step;
            if (e.level >= 1.0F) {
                e.level = 1.0F;
                e.stage = c.hold > 0 ? Stage::Hold : Stage::Decay;
            }
            break;
        case Stage::Hold:
            if (++e.held >= c.hold) {
                e.stage = Stage::Decay;
            }
            break;
        case Stage::Decay:
            e.level = c.sustain + (e.level - c.sustain) * c.decay;
            if (std::fabs(e.level - c.sustain) < kSettled) {
                e.level = c.sustain;
                e.stage = Stage::Sustain;
            }
            break;
        case Stage::Sustain:
            e.level += (c.sustain - e.level) * 0.005F; // follows a moved knob without clicks
            if (std::fabs(e.level - c.sustain) < kSettled) {
                e.level = c.sustain;
                if (c.sustain <= 0.0F) {
                    e.stage = Stage::Idle;
                }
            }
            break;
        case Stage::Release:
            e.level *= c.release;
            if (e.level < 1.0e-4F) {
                e.level = 0.0F;
                e.stage = Stage::Idle;
            }
            break;
        case Stage::Idle:
            break;
        }
        return e.level;
    }

    /// The sample at playback position `k` as the voice hears it: loop repeats and the crossfade
    /// applied, silence outside the region.
    [[nodiscard]] static float fetch(const float* data, const Zone& z, const Region& r, const Voice& v,
                                     std::int64_t k) noexcept {
        const std::int64_t loop = r.loop_b - r.loop_a;
        if (v.looping) {
            if (k >= r.loop_b) {
                k = r.loop_a + (k - r.loop_a) % loop;
            } else if (v.wrapped && k < r.loop_a) {
                k = r.loop_b - 1 - (r.loop_a - 1 - k) % loop;
            }
        }
        if (k < 0 || k >= r.length) {
            return 0.0F;
        }
        const auto at = [data, &z](std::int64_t position) noexcept {
            const auto p = static_cast<std::uint64_t>(position);
            return data[z.reverse ? z.end - 1 - p : z.start + p];
        };
        float value = at(k);
        if (v.looping && r.crossfade > 0 && k >= r.loop_b - r.crossfade && k < r.loop_b) {
            // Linear blend towards the audio that leads into the loop start; complete on the last frame.
            const float w = static_cast<float>(k - (r.loop_b - r.crossfade) + 1) /
                            static_cast<float>(r.crossfade);
            value += w * (at(k - loop) - value);
        }
        return value;
    }

    void render_voice(Voice& v, float* out_l, float* out_r, std::uint32_t frames) noexcept {
        const Zone& z = *v.zone;
        const Region region = region_of(z);
        const Settings& s = settings_;
        const std::uint8_t ch = v.channel;

        advance_lfos(v, frames);
        const std::array<float, kModDestCount> mod = modulation(v);
        const auto moved = [&mod](ModDest d) noexcept { return mod[static_cast<std::size_t>(d)]; };
        const float lfo = v.lfo[0].value;

        const float wheel = std::max(mod_[ch], pressure_[ch]);
        const float vibrato = (s.vibrato_cents + wheel * 50.0F) * 0.01F * lfo;
        const double semitones = (z.key_track ? v.key - z.root_key : 0) +
                                 static_cast<double>(z.tune_cents + s.fine_cents) * 0.01 +
                                 s.transpose + bend_[ch] * s.bend_range + v.tuning + v.glide + vibrato +
                                 moved(ModDest::Pitch) * 48.0F;
        const double raw_ratio = std::exp2(semitones / 12.0) * z.sample_rate / sample_rate_;
        const double ratio =
            std::isfinite(raw_ratio) ? std::clamp(raw_ratio, 1.0 / 1024.0, kMaxRatio) : 1.0;
        const SincBank& bank = tables_->bank_for(ratio);
        if (v.glide != 0.0F) {
            const float travel = v.glide_step * static_cast<float>(frames);
            v.glide = std::fabs(v.glide) <= travel ? 0.0F : v.glide - std::copysign(travel, v.glide);
        }

        const EnvCoefficients amp = coefficients(amp_envelope(z));
        const EnvCoefficients fenv = coefficients(s.filter_env);

        const bool filtering = s.filter != FilterType::Off;
        float k1 = 2.0F;
        std::array<float, 3> a{};
        std::array<float, 3> b{}; // second stage of the 24 dB low pass
        if (filtering) {
            const float octaves = s.env_octaves * v.filter_env.level +
                                  s.key_track * static_cast<float>(v.key - 60) / 12.0F +
                                  s.velocity_octaves * (v.velocity - 1.0F) + s.lfo_filter_octaves * lfo +
                                  moved(ModDest::Cutoff) * 6.0F;
            const float top = 0.45F * static_cast<float>(sample_rate_);
            const float hz = std::clamp(smoothed_cutoff_ * std::exp2(octaves), 20.0F, top);
            const float g = std::tan(std::numbers::pi_v<float> * hz / static_cast<float>(sample_rate_));
            k1 = 2.0F - 1.96F * std::clamp(s.resonance + moved(ModDest::Resonance), 0.0F, 1.0F);
            const auto solve = [g](float k) noexcept {
                const float a1 = 1.0F / (1.0F + g * (g + k));
                const float a2 = g * a1;
                return std::array<float, 3>{a1, a2, g * a2};
            };
            a = solve(k1);
            b = solve(std::numbers::sqrt2_v<float>);
        }

        const float sensitivity = z.velocity_track >= 0.0F
                                      ? std::clamp(z.velocity_track * s.velocity_scale, 0.0F, 1.0F)
                                      : s.velocity_amount;
        const float velocity_gain = 1.0F - sensitivity + sensitivity * v.velocity * v.velocity;
        const float gain = z.gain * velocity_gain * s.gain * std::clamp(1.0F + moved(ModDest::Level), 0.0F, 2.0F);
        const float pan = std::clamp(z.pan + s.pan + moved(ModDest::Pan), -1.0F, 1.0F);
        // Saturation: a tanh curve that keeps full scale where it is; no drive, no change.
        const float drive = std::clamp(s.drive + moved(ModDest::Drive), 0.0F, 1.0F);
        const float push = 1.0F + 15.0F * drive * drive;
        const float makeup = drive > 0.0F ? 1.0F / std::tanh(push) : 1.0F;
        const float target_l = gain * std::min(1.0F, 1.0F - pan);
        const float target_r = gain * std::min(1.0F, 1.0F + pan);
        if (!v.gain_valid) {
            v.gain_valid = true;
            v.gain_l = target_l;
            v.gain_r = target_r;
        }
        const float step_l = (target_l - v.gain_l) / static_cast<float>(frames);
        const float step_r = (target_r - v.gain_r) / static_cast<float>(frames);

        // Declick at an end that cuts into the sample.
        const bool ends_inside = z.reverse ? z.start > 0 : z.end < z.frames;
        const double end_fade = ends_inside ? kEndFadeMs * 0.001 * z.sample_rate : 0.0;

        const int half = bank.half;
        std::array<float, 2 * kMaxKernelHalf> scratch_l{};
        std::array<float, 2 * kMaxKernelHalf> scratch_r{};
        const bool mono = z.left == z.right;

        for (std::uint32_t i = 0; i < frames; ++i) {
            if (v.looping && v.released && z.loop == LoopMode::UntilRelease) {
                // Leave the loop where the kernel sees plain audio on both sides.
                const auto at = static_cast<std::int64_t>(v.pos);
                if (at + half < region.loop_b - region.crossfade &&
                    (!v.wrapped || at - half >= region.loop_a)) {
                    v.looping = false;
                }
            }
            if (!v.looping && v.pos >= static_cast<double>(region.length)) {
                v.active = false;
                return;
            }

            const auto index = static_cast<std::int64_t>(v.pos);
            const double frac = v.pos - static_cast<double>(index);
            const std::int64_t first = index - half + 1;
            const std::int64_t last = index + half;
            const std::int64_t plain_from = v.looping && v.wrapped ? region.loop_a : 0;
            const std::int64_t plain_to =
                v.looping ? region.loop_b - region.crossfade : region.length;
            const float* in_l = scratch_l.data();
            const float* in_r = scratch_r.data();
            if (!z.reverse && first >= plain_from && last < plain_to) {
                const auto offset = static_cast<std::size_t>(z.start) + static_cast<std::size_t>(first);
                in_l = z.left + offset;
                in_r = z.right + offset;
            } else {
                for (int m = 0; m < 2 * half; ++m) {
                    scratch_l[static_cast<std::size_t>(m)] = fetch(z.left, z, region, v, first + m);
                }
                if (mono) {
                    in_r = in_l;
                } else {
                    for (int m = 0; m < 2 * half; ++m) {
                        scratch_r[static_cast<std::size_t>(m)] = fetch(z.right, z, region, v, first + m);
                    }
                }
            }
            float left = 0.0F;
            float right = 0.0F;
            sinc_read(bank, frac, in_l, in_r, left, right);

            if (drive > 0.0F) {
                // Crossfades in over the first 5 % so that moving the knob off zero does not jump.
                const float wet = std::min(1.0F, drive * 20.0F);
                left += wet * (std::tanh(push * left) * makeup - left);
                right += wet * (std::tanh(push * right) * makeup - right);
            }

            if (filtering) {
                left = filter_sample(s.filter, left, a, k1, v.svf[0], v.svf[1]);
                right = filter_sample(s.filter, right, a, k1, v.svf[2], v.svf[3]);
                if (s.filter == FilterType::LowPass24) {
                    left = filter_sample(s.filter, left, b, std::numbers::sqrt2_v<float>, v.svf[4], v.svf[5]);
                    right = filter_sample(s.filter, right, b, std::numbers::sqrt2_v<float>, v.svf[6], v.svf[7]);
                }
            }

            float level = advance(v.amp, amp);
            (void)advance(v.filter_env, fenv);
            if (v.fade_in_left > 0) {
                level *= 1.0F - static_cast<float>(v.fade_in_left) / static_cast<float>(v.fade_in_frames + 1U);
                --v.fade_in_left;
            }
            if (end_fade > 0.0 && !v.looping) {
                const double left_over = static_cast<double>(region.length) - v.pos;
                if (left_over < end_fade) {
                    level *= static_cast<float>(std::max(0.0, left_over / end_fade));
                }
            }
            level *= v.fade;
            v.gain_l += step_l;
            v.gain_r += step_r;
            out_l[i] += left * level * v.gain_l;
            out_r[i] += right * level * v.gain_r;

            if (v.fade_step > 0.0F) {
                v.fade -= v.fade_step;
                if (v.fade <= 0.0F) {
                    v.active = false;
                    return;
                }
            }
            if (v.amp.stage == Stage::Idle) {
                v.active = false;
                return;
            }
            v.pos += ratio;
            if (v.looping && v.pos >= static_cast<double>(region.loop_b)) {
                const auto loop = static_cast<double>(region.loop_b - region.loop_a);
                v.pos -= loop * std::floor((v.pos - static_cast<double>(region.loop_a)) / loop);
                v.wrapped = true;
            }
        }
        v.gain_l = target_l;
        v.gain_r = target_r;
    }

    static float filter_sample(FilterType type, float in, const std::array<float, 3>& a, float k,
                               float& ic1, float& ic2) noexcept {
        const float v3 = in - ic2;
        const float v1 = a[0] * ic1 + a[1] * v3;
        const float v2 = ic2 + a[1] * ic1 + a[2] * v3;
        ic1 = 2.0F * v1 - ic1;
        ic2 = 2.0F * v2 - ic2;
        if (!std::isfinite(ic1) || std::fabs(ic1) < 1e-20F) {
            ic1 = 0.0F;
        }
        if (!std::isfinite(ic2) || std::fabs(ic2) < 1e-20F) {
            ic2 = 0.0F;
        }
        switch (type) {
        case FilterType::HighPass12:
            return in - k * v1 - v2;
        case FilterType::BandPass:
            return k * v1; // unity gain at the centre
        case FilterType::Notch:
            return in - k * v1;
        case FilterType::Off:
        case FilterType::LowPass12:
        case FilterType::LowPass24:
            break;
        }
        return v2;
    }

    void smooth_cutoff() noexcept {
        const float target = std::clamp(settings_.cutoff_hz, 20.0F, 22000.0F);
        if (smoothed_cutoff_ <= 0.0F) {
            smoothed_cutoff_ = target;
        } else { // glide in pitch, not in Hz
            smoothed_cutoff_ *= std::pow(target / smoothed_cutoff_, 0.25F);
        }
    }

    // ---- Program hand-over ---------------------------------------------------------------------

    [[nodiscard]] bool uses(const Program* program) const noexcept {
        return std::any_of(voices_.begin(), voices_.end(), [program](const Voice& v) {
            return v.active && v.owner == program;
        });
    }

    void retire(Program* program) noexcept {
        const std::size_t head = retired_head_.load(std::memory_order_relaxed);
        if (head - retired_tail_.load(std::memory_order_acquire) >= kRetiredCapacity) {
            return; // cannot happen: every publish empties the ring and retires at most two
        }
        retired_[head % kRetiredCapacity] = program;
        retired_head_.store(head + 1, std::memory_order_release);
    }

    void adopt_pending() noexcept {
        const std::size_t head = retired_head_.load(std::memory_order_relaxed);
        const std::size_t tail = retired_tail_.load(std::memory_order_acquire);
        if (kRetiredCapacity - (head - tail) < 2U) {
            return; // wait until the owner drains so retire() cannot overflow
        }
        Program* next = pending_.exchange(nullptr, std::memory_order_acq_rel);
        if (next == nullptr) {
            return;
        }
        if (retiring_ != nullptr) { // a second swap while old voices still fade: they stop now
            for (Voice& v : voices_) {
                if (v.owner == retiring_) {
                    v.active = false;
                }
            }
            retire(retiring_);
            retiring_ = nullptr;
        }
        Program* old = current_;
        current_ = next;
        if (old == nullptr) {
            return;
        }
        for (Voice& v : voices_) {
            if (v.active && v.owner == old && !migrate(v, *next)) {
                start_fade(v, kSwapFadeMs);
            }
        }
        if (uses(old)) {
            retiring_ = old;
        } else {
            retire(old);
        }
    }

    /// Moves a sounding voice to the zone with the same id in `next` when it plays the same audio,
    /// so that editing a zone (its level, loop points, ...) is heard without restarting notes.
    [[nodiscard]] static bool migrate(Voice& v, const Program& next) noexcept {
        const Zone& before = *v.zone;
        for (const Zone& z : next.zones) {
            if (z.id != before.id) {
                continue;
            }
            if (z.left != before.left || z.right != before.right || z.frames != before.frames ||
                z.reverse != before.reverse) {
                return false;
            }
            const double frame = source_position(before, v.pos);
            const double pos = z.reverse ? static_cast<double>(z.end) - 1.0 - frame
                                         : frame - static_cast<double>(z.start);
            if (pos < 0.0 || pos >= static_cast<double>(z.end - z.start)) {
                return false;
            }
            const bool stays_looping = z.loop != LoopMode::Off && !z.one_shot &&
                                       !(v.released && z.loop == LoopMode::UntilRelease && !v.looping);
            v.zone = &z;
            v.owner = &next;
            v.pos = pos;
            const Region r = region_of(z);
            v.looping = stays_looping && pos < static_cast<double>(r.loop_b);
            v.wrapped = v.wrapped && pos >= static_cast<double>(r.loop_a);
            return true;
        }
        return false;
    }

    const SincTables* tables_;
    Settings settings_;
    double sample_rate_ = 48000.0;
    std::array<Voice, kMaxVoices> voices_{};
    std::uint64_t next_serial_ = 0;

    std::array<Held, kMaxHeld> held_{};
    std::size_t held_count_ = 0;
    std::array<bool, 16> pedal_{};
    std::array<float, 16> bend_{};
    std::array<float, 16> mod_{};
    std::array<float, 16> pressure_{};
    std::array<int, 16> last_key_{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::array<std::uint32_t, 256> rr_counter_{};
    std::uint32_t random_state_ = 0;
    float smoothed_cutoff_ = -1.0F;

    std::atomic<Program*> pending_{nullptr};
    Program* current_ = nullptr;  ///< owned by the audio thread
    Program* retiring_ = nullptr; ///< the previous program while its voices fade out
    std::array<Program*, kRetiredCapacity> retired_{};
    std::atomic<std::size_t> retired_head_{0};
    std::atomic<std::size_t> retired_tail_{0};
};

} // namespace baccan::sampler

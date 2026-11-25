// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// What every instrument built on the Baccan sampling engine shares: the adapter between the host's
// device interface and project zones on one side and the host independent engine (engine.hpp) on
// the other. A concrete instrument adds its parameters and their mapping to the engine's settings.

#pragma once

#include "audio/devices/device.hpp"
#include "baccan_sampler/engine.hpp"
#include "core/project_model.hpp"
#include "core/sampler_zones.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace baccan::sampler {

/// The engine program for a set of project zones; zones without audio are left out.
[[nodiscard]] inline std::unique_ptr<Program> make_program(const std::vector<core::SampleSlotModel>& zones) {
    static_assert(static_cast<int>(core::ZoneLoop::Off) == static_cast<int>(LoopMode::Off));
    static_assert(static_cast<int>(core::ZoneLoop::Forward) == static_cast<int>(LoopMode::Forward));
    static_assert(static_cast<int>(core::ZoneLoop::UntilRelease) == static_cast<int>(LoopMode::UntilRelease));
    auto program = std::make_unique<Program>();
    program->zones.reserve(zones.size());
    for (const core::SampleSlotModel& slot : zones) {
        if (slot.buffer == nullptr || slot.buffer->frame_count() == 0) {
            continue;
        }
        const core::SampleZone& m = slot.zone;
        const std::uint64_t frames = slot.buffer->frame_count();
        const core::ZonePoints points = core::resolve_zone_points(m, frames);
        Zone z;
        z.id = slot.slot;
        z.left = slot.buffer->samples_l.data();
        z.right = slot.buffer->samples_r.data();
        z.frames = frames;
        z.sample_rate = slot.buffer->sample_rate;
        z.key_low = m.key_low;
        z.key_high = m.key_high;
        z.root_key = m.root_key;
        z.velocity_low = m.velocity_low;
        z.velocity_high = m.velocity_high;
        z.key_track = m.key_track;
        z.tune_cents = m.tune_cents;
        z.gain = std::pow(10.0F, m.gain_db / 20.0F);
        z.pan = m.pan;
        z.start = points.start;
        z.end = points.end;
        z.loop = static_cast<LoopMode>(m.loop);
        z.loop_start = points.loop_start;
        z.loop_end = points.loop_end;
        z.crossfade = static_cast<std::uint64_t>(
            std::llround(std::max(0.0F, m.crossfade_ms) * 0.001 * static_cast<double>(slot.buffer->sample_rate)));
        z.one_shot = m.one_shot;
        z.reverse = m.reverse;
        // A choke group is a zone silencing its own group; instruments from packs name both sides.
        z.group = m.choke_group != 0 ? m.choke_group : m.group;
        z.off_by = m.choke_group != 0 ? m.choke_group : m.off_by;
        z.off_release = m.off_release;
        z.sequence_length = m.sequence_length;
        z.sequence_position = m.sequence_position;
        z.random_low = m.random_low;
        z.random_high = m.random_high;
        z.velocity_track = m.velocity_track;
        if (m.envelope.has_value()) {
            z.own_envelope = true;
            z.amp = {m.envelope->attack_s, m.envelope->decay_s, m.envelope->sustain, m.envelope->release_s,
                     m.envelope->hold_s};
        }
        z.rr_group = m.rr_group;
        if (program->add(z)) {
            program->owners.push_back(slot.buffer);
        }
    }
    return program;
}

class ZoneInstrument : public audio::AudioDevice {
public:
    [[nodiscard]] audio::DeviceKind kind() const noexcept override { return audio::DeviceKind::Instrument; }

    void activate(double sample_rate, std::uint32_t /*max_frames*/) noexcept override {
        sample_rate_ = sample_rate > 1000.0 ? sample_rate : 48000.0;
        reset();
    }

    void reset() noexcept override {
        engine_.reset();
        playhead_.store(0, std::memory_order_relaxed);
    }

    void process(const audio::ProcessContext& ctx) noexcept override {
        if (ctx.out_l == nullptr || ctx.out_r == nullptr || ctx.nframes == 0U) {
            return;
        }
        std::fill_n(ctx.out_l, ctx.nframes, 0.0F);
        std::fill_n(ctx.out_r, ctx.nframes, 0.0F);
        engine_.begin_block(settings(), ctx.sample_rate > 1000.0 ? ctx.sample_rate : sample_rate_);
        std::uint32_t position = 0;
        std::uint32_t event = 0;
        while (position < ctx.nframes) {
            while (event < ctx.note_event_count && ctx.note_events[event].sample_offset <= position) {
                handle(ctx.note_events[event++]);
            }
            std::uint32_t next = ctx.nframes;
            if (event < ctx.note_event_count) {
                next = std::min(next, ctx.note_events[event].sample_offset);
            }
            engine_.render(ctx.out_l + position, ctx.out_r + position, next - position);
            position = next;
        }
        std::uint32_t zone = 0;
        double frame = 0.0;
        playhead_.store(engine_.newest_voice(zone, frame)
                            ? (static_cast<std::uint64_t>(zone + 1U) << 40U) |
                                  static_cast<std::uint64_t>(std::max(0.0, frame))
                            : 0U,
                        std::memory_order_relaxed);
    }

    [[nodiscard]] bool accepts_sample_zones() const noexcept override { return true; }

    /// Non-RT (one thread at a time): the zones to play. Safe while `process()` runs, and a no-op
    /// when neither the zones nor their audio changed.
    void set_sample_zones(const std::vector<core::SampleSlotModel>& zones) override {
        const bool unchanged = std::equal(zones.begin(), zones.end(), published_.begin(), published_.end(),
                                          [](const core::SampleSlotModel& a, const core::SampleSlotModel& b) {
                                              return a == b && a.buffer == b.buffer;
                                          });
        if (unchanged) {
            engine_.collect_retired();
            return;
        }
        engine_.publish(make_program(zones));
        published_ = zones;
    }

    [[nodiscard]] bool sample_playhead(std::uint32_t& zone_id, double& frame) const noexcept override {
        const std::uint64_t packed = playhead_.load(std::memory_order_relaxed);
        if (packed == 0) {
            return false;
        }
        zone_id = static_cast<std::uint32_t>(packed >> 40U) - 1U;
        frame = static_cast<double>(packed & 0xFFFFFFFFFFULL);
        return true;
    }

    /// For tests: read only while `process()` is not running.
    [[nodiscard]] const SamplerEngine& engine() const noexcept { return engine_; }

protected:
    /// The sound settings for the coming block, read from the parameters (audio thread).
    [[nodiscard]] virtual Settings settings() noexcept = 0;

private:
    void handle(const audio::NoteEvent& e) noexcept {
        switch (e.type) {
        case audio::NoteEventType::NoteOn:
            if (e.velocity > 0.0F) {
                engine_.note_on(e.channel, e.key, e.velocity);
            } else {
                engine_.note_off(e.channel, e.key);
            }
            break;
        case audio::NoteEventType::NoteOff:
            engine_.note_off(e.channel, e.key);
            break;
        case audio::NoteEventType::AllNotesOff:
            engine_.all_notes_off();
            break;
        case audio::NoteEventType::PitchBend:
            engine_.pitch_bend(e.channel, e.velocity);
            break;
        case audio::NoteEventType::ControlChange:
            engine_.controller(e.channel, e.key, e.velocity);
            break;
        case audio::NoteEventType::NoteTuning:
            engine_.note_tuning(e.channel, e.key, e.velocity);
            break;
        case audio::NoteEventType::ChannelPressure:
            engine_.channel_pressure(e.channel, e.velocity);
            break;
        }
    }

    SamplerEngine engine_;
    std::vector<core::SampleSlotModel> published_; ///< publishing thread only
    std::atomic<std::uint64_t> playhead_{0};
    double sample_rate_ = 48000.0;
};

} // namespace baccan::sampler

#include "audio/devices/basic_synth.hpp"

#include <clap/clap.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <new>
#include <utility>

namespace {

struct ClapSynthStateBlob {
    std::uint32_t                                      magic{0x42435359U}; // "BCSY"
    std::array<float, baccan::audio::BasicSynth::ParamCount> params{};
};

struct ClapSynthWrapper {
    clap_plugin_t             plugin{};
    baccan::audio::BasicSynth dsp{"baccan.synth", "Baccan Multi-Wave Synth"};
    std::array<baccan::audio::NoteEvent, 128> note_buf{};
};

constexpr const char* const kFeatures[] = {
    CLAP_PLUGIN_FEATURE_INSTRUMENT,
    CLAP_PLUGIN_FEATURE_SYNTHESIZER,
    CLAP_PLUGIN_FEATURE_STEREO,
    nullptr,
};

constexpr clap_plugin_descriptor_t kDescriptor = {
    .clap_version = CLAP_VERSION,
    .id           = "baccan.synth.clap",
    .name         = "Baccan Multi-Wave Synth (CLAP)",
    .vendor       = "Baccan Audio",
    .url          = "https://github.com/baccan-audio/baccan-synth",
    .manual_url   = "",
    .support_url  = "",
    .version      = "0.1.0",
    .description  = "16-voice Dual-Oscillator Multi-Wave Unison Polysynth",
    .features     = kFeatures,
};

std::uint32_t params_count(const clap_plugin_t* /*plugin*/) noexcept {
    return baccan::audio::BasicSynth::ParamCount;
}

bool params_get_info(
    const clap_plugin_t* plugin,
    std::uint32_t        param_index,
    clap_param_info_t*   param_info) noexcept {
    const auto* self = static_cast<const ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr || param_info == nullptr || param_index >= self->dsp.param_count()) {
        return false;
    }
    const auto info = self->dsp.param_info(param_index);
    *param_info = {};
    param_info->id            = info.id;
    param_info->flags         = CLAP_PARAM_IS_AUTOMATABLE;
    param_info->min_value     = 0.0;
    param_info->max_value     = 1.0;
    param_info->default_value = static_cast<double>(info.default_normalized);
    std::snprintf(param_info->name, sizeof(param_info->name), "%s", info.name);
    std::snprintf(param_info->module, sizeof(param_info->module), "%s", info.group);
    return true;
}

bool params_get_value(
    const clap_plugin_t* plugin,
    clap_id              param_id,
    double*              out_value) noexcept {
    const auto* self = static_cast<const ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr || out_value == nullptr || param_id >= self->dsp.param_count()) {
        return false;
    }
    *out_value = static_cast<double>(self->dsp.get_param_normalized(param_id));
    return true;
}

bool params_value_to_text(
    const clap_plugin_t* plugin,
    clap_id              param_id,
    double               value,
    char*                out_buffer,
    std::uint32_t        out_buffer_capacity) noexcept {
    const auto* self = static_cast<const ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr || out_buffer == nullptr || out_buffer_capacity == 0U) {
        return false;
    }
    self->dsp.format_param(param_id, static_cast<float>(value), out_buffer, out_buffer_capacity);
    return true;
}

bool params_text_to_value(
    const clap_plugin_t* /*plugin*/,
    clap_id              /*param_id*/,
    const char*          /*param_value_text*/,
    double*              /*out_value*/) noexcept {
    return false;
}

void params_flush(
    const clap_plugin_t*        plugin,
    const clap_input_events_t*  in,
    const clap_output_events_t* /*out*/) noexcept {
    auto* self = static_cast<ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr || in == nullptr || in->size == nullptr || in->get == nullptr) {
        return;
    }
    const std::uint32_t n = in->size(in);
    for (std::uint32_t i = 0; i < n; ++i) {
        const clap_event_header_t* hdr = in->get(in, i);
        if (hdr != nullptr && hdr->space_id == CLAP_CORE_EVENT_SPACE_ID &&
            hdr->type == CLAP_EVENT_PARAM_VALUE) {
            const auto* pev = reinterpret_cast<const clap_event_param_value_t*>(hdr);
            self->dsp.set_param_normalized(pev->param_id, static_cast<float>(pev->value));
        }
    }
}

constexpr clap_plugin_params_t kExtParams = {
    .count         = params_count,
    .get_info      = params_get_info,
    .get_value     = params_get_value,
    .value_to_text = params_value_to_text,
    .text_to_value = params_text_to_value,
    .flush         = params_flush,
};

bool state_save(const clap_plugin_t* plugin, const clap_ostream_t* stream) noexcept {
    const auto* self = static_cast<const ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr || stream == nullptr || stream->write == nullptr) {
        return false;
    }
    ClapSynthStateBlob blob{};
    for (std::uint32_t i = 0; i < baccan::audio::BasicSynth::ParamCount; ++i) {
        blob.params[i] = self->dsp.get_param_normalized(i);
    }
    const auto written = stream->write(stream, &blob, sizeof(blob));
    return std::cmp_equal(written, sizeof(blob));
}

bool state_load(const clap_plugin_t* plugin, const clap_istream_t* stream) noexcept {
    auto* self = static_cast<ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr || stream == nullptr || stream->read == nullptr) {
        return false;
    }
    ClapSynthStateBlob blob{};
    const auto read_bytes = stream->read(stream, &blob, sizeof(blob));
    if (!std::cmp_equal(read_bytes, sizeof(blob)) || blob.magic != 0x42435359U) {
        return false;
    }
    for (std::uint32_t i = 0; i < baccan::audio::BasicSynth::ParamCount; ++i) {
        self->dsp.set_param_normalized(i, blob.params[i]);
    }
    return true;
}

constexpr clap_plugin_state_t kExtState = {
    .save = state_save,
    .load = state_load,
};

bool plugin_init(const clap_plugin_t* /*plugin*/) noexcept { return true; }

void plugin_destroy(const clap_plugin_t* plugin) noexcept {
    auto* self = static_cast<ClapSynthWrapper*>(plugin->plugin_data);
    delete self;
}

bool plugin_activate(
    const clap_plugin_t* plugin,
    double               sample_rate,
    std::uint32_t        /*min_frames_count*/,
    std::uint32_t        max_frames_count) noexcept {
    auto* self = static_cast<ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr) {
        return false;
    }
    self->dsp.activate(sample_rate, max_frames_count);
    return true;
}

void plugin_deactivate(const clap_plugin_t* /*plugin*/) noexcept {}
bool plugin_start_processing(const clap_plugin_t* /*plugin*/) noexcept { return true; }
void plugin_stop_processing(const clap_plugin_t* /*plugin*/) noexcept {}

void plugin_reset(const clap_plugin_t* plugin) noexcept {
    auto* self = static_cast<ClapSynthWrapper*>(plugin->plugin_data);
    if (self != nullptr) {
        self->dsp.reset();
    }
}

clap_process_status plugin_process(
    const clap_plugin_t*  plugin,
    const clap_process_t* process) noexcept {
    auto* self = static_cast<ClapSynthWrapper*>(plugin->plugin_data);
    if (self == nullptr || process == nullptr || process->audio_outputs_count == 0U) {
        return CLAP_PROCESS_ERROR;
    }

    std::uint32_t note_count = 0;
    if (process->in_events != nullptr && process->in_events->size != nullptr &&
        process->in_events->get != nullptr) {
        const std::uint32_t ev_count = process->in_events->size(process->in_events);
        for (std::uint32_t i = 0; i < ev_count; ++i) {
            const clap_event_header_t* hdr = process->in_events->get(process->in_events, i);
            if (hdr == nullptr || hdr->space_id != CLAP_CORE_EVENT_SPACE_ID) {
                continue;
            }
            if ((hdr->type == CLAP_EVENT_NOTE_ON || hdr->type == CLAP_EVENT_NOTE_OFF) &&
                note_count < self->note_buf.size()) {
                const auto* nev = reinterpret_cast<const clap_event_note_t*>(hdr);
                auto& dst         = self->note_buf[note_count++];
                dst.type          = (hdr->type == CLAP_EVENT_NOTE_ON)
                                        ? baccan::audio::NoteEventType::NoteOn
                                        : baccan::audio::NoteEventType::NoteOff;
                dst.channel       = static_cast<std::uint8_t>(nev->channel);
                dst.key           = static_cast<std::uint8_t>(nev->key);
                dst.sample_offset = hdr->time;
                dst.velocity      = static_cast<float>(nev->velocity);
            } else if (hdr->type == CLAP_EVENT_MIDI && note_count < self->note_buf.size()) {
                // Pitch bend (0xE0), controllers (0xB0: mod wheel, sustain pedal) and channel pressure (0xD0).
                const auto* mev = reinterpret_cast<const clap_event_midi_t*>(hdr);
                const std::uint8_t status = mev->data[0] & 0xF0U;
                if (status == 0xE0U || status == 0xB0U || status == 0xD0U) {
                    auto& dst         = self->note_buf[note_count++];
                    dst               = {};
                    dst.channel       = static_cast<std::uint8_t>(mev->data[0] & 0x0FU);
                    dst.sample_offset = hdr->time;
                    if (status == 0xE0U) {
                        const int raw = (mev->data[1] & 0x7F) | ((mev->data[2] & 0x7F) << 7);
                        dst.type      = baccan::audio::NoteEventType::PitchBend;
                        dst.velocity  = (static_cast<float>(raw) - 8192.0F) / 8192.0F;
                    } else if (status == 0xD0U) {
                        dst.type     = baccan::audio::NoteEventType::ChannelPressure;
                        dst.velocity = static_cast<float>(mev->data[1] & 0x7F) / 127.0F;
                    } else {
                        dst.type     = baccan::audio::NoteEventType::ControlChange;
                        dst.key      = mev->data[1] & 0x7F;
                        dst.velocity = static_cast<float>(mev->data[2] & 0x7F) / 127.0F;
                    }
                }
            } else if (hdr->type == CLAP_EVENT_NOTE_EXPRESSION &&
                       note_count < self->note_buf.size()) {
                // Per-note tuning in semitones (glide notes).
                const auto* xev = reinterpret_cast<const clap_event_note_expression_t*>(hdr);
                if (xev->expression_id == CLAP_NOTE_EXPRESSION_TUNING && xev->key >= 0) {
                    auto& dst         = self->note_buf[note_count++];
                    dst               = {};
                    dst.type          = baccan::audio::NoteEventType::NoteTuning;
                    dst.channel       = static_cast<std::uint8_t>(xev->channel < 0 ? 0 : xev->channel);
                    dst.key           = static_cast<std::uint8_t>(xev->key);
                    dst.sample_offset = hdr->time;
                    dst.velocity      = static_cast<float>(xev->value);
                }
            } else if (hdr->type == CLAP_EVENT_PARAM_VALUE) {
                const auto* pev = reinterpret_cast<const clap_event_param_value_t*>(hdr);
                self->dsp.set_param_normalized(pev->param_id, static_cast<float>(pev->value));
            }
        }
    }

    baccan::audio::ProcessContext ctx{};
    ctx.out_l            = process->audio_outputs[0].data32[0];
    ctx.out_r            = (process->audio_outputs[0].channel_count > 1U)
                               ? process->audio_outputs[0].data32[1]
                               : ctx.out_l;
    ctx.nframes          = process->frames_count;
    ctx.sample_rate      = 48000.0;
    ctx.note_events      = (note_count > 0) ? self->note_buf.data() : nullptr;
    ctx.note_event_count = note_count;
    self->dsp.process(ctx);
    return CLAP_PROCESS_CONTINUE;
}

const void* plugin_get_extension(const clap_plugin_t* /*plugin*/, const char* id) noexcept {
    if (id == nullptr) {
        return nullptr;
    }
    if (std::strcmp(id, CLAP_EXT_PARAMS) == 0) {
        return &kExtParams;
    }
    if (std::strcmp(id, CLAP_EXT_STATE) == 0) {
        return &kExtState;
    }
    return nullptr;
}

void plugin_on_main_thread(const clap_plugin_t* /*plugin*/) noexcept {}

std::uint32_t factory_get_plugin_count(const clap_plugin_factory_t* /*factory*/) noexcept {
    return 1U;
}

const clap_plugin_descriptor_t* factory_get_plugin_descriptor(
    const clap_plugin_factory_t* /*factory*/,
    std::uint32_t                index) noexcept {
    return (index == 0U) ? &kDescriptor : nullptr;
}

const clap_plugin_t* factory_create_plugin(
    const clap_plugin_factory_t* /*factory*/,
    const clap_host_t*           host,
    const char*                  plugin_id) noexcept {
    if (host == nullptr || plugin_id == nullptr ||
        std::strcmp(plugin_id, kDescriptor.id) != 0) {
        return nullptr;
    }
    auto* inst = new (std::nothrow) ClapSynthWrapper{};
    if (inst == nullptr) {
        return nullptr;
    }
    inst->plugin.desc             = &kDescriptor;
    inst->plugin.plugin_data      = inst;
    inst->plugin.init             = plugin_init;
    inst->plugin.destroy          = plugin_destroy;
    inst->plugin.activate         = plugin_activate;
    inst->plugin.deactivate       = plugin_deactivate;
    inst->plugin.start_processing = plugin_start_processing;
    inst->plugin.stop_processing  = plugin_stop_processing;
    inst->plugin.reset            = plugin_reset;
    inst->plugin.process          = plugin_process;
    inst->plugin.get_extension    = plugin_get_extension;
    inst->plugin.on_main_thread   = plugin_on_main_thread;
    return &inst->plugin;
}

constexpr clap_plugin_factory_t kFactory = {
    .get_plugin_count      = factory_get_plugin_count,
    .get_plugin_descriptor = factory_get_plugin_descriptor,
    .create_plugin         = factory_create_plugin,
};

bool entry_init(const char* /*plugin_path*/) noexcept { return true; }
void entry_deinit() noexcept {}

const void* entry_get_factory(const char* factory_id) noexcept {
    if (factory_id != nullptr && std::strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0) {
        return &kFactory;
    }
    return nullptr;
}

} // namespace

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    .clap_version = CLAP_VERSION,
    .init         = entry_init,
    .deinit       = entry_deinit,
    .get_factory  = entry_get_factory,
};

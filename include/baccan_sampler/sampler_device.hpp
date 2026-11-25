// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// Baccan Sampler (`baccan.sampler`): the first instrument built on the Baccan sampling engine. This
// is the adapter between the host's device interface and project model on one side and the host
// independent engine (engine.hpp) on the other. See docs/SAMPLER.md.

#pragma once

#include "baccan_sampler/parameters.hpp"
#include "baccan_sampler/zone_instrument.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace baccan::sampler {

class BaccanSampler final : public ZoneInstrument {
public:
    BaccanSampler() noexcept {
        for (std::size_t i = 0; i < kSamplerParamCount; ++i) {
            params_[i].store(kParamDescriptors[i].default_norm, std::memory_order_relaxed);
        }
    }

    [[nodiscard]] const char* id() const noexcept override { return "baccan.sampler"; }
    [[nodiscard]] const char* name() const noexcept override { return "Baccan Sampler"; }

    // ---- Parameters and presets ----------------------------------------------------------------
    [[nodiscard]] std::uint32_t param_count() const noexcept override { return kSamplerParamCount; }

    [[nodiscard]] audio::ParamInfo param_info(std::uint32_t index) const noexcept override {
        if (index >= kSamplerParamCount) {
            return {};
        }
        const ParamDescriptor& d = kParamDescriptors[index];
        return audio::ParamInfo{d.id, d.name, d.unit, d.default_norm, d.group};
    }

    [[nodiscard]] float get_param_normalized(std::uint32_t param_id) const noexcept override {
        return param_id < kSamplerParamCount ? params_[param_id].load(std::memory_order_acquire) : 0.0F;
    }

    void set_param_normalized(std::uint32_t param_id, float value) noexcept override {
        if (param_id < kSamplerParamCount && std::isfinite(value)) {
            params_[param_id].store(std::clamp(value, 0.0F, 1.0F), std::memory_order_release);
        }
    }

    void format_param(std::uint32_t param_id, float normalized, char* buf,
                      std::size_t buf_size) const noexcept override {
        format_value(param_id, normalized, buf, buf_size);
    }

    [[nodiscard]] std::uint32_t preset_count() const noexcept override {
        return static_cast<std::uint32_t>(kFactoryPresets.size());
    }
    [[nodiscard]] const char* preset_name(std::uint32_t index) const noexcept override {
        return index < kFactoryPresets.size() ? kFactoryPresets[index].name : "";
    }
    bool load_preset(std::uint32_t index) noexcept override {
        if (index >= kFactoryPresets.size()) {
            return false;
        }
        for (std::uint32_t i = 0; i < kSamplerParamCount; ++i) {
            set_param_normalized(i, kFactoryPresets[index].values[i]);
        }
        return true;
    }

protected:
    [[nodiscard]] Settings settings() noexcept override {
        ParamValues values;
        for (std::size_t i = 0; i < kSamplerParamCount; ++i) {
            values[i] = params_[i].load(std::memory_order_relaxed);
        }
        return settings_from(values);
    }

private:
    std::array<std::atomic<float>, kSamplerParamCount> params_{};
};

} // namespace baccan::sampler

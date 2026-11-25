// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// The preset player (`baccan.player`): the second instrument built on the Baccan sampling engine.
// It plays an instrument loaded from a sound pack or an SFZ file through a few macro parameters; the
// zones are not edited here. See docs/PLAYER.md.

#pragma once

#include "baccan_sampler/player_parameters.hpp"
#include "baccan_sampler/zone_instrument.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace baccan::sampler {

class BaccanPlayer final : public ZoneInstrument {
public:
    BaccanPlayer() noexcept {
        for (std::size_t i = 0; i < player::kParamCount; ++i) {
            params_[i].store(player::kParams[i].default_norm, std::memory_order_relaxed);
        }
    }

    [[nodiscard]] const char* id() const noexcept override { return core::kPlayerId.data(); }
    [[nodiscard]] const char* name() const noexcept override { return core::kPlayerName; }

    // ---- Parameters and presets ----------------------------------------------------------------
    [[nodiscard]] std::uint32_t param_count() const noexcept override { return player::kParamCount; }

    [[nodiscard]] audio::ParamInfo param_info(std::uint32_t index) const noexcept override {
        if (index >= player::kParamCount) {
            return {};
        }
        const ParamDescriptor& d = player::kParams[index];
        return audio::ParamInfo{d.id, d.name, d.unit, d.default_norm, d.group};
    }

    [[nodiscard]] float get_param_normalized(std::uint32_t param_id) const noexcept override {
        return param_id < player::kParamCount ? params_[param_id].load(std::memory_order_acquire) : 0.0F;
    }

    void set_param_normalized(std::uint32_t param_id, float value) noexcept override {
        if (param_id < player::kParamCount && std::isfinite(value)) {
            params_[param_id].store(std::clamp(value, 0.0F, 1.0F), std::memory_order_release);
        }
    }

    void format_param(std::uint32_t param_id, float normalized, char* buf,
                      std::size_t buf_size) const noexcept override {
        player::format_value(param_id, normalized, buf, buf_size);
    }

    [[nodiscard]] std::uint32_t preset_count() const noexcept override {
        return static_cast<std::uint32_t>(player::kPresets.size());
    }
    [[nodiscard]] const char* preset_name(std::uint32_t index) const noexcept override {
        return index < player::kPresets.size() ? player::kPresets[index].name : "";
    }
    bool load_preset(std::uint32_t index) noexcept override {
        if (index >= player::kPresets.size()) {
            return false;
        }
        for (std::uint32_t i = 0; i < player::kParamCount; ++i) {
            set_param_normalized(i, player::kPresets[index].values[i]);
        }
        return true;
    }

protected:
    [[nodiscard]] Settings settings() noexcept override {
        player::Values values;
        for (std::size_t i = 0; i < player::kParamCount; ++i) {
            values[i] = params_[i].load(std::memory_order_relaxed);
        }
        return player::settings_from(values);
    }

private:
    std::array<std::atomic<float>, player::kParamCount> params_{};
};

} // namespace baccan::sampler

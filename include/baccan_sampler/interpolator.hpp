// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Daino Selvatico
//
// Band-limited sample interpolation: polyphase windowed-sinc filters, one bank per range of
// playback ratios. Part of the Baccan sampling engine (host independent).

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace baccan::sampler {

/// Widest filter half-length in samples: a kernel spans `2 * half` samples, and `half` is always a
/// multiple of four.
inline constexpr int kMaxKernelHalf = 64;
inline constexpr int kKernelPhases = 256;

/// One filter bank: reading position `i + f` is `sum x[i - half + 1 + m] * h_f[m]`, m in [0, 2 half).
struct SincBank {
    double max_ratio = 1.0; ///< highest playback ratio (source samples per output sample) it serves
    int half = 16;
    std::vector<float> table; ///< (kKernelPhases + 1) rows of `2 * half` coefficients

    [[nodiscard]] const float* row(int phase) const noexcept {
        return table.data() + static_cast<std::size_t>(phase) * static_cast<std::size_t>(2 * half);
    }
};

/// The banks of every ratio range. Building them allocates: call `get()` once off the audio thread
/// (the engine does so when it is constructed).
///
/// Up to a ratio of 1.03 the cutoff is the source's Nyquist frequency, so that a sample played at its
/// own pitch comes out bit for bit. Above it the cutoff follows the ratio (0.92 / ratio) and the
/// kernel grows with it, which keeps aliasing low. Past a ratio of 8 the last bank is used and some
/// aliasing remains.
class SincTables {
public:
    static constexpr std::size_t kBankCount = 14;
    static constexpr double kUnityRatio = 1.03;

    [[nodiscard]] static const SincTables& get() {
        static const SincTables tables;
        return tables;
    }

    /// RT-safe: the bank for a playback ratio.
    [[nodiscard]] const SincBank& bank_for(double ratio) const noexcept {
        for (const SincBank& b : banks_) {
            if (ratio <= b.max_ratio) {
                return b;
            }
        }
        return banks_.back();
    }

private:
    static double bessel_i0(double x) {
        double sum = 1.0;
        double term = 1.0;
        for (int k = 1; k < 40; ++k) {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    SincTables() {
        constexpr std::array<double, kBankCount> kRatios{kUnityRatio, 1.1, 1.25, 1.45, 1.7, 2.0, 2.4,
                                                         2.85,        3.4, 4.0,  4.8,  5.7, 6.8, 8.0};
        constexpr double kBeta = 8.6; // Kaiser window, about 90 dB of stopband attenuation
        const double window_norm = bessel_i0(kBeta);
        for (std::size_t b = 0; b < kBankCount; ++b) {
            SincBank& bank = banks_[b];
            bank.max_ratio = kRatios[b];
            const double cutoff = b == 0 ? 1.0 : 0.92 / kRatios[b];
            const int wanted = b == 0 ? 16 : static_cast<int>(std::ceil(16.0 * kRatios[b]));
            bank.half = std::min(((wanted + 3) / 4) * 4, kMaxKernelHalf);
            const int taps = 2 * bank.half;
            bank.table.assign(static_cast<std::size_t>((kKernelPhases + 1) * taps), 0.0F);
            std::vector<double> coef(static_cast<std::size_t>(taps));
            for (int p = 0; p <= kKernelPhases; ++p) {
                const double frac = static_cast<double>(p) / kKernelPhases;
                double sum = 0.0;
                for (int m = 0; m < taps; ++m) {
                    const double t = frac + bank.half - 1 - m; // distance from the read position
                    double value = 0.0;
                    const double u = t / bank.half;
                    if (std::fabs(u) < 1.0) {
                        const double window = bessel_i0(kBeta * std::sqrt(1.0 - u * u)) / window_norm;
                        const double a = cutoff * t;
                        double s = 1.0;
                        if (std::fabs(a) > 1e-12) {
                            const bool zero_crossing = std::fabs(a - std::round(a)) < 1e-12;
                            s = zero_crossing ? 0.0 : std::sin(std::numbers::pi * a) / (std::numbers::pi * a);
                        }
                        value = cutoff * s * window;
                    }
                    coef[static_cast<std::size_t>(m)] = value;
                    sum += value;
                }
                float* out = bank.table.data() + static_cast<std::size_t>(p) * static_cast<std::size_t>(taps);
                for (int m = 0; m < taps; ++m) { // unity gain at DC in every phase
                    out[m] = static_cast<float>(coef[static_cast<std::size_t>(m)] / sum);
                }
            }
        }
    }

    std::array<SincBank, kBankCount> banks_;
};

/// Applies a bank at fraction `frac` in [0, 1) to the `2 * bank.half` samples starting at `left` and
/// `right` (`right` may equal `left`: mono sources are filtered once).
inline void sinc_read(const SincBank& bank, double frac, const float* left, const float* right,
                      float& out_l, float& out_r) noexcept {
    const double safe_frac = std::isfinite(frac) ? std::clamp(frac, 0.0, 1.0 - 1e-12) : 0.0;
    const double scaled = safe_frac * kKernelPhases;
    const int phase = std::clamp(static_cast<int>(scaled), 0, kKernelPhases - 1);
    const auto blend = static_cast<float>(scaled - phase);
    const float* c0 = bank.row(phase);
    const float* c1 = bank.row(phase + 1);
    const int taps = 2 * bank.half;
    constexpr int kLanes = 8;
    std::array<float, kLanes> acc_l{};
    if (left == right) {
        for (int m = 0; m < taps; m += kLanes) {
            for (int k = 0; k < kLanes; ++k) {
                const float c = c0[m + k] + blend * (c1[m + k] - c0[m + k]);
                acc_l[static_cast<std::size_t>(k)] += left[m + k] * c;
            }
        }
        float sum = 0.0F;
        for (const float v : acc_l) {
            sum += v;
        }
        out_l = sum;
        out_r = sum;
        return;
    }
    std::array<float, kLanes> acc_r{};
    for (int m = 0; m < taps; m += kLanes) {
        for (int k = 0; k < kLanes; ++k) {
            const float c = c0[m + k] + blend * (c1[m + k] - c0[m + k]);
            acc_l[static_cast<std::size_t>(k)] += left[m + k] * c;
            acc_r[static_cast<std::size_t>(k)] += right[m + k] * c;
        }
    }
    float sum_l = 0.0F;
    float sum_r = 0.0F;
    for (int k = 0; k < kLanes; ++k) {
        sum_l += acc_l[static_cast<std::size_t>(k)];
        sum_r += acc_r[static_cast<std::size_t>(k)];
    }
    out_l = sum_l;
    out_r = sum_r;
}

} // namespace baccan::sampler

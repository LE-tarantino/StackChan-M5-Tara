// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// How loud a recording was, for the log. 0 dB is the loudest that fits into 16 bits.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

class Level {
public:
    void add(const int16_t* pcm, size_t count)
    {
        for (size_t i = 0; i < count; i++) {
            const int value = std::abs(static_cast<int>(pcm[i]));
            sum_ += static_cast<int64_t>(value) * value;
            clipped_ += value >= CLIPPED;
        }
        count_ += count;
    }
    // Average, at least -96
    float decibels() const
    {
        const double square = count_ ? static_cast<double>(sum_) / count_ : 0;
        return square < 1 ? -96 : std::fmax(-96, 10 * std::log10(square / (32768.0 * 32768.0)));
    }
    // Share of the samples that were cut off, in percent
    float clipped() const { return count_ ? 100.0f * clipped_ / count_ : 0; }

private:
    static constexpr int CLIPPED = 32700;
    int64_t sum_    = 0;
    size_t count_   = 0;
    size_t clipped_ = 0;
};

#pragma once

#include "arth/types.hpp"

#include <cstdint>
#include <random>

namespace arth {

// Seeded latency model: deterministic, so replay runs bit-identical with the
// same seed. Combination of a fixed base, gaussian jitter, and occasional
// anomalous spikes. Also models sporadic message drop (a single retry layer
// above handles reconnects).
class LatencyModel {
public:
    LatencyModel(int64_t base_us = 1500, int64_t jitter_us = 750,
                 uint64_t seed = 42, double drop_probability = 0.0)
        : base_us_(base_us), jitter_us_(jitter_us),
          drop_probability_(drop_probability), rng_(seed) {}


    // Round-trip latency for order acknowledgement/execution.
    int64_t sample() {
        std::normal_distribution<double> gaus(0.0, 1.0);
        int64_t j = static_cast<int64_t>(gaus(rng_) * static_cast<double>(jitter_us_));
        if (std::fabs(j) > jitter_us_) j = jitter_us_ * (j < 0 ? -1 : 1);  // clamp
        // ~1 in 200 spikes of +2x base (network hiccup)
        std::uniform_real_distribution<double> u(0.0, 1.0);
        if (u(rng_) < 0.005) return base_us_ + jitter_us_ * 2 + j;
        return base_us_ + j;
    }

    bool dropped() {
        if (drop_probability_ <= 0.0) return false;
        std::uniform_real_distribution<double> u(0.0, 1.0);
        return u(rng_) < drop_probability_;
    }

private:
    int64_t base_us_;
    int64_t jitter_us_;
    double drop_probability_;
    std::mt19937_64 rng_;
};

}  // namespace arth
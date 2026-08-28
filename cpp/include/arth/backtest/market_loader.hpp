#pragma once

#include "arth/market/market_types.hpp"

#include <string>
#include <vector>

namespace arth {

// Reads the compact JSON-lines market format consumed by the simulator:
//   {"ts":<us>,"sym":"RELIANCE","b":[[px,qty],...x5],"a":[[px,qty],...x5],
//    "p":<last px>,"pq":<last qty>}
//
// A single responsibility: parse market-data serialization. The simulator
// consumes the returned events and owns orchestration (SRP).
class MarketDataLoader {
public:
    // Parses a market NDJSON file into market events. Throws std::runtime_error
    // if the file cannot be opened. Malformed lines are skipped.
    static std::vector<MarketEvent> load(const std::string& path);
};

}  // namespace arth

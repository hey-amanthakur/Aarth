#include "arth/backtest/market_loader.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace arth {

using nlohmann::json;

namespace {

bool parse_line(const std::string& line, MarketEvent* out) {
    if (line.empty() || line[0] != '{') return false;
    try {
        json j = json::parse(line);
        auto& snap = out->snapshot;
        snap.timestamp_us = j.at("ts").get<int64_t>();
        snap.symbol = j.at("sym").get<std::string>();
        const auto& b = j.at("b");
        const auto& a = j.at("a");
        const int levels = std::min<int>(kNumDepthLevels,
                                         std::min<int>(b.size(), a.size()));
        for (int i = 0; i < levels; ++i) {
            snap.bid_levels[i].price_paise = b[i][0].get<Money>();
            snap.bid_levels[i].quantity = b[i][1].get<int64_t>();
            snap.ask_levels[i].price_paise = a[i][0].get<Money>();
            snap.ask_levels[i].quantity = a[i][1].get<int64_t>();
        }
        out->has_quote = true;
        if (j.contains("p") && j.contains("pq")) {
            out->print.price_paise = j["p"].get<Money>();
            out->print.quantity = j["pq"].get<int64_t>();
            out->print.timestamp_us = snap.timestamp_us;
            out->has_print = true;
        }
        return true;
    } catch (const json::exception&) {
        return false;
    }
}

}  // namespace

std::vector<MarketEvent> MarketDataLoader::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open market data " + path);

    std::vector<MarketEvent> out;
    std::string line;
    std::size_t capacity_guess = 0;
    while (std::getline(in, line)) {
        MarketEvent mev;
        if (parse_line(line, &mev)) out.push_back(std::move(mev));
        if (++capacity_guess % 50000 == 0) out.reserve(out.capacity() + 50000);
    }
    return out;
}

}  // namespace arth

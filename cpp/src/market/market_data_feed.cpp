#include "arth/market/market_data_feed.hpp"

namespace arth {

namespace {

// Sentinel used when a feed has no observation for a symbol.
const OrderBookSnapshot kEmptyBook{};

}  // namespace

void MarketDataFeed::update(const std::string& symbol, const OrderBookSnapshot& snap) {
    books_[symbol] = snap;
    // Roll the previous current price into the intraday-move baseline.
    auto it = mkt_state_.last_price_paise.find(symbol);
    if (it != mkt_state_.last_price_paise.end() && it->second != 0) {
        mkt_state_.prev_price_paise[symbol] = it->second;
    }
    mkt_state_.last_price_paise[symbol] = snap.mid();
    // Track the most recent observation time so a later feed gap (stale data)
    // can be detected. The baseline must advance with every quote, otherwise
    // the stale guard would trip on the whole session after the first gap.
    mkt_state_.last_ts_us[symbol] = snap.timestamp_us;
}

bool MarketDataFeed::has(const std::string& symbol) const {
    return books_.find(symbol) != books_.end();
}

const OrderBookSnapshot& MarketDataFeed::book(const std::string& symbol) const {
    auto it = books_.find(symbol);
    return it == books_.end() ? kEmptyBook : it->second;
}

std::optional<Money> MarketDataFeed::mid(const std::string& symbol) const {
    auto it = books_.find(symbol);
    if (it == books_.end()) return std::nullopt;
    return it->second.mid();
}

}  // namespace arth

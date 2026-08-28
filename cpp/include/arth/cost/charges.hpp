#pragma once

#include "arth/types.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>

namespace arth {

using nlohmann::json;

// ChargeConfig mirrors config/charges/<region>/<date>/*.json exactly.
// Rates are stored as decimal fractions. Monetary constants are in paise.
struct ChargeConfig {
    std::string version;
    std::string instrument;
    std::string exchange;
    std::string effective_from;

    enum class BrokerageType { PER_TRADE_MIN, PERCENTAGE, FLAT, NONE };
    BrokerageType brokerage_type = BrokerageType::NONE;
    double brokerage_pct = 0.0;
    Money brokerage_flat_paise = 0;

    double stt_buy_pct = 0.0;
    double stt_sell_pct = 0.0;

    double exchange_txn_pct = 0.0;
    Money sebi_per_crore_paise = 0;

    double stamp_buy_pct = 0.0;
    double stamp_sell_pct = 0.0;

    double gst_rate = 0.0;

    static BrokerageType parse_brokerage_type(const std::string& s) {
        if (s == "per_trade_min") return BrokerageType::PER_TRADE_MIN;
        if (s == "percentage") return BrokerageType::PERCENTAGE;
        if (s == "flat") return BrokerageType::FLAT;
        return BrokerageType::NONE;
    }

    static ChargeConfig from_json(const json& j) {
        ChargeConfig c;
        c.version = j.value("charge_model_version", c.version);
        c.instrument = j.at("instrument").get<std::string>();
        c.exchange = j.at("exchange").get<std::string>();
        c.effective_from = j.at("effective_from").get<std::string>();
        if (j.contains("brokerage")) {
            const auto& b = j.at("brokerage");
            c.brokerage_type = parse_brokerage_type(b.value("type", "none"));
            c.brokerage_pct = b.value("percentage", 0.0);
            c.brokerage_flat_paise = b.value("flat_paise", Money{0});
        }
        c.stt_buy_pct = j.at("stt").value("buy", 0.0);
        c.stt_sell_pct = j.at("stt").value("sell", 0.0);
        c.exchange_txn_pct = j.at("exchange_transaction").value("percentage", 0.0);
        c.sebi_per_crore_paise = j.at("sebi_fee").value("per_crore_paise", Money{0});
        c.stamp_buy_pct = j.at("stamp_duty").value("buy", 0.0);
        c.stamp_sell_pct = j.at("stamp_duty").value("sell", 0.0);
        c.gst_rate = j.at("gst").value("rate", 0.0);
        return c;
    }
};

}  // namespace arth
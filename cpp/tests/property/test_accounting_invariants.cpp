// Invariant / property tests for the portfolio and P&L accounting.
#include "test_framework.hpp"

#include "arth/accounting/pnl.hpp"
#include "arth/accounting/portfolio.hpp"
#include "arth/cost/charges.hpp"
#include "arth/cost/cost_model.hpp"
#include "arth/order.hpp"

#include <nlohmann/json.hpp>

#include <random>

using namespace arth;

TEST(property_position_conservation) {
    // Invariant: position_after == position_before + buy_qty - sell_qty.
    std::mt19937 rng(7);
    Portfolio p;
    int64_t expected = 0;
    for (int i = 0; i < 2000; ++i) {
        Fill f;
        f.order_id = i;
        f.symbol = "SYM";
        f.side = (rng() % 2) ? Side::BUY : Side::SELL;
        f.quantity = 1 + rng() % 5;
        f.price_paise = 100 + rng() % 500;
        if (f.side == Side::BUY) expected += f.quantity;
        else expected -= f.quantity;
        p.apply_fill(f);
        const Position* pos = p.position("SYM");
        EXPECT(pos != nullptr);
        if (pos) EXPECT(pos->quantity == expected);
    }
}

TEST(property_zero_gross_negative_net) {
    // Buy then sell same quantity at same price: gross == 0 but net < 0
    // because transaction costs exist. This is the platform's defining
    // economic invariant (-> NO TRADE).
    ChargeConfig cfg = ChargeConfig::from_json(nlohmann::json::parse(R"({
        "charge_model_version": "T",
        "instrument": "EQUITY_INTRADAY",
        "exchange": "NSE",
        "effective_from": "2026-04-01",
        "brokerage": {"type": "per_trade_min", "percentage": 0.0003, "flat_paise": 2000},
        "stt": {"buy": 0.0, "sell": 0.00025},
        "exchange_transaction": {"percentage": 0.0000307},
        "sebi_fee": {"per_crore_paise": 1000},
        "stamp_duty": {"buy": 0.00003, "sell": 0.0},
        "gst": {"rate": 0.18}
    })"));
    IndiaCostModel cm(cfg);

    Fill buy;
    buy.order_id = 1; buy.symbol = "TEST"; buy.strategy = "s"; buy.side = Side::BUY;
    buy.quantity = 100; buy.price_paise = 10000; buy.timestamp_us = 0;
    buy.gross_notional_paise = 100 * 10000;
    Fill sell;
    sell.order_id = 2; sell.symbol = "TEST"; sell.strategy = "s"; sell.side = Side::SELL;
    sell.quantity = 100; sell.price_paise = 10000; sell.timestamp_us = 1;
    sell.gross_notional_paise = 100 * 10000;

    RoundTripPnl pnl = compute_roundtrip_pnl(buy, sell, cm, 0.0);
    EXPECT(pnl.gross_pnl_paise == 0);
    EXPECT(pnl.total_costs_paise() > 0);
    EXPECT(pnl.net_pnl_paise() < 0);
}

TEST(property_roundtrip_gross_matches_manual) {
    ChargeConfig cfg = ChargeConfig::from_json(nlohmann::json::parse(R"({
        "charge_model_version": "T",
        "instrument": "EQUITY_DELIVERY",
        "exchange": "NSE",
        "effective_from": "2026-04-01",
        "brokerage": {"type": "none", "percentage": 0, "flat_paise": 0},
        "stt": {"buy": 0.001, "sell": 0.001},
        "exchange_transaction": {"percentage": 0.0000307},
        "sebi_fee": {"per_crore_paise": 1000},
        "stamp_duty": {"buy": 0.00015, "sell": 0.0},
        "gst": {"rate": 0.18}
    })"));
    IndiaCostModel cm(cfg);

    const int64_t qty = 500;
    const Money ep = 20000, xp = 20060;
    Fill buy{1, "TEST", "s", Side::BUY, qty, ep, 0, qty * ep};
    Fill sell{2, "TEST", "s", Side::SELL, qty, xp, 1, qty * xp};
    RoundTripPnl pnl = compute_roundtrip_pnl(buy, sell, cm, 0.0);
    EXPECT(pnl.gross_pnl_paise == (xp - ep) * qty);
    EXPECT(pnl.entry_costs.brokerage_paise == 0);
    // Large round-trip win remains positive after costs+tax(0).
    EXPECT(pnl.net_pnl_paise() > 0);
    // No tax provision requested.
    EXPECT(pnl.tax_provision_paise == 0);
    EXPECT(pnl.net_after_tax_paise() == pnl.net_pnl_paise());
}

TEST(property_tax_provision_scales_with_net) {
    ChargeConfig cfg = ChargeConfig::from_json(nlohmann::json::parse(R"({
        "charge_model_version": "T",
        "instrument": "EQUITY_DELIVERY",
        "exchange": "NSE",
        "effective_from": "2026-04-01",
        "brokerage": {"type": "none", "percentage": 0, "flat_paise": 0},
        "stt": {"buy": 0.0, "sell": 0.0},
        "exchange_transaction": {"percentage": 0.0},
        "sebi_fee": {"per_crore_paise": 0},
        "stamp_duty": {"buy": 0.0, "sell": 0.0},
        "gst": {"rate": 0.0}
    })"));
    IndiaCostModel cm(cfg);
    Fill buy{1, "TEST", "s", Side::BUY, 10, 10000, 0, 100000};
    Fill sell{2, "TEST", "s", Side::SELL, 10, 11000, 1, 110000};
    RoundTripPnl pnl = compute_roundtrip_pnl(buy, sell, cm, 0.10);
    EXPECT(pnl.net_pnl_paise() == 10000);            // 10 * 1000 paise
    EXPECT(pnl.tax_provision_paise == 1000);       // 10% of net
    EXPECT(pnl.net_after_tax_paise() == 9000);
}


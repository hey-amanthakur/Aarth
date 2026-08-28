#include "arth/backtest/simulator.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include <unistd.h>

using namespace arth;

namespace {

void print_usage(const char* argv0) {
    std::cerr
        << "Usage:\n"
        << "  " << argv0 << " --data <market.ndjson>\n"
        << "              --strategy <strategy.yaml>\n"
        << "              --charges <charge.json>\n"
        << "              [--capital <paise>]\n"
        << "              [--risk <risk.json>]\n"
        << "              [--tax <rate>]\n"
        << "              [--buffer <paise>]\n"
        << "              [--latency-base-us <us>]\n"
        << "              [--latency-jitter-us <us>]\n"
        << "              [--drop-prob <p>]\n"
        << "              [--participation <p>]\n"
        << "              [--seed <n>]\n"
        << "              [--no-flatten]\n"
        << "              [--out <dir>]\n";
}

}  // namespace

int main(int argc, char** argv) {
    BacktestParams p;
    double tax = 0.0;
    long long buffer_paise = 0;
    bool flatten = true;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << name << "\n";
                std::exit(1);
            }
            return argv[++i];
        };
        if (a == "--data") p.market_data_path = next("--data");
        else if (a == "--strategy") p.strategy_config_path = next("--strategy");
        else if (a == "--charges") p.charges_path = next("--charges");
        else if (a == "--risk") p.risk_config_path = next("--risk");
        else if (a == "--capital") p.initial_capital_paise = std::stoll(next("--capital"));
        else if (a == "--tax") tax = std::stod(next("--tax"));
        else if (a == "--buffer") buffer_paise = std::stoll(next("--buffer"));
        else if (a == "--latency-base-us") p.latency_base_us = std::stoll(next("--latency-base-us"));
        else if (a == "--latency-jitter-us") p.latency_jitter_us = std::stoll(next("--latency-jitter-us"));
        else if (a == "--drop-prob") p.latency_drop_probability = std::stod(next("--drop-prob"));
        else if (a == "--participation") p.participation = std::stod(next("--participation"));
        else if (a == "--seed") p.seed = std::stoull(next("--seed"));
        else if (a == "--out") p.output_dir = next("--out");
        else if (a == "--no-flatten") flatten = false;
        else if (a == "-h" || a == "--help") { print_usage(argv[0]); return 0; }
        else { std::cerr << "unknown arg " << a << "\n"; print_usage(argv[0]); return 1; }
    }

    if (p.market_data_path.empty() || p.strategy_config_path.empty() || p.charges_path.empty()) {
        std::cerr << "--data, --strategy and --charges are required\n";
        return 1;
    }

    p.tax_rate = tax;
    p.risk_buffer_paise = buffer_paise;
    p.flatten_at_end = flatten;

    try {
        Simulator sim(p);
        BacktestReport r = sim.run();

        std::cout << "=== ARTH BACKTEST REPORT ===\n";
        std::cout << r.summary().dump(2) << "\n";

        if (!p.output_dir.empty()) {
            std::filesystem::create_directories(p.output_dir);
            const std::string base = p.output_dir + "/" + p.ledger_name;
            {
                std::ofstream o(base + ".summary.json");
                o << r.summary().dump(2);
            }
            {
                std::ofstream o(base + ".orders.ndjson");
                for (const auto& j : sim.orders_log()) o << j.dump() << "\n";
            }
            {
                std::ofstream o(base + ".fills.ndjson");
                for (const auto& j : sim.fills_log()) o << j.dump() << "\n";
            }
            {
                std::ofstream o(base + ".trades.ndjson");
                for (const auto& j : sim.trades_log()) o << j.dump() << "\n";
            }
            std::cout << "Artifacts written under " << p.output_dir << "\n";
        }
        return r.net_after_tax_paise > 0 ? 0 : 2;
    } catch (const std::exception& e) {
        std::cerr << "backtest failed: " << e.what() << "\n";
        return 1;
    }
}
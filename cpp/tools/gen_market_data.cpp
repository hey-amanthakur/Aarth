/**
 * Generates realistic synthetic NSE equity market data in the simulator's
 * NDJSON format so the whole pipeline can be exercised end-to-end before
 * wiring a real broker feed.
 *
 * Each instrument evolves under a geometric random walk around its closing
 * base price with a small bid-ask spread, five levels of depth, and trade
 * prints. The process is seeded and deterministic.
 */
#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using nlohmann::json;

namespace {

struct Sym {
    std::string name;
    long double px;      // paise, last price
    long double vol;     // per-tick volatility (fraction of price)
    int64_t qty_base;
    long double drift;
};

int64_t us(int day, double hour) {
    // ~ a trading day in microseconds from an epoch; compact.
    return static_cast<int64_t>(day) * 86400000000LL +
           static_cast<int64_t>(hour * 3600.0) * 1000000LL;
}

}  // namespace

int main(int argc, char** argv) {
    std::string out = "data/raw/market.ndjson";
    int days = 1;
    int ticks_per_day = 100;
    uint64_t seed = 42;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : ""; };
        if (a == "--out") out = next();
        else if (a == "--days") days = std::stoi(next());
        else if (a == "--ticks") ticks_per_day = std::stoi(next());
        else if (a == "--seed") seed = std::stoull(next());
        else { std::cerr << "unknown arg " << a << "\n"; return 1; }
    }

    // Symbols mirror config/instruments/nse_equity.json base prices (in paise).
    std::vector<Sym> syms = {
        {"RELIANCE", 295100.0L, 0, 0, 0}, {"HDFCBANK", 168200.0L, 0, 0, 0},
        {"TCS", 420500.0L, 0, 0, 0}, {"INFY", 150300.0L, 0, 0, 0},
        {"ICICIBANK", 128100.0L, 0, 0, 0}, {"SBIN", 84300.0L, 0, 0, 0},
        {"ITC", 46300.0L, 0, 0, 0}, {"BHARTIARTL", 165100.0L, 0, 0, 0},
        {"LT", 360500.0L, 0, 0, 0}, {"AXISBANK", 119200.0L, 0, 0, 0},
        {"KOTAKBANK", 180100.0L, 0, 0, 0}, {"MARUTI", 1254100.0L, 0, 0, 0},
        {"SUNPHARMA", 178300.0L, 0, 0, 0}, {"TITAN", 350200.0L, 0, 0, 0},
        {"NTPC", 36500.0L, 0, 0, 0}, {"TATASTEEL", 16900.0L, 0, 0, 0},
        {"WIPRO", 54300.0L, 0, 0, 0}, {"ASIANPAINT", 290100.0L, 0, 0, 0},
        {"HCLTECH", 185100.0L, 0, 0, 0}, {"HINDALCO", 68200.0L, 0, 0, 0},
    };
    for (auto& s : syms) {
        s.vol = 2.5e-4;          // ~0.025% per tick
        s.qty_base = 500 + (static_cast<int64_t>(std::hash<std::string>{}(s.name)) % 3000);
        s.drift = 0.0;
    }

    std::mt19937_64 rng(seed);
    std::normal_distribution<long double> gauss(0.0, 1.0);

    std::ofstream of(out);
    if (!of) { std::cerr << "cannot open " << out << "\n"; return 1; }

    long double px_day0 = 0;  // unused variable guard
    (void)px_day0;

    for (int d = 0; d < days; ++d) {
        for (int t = 0; t < ticks_per_day; ++t) {
            // Stagger instruments across the trading window 9:15-15:30.
            const double hour = 9.25 + (15.5 - 9.25) * (static_cast<double>(t) / ticks_per_day);
            for (auto& s : syms) {
                s.px *= std::exp(s.drift + s.vol * gauss(rng));
                if (s.px < 1000) s.px = 1000;
                const long double spread = std::max<long double>(s.px * 0.0004, 5.0);
                const long double mid = s.px;
                const long double b0 = mid - spread / 2;
                const long double a0 = mid + spread / 2;

                const int levels = 5;
                json b = json::array(), a = json::array();
                for (int i = 0; i < levels; ++i) {
                    // Step each depth level one tick further from the best price.
                    long double bp = b0 - i * spread;
                    long double ap = a0 + i * spread;
                    long double bq = static_cast<long double>(s.qty_base) *
                                     (1.0 - 0.12 * i) * (0.9 + 0.2 * std::fabs(gauss(rng)));
                    long double aq = static_cast<long double>(s.qty_base) *
                                     (1.0 - 0.12 * i) * (0.9 + 0.2 * std::fabs(gauss(rng)));
                    b.push_back({std::llround(bp), std::llround(std::max<long double>(bq, 1))});
                    a.push_back({std::llround(ap), std::llround(std::max<long double>(aq, 1))});
                }

                json rec;
                rec["ts"] = us(d, hour) + t * 1000;
                rec["sym"] = s.name;
                rec["b"] = b;
                rec["a"] = a;
                // ~70% of ticks carry a trade print.
                if (std::fabs(gauss(rng)) < 1.05) {
                    rec["p"] = std::llround(mid + (gauss(rng)) * s.vol * s.px);
                    rec["pq"] = 1 + static_cast<int>(std::fabs(gauss(rng)) * s.qty_base * 0.4);
                }
                of << rec.dump() << "\n";
            }
        }
    }

    std::cerr << "wrote " << out << " (" << syms.size() << " symbols x "
              << days << " days x " << ticks_per_day << " ticks)\n";
    return 0;
}
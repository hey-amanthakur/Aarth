#pragma once

#include <cstdint>
#include <string>
#include <cmath>
#include <iomanip>
#include <ostream>
#include <sstream>

namespace arth {

// All monetary values are stored as integer paise (1 INR == 100 paise).
// This avoids floating-point drift in the P&L critical path.
using Money = int64_t;

inline Money paise(int64_t v) { return v; }
inline Money rupees(double v) { return static_cast<Money>(std::llround(v * 100.0)); }
inline double to_rupees(Money v) { return static_cast<double>(v) / 100.0; }

// Saturated 64-bit multiply for paise products (notional, PnL). Computes in
// 128-bit and clamps to [INT64_MIN, INT64_MAX] on overflow instead of silently
// wrapping, so a single overflow can never corrupt an accounting figure.
inline Money mul_money(int64_t a, int64_t b) {
    __int128 r = static_cast<__int128>(a) * static_cast<__int128>(b);
    if (r > INT64_MAX) return INT64_MAX;
    if (r < INT64_MIN) return INT64_MIN;
    return static_cast<Money>(r);
}

inline std::string format_inr(Money v) {
    std::ostringstream os;
    os << "\u20b9" << std::fixed << std::setprecision(2) << to_rupees(v);
    return os.str();
}

enum class Side : uint8_t { BUY = 0, SELL = 1 };

inline const char* to_string(Side s) { return s == Side::BUY ? "BUY" : "SELL"; }
inline Side opposite(Side s) { return s == Side::BUY ? Side::SELL : Side::BUY; }

enum class OrderType : uint8_t { MARKET = 0, LIMIT = 1, IOC = 2 };
inline const char* to_string(OrderType t) {
    switch (t) {
        case OrderType::MARKET: return "MARKET";
        case OrderType::LIMIT:  return "LIMIT";
        case OrderType::IOC:    return "IOC";
    }
    return "?";
}

enum class OrderStatus : uint8_t {
    PENDING = 0, NEW = 1, PARTIALLY_FILLED = 2, FILLED = 3, CANCELLED = 4, REJECTED = 5
};
inline const char* to_string(OrderStatus s) {
    switch (s) {
        case OrderStatus::PENDING:         return "PENDING";
        case OrderStatus::NEW:             return "NEW";
        case OrderStatus::PARTIALLY_FILLED:return "PARTIALLY_FILLED";
        case OrderStatus::FILLED:          return "FILLED";
        case OrderStatus::CANCELLED:       return "CANCELLED";
        case OrderStatus::REJECTED:        return "REJECTED";
    }
    return "?";
}

using OrderId = uint64_t;

inline std::string unix_to_iso8601(int64_t us) {
    time_t secs = static_cast<time_t>(us / 1'000'000);
    int64_t rem = us % 1'000'000;
    std::tm t{};
    localtime_r(&secs, &t);
    char buf[64];
    strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S", &t);
    std::ostringstream os;
    os << buf << "." << std::setfill('0') << std::setw(6) << (rem % 1'000'000) << "Z";
    return os.str();
}

}  // namespace arth
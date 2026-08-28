#pragma once

#include <nlohmann/json.hpp>

#include <fstream>
#include <string>
#include <vector>

namespace arth {

using nlohmann::json;

// Append-only JSON-lines ledger. Every trade produces an accounting record.
class Ledger {
public:
    void record(json entry) { entries_.push_back(std::move(entry)); }

    const std::vector<json>& entries() const { return entries_; }
    size_t size() const { return entries_.size(); }

    void clear() { entries_.clear(); }

    // Writes records as JSON Lines. Rebuilds the file on each call.
    bool write_ndjson(const std::string& path) const {
        std::ofstream out(path);
        if (!out) return false;
        for (const auto& e : entries_) out << e.dump() << "\n";
        return out.good();
    }

private:
    std::vector<json> entries_;
};

}  // namespace arth
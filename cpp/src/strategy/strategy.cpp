#include "arth/strategy/strategy.hpp"

#include <memory>
#include <utility>

namespace arth {

StrategyRegistry& StrategyRegistry::instance() {
    static StrategyRegistry registry;
    return registry;
}

void StrategyRegistry::register_class(const std::string& clazz, Factory factory) {
    makers_[clazz] = factory;
}

std::unique_ptr<IStrategy> StrategyRegistry::create(const StrategyConfig& cfg) const {
    const auto it = makers_.find(cfg.clazz);
    return it == makers_.end() ? nullptr : it->second(cfg);
}

std::unique_ptr<IStrategy> make_strategy(const StrategyConfig& cfg) {
    return StrategyRegistry::instance().create(cfg);
}

}  // namespace arth
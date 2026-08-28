#include "arth/strategy/strategy.hpp"

#include "arth/strategy/mean_reversion_strategy.hpp"
#include "arth/strategy/momentum_strategy.hpp"
#include "arth/strategy/orderbook_imbalance_strategy.hpp"

namespace arth {

template <typename T>
std::unique_ptr<IStrategy> build(const StrategyConfig& cfg) {
    return std::make_unique<T>(cfg);
}

std::unique_ptr<IStrategy> make_strategy(const StrategyConfig& cfg) {
    const std::string& clazz = cfg.clazz;
    if (clazz == "MomentumStrategy") return build<MomentumStrategy>(cfg);
    if (clazz == "MeanReversionStrategy") return build<MeanReversionStrategy>(cfg);
    if (clazz == "OrderBookImbalanceStrategy") return build<OrderBookImbalanceStrategy>(cfg);
    return nullptr;
}

}  // namespace arth
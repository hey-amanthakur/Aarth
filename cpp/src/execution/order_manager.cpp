#include "arth/execution/broker.hpp"

namespace arth {

OrderManager::OrderManager(IBroker& broker, IOrderSink& sink, int max_retries)
    : broker_(broker), sink_(sink), max_retries_(max_retries) {}

namespace {
// Outcome of a single submission attempt to the venue.
enum class Attempt { ACCEPTED, RETRYABLE, REJECTED };
}

bool OrderManager::submit(Order& order) {
    order.id = next_id_order_++;
    order.status = OrderStatus::NEW;
    order.acknowledged_at_us = order.requested_at_us;
    orders_[order.id] = order;
    sink_.on_order_update(order);

    auto attempt = [&](const Order& o) -> Attempt {
        IBroker::Ack ack = broker_.place(o);
        if (ack.accepted) return Attempt::ACCEPTED;
        // Only transient venue conditions justify another submission. Any
        // other reason is a final rejection that must never duplicate the
        // order on the wire.
        if (ack.reason == "timeout" || ack.reason == "reconnect" ||
            ack.reason == "rate_limit") {
            return Attempt::RETRYABLE;
        }
        return Attempt::REJECTED;
    };

    for (int t = 0; t <= max_retries_; ++t) {
        switch (attempt(order)) {
            case Attempt::ACCEPTED: {
                auto& stored = orders_[order.id];
                if (stored.id != order.id) stored = order;
                return true;
            }
            case Attempt::RETRYABLE:
                break;  // transient venue issue: try again
            case Attempt::REJECTED: {
                auto& stored = orders_[order.id];
                stored.status = OrderStatus::REJECTED;
                sink_.on_order_update(stored);
                return false;
            }
        }
    }

    auto& stored = orders_[order.id];
    stored.status = OrderStatus::REJECTED;
    sink_.on_order_update(stored);
    return false;
}

bool OrderManager::cancel(OrderId id) {
    auto it = orders_.find(id);
    if (it == orders_.end()) return false;
    if (!it->second.is_active()) return false;
    const bool ok = broker_.cancel(id);
    if (ok) {
        it->second.status = OrderStatus::CANCELLED;
        sink_.on_order_update(it->second);
    }
    return ok;
}

void OrderManager::on_fill(const Fill& fill) {
    auto it = orders_.find(fill.order_id);
    if (it == orders_.end()) return;
    Order& o = it->second;
    o.filled_quantity += fill.quantity;
    if (o.filled_quantity >= o.quantity) {
        o.status = OrderStatus::FILLED;
    } else if (o.status == OrderStatus::NEW || o.status == OrderStatus::PENDING) {
        o.status = OrderStatus::PARTIALLY_FILLED;
    }
    sink_.on_order_update(o);
}

const Order* OrderManager::find(OrderId id) const {
    auto it = orders_.find(id);
    return it == orders_.end() ? nullptr : &it->second;
}

std::vector<Order> OrderManager::orders() const {
    std::vector<Order> out;
    out.reserve(orders_.size());
    for (const auto& [id, o] : orders_) out.push_back(o);
    return out;
}

}  // namespace arth
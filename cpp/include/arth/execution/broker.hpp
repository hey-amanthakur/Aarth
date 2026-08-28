#pragma once

#include "arth/order.hpp"
#include "arth/types.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace arth {

using FillCallback = std::function<void(const Fill&)>;

// Abstraction over execution venues. All brokers (sim, paper, live) speak this.
class IBroker {
public:
    virtual ~IBroker() = default;

    struct Ack {
        bool accepted = false;
        std::string reason;
        OrderId assigned_id = 0;
    };

    // Submit a tracked order. Fills are reported through IOrderSink (ISP: the
    // venue contract is concerned with placement, not fill delivery).
    virtual Ack place(const Order& order) = 0;
    virtual bool cancel(OrderId id) = 0;
    virtual std::string name() const = 0;
};

class IOrderSink {
public:
    virtual ~IOrderSink() = default;
    virtual void on_fill(const Fill& fill) = 0;
    virtual void on_order_update(const Order& order) = 0;
};

// Tracks submitted orders, attaches ids, tolerates transient broker retries.
class OrderManager {
public:
    OrderManager(IBroker& broker, IOrderSink& sink, int max_retries = 2);

    // Assigns an id and submits. Returns true if accepted by the venue.
    bool submit(Order& order);
    bool cancel(OrderId id);

    // Record an execution against a tracked order (updates status / filled
    // quantity and notifies the sink) so find() never returns stale state.
    void on_fill(const Fill& fill);

    const Order* find(OrderId id) const;
    std::vector<Order> orders() const;

    OrderId last_id() const { return next_id_order_ - 1; }

private:
    IBroker& broker_;
    IOrderSink& sink_;
    int max_retries_;
    OrderId next_id_order_ = 1;
    std::unordered_map<OrderId, Order> orders_;
};

}  // namespace arth
#pragma once

#include "core/order.hpp"
#include <deque>
#include <algorithm>

namespace engine {

class PriceLevel {
public:
    void add(Order order) {
        total_quantity_ += order.remaining_quantity();
        orders_.push_back(std::move(order));
    }

    [[nodiscard]] Order& front() {
        return orders_.front();
    }

    [[nodiscard]] const Order& front() const {
        return orders_.front();
    }

    void pop_front() {
        if (!orders_.empty()) {
            orders_.pop_front();
        }
    }

    bool remove(OrderId id) {
        auto it = std::find_if(orders_.begin(), orders_.end(),
            [id](const Order& o) { return o.id == id; });

        if (it != orders_.end()) {
            total_quantity_ -= it->remaining_quantity();
            orders_.erase(it);
            return true;
        }
        return false;
    }

    [[nodiscard]] bool empty() const {
        return orders_.empty();
    }

    [[nodiscard]] size_t size() const {
        return orders_.size();
    }

    [[nodiscard]] Quantity total_quantity() const {
        return total_quantity_;
    }

    void update_total_quantity(Quantity delta) {
        total_quantity_ -= delta;
    }

    // Find order by ID (for cancel lookup)
    Order* find(OrderId id) {
        auto it = std::find_if(orders_.begin(), orders_.end(),
            [id](const Order& o) { return o.id == id; });
        return it != orders_.end() ? &(*it) : nullptr;
    }

    const Order* find(OrderId id) const {
        auto it = std::find_if(orders_.begin(), orders_.end(),
            [id](const Order& o) { return o.id == id; });
        return it != orders_.end() ? &(*it) : nullptr;
    }

private:
    std::deque<Order> orders_;
    Quantity total_quantity_{0};
};

} // namespace engine

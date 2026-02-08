#pragma once

#include "order_book.hpp"
#include <optional>

namespace engine {

class MatchingEngine {
public:
    struct Result {
        std::vector<Trade> trades;
        std::optional<OrderId> resting_order_id;
        OrderStatus status;
    };

    Result process(Side side, Price price, Quantity qty, OrderType type = OrderType::LIMIT) {
        OrderId id{next_order_id_++};

        Order order{
            .id = id,
            .price = price,
            .quantity = qty,
            .filled_quantity = Quantity{0},
            .side = side,
            .type = type
        };

        auto trades = book_.add_order(order);

        // Determine final status
        OrderStatus status;
        std::optional<OrderId> resting_id;

        if (order.is_filled()) {
            status = OrderStatus::FILLED;
        } else if (order.filled_quantity > Quantity{0}) {
            status = OrderStatus::PARTIAL;
            if (type == OrderType::LIMIT) {
                resting_id = id;  // Partial fill, rest is resting
            }
        } else {
            status = OrderStatus::NEW;
            if (type == OrderType::LIMIT) {
                resting_id = id;  // No fill, entire order is resting
            }
        }

        return Result{
            .trades = std::move(trades),
            .resting_order_id = resting_id,
            .status = status
        };
    }

    Result cancel(OrderId id) {
        bool success = book_.cancel_order(id);

        return Result{
            .trades = {},
            .resting_order_id = std::nullopt,
            .status = success ? OrderStatus::CANCELLED : OrderStatus::REJECTED
        };
    }

    [[nodiscard]] const OrderBook& book() const {
        return book_;
    }

private:
    OrderBook book_;
    uint64_t next_order_id_{1};
};

} // namespace engine

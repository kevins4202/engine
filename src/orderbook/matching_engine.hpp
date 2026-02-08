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

    Result process(Side side, Price price, Quantity qty, OrderType type = OrderType::LIMIT,
                   ClientId client_id = ClientId{}) {
        OrderId id{next_order_id_++};

        Order order{
            .id = id,
            .client_id = client_id,
            .price = price,
            .quantity = qty,
            .filled_quantity = Quantity{0},
            .side = side,
            .type = type
        };

        // FOK: reject immediately if full quantity is not available
        if (type == OrderType::FOK) {
            Quantity available = (side == Side::BUY)
                ? book_.available_ask_quantity(price)
                : book_.available_bid_quantity(price);
            if (available < qty) {
                return Result{.trades = {}, .resting_order_id = std::nullopt, .status = OrderStatus::REJECTED};
            }
        }

        auto trades = book_.add_order(order);

        // Determine final status
        OrderStatus status;
        std::optional<OrderId> resting_id;

        if (order.is_filled()) {
            status = OrderStatus::FILLED;
        } else if (order.filled_quantity > Quantity{0}) {
            if (type == OrderType::LIMIT) {
                status = OrderStatus::PARTIAL;
                resting_id = id;
            } else {
                // IOC/MARKET: unfilled remainder is cancelled
                status = OrderStatus::CANCELLED;
            }
        } else {
            if (type == OrderType::LIMIT) {
                status = OrderStatus::NEW;
                resting_id = id;
            } else {
                // IOC/MARKET with no fills
                status = OrderStatus::CANCELLED;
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

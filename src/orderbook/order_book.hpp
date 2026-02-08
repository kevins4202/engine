#pragma once

#include "price_level.hpp"
#include "core/trade.hpp"
#include <map>
#include <unordered_map>
#include <optional>
#include <vector>

namespace engine {

// Lightweight location info for O(1) cancel lookup
struct OrderLocation {
    Price price;
    Side side;
};

class OrderBook {
public:
    std::vector<Trade> add_order(Order& order) {
        std::vector<Trade> trades;

        if (order.side == Side::BUY) {
            trades = match_buy(order);
        } else {
            trades = match_sell(order);
        }

        if (!order.is_filled() && order.type == OrderType::LIMIT) {
            add_to_book(order);
        }

        return trades;
    }

    bool cancel_order(OrderId id) {
        auto it = order_locations_.find(id);
        if (it == order_locations_.end()) {
            return false;
        }

        const auto& loc = it->second;

        if (loc.side == Side::BUY) {
            auto level_it = bids_.find(loc.price);
            if (level_it != bids_.end()) {
                level_it->second.remove(id);
                if (level_it->second.empty()) {
                    bids_.erase(level_it);
                }
            }
        } else {
            auto level_it = asks_.find(loc.price);
            if (level_it != asks_.end()) {
                level_it->second.remove(id);
                if (level_it->second.empty()) {
                    asks_.erase(level_it);
                }
            }
        }

        order_locations_.erase(it);
        return true;
    }

    [[nodiscard]] std::optional<Price> best_bid() const {
        if (bids_.empty()) {
            return std::nullopt;
        }
        return bids_.begin()->first;
    }

    [[nodiscard]] std::optional<Price> best_ask() const {
        if (asks_.empty()) {
            return std::nullopt;
        }
        return asks_.begin()->first;
    }

    [[nodiscard]] size_t bid_levels() const { return bids_.size(); }
    [[nodiscard]] size_t ask_levels() const { return asks_.size(); }

    // Total available quantity on ask side at or below max_price.
    [[nodiscard]] Quantity available_ask_quantity(Price max_price) const {
        Quantity total{0};
        for (const auto& [price, level] : asks_) {
            if (price > max_price) break;
            total += level.total_quantity();
        }
        return total;
    }

    // Total available quantity on bid side at or above min_price.
    [[nodiscard]] Quantity available_bid_quantity(Price min_price) const {
        Quantity total{0};
        for (const auto& [price, level] : bids_) {
            if (price < min_price) break;
            total += level.total_quantity();
        }
        return total;
    }

    [[nodiscard]] const Order* get_order(OrderId id) const {
        auto loc_it = order_locations_.find(id);
        if (loc_it == order_locations_.end()) {
            return nullptr;
        }

        const auto& loc = loc_it->second;
        if (loc.side == Side::BUY) {
            auto level_it = bids_.find(loc.price);
            if (level_it != bids_.end()) {
                return level_it->second.find(id);
            }
        } else {
            auto level_it = asks_.find(loc.price);
            if (level_it != asks_.end()) {
                return level_it->second.find(id);
            }
        }
        return nullptr;
    }

private:
    std::vector<Trade> match_buy(Order& order) {
        std::vector<Trade> trades;
        bool is_market = order.type == OrderType::MARKET;

        while (!order.is_filled() && !asks_.empty()) {
            auto& [ask_price, level] = *asks_.begin();

            // Market orders match at any price; limit-like orders check price
            if (!is_market && order.price < ask_price) {
                break;
            }

            while (!order.is_filled() && !level.empty()) {
                Order& resting = level.front();

                // Self-trade prevention: cancel resting order if same client
                if (resting.client_id != ClientId{} && resting.client_id == order.client_id) {
                    order_locations_.erase(resting.id);
                    level.update_total_quantity(resting.remaining_quantity());
                    level.pop_front();
                    continue;
                }

                Quantity fill_qty = std::min(order.remaining_quantity(), resting.remaining_quantity());

                trades.push_back(Trade{
                    .aggressive_order_id = order.id,
                    .passive_order_id = resting.id,
                    .price = resting.price,
                    .quantity = fill_qty
                });

                order.filled_quantity += fill_qty;
                resting.filled_quantity += fill_qty;
                level.update_total_quantity(fill_qty);

                if (resting.is_filled()) {
                    order_locations_.erase(resting.id);
                    level.pop_front();
                }
            }

            if (level.empty()) {
                asks_.erase(asks_.begin());
            }
        }

        return trades;
    }

    std::vector<Trade> match_sell(Order& order) {
        std::vector<Trade> trades;
        bool is_market = order.type == OrderType::MARKET;

        while (!order.is_filled() && !bids_.empty()) {
            auto& [bid_price, level] = *bids_.begin();

            // Market orders match at any price; limit-like orders check price
            if (!is_market && order.price > bid_price) {
                break;
            }

            while (!order.is_filled() && !level.empty()) {
                Order& resting = level.front();

                // Self-trade prevention: cancel resting order if same client
                if (resting.client_id != ClientId{} && resting.client_id == order.client_id) {
                    order_locations_.erase(resting.id);
                    level.update_total_quantity(resting.remaining_quantity());
                    level.pop_front();
                    continue;
                }

                Quantity fill_qty = std::min(order.remaining_quantity(), resting.remaining_quantity());

                trades.push_back(Trade{
                    .aggressive_order_id = order.id,
                    .passive_order_id = resting.id,
                    .price = resting.price,
                    .quantity = fill_qty
                });

                order.filled_quantity += fill_qty;
                resting.filled_quantity += fill_qty;
                level.update_total_quantity(fill_qty);

                if (resting.is_filled()) {
                    order_locations_.erase(resting.id);
                    level.pop_front();
                }
            }

            if (level.empty()) {
                bids_.erase(bids_.begin());
            }
        }

        return trades;
    }

    void add_to_book(Order order) {
        Price price = order.price;
        OrderId id = order.id;
        Side side = order.side;

        order_locations_[id] = OrderLocation{price, side};

        if (side == Side::BUY) {
            bids_[price].add(std::move(order));
        } else {
            asks_[price].add(std::move(order));
        }
    }

    std::map<Price, PriceLevel, std::greater<>> bids_;  // highest first
    std::map<Price, PriceLevel, std::less<>> asks_;     // lowest first
    std::unordered_map<OrderId, OrderLocation, OrderIdHash> order_locations_;  // O(1) cancel lookup
};

} // namespace engine

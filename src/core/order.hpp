#pragma once

#include "types.hpp"

namespace engine {

struct Order {
    OrderId id;
    ClientId client_id{};
    Price price;
    Quantity quantity;
    Quantity filled_quantity{};
    Side side;
    OrderType type;

    [[nodiscard]] constexpr Quantity remaining_quantity() const {
        return quantity - filled_quantity;
    }

    [[nodiscard]] constexpr bool is_filled() const {
        return remaining_quantity() == Quantity{0};
    }
};

} // namespace engine

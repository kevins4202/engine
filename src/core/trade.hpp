#pragma once

#include "types.hpp"

namespace engine {

struct Trade {
    OrderId aggressive_order_id;  // taker
    OrderId passive_order_id;     // maker (resting order)
    Price price;
    Quantity quantity;
};

} // namespace engine

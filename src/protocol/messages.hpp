#pragma once

#include <cstdint>
#include <cstring>

namespace engine::protocol {

enum class MessageType : uint16_t {
    NEW_ORDER     = 1,
    CANCEL_ORDER  = 2,
    EXECUTION     = 3,  // Trade report
    ORDER_ACK     = 4,  // Order accepted/rejected
};

// All messages are little-endian, fixed-size, prefixed with a common header.

struct MessageHeader {
    uint16_t message_type;
    uint16_t message_length;   // Total message size including header
    uint32_t sequence_number;
};
static_assert(sizeof(MessageHeader) == 8);

// Client -> Exchange: new order request (48 bytes)
struct NewOrderMessage {
    MessageHeader header;
    uint64_t client_order_id;
    uint64_t client_id;
    int64_t  price;            // Fixed-point raw value
    int64_t  quantity;
    uint8_t  side;             // 0 = BUY, 1 = SELL
    uint8_t  order_type;       // 0 = LIMIT, 1 = MARKET, 2 = IOC, 3 = FOK
    uint8_t  padding[6];
};
static_assert(sizeof(NewOrderMessage) == 48);

// Client -> Exchange: cancel request (24 bytes)
struct CancelOrderMessage {
    MessageHeader header;
    uint64_t order_id;         // Exchange-assigned order ID to cancel
    uint64_t client_id;
};
static_assert(sizeof(CancelOrderMessage) == 24);

// Exchange -> Client: execution/trade report (48 bytes)
struct ExecutionMessage {
    MessageHeader header;
    uint64_t order_id;
    uint64_t contra_order_id;
    int64_t  price;
    int64_t  quantity;
    uint8_t  side;
    uint8_t  padding[7];
};
static_assert(sizeof(ExecutionMessage) == 48);

// Exchange -> Client: order acknowledgement (24 bytes)
struct OrderAckMessage {
    MessageHeader header;
    uint64_t order_id;
    uint8_t  status;           // Maps to OrderStatus enum
    uint8_t  padding[7];
};
static_assert(sizeof(OrderAckMessage) == 24);

} // namespace engine::protocol

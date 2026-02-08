#pragma once

#include "messages.hpp"
#include "core/types.hpp"
#include "core/trade.hpp"
#include <vector>
#include <cstring>

namespace engine::protocol {

class Encoder {
public:
    static std::vector<uint8_t> encode_new_order(uint32_t seq, uint64_t client_order_id,
                                                  uint64_t client_id, int64_t price,
                                                  int64_t quantity, Side side, OrderType type) {
        NewOrderMessage msg{};
        msg.header.message_type = static_cast<uint16_t>(MessageType::NEW_ORDER);
        msg.header.message_length = sizeof(NewOrderMessage);
        msg.header.sequence_number = seq;
        msg.client_order_id = client_order_id;
        msg.client_id = client_id;
        msg.price = price;
        msg.quantity = quantity;
        msg.side = (side == Side::BUY) ? uint8_t{0} : uint8_t{1};
        msg.order_type = static_cast<uint8_t>(type);

        return to_bytes(msg);
    }

    static std::vector<uint8_t> encode_cancel_order(uint32_t seq, uint64_t order_id,
                                                     uint64_t client_id) {
        CancelOrderMessage msg{};
        msg.header.message_type = static_cast<uint16_t>(MessageType::CANCEL_ORDER);
        msg.header.message_length = sizeof(CancelOrderMessage);
        msg.header.sequence_number = seq;
        msg.order_id = order_id;
        msg.client_id = client_id;

        return to_bytes(msg);
    }

    static std::vector<uint8_t> encode_execution(uint32_t seq, uint64_t order_id,
                                                  uint64_t contra_order_id, int64_t price,
                                                  int64_t quantity, Side side) {
        ExecutionMessage msg{};
        msg.header.message_type = static_cast<uint16_t>(MessageType::EXECUTION);
        msg.header.message_length = sizeof(ExecutionMessage);
        msg.header.sequence_number = seq;
        msg.order_id = order_id;
        msg.contra_order_id = contra_order_id;
        msg.price = price;
        msg.quantity = quantity;
        msg.side = (side == Side::BUY) ? uint8_t{0} : uint8_t{1};

        return to_bytes(msg);
    }

    static std::vector<uint8_t> encode_order_ack(uint32_t seq, uint64_t order_id,
                                                  OrderStatus status) {
        OrderAckMessage msg{};
        msg.header.message_type = static_cast<uint16_t>(MessageType::ORDER_ACK);
        msg.header.message_length = sizeof(OrderAckMessage);
        msg.header.sequence_number = seq;
        msg.order_id = order_id;
        msg.status = static_cast<uint8_t>(status);

        return to_bytes(msg);
    }

private:
    template<typename T>
    static std::vector<uint8_t> to_bytes(const T& msg) {
        std::vector<uint8_t> buf(sizeof(T));
        std::memcpy(buf.data(), &msg, sizeof(T));
        return buf;
    }
};

} // namespace engine::protocol

#pragma once

#include "messages.hpp"
#include "core/types.hpp"
#include <cstring>
#include <optional>
#include <span>
#include <variant>

namespace engine::protocol {

struct DecodedNewOrder {
    uint32_t sequence_number;
    uint64_t client_order_id;
    ClientId client_id;
    Price price;
    Quantity quantity;
    Side side;
    OrderType type;
};

struct DecodedCancel {
    uint32_t sequence_number;
    OrderId order_id;
    ClientId client_id;
};

struct DecodedExecution {
    uint32_t sequence_number;
    OrderId order_id;
    OrderId contra_order_id;
    Price price;
    Quantity quantity;
    Side side;
};

struct DecodedOrderAck {
    uint32_t sequence_number;
    OrderId order_id;
    OrderStatus status;
};

using DecodedMessage = std::variant<DecodedNewOrder, DecodedCancel, DecodedExecution, DecodedOrderAck>;

class Decoder {
public:
    // Peek at header to determine message type and length.
    // Returns nullopt if buffer is too small for a header.
    static std::optional<MessageHeader> peek_header(std::span<const uint8_t> data) {
        if (data.size() < sizeof(MessageHeader)) {
            return std::nullopt;
        }
        MessageHeader header{};
        std::memcpy(&header, data.data(), sizeof(MessageHeader));
        return header;
    }

    // Decode a complete message from the buffer.
    // Returns nullopt if the buffer is too small or the message type is unknown.
    static std::optional<DecodedMessage> decode(std::span<const uint8_t> data) {
        auto header = peek_header(data);
        if (!header) return std::nullopt;

        auto type = static_cast<MessageType>(header->message_type);

        switch (type) {
            case MessageType::NEW_ORDER:    return decode_new_order(data);
            case MessageType::CANCEL_ORDER: return decode_cancel(data);
            case MessageType::EXECUTION:    return decode_execution(data);
            case MessageType::ORDER_ACK:    return decode_order_ack(data);
        }
        return std::nullopt;
    }

private:
    static std::optional<DecodedMessage> decode_new_order(std::span<const uint8_t> data) {
        if (data.size() < sizeof(NewOrderMessage)) return std::nullopt;

        NewOrderMessage msg{};
        std::memcpy(&msg, data.data(), sizeof(NewOrderMessage));

        return DecodedNewOrder{
            .sequence_number = msg.header.sequence_number,
            .client_order_id = msg.client_order_id,
            .client_id = ClientId{msg.client_id},
            .price = Price{msg.price},
            .quantity = Quantity{msg.quantity},
            .side = (msg.side == 0) ? Side::BUY : Side::SELL,
            .type = static_cast<OrderType>(msg.order_type),
        };
    }

    static std::optional<DecodedMessage> decode_cancel(std::span<const uint8_t> data) {
        if (data.size() < sizeof(CancelOrderMessage)) return std::nullopt;

        CancelOrderMessage msg{};
        std::memcpy(&msg, data.data(), sizeof(CancelOrderMessage));

        return DecodedCancel{
            .sequence_number = msg.header.sequence_number,
            .order_id = OrderId{msg.order_id},
            .client_id = ClientId{msg.client_id},
        };
    }

    static std::optional<DecodedMessage> decode_execution(std::span<const uint8_t> data) {
        if (data.size() < sizeof(ExecutionMessage)) return std::nullopt;

        ExecutionMessage msg{};
        std::memcpy(&msg, data.data(), sizeof(ExecutionMessage));

        return DecodedExecution{
            .sequence_number = msg.header.sequence_number,
            .order_id = OrderId{msg.order_id},
            .contra_order_id = OrderId{msg.contra_order_id},
            .price = Price{msg.price},
            .quantity = Quantity{msg.quantity},
            .side = (msg.side == 0) ? Side::BUY : Side::SELL,
        };
    }

    static std::optional<DecodedMessage> decode_order_ack(std::span<const uint8_t> data) {
        if (data.size() < sizeof(OrderAckMessage)) return std::nullopt;

        OrderAckMessage msg{};
        std::memcpy(&msg, data.data(), sizeof(OrderAckMessage));

        return DecodedOrderAck{
            .sequence_number = msg.header.sequence_number,
            .order_id = OrderId{msg.order_id},
            .status = static_cast<OrderStatus>(msg.status),
        };
    }
};

} // namespace engine::protocol

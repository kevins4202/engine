#include <gtest/gtest.h>
#include "protocol/messages.hpp"
#include "protocol/encoder.hpp"
#include "protocol/decoder.hpp"

using namespace engine;
using namespace engine::protocol;

// ==================== Message layout tests ====================

TEST(ProtocolTest, MessageSizes) {
    EXPECT_EQ(sizeof(MessageHeader), 8);
    EXPECT_EQ(sizeof(NewOrderMessage), 48);
    EXPECT_EQ(sizeof(CancelOrderMessage), 24);
    EXPECT_EQ(sizeof(ExecutionMessage), 48);
    EXPECT_EQ(sizeof(OrderAckMessage), 24);
}

// ==================== New order round-trip ====================

TEST(ProtocolTest, NewOrderRoundTrip) {
    auto bytes = Encoder::encode_new_order(
        /*seq=*/1,
        /*client_order_id=*/42,
        /*client_id=*/7,
        /*price=*/10050000000,  // $100.50
        /*quantity=*/100,
        Side::BUY,
        OrderType::LIMIT
    );

    ASSERT_EQ(bytes.size(), sizeof(NewOrderMessage));

    auto header = Decoder::peek_header(std::span<const uint8_t>(bytes.data(), bytes.size()));
    ASSERT_TRUE(header.has_value());
    EXPECT_EQ(header->message_type, static_cast<uint16_t>(MessageType::NEW_ORDER));
    EXPECT_EQ(header->message_length, sizeof(NewOrderMessage));
    EXPECT_EQ(header->sequence_number, 1u);

    auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(std::holds_alternative<DecodedNewOrder>(*decoded));

    const auto& order = std::get<DecodedNewOrder>(*decoded);
    EXPECT_EQ(order.sequence_number, 1u);
    EXPECT_EQ(order.client_order_id, 42u);
    EXPECT_EQ(order.client_id, ClientId{7});
    EXPECT_EQ(order.price, Price{10050000000});
    EXPECT_EQ(order.quantity, Quantity{100});
    EXPECT_EQ(order.side, Side::BUY);
    EXPECT_EQ(order.type, OrderType::LIMIT);
}

TEST(ProtocolTest, NewOrderSellMarket) {
    auto bytes = Encoder::encode_new_order(
        /*seq=*/5, /*client_order_id=*/99, /*client_id=*/3,
        /*price=*/0, /*quantity=*/200,
        Side::SELL, OrderType::MARKET
    );

    auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
    ASSERT_TRUE(decoded.has_value());
    const auto& order = std::get<DecodedNewOrder>(*decoded);
    EXPECT_EQ(order.side, Side::SELL);
    EXPECT_EQ(order.type, OrderType::MARKET);
    EXPECT_EQ(order.quantity, Quantity{200});
}

// ==================== Cancel order round-trip ====================

TEST(ProtocolTest, CancelOrderRoundTrip) {
    auto bytes = Encoder::encode_cancel_order(
        /*seq=*/10, /*order_id=*/55, /*client_id=*/7
    );

    ASSERT_EQ(bytes.size(), sizeof(CancelOrderMessage));

    auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(std::holds_alternative<DecodedCancel>(*decoded));

    const auto& cancel = std::get<DecodedCancel>(*decoded);
    EXPECT_EQ(cancel.sequence_number, 10u);
    EXPECT_EQ(cancel.order_id, OrderId{55});
    EXPECT_EQ(cancel.client_id, ClientId{7});
}

// ==================== Execution round-trip ====================

TEST(ProtocolTest, ExecutionRoundTrip) {
    auto bytes = Encoder::encode_execution(
        /*seq=*/20, /*order_id=*/1, /*contra_order_id=*/2,
        /*price=*/10050000000, /*quantity=*/50,
        Side::BUY
    );

    ASSERT_EQ(bytes.size(), sizeof(ExecutionMessage));

    auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(std::holds_alternative<DecodedExecution>(*decoded));

    const auto& exec = std::get<DecodedExecution>(*decoded);
    EXPECT_EQ(exec.sequence_number, 20u);
    EXPECT_EQ(exec.order_id, OrderId{1});
    EXPECT_EQ(exec.contra_order_id, OrderId{2});
    EXPECT_EQ(exec.price, Price{10050000000});
    EXPECT_EQ(exec.quantity, Quantity{50});
    EXPECT_EQ(exec.side, Side::BUY);
}

// ==================== Order ack round-trip ====================

TEST(ProtocolTest, OrderAckRoundTrip) {
    auto bytes = Encoder::encode_order_ack(
        /*seq=*/30, /*order_id=*/42, OrderStatus::FILLED
    );

    ASSERT_EQ(bytes.size(), sizeof(OrderAckMessage));

    auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(std::holds_alternative<DecodedOrderAck>(*decoded));

    const auto& ack = std::get<DecodedOrderAck>(*decoded);
    EXPECT_EQ(ack.sequence_number, 30u);
    EXPECT_EQ(ack.order_id, OrderId{42});
    EXPECT_EQ(ack.status, OrderStatus::FILLED);
}

TEST(ProtocolTest, OrderAckAllStatuses) {
    for (auto status : {OrderStatus::NEW, OrderStatus::PARTIAL, OrderStatus::FILLED,
                        OrderStatus::CANCELLED, OrderStatus::REJECTED}) {
        auto bytes = Encoder::encode_order_ack(0, 1, status);
        auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
        ASSERT_TRUE(decoded.has_value());
        const auto& ack = std::get<DecodedOrderAck>(*decoded);
        EXPECT_EQ(ack.status, status);
    }
}

// ==================== Decoder edge cases ====================

TEST(ProtocolTest, DecoderTooSmallForHeader) {
    std::vector<uint8_t> tiny{0x01, 0x02};
    auto header = Decoder::peek_header(std::span<const uint8_t>(tiny.data(), tiny.size()));
    EXPECT_FALSE(header.has_value());

    auto decoded = Decoder::decode(std::span<const uint8_t>(tiny.data(), tiny.size()));
    EXPECT_FALSE(decoded.has_value());
}

TEST(ProtocolTest, DecoderTruncatedBody) {
    auto bytes = Encoder::encode_new_order(1, 1, 1, 100, 10, Side::BUY, OrderType::LIMIT);
    // Truncate the message
    bytes.resize(sizeof(MessageHeader) + 4);

    auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
    EXPECT_FALSE(decoded.has_value());
}

TEST(ProtocolTest, DecoderEmptyBuffer) {
    std::span<const uint8_t> empty;
    auto header = Decoder::peek_header(empty);
    EXPECT_FALSE(header.has_value());
}

// ==================== Sequence number tests ====================

TEST(ProtocolTest, SequenceNumberPreserved) {
    uint32_t seq = 0xDEADBEEF;
    auto bytes = Encoder::encode_new_order(seq, 1, 1, 100, 10, Side::BUY, OrderType::LIMIT);
    auto decoded = Decoder::decode(std::span<const uint8_t>(bytes.data(), bytes.size()));
    ASSERT_TRUE(decoded.has_value());
    const auto& order = std::get<DecodedNewOrder>(*decoded);
    EXPECT_EQ(order.sequence_number, seq);
}

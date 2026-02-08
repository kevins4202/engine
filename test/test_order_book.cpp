#include <gtest/gtest.h>
#include "orderbook/order_book.hpp"

using namespace engine;

class OrderBookTest : public ::testing::Test {
protected:
    OrderBook book;
    uint64_t next_id = 1;

    Order make_buy(double price, int64_t qty) {
        return Order{
            .id = OrderId{next_id++},
            .price = Price::from_double(price),
            .quantity = Quantity{qty},
            .filled_quantity = Quantity{0},
            .side = Side::BUY,
            .type = OrderType::LIMIT
        };
    }

    Order make_sell(double price, int64_t qty) {
        return Order{
            .id = OrderId{next_id++},
            .price = Price::from_double(price),
            .quantity = Quantity{qty},
            .filled_quantity = Quantity{0},
            .side = Side::SELL,
            .type = OrderType::LIMIT
        };
    }
};

TEST_F(OrderBookTest, EmptyBook) {
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_EQ(book.bid_levels(), 0);
    EXPECT_EQ(book.ask_levels(), 0);
}

TEST_F(OrderBookTest, AddBuyOrder) {
    auto order = make_buy(100.0, 50);
    auto trades = book.add_order(order);

    EXPECT_TRUE(trades.empty());
    EXPECT_TRUE(book.best_bid().has_value());
    EXPECT_EQ(book.best_bid()->to_double(), 100.0);
    EXPECT_EQ(book.bid_levels(), 1);
}

TEST_F(OrderBookTest, AddSellOrder) {
    auto order = make_sell(100.0, 50);
    auto trades = book.add_order(order);

    EXPECT_TRUE(trades.empty());
    EXPECT_TRUE(book.best_ask().has_value());
    EXPECT_EQ(book.best_ask()->to_double(), 100.0);
    EXPECT_EQ(book.ask_levels(), 1);
}

TEST_F(OrderBookTest, BestBidIsHighest) {
    auto o1 = make_buy(100.0, 50);
    auto o2 = make_buy(101.0, 50);
    auto o3 = make_buy(99.0, 50);
    book.add_order(o1);
    book.add_order(o2);
    book.add_order(o3);

    EXPECT_EQ(book.best_bid()->to_double(), 101.0);
    EXPECT_EQ(book.bid_levels(), 3);
}

TEST_F(OrderBookTest, BestAskIsLowest) {
    auto o1 = make_sell(100.0, 50);
    auto o2 = make_sell(101.0, 50);
    auto o3 = make_sell(99.0, 50);
    book.add_order(o1);
    book.add_order(o2);
    book.add_order(o3);

    EXPECT_EQ(book.best_ask()->to_double(), 99.0);
    EXPECT_EQ(book.ask_levels(), 3);
}

TEST_F(OrderBookTest, CancelOrder) {
    auto order = make_buy(100.0, 50);
    OrderId id = order.id;
    book.add_order(order);

    EXPECT_TRUE(book.best_bid().has_value());

    bool cancelled = book.cancel_order(id);
    EXPECT_TRUE(cancelled);
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_EQ(book.bid_levels(), 0);
}

TEST_F(OrderBookTest, CancelNonExistentOrder) {
    auto order = make_buy(100.0, 50);
    book.add_order(order);

    bool cancelled = book.cancel_order(OrderId{999});
    EXPECT_FALSE(cancelled);
    EXPECT_TRUE(book.best_bid().has_value());
}

TEST_F(OrderBookTest, CancelOneOfMultipleAtSamePrice) {
    auto order1 = make_buy(100.0, 50);
    auto order2 = make_buy(100.0, 75);
    OrderId id1 = order1.id;
    book.add_order(order1);
    book.add_order(order2);

    EXPECT_EQ(book.bid_levels(), 1);

    book.cancel_order(id1);

    // Level should still exist with one order
    EXPECT_EQ(book.bid_levels(), 1);
    EXPECT_TRUE(book.best_bid().has_value());
}

TEST_F(OrderBookTest, GetOrder) {
    auto order = make_buy(100.0, 50);
    OrderId id = order.id;
    book.add_order(order);

    const Order* found = book.get_order(id);
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->id, id);
    EXPECT_EQ(found->quantity.value(), 50);

    const Order* not_found = book.get_order(OrderId{999});
    EXPECT_EQ(not_found, nullptr);
}

TEST_F(OrderBookTest, MultipleOrdersSamePrice) {
    auto order1 = make_sell(100.0, 50);
    auto order2 = make_sell(100.0, 75);
    auto order3 = make_sell(100.0, 25);

    book.add_order(order1);
    book.add_order(order2);
    book.add_order(order3);

    EXPECT_EQ(book.ask_levels(), 1);
    EXPECT_EQ(book.best_ask()->to_double(), 100.0);
}

TEST_F(OrderBookTest, NoMatchWhenPricesDontCross) {
    auto buy = make_buy(99.0, 50);
    book.add_order(buy);
    auto sell = make_sell(100.0, 50);
    auto trades = book.add_order(sell);

    EXPECT_TRUE(trades.empty());
    EXPECT_TRUE(book.best_bid().has_value());
    EXPECT_TRUE(book.best_ask().has_value());
    EXPECT_EQ(book.best_bid()->to_double(), 99.0);
    EXPECT_EQ(book.best_ask()->to_double(), 100.0);
}

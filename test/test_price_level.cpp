#include <gtest/gtest.h>
#include "orderbook/price_level.hpp"

using namespace engine;

class PriceLevelTest : public ::testing::Test {
protected:
    Order make_order(uint64_t id, int64_t qty) {
        return Order{
            .id = OrderId{id},
            .price = Price::from_double(100.0),
            .quantity = Quantity{qty},
            .filled_quantity = Quantity{0},
            .side = Side::BUY,
            .type = OrderType::LIMIT
        };
    }
};

TEST_F(PriceLevelTest, EmptyLevel) {
    PriceLevel level;
    EXPECT_TRUE(level.empty());
    EXPECT_EQ(level.size(), 0);
    EXPECT_EQ(level.total_quantity().value(), 0);
}

TEST_F(PriceLevelTest, AddOrder) {
    PriceLevel level;
    level.add(make_order(1, 100));

    EXPECT_FALSE(level.empty());
    EXPECT_EQ(level.size(), 1);
    EXPECT_EQ(level.total_quantity().value(), 100);
}

TEST_F(PriceLevelTest, FIFOOrdering) {
    PriceLevel level;
    level.add(make_order(1, 100));
    level.add(make_order(2, 200));
    level.add(make_order(3, 150));

    EXPECT_EQ(level.size(), 3);
    EXPECT_EQ(level.total_quantity().value(), 450);

    // First order should be at front
    EXPECT_EQ(level.front().id, OrderId{1});
    level.pop_front();

    EXPECT_EQ(level.front().id, OrderId{2});
    level.pop_front();

    EXPECT_EQ(level.front().id, OrderId{3});
    level.pop_front();

    EXPECT_TRUE(level.empty());
}

TEST_F(PriceLevelTest, PopFrontWithManualQuantityUpdate) {
    PriceLevel level;
    level.add(make_order(1, 100));
    level.add(make_order(2, 200));

    EXPECT_EQ(level.total_quantity().value(), 300);

    // Caller is responsible for updating total before popping
    level.update_total_quantity(level.front().remaining_quantity());
    level.pop_front();
    EXPECT_EQ(level.total_quantity().value(), 200);
    EXPECT_EQ(level.size(), 1);
}

TEST_F(PriceLevelTest, RemoveById) {
    PriceLevel level;
    level.add(make_order(1, 100));
    level.add(make_order(2, 200));
    level.add(make_order(3, 150));

    // Remove middle order
    bool removed = level.remove(OrderId{2});
    EXPECT_TRUE(removed);
    EXPECT_EQ(level.size(), 2);
    EXPECT_EQ(level.total_quantity().value(), 250);

    // First and last should remain
    EXPECT_EQ(level.front().id, OrderId{1});
    level.pop_front();
    EXPECT_EQ(level.front().id, OrderId{3});
}

TEST_F(PriceLevelTest, RemoveNonExistent) {
    PriceLevel level;
    level.add(make_order(1, 100));

    bool removed = level.remove(OrderId{999});
    EXPECT_FALSE(removed);
    EXPECT_EQ(level.size(), 1);
}

TEST_F(PriceLevelTest, FindOrder) {
    PriceLevel level;
    level.add(make_order(1, 100));
    level.add(make_order(2, 200));

    Order* found = level.find(OrderId{2});
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->id, OrderId{2});
    EXPECT_EQ(found->quantity.value(), 200);

    Order* not_found = level.find(OrderId{999});
    EXPECT_EQ(not_found, nullptr);
}

TEST_F(PriceLevelTest, UpdateTotalQuantity) {
    PriceLevel level;
    level.add(make_order(1, 100));

    EXPECT_EQ(level.total_quantity().value(), 100);

    // Simulate partial fill
    level.update_total_quantity(Quantity{30});
    EXPECT_EQ(level.total_quantity().value(), 70);
}

TEST_F(PriceLevelTest, PopFrontOnEmpty) {
    PriceLevel level;
    // Should not crash
    level.pop_front();
    EXPECT_TRUE(level.empty());
}

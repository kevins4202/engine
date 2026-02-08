#include <gtest/gtest.h>
#include "orderbook/matching_engine.hpp"

using namespace engine;

// Integration tests that simulate realistic trading scenarios.

class IntegrationTest : public ::testing::Test {
protected:
    MatchingEngine engine;
};

// ==================== Realistic trading scenarios ====================

TEST_F(IntegrationTest, BuildBookThenSweep) {
    // Build a 5-level ask book: 100, 101, 102, 103, 104
    for (int i = 0; i < 5; ++i) {
        engine.process(Side::SELL, Price::from_double(100.0 + i), Quantity{100});
    }

    EXPECT_EQ(engine.book().ask_levels(), 5);
    EXPECT_EQ(engine.book().best_ask()->to_double(), 100.0);

    // Large market buy sweeps all levels
    auto result = engine.process(Side::BUY, Price{0}, Quantity{500}, OrderType::MARKET);

    EXPECT_EQ(result.trades.size(), 5);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

TEST_F(IntegrationTest, BuildBookThenPartialSweep) {
    for (int i = 0; i < 5; ++i) {
        engine.process(Side::SELL, Price::from_double(100.0 + i), Quantity{100});
    }

    // Buy 250: sweeps 100, 101, and half of 102
    auto result = engine.process(Side::BUY, Price::from_double(104.0), Quantity{250});

    EXPECT_EQ(result.trades.size(), 3);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_EQ(engine.book().ask_levels(), 3);
    EXPECT_EQ(engine.book().best_ask()->to_double(), 102.0);
}

TEST_F(IntegrationTest, AlternatingBuySellNoMatch) {
    // Bids below asks — no crossing
    engine.process(Side::BUY, Price::from_double(99.0), Quantity{100});
    engine.process(Side::SELL, Price::from_double(101.0), Quantity{100});
    engine.process(Side::BUY, Price::from_double(98.0), Quantity{100});
    engine.process(Side::SELL, Price::from_double(102.0), Quantity{100});

    EXPECT_EQ(engine.book().bid_levels(), 2);
    EXPECT_EQ(engine.book().ask_levels(), 2);
    EXPECT_EQ(engine.book().best_bid()->to_double(), 99.0);
    EXPECT_EQ(engine.book().best_ask()->to_double(), 101.0);
}

TEST_F(IntegrationTest, ManyOrdersSamePriceFIFO) {
    // 100 orders at the same price
    std::vector<OrderId> ids;
    for (int i = 0; i < 100; ++i) {
        auto r = engine.process(Side::SELL, Price::from_double(100.0), Quantity{1});
        ids.push_back(r.resting_order_id.value());
    }

    // Buy 50 — should match first 50 in FIFO order
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 50);
    for (int i = 0; i < 50; ++i) {
        EXPECT_EQ(result.trades[i].passive_order_id, ids[i]);
    }
    EXPECT_EQ(engine.book().ask_levels(), 1);
}

TEST_F(IntegrationTest, CancelAllThenTrade) {
    std::vector<OrderId> ids;
    for (int i = 0; i < 10; ++i) {
        auto r = engine.process(Side::BUY, Price::from_double(100.0), Quantity{10});
        ids.push_back(r.resting_order_id.value());
    }

    // Cancel all
    for (auto& id : ids) {
        auto r = engine.cancel(id);
        EXPECT_EQ(r.status, OrderStatus::CANCELLED);
    }

    EXPECT_EQ(engine.book().bid_levels(), 0);

    // New sell should not match anything
    auto result = engine.process(Side::SELL, Price::from_double(100.0), Quantity{10});
    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::NEW);
}

TEST_F(IntegrationTest, DoubleCancelRejected) {
    auto r = engine.process(Side::BUY, Price::from_double(100.0), Quantity{10});
    OrderId id = r.resting_order_id.value();

    EXPECT_EQ(engine.cancel(id).status, OrderStatus::CANCELLED);
    EXPECT_EQ(engine.cancel(id).status, OrderStatus::REJECTED);
}

TEST_F(IntegrationTest, PartialFillThenCancel) {
    // Sell 100, buy 60 (partial), then cancel remaining 40
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{100});
    engine.process(Side::BUY, Price::from_double(100.0), Quantity{60});

    // The sell order (id 1) should have 40 remaining
    auto order = engine.book().get_order(OrderId{1});
    ASSERT_NE(order, nullptr);
    EXPECT_EQ(order->remaining_quantity().value(), 40);

    auto cancel = engine.cancel(OrderId{1});
    EXPECT_EQ(cancel.status, OrderStatus::CANCELLED);
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

// ==================== Edge cases ====================

TEST_F(IntegrationTest, ZeroQuantityHandling) {
    // Exact fill leaves nothing on book
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_EQ(engine.book().bid_levels(), 0);
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

TEST_F(IntegrationTest, LargeQuantity) {
    int64_t large_qty = 1'000'000'000;
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{large_qty});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{large_qty});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), large_qty);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(IntegrationTest, ManyPriceLevels) {
    // Create 1000 price levels
    for (int i = 0; i < 1000; ++i) {
        engine.process(Side::SELL, Price::from_double(100.0 + i * 0.01), Quantity{1});
    }

    EXPECT_EQ(engine.book().ask_levels(), 1000);
    EXPECT_EQ(engine.book().best_ask()->to_double(), 100.0);
}

TEST_F(IntegrationTest, STPMultiClientScenario) {
    ClientId alice{1};
    ClientId bob{2};

    // Alice sells 100 at 100.0
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{100}, OrderType::LIMIT, alice);
    // Bob sells 100 at 100.0
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{100}, OrderType::LIMIT, bob);

    // Alice buys 150: should skip own sell (100 cancelled), match 100 from Bob, rest 50
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{150}, OrderType::LIMIT, alice);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 100);
    EXPECT_EQ(result.status, OrderStatus::PARTIAL);
    EXPECT_TRUE(result.resting_order_id.has_value());
    EXPECT_EQ(engine.book().ask_levels(), 0);
    EXPECT_EQ(engine.book().bid_levels(), 1);
}

TEST_F(IntegrationTest, FOKWithExactLiquidity) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    engine.process(Side::SELL, Price::from_double(101.0), Quantity{20});

    // FOK for exactly 50 — should fill
    auto result = engine.process(Side::BUY, Price::from_double(101.0), Quantity{50}, OrderType::FOK);
    ASSERT_EQ(result.trades.size(), 2);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(IntegrationTest, FOKWithOneTooFew) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{49});

    // FOK for 50 when only 49 available — rejected
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::FOK);
    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
    // The 49-lot sell should still be on book
    EXPECT_EQ(engine.book().ask_levels(), 1);
}

TEST_F(IntegrationTest, IOCPartialFillDoesNotCorruptBook) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    engine.process(Side::SELL, Price::from_double(101.0), Quantity{30});

    // IOC buy 50 at 100 — matches 30, cancels remaining 20 (won't reach 101 level)
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::IOC);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 30);
    EXPECT_EQ(result.status, OrderStatus::CANCELLED);
    // 101 level untouched
    EXPECT_EQ(engine.book().ask_levels(), 1);
    EXPECT_EQ(engine.book().best_ask()->to_double(), 101.0);
}

TEST_F(IntegrationTest, RapidOrderCancel) {
    // Rapid add/cancel cycle
    for (int i = 0; i < 1000; ++i) {
        auto r = engine.process(Side::BUY, Price::from_double(100.0), Quantity{1});
        engine.cancel(r.resting_order_id.value());
    }

    EXPECT_EQ(engine.book().bid_levels(), 0);
}

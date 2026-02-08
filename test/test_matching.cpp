#include <gtest/gtest.h>
#include "orderbook/matching_engine.hpp"

using namespace engine;

class MatchingEngineTest : public ::testing::Test {
protected:
    MatchingEngine engine;
};

// Basic order submission tests
TEST_F(MatchingEngineTest, NewOrderNoMatch) {
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    EXPECT_TRUE(result.trades.empty());
    EXPECT_TRUE(result.resting_order_id.has_value());
    EXPECT_EQ(result.status, OrderStatus::NEW);
}

TEST_F(MatchingEngineTest, OrderIdsAreUnique) {
    auto result1 = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});
    auto result2 = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    EXPECT_NE(result1.resting_order_id.value(), result2.resting_order_id.value());
}

// Full fill tests
TEST_F(MatchingEngineTest, FullFillExactMatch) {
    engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});
    auto result = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 50);
    EXPECT_EQ(result.trades[0].price.to_double(), 100.0);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_FALSE(result.resting_order_id.has_value());
}

TEST_F(MatchingEngineTest, BuyMatchesAtAskPrice) {
    engine.process(Side::SELL, Price::from_double(99.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    // Trade should occur at the passive (resting) order's price
    EXPECT_EQ(result.trades[0].price.to_double(), 99.0);
}

TEST_F(MatchingEngineTest, SellMatchesAtBidPrice) {
    engine.process(Side::BUY, Price::from_double(101.0), Quantity{50});
    auto result = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    // Trade should occur at the passive (resting) order's price
    EXPECT_EQ(result.trades[0].price.to_double(), 101.0);
}

// Partial fill tests
TEST_F(MatchingEngineTest, PartialFillBuy) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 30);
    EXPECT_EQ(result.status, OrderStatus::PARTIAL);
    EXPECT_TRUE(result.resting_order_id.has_value());

    // Remaining 20 should be resting
    const Order* resting = engine.book().get_order(result.resting_order_id.value());
    ASSERT_NE(resting, nullptr);
    EXPECT_EQ(resting->remaining_quantity().value(), 20);
}

TEST_F(MatchingEngineTest, PartialFillSell) {
    engine.process(Side::BUY, Price::from_double(100.0), Quantity{30});
    auto result = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 30);
    EXPECT_EQ(result.status, OrderStatus::PARTIAL);
    EXPECT_TRUE(result.resting_order_id.has_value());
}

// Price-time priority tests
TEST_F(MatchingEngineTest, PricePriorityBuySide) {
    auto r1 = engine.process(Side::BUY, Price::from_double(99.0), Quantity{50});
    auto r2 = engine.process(Side::BUY, Price::from_double(101.0), Quantity{50});
    auto r3 = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    // Sell should match highest bid first (101)
    auto result = engine.process(Side::SELL, Price::from_double(99.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].passive_order_id, r2.resting_order_id.value());
    EXPECT_EQ(result.trades[0].price.to_double(), 101.0);
}

TEST_F(MatchingEngineTest, PricePrioritySellSide) {
    auto r1 = engine.process(Side::SELL, Price::from_double(101.0), Quantity{50});
    auto r2 = engine.process(Side::SELL, Price::from_double(99.0), Quantity{50});
    auto r3 = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});

    // Buy should match lowest ask first (99)
    auto result = engine.process(Side::BUY, Price::from_double(101.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].passive_order_id, r2.resting_order_id.value());
    EXPECT_EQ(result.trades[0].price.to_double(), 99.0);
}

TEST_F(MatchingEngineTest, TimePriority) {
    auto r1 = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto r2 = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto r3 = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});

    // Buy should match first order at this price (FIFO)
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].passive_order_id, r1.resting_order_id.value());
}

// Multiple fills
TEST_F(MatchingEngineTest, MultipleFillsSingleOrder) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});

    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{80});

    ASSERT_EQ(result.trades.size(), 3);
    EXPECT_EQ(result.trades[0].quantity.value(), 30);
    EXPECT_EQ(result.trades[1].quantity.value(), 30);
    EXPECT_EQ(result.trades[2].quantity.value(), 20);  // Partial fill of third order

    // 10 remaining in ask book
    EXPECT_EQ(engine.book().best_ask()->to_double(), 100.0);
}

TEST_F(MatchingEngineTest, MultiplePriceLevelsFilled) {
    engine.process(Side::SELL, Price::from_double(99.0), Quantity{25});
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{25});
    engine.process(Side::SELL, Price::from_double(101.0), Quantity{25});

    auto result = engine.process(Side::BUY, Price::from_double(101.0), Quantity{60});

    ASSERT_EQ(result.trades.size(), 3);
    // Should match in price order: 99, 100, 101
    EXPECT_EQ(result.trades[0].price.to_double(), 99.0);
    EXPECT_EQ(result.trades[1].price.to_double(), 100.0);
    EXPECT_EQ(result.trades[2].price.to_double(), 101.0);

    // 15 remaining at 101
    EXPECT_EQ(engine.book().best_ask()->to_double(), 101.0);
}

// Cancel tests
TEST_F(MatchingEngineTest, CancelRestingOrder) {
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});
    OrderId id = result.resting_order_id.value();

    auto cancel_result = engine.cancel(id);
    EXPECT_EQ(cancel_result.status, OrderStatus::CANCELLED);
    EXPECT_TRUE(cancel_result.trades.empty());

    EXPECT_FALSE(engine.book().best_bid().has_value());
}

TEST_F(MatchingEngineTest, CancelNonExistent) {
    auto result = engine.cancel(OrderId{999});
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
}

// Self-crossing (buy price >= ask price triggers match)
TEST_F(MatchingEngineTest, CrossingOrders) {
    engine.process(Side::SELL, Price::from_double(99.0), Quantity{50});

    // This buy should cross with the ask
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_FALSE(engine.book().best_ask().has_value());
    EXPECT_FALSE(engine.book().best_bid().has_value());
}

// Aggressive/passive order ID tracking
TEST_F(MatchingEngineTest, AggressivePassiveOrderIds) {
    auto passive_result = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto aggressive_result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(aggressive_result.trades.size(), 1);
    const auto& trade = aggressive_result.trades[0];

    // The buy order is the aggressor (taker)
    EXPECT_NE(trade.aggressive_order_id, passive_result.resting_order_id.value());
    // The sell order was passive (maker)
    EXPECT_EQ(trade.passive_order_id, passive_result.resting_order_id.value());
}

// ==================== MARKET order tests ====================

TEST_F(MatchingEngineTest, MarketBuyFullFill) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price{0}, Quantity{50}, OrderType::MARKET);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 50);
    EXPECT_EQ(result.trades[0].price.to_double(), 100.0);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_FALSE(result.resting_order_id.has_value());
}

TEST_F(MatchingEngineTest, MarketSellFullFill) {
    engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});
    auto result = engine.process(Side::SELL, Price{0}, Quantity{50}, OrderType::MARKET);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 50);
    EXPECT_EQ(result.trades[0].price.to_double(), 100.0);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(MatchingEngineTest, MarketBuyPartialFillCancelsRemainder) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    auto result = engine.process(Side::BUY, Price{0}, Quantity{50}, OrderType::MARKET);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 30);
    EXPECT_EQ(result.status, OrderStatus::CANCELLED);
    EXPECT_FALSE(result.resting_order_id.has_value());
}

TEST_F(MatchingEngineTest, MarketBuyNoLiquidity) {
    auto result = engine.process(Side::BUY, Price{0}, Quantity{50}, OrderType::MARKET);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::CANCELLED);
    EXPECT_FALSE(result.resting_order_id.has_value());
}

TEST_F(MatchingEngineTest, MarketBuySweepsMultipleLevels) {
    engine.process(Side::SELL, Price::from_double(99.0), Quantity{20});
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{20});
    engine.process(Side::SELL, Price::from_double(101.0), Quantity{20});

    auto result = engine.process(Side::BUY, Price{0}, Quantity{50}, OrderType::MARKET);

    ASSERT_EQ(result.trades.size(), 3);
    EXPECT_EQ(result.trades[0].price.to_double(), 99.0);
    EXPECT_EQ(result.trades[1].price.to_double(), 100.0);
    EXPECT_EQ(result.trades[2].price.to_double(), 101.0);
    EXPECT_EQ(result.trades[2].quantity.value(), 10);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(MatchingEngineTest, MarketOrderNeverRests) {
    auto result = engine.process(Side::BUY, Price{0}, Quantity{50}, OrderType::MARKET);

    EXPECT_FALSE(result.resting_order_id.has_value());
    EXPECT_EQ(engine.book().bid_levels(), 0);
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

// ==================== IOC order tests ====================

TEST_F(MatchingEngineTest, IOCFullFill) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::IOC);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 50);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(MatchingEngineTest, IOCPartialFillCancelsRemainder) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::IOC);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 30);
    EXPECT_EQ(result.status, OrderStatus::CANCELLED);
    EXPECT_FALSE(result.resting_order_id.has_value());
    EXPECT_EQ(engine.book().bid_levels(), 0);
}

TEST_F(MatchingEngineTest, IOCNoMatch) {
    engine.process(Side::SELL, Price::from_double(101.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::IOC);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::CANCELLED);
    EXPECT_FALSE(result.resting_order_id.has_value());
    EXPECT_EQ(engine.book().bid_levels(), 0);
}

TEST_F(MatchingEngineTest, IOCNeverRests) {
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::IOC);

    EXPECT_FALSE(result.resting_order_id.has_value());
    EXPECT_EQ(engine.book().bid_levels(), 0);
}

// ==================== FOK order tests ====================

TEST_F(MatchingEngineTest, FOKFullFill) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::FOK);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 50);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(MatchingEngineTest, FOKRejectedInsufficientQuantity) {
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::FOK);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
    EXPECT_FALSE(result.resting_order_id.has_value());
    // The existing sell should still be untouched
    EXPECT_EQ(engine.book().ask_levels(), 1);
}

TEST_F(MatchingEngineTest, FOKRejectedNoLiquidity) {
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::FOK);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
}

TEST_F(MatchingEngineTest, FOKRejectedPriceTooLow) {
    engine.process(Side::SELL, Price::from_double(101.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::FOK);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
    // Existing sell untouched
    EXPECT_EQ(engine.book().ask_levels(), 1);
}

TEST_F(MatchingEngineTest, FOKFillsAcrossMultipleLevels) {
    engine.process(Side::SELL, Price::from_double(99.0), Quantity{20});
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});

    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::FOK);

    ASSERT_EQ(result.trades.size(), 2);
    EXPECT_EQ(result.trades[0].quantity.value(), 20);
    EXPECT_EQ(result.trades[1].quantity.value(), 30);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

TEST_F(MatchingEngineTest, FOKSellRejectedInsufficientBids) {
    engine.process(Side::BUY, Price::from_double(100.0), Quantity{30});
    auto result = engine.process(Side::SELL, Price::from_double(100.0), Quantity{50}, OrderType::FOK);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
    EXPECT_EQ(engine.book().bid_levels(), 1);
}

TEST_F(MatchingEngineTest, FOKNeverRests) {
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::FOK);

    EXPECT_FALSE(result.resting_order_id.has_value());
    EXPECT_EQ(engine.book().bid_levels(), 0);
}

// Book state after operations
TEST_F(MatchingEngineTest, BookStateAfterFullMatch) {
    engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});

    EXPECT_EQ(engine.book().bid_levels(), 0);
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

TEST_F(MatchingEngineTest, BookStateAfterPartialMatch) {
    engine.process(Side::BUY, Price::from_double(100.0), Quantity{100});
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{30});

    EXPECT_EQ(engine.book().bid_levels(), 1);
    EXPECT_EQ(engine.book().ask_levels(), 0);

    const Order* remaining = engine.book().get_order(OrderId{1});
    ASSERT_NE(remaining, nullptr);
    EXPECT_EQ(remaining->remaining_quantity().value(), 70);
}

// ==================== Self-trade prevention tests ====================

TEST_F(MatchingEngineTest, STPCancelsRestingOrderSameClient) {
    ClientId client{1};

    // Client 1 places a sell
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client);
    // Client 1 places a buy that would cross — STP should cancel the resting sell
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client);

    // No trade should occur
    EXPECT_TRUE(result.trades.empty());
    // The buy should rest on the book (sell was cancelled by STP)
    EXPECT_TRUE(result.resting_order_id.has_value());
    EXPECT_EQ(result.status, OrderStatus::NEW);
    EXPECT_EQ(engine.book().ask_levels(), 0);
    EXPECT_EQ(engine.book().bid_levels(), 1);
}

TEST_F(MatchingEngineTest, STPDoesNotAffectDifferentClients) {
    ClientId client1{1};
    ClientId client2{2};

    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client1);
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client2);

    // Different clients — should match normally
    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 50);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(MatchingEngineTest, STPSkipsOwnOrderMatchesBehind) {
    ClientId client1{1};
    ClientId client2{2};

    // Client 1 sells 50 at 100, Client 2 sells 50 at 100 (behind in queue)
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client1);
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client2);

    // Client 1 buys 50 — should skip own sell, match against client 2's sell
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client1);

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.trades[0].quantity.value(), 50);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    // Client 1's sell was cancelled by STP, client 2's sell was matched
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

TEST_F(MatchingEngineTest, STPWithDefaultClientIdDoesNotPrevent) {
    // Default ClientId{0} should not trigger STP (allows anonymous orders)
    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50});
    auto result = engine.process(Side::BUY, Price::from_double(100.0), Quantity{50});

    ASSERT_EQ(result.trades.size(), 1);
    EXPECT_EQ(result.status, OrderStatus::FILLED);
}

TEST_F(MatchingEngineTest, STPMarketOrderSkipsSameClient) {
    ClientId client{1};

    engine.process(Side::SELL, Price::from_double(100.0), Quantity{50}, OrderType::LIMIT, client);
    auto result = engine.process(Side::BUY, Price{0}, Quantity{50}, OrderType::MARKET, client);

    // Self-trade prevented, no match, market order cancelled
    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.status, OrderStatus::CANCELLED);
    EXPECT_EQ(engine.book().ask_levels(), 0);
}

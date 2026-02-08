#include <gtest/gtest.h>
#include "core/types.hpp"

using namespace engine;

// Price tests
TEST(PriceTest, DefaultConstruction) {
    Price p;
    EXPECT_EQ(p.raw(), 0);
}

TEST(PriceTest, FromDouble) {
    Price p = Price::from_double(100.50);
    EXPECT_EQ(p.raw(), 10050000000);  // 100.50 * 100,000,000
}

TEST(PriceTest, ToDouble) {
    Price p{10050000000};
    EXPECT_DOUBLE_EQ(p.to_double(), 100.50);
}

TEST(PriceTest, RoundTrip) {
    double original = 123.456789;
    Price p = Price::from_double(original);
    EXPECT_NEAR(p.to_double(), original, 1e-8);
}

TEST(PriceTest, Comparison) {
    Price p1 = Price::from_double(100.0);
    Price p2 = Price::from_double(101.0);
    Price p3 = Price::from_double(100.0);

    EXPECT_LT(p1, p2);
    EXPECT_GT(p2, p1);
    EXPECT_EQ(p1, p3);
    EXPECT_LE(p1, p3);
    EXPECT_GE(p1, p3);
}

TEST(PriceTest, Arithmetic) {
    Price p1 = Price::from_double(100.0);
    Price p2 = Price::from_double(50.0);

    EXPECT_EQ((p1 + p2).to_double(), 150.0);
    EXPECT_EQ((p1 - p2).to_double(), 50.0);

    Price p3 = Price::from_double(10.0);
    p3 += Price::from_double(5.0);
    EXPECT_EQ(p3.to_double(), 15.0);

    p3 -= Price::from_double(3.0);
    EXPECT_EQ(p3.to_double(), 12.0);
}

TEST(PriceTest, SpaceshipOperator) {
    Price p1 = Price::from_double(100.0);
    Price p2 = Price::from_double(200.0);

    EXPECT_TRUE((p1 <=> p2) < 0);
    EXPECT_TRUE((p2 <=> p1) > 0);
    EXPECT_TRUE((p1 <=> p1) == 0);
}

// Quantity tests
TEST(QuantityTest, DefaultConstruction) {
    Quantity q;
    EXPECT_EQ(q.value(), 0);
}

TEST(QuantityTest, ExplicitConstruction) {
    Quantity q{100};
    EXPECT_EQ(q.value(), 100);
}

TEST(QuantityTest, Comparison) {
    Quantity q1{100};
    Quantity q2{200};
    Quantity q3{100};

    EXPECT_LT(q1, q2);
    EXPECT_GT(q2, q1);
    EXPECT_EQ(q1, q3);
}

TEST(QuantityTest, Arithmetic) {
    Quantity q1{100};
    Quantity q2{50};

    EXPECT_EQ((q1 + q2).value(), 150);
    EXPECT_EQ((q1 - q2).value(), 50);

    Quantity q3{10};
    q3 += Quantity{5};
    EXPECT_EQ(q3.value(), 15);

    q3 -= Quantity{3};
    EXPECT_EQ(q3.value(), 12);
}

// OrderId tests
TEST(OrderIdTest, DefaultConstruction) {
    OrderId id;
    EXPECT_EQ(id.value(), 0);
}

TEST(OrderIdTest, ExplicitConstruction) {
    OrderId id{42};
    EXPECT_EQ(id.value(), 42);
}

TEST(OrderIdTest, Comparison) {
    OrderId id1{1};
    OrderId id2{2};
    OrderId id3{1};

    EXPECT_LT(id1, id2);
    EXPECT_GT(id2, id1);
    EXPECT_EQ(id1, id3);
}

TEST(OrderIdTest, HashSupport) {
    OrderIdHash hasher;
    OrderId id1{42};
    OrderId id2{42};
    OrderId id3{43};

    EXPECT_EQ(hasher(id1), hasher(id2));
    EXPECT_NE(hasher(id1), hasher(id3));
}

// Enum tests
TEST(EnumTest, SideValues) {
    EXPECT_NE(Side::BUY, Side::SELL);
}

TEST(EnumTest, OrderTypeValues) {
    EXPECT_NE(OrderType::LIMIT, OrderType::MARKET);
    EXPECT_NE(OrderType::LIMIT, OrderType::IOC);
    EXPECT_NE(OrderType::LIMIT, OrderType::FOK);
}

TEST(EnumTest, OrderStatusValues) {
    EXPECT_NE(OrderStatus::NEW, OrderStatus::PARTIAL);
    EXPECT_NE(OrderStatus::NEW, OrderStatus::FILLED);
    EXPECT_NE(OrderStatus::NEW, OrderStatus::CANCELLED);
    EXPECT_NE(OrderStatus::NEW, OrderStatus::REJECTED);
}

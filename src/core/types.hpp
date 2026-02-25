#pragma once

#include <compare>
#include <cstdint>
#include <cmath>
#include <functional>

namespace engine {

// Fixed-point price with 8 decimal places
class Price {
public:
    static constexpr int64_t SCALE = 100'000'000;

    constexpr Price() = default;
    constexpr explicit Price(int64_t raw) : raw_(raw) {}

    static Price from_double(double value) {
        return Price{static_cast<int64_t>(std::round(value * SCALE))};
    }

    [[nodiscard]] constexpr double to_double() const {
        return static_cast<double>(raw_) / SCALE;
    }

    [[nodiscard]] constexpr int64_t raw() const { return raw_; }

    constexpr auto operator<=>(const Price&) const = default;

    constexpr Price operator+(Price other) const { return Price{raw_ + other.raw_}; }
    constexpr Price operator-(Price other) const { return Price{raw_ - other.raw_}; }
    constexpr Price& operator+=(Price other) { raw_ += other.raw_; return *this; }
    constexpr Price& operator-=(Price other) { raw_ -= other.raw_; return *this; }

private:
    int64_t raw_{0};
};

// Quantity wrapper
class Quantity {
public:
    constexpr Quantity() = default;
    constexpr explicit Quantity(int64_t value) : value_(value) {}

    [[nodiscard]] constexpr int64_t value() const { return value_; }

    constexpr auto operator<=>(const Quantity&) const = default;

    constexpr Quantity operator+(Quantity other) const { return Quantity{value_ + other.value_}; }
    constexpr Quantity operator-(Quantity other) const { return Quantity{value_ - other.value_}; }
    constexpr Quantity& operator+=(Quantity other) { value_ += other.value_; return *this; }
    constexpr Quantity& operator-=(Quantity other) { value_ -= other.value_; return *this; }

private:
    int64_t value_{0};
};

// Order ID wrapper
class OrderId {
public:
    constexpr OrderId() = default;
    constexpr explicit OrderId(uint64_t id) : id_(id) {}

    [[nodiscard]] constexpr uint64_t value() const { return id_; }

    constexpr auto operator<=>(const OrderId&) const = default;

private:
    uint64_t id_{0};
};

// Hash support for OrderId
struct OrderIdHash {
    std::size_t operator()(const OrderId& id) const noexcept {
        return std::hash<uint64_t>{}(id.value());
    }
};

// Client/trader identifier for self-trade prevention
class ClientId {
public:
    constexpr ClientId() = default;
    constexpr explicit ClientId(uint64_t id) : id_(id) {}

    [[nodiscard]] constexpr uint64_t value() const { return id_; }

    constexpr auto operator<=>(const ClientId&) const = default;

private:
    uint64_t id_{0};
};

enum class Side {
    BUY,
    SELL
};

enum class OrderType {
    LIMIT,
    MARKET,
    IOC,
    FOK
};

enum class OrderStatus {
    NEW,
    PARTIAL,
    FILLED,
    CANCELLED,
    REJECTED
};

} // namespace engine

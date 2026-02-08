#include <benchmark/benchmark.h>
#include "orderbook/order_book.hpp"
#include "orderbook/matching_engine.hpp"

using namespace engine;

// ==================== OrderBook insert benchmarks ====================

static void BM_OrderBookInsertDistinctPrices(benchmark::State& state) {
    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        uint64_t id = 1;
        state.ResumeTiming();

        for (int64_t i = 0; i < state.range(0); ++i) {
            Order order{
                .id = OrderId{id++},
                .price = Price{i * Price::SCALE},
                .quantity = Quantity{100},
                .side = Side::BUY,
                .type = OrderType::LIMIT
            };
            book.add_order(order);
        }
    }
    state.SetItemsProcessed(state.iterations() * state.range(0));
}
BENCHMARK(BM_OrderBookInsertDistinctPrices)->Range(100, 10000);

static void BM_OrderBookInsertSamePrice(benchmark::State& state) {
    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        uint64_t id = 1;
        Price price = Price::from_double(100.0);
        state.ResumeTiming();

        for (int64_t i = 0; i < state.range(0); ++i) {
            Order order{
                .id = OrderId{id++},
                .price = price,
                .quantity = Quantity{100},
                .side = Side::BUY,
                .type = OrderType::LIMIT
            };
            book.add_order(order);
        }
    }
    state.SetItemsProcessed(state.iterations() * state.range(0));
}
BENCHMARK(BM_OrderBookInsertSamePrice)->Range(100, 10000);

// ==================== Cancel benchmarks ====================

static void BM_OrderBookCancel(benchmark::State& state) {
    int64_t n = state.range(0);

    for (auto _ : state) {
        state.PauseTiming();
        OrderBook book;
        std::vector<OrderId> ids;
        ids.reserve(n);
        for (int64_t i = 0; i < n; ++i) {
            OrderId oid{static_cast<uint64_t>(i + 1)};
            Order order{
                .id = oid,
                .price = Price{i * Price::SCALE},
                .quantity = Quantity{100},
                .side = Side::BUY,
                .type = OrderType::LIMIT
            };
            book.add_order(order);
            ids.push_back(oid);
        }
        state.ResumeTiming();

        for (auto& id : ids) {
            book.cancel_order(id);
        }
    }
    state.SetItemsProcessed(state.iterations() * n);
}
BENCHMARK(BM_OrderBookCancel)->Range(100, 10000);

// ==================== Matching benchmarks ====================

static void BM_MatchingFullFill(benchmark::State& state) {
    // Measure matching a single incoming order against a single resting order.
    Price price = Price::from_double(100.0);

    for (auto _ : state) {
        state.PauseTiming();
        MatchingEngine engine;
        engine.process(Side::SELL, price, Quantity{100});
        state.ResumeTiming();

        benchmark::DoNotOptimize(
            engine.process(Side::BUY, price, Quantity{100})
        );
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_MatchingFullFill);

static void BM_MatchingSweepLevels(benchmark::State& state) {
    int64_t levels = state.range(0);

    for (auto _ : state) {
        state.PauseTiming();
        MatchingEngine engine;
        for (int64_t i = 0; i < levels; ++i) {
            engine.process(Side::SELL, Price::from_double(100.0 + i), Quantity{100});
        }
        state.ResumeTiming();

        benchmark::DoNotOptimize(
            engine.process(Side::BUY, Price{0}, Quantity{levels * 100}, OrderType::MARKET)
        );
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_MatchingSweepLevels)->Range(1, 1000);

// ==================== Throughput benchmark ====================

static void BM_MatchingThroughput(benchmark::State& state) {
    // Alternating add/match cycle to simulate steady-state throughput.
    Price price = Price::from_double(100.0);

    for (auto _ : state) {
        MatchingEngine engine;
        for (int64_t i = 0; i < state.range(0); ++i) {
            engine.process(Side::SELL, price, Quantity{100});
            benchmark::DoNotOptimize(
                engine.process(Side::BUY, price, Quantity{100})
            );
        }
    }
    state.SetItemsProcessed(state.iterations() * state.range(0) * 2);
}
BENCHMARK(BM_MatchingThroughput)->Range(1000, 100000);

BENCHMARK_MAIN();

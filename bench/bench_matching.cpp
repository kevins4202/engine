#include <benchmark/benchmark.h>
#include "orderbook/matching_engine.hpp"
#include <random>

using namespace engine;

// ==================== Latency benchmarks ====================

static void BM_LatencyAddNoMatch(benchmark::State& state) {
    // Measure latency of adding an order that doesn't match (rests on book).
    MatchingEngine engine;
    int64_t price_tick = 0;

    for (auto _ : state) {
        benchmark::DoNotOptimize(
            engine.process(Side::BUY, Price{price_tick++ * Price::SCALE}, Quantity{100})
        );
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_LatencyAddNoMatch);

static void BM_LatencyCancel(benchmark::State& state) {
    // Pre-populate book, then measure cancel latency.
    MatchingEngine engine;
    std::vector<OrderId> ids;
    int64_t n = 10000;
    ids.reserve(n);
    for (int64_t i = 0; i < n; ++i) {
        auto r = engine.process(Side::BUY, Price::from_double(100.0 + i * 0.01), Quantity{100});
        ids.push_back(r.resting_order_id.value());
    }

    int64_t idx = 0;
    for (auto _ : state) {
        if (idx >= n) {
            state.PauseTiming();
            ids.clear();
            for (int64_t i = 0; i < n; ++i) {
                auto r = engine.process(Side::BUY, Price::from_double(100.0 + i * 0.01), Quantity{100});
                ids.push_back(r.resting_order_id.value());
            }
            idx = 0;
            state.ResumeTiming();
        }
        benchmark::DoNotOptimize(engine.cancel(ids[idx++]));
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_LatencyCancel);

// ==================== Realistic workload ====================

static void BM_RealisticWorkload(benchmark::State& state) {
    // 70% limit orders (no match), 20% matching orders, 10% cancels.
    // Simulates a more realistic exchange workload.
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> action_dist(0, 99);
    std::uniform_int_distribution<int64_t> price_dist(9900, 10100);  // narrow spread
    std::uniform_int_distribution<int64_t> qty_dist(1, 100);

    for (auto _ : state) {
        MatchingEngine engine;
        std::vector<OrderId> resting_ids;

        for (int64_t i = 0; i < state.range(0); ++i) {
            int action = action_dist(rng);

            if (action < 70) {
                // Limit order that rests (buy below mid, sell above mid)
                Side side = (action < 35) ? Side::BUY : Side::SELL;
                int64_t raw_price = (side == Side::BUY)
                    ? price_dist(rng) - 50
                    : price_dist(rng) + 50;
                auto r = engine.process(side, Price{raw_price * Price::SCALE / 100},
                                        Quantity{qty_dist(rng)});
                if (r.resting_order_id.has_value()) {
                    resting_ids.push_back(r.resting_order_id.value());
                }
            } else if (action < 90) {
                // Aggressive order that crosses the spread
                Side side = (action < 80) ? Side::BUY : Side::SELL;
                int64_t raw_price = (side == Side::BUY) ? 10200 : 9800;
                benchmark::DoNotOptimize(
                    engine.process(side, Price{raw_price * Price::SCALE / 100},
                                   Quantity{qty_dist(rng)})
                );
            } else {
                // Cancel a random resting order
                if (!resting_ids.empty()) {
                    std::uniform_int_distribution<size_t> idx_dist(0, resting_ids.size() - 1);
                    size_t idx = idx_dist(rng);
                    engine.cancel(resting_ids[idx]);
                    resting_ids[idx] = resting_ids.back();
                    resting_ids.pop_back();
                }
            }
        }
    }
    state.SetItemsProcessed(state.iterations() * state.range(0));
}
BENCHMARK(BM_RealisticWorkload)->Range(1000, 100000);

BENCHMARK_MAIN();

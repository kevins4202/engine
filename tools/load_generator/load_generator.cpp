#include "protocol/encoder.hpp"
#include "protocol/decoder.hpp"
#include "protocol/messages.hpp"

#include <asio.hpp>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace engine;
using namespace engine::protocol;
using asio::ip::tcp;

struct Stats {
    int64_t orders_sent{0};
    int64_t acks_received{0};
    int64_t trades_received{0};
    int64_t errors{0};
};

// Drain all available responses (non-blocking-ish: uses a short timeout).
static void drain_responses(tcp::socket& socket, Stats& stats) {
    while (true) {
        // Check if data is available
        std::error_code ec;
        if (socket.available(ec) < sizeof(MessageHeader) || ec) break;

        std::array<uint8_t, sizeof(MessageHeader)> header_buf{};
        asio::read(socket, asio::buffer(header_buf), ec);
        if (ec) break;

        auto header = Decoder::peek_header(
            std::span<const uint8_t>(header_buf.data(), header_buf.size()));
        if (!header) { stats.errors++; break; }

        size_t remaining = header->message_length - sizeof(MessageHeader);
        std::vector<uint8_t> full_msg(header_buf.begin(), header_buf.end());
        if (remaining > 0) {
            std::vector<uint8_t> body(remaining);
            asio::read(socket, asio::buffer(body), ec);
            if (ec) { stats.errors++; break; }
            full_msg.insert(full_msg.end(), body.begin(), body.end());
        }

        auto decoded = Decoder::decode(
            std::span<const uint8_t>(full_msg.data(), full_msg.size()));
        if (!decoded) { stats.errors++; continue; }

        std::visit([&stats](auto&& msg) {
            using T = std::decay_t<decltype(msg)>;
            if constexpr (std::is_same_v<T, DecodedOrderAck>) {
                stats.acks_received++;
            } else if constexpr (std::is_same_v<T, DecodedExecution>) {
                stats.trades_received++;
            }
        }, *decoded);
    }
}

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    uint16_t port = 9000;
    int64_t num_orders = 10000;
    uint64_t client_id = 100;

    if (argc > 1) host = argv[1];
    if (argc > 2) port = static_cast<uint16_t>(std::atoi(argv[2]));
    if (argc > 3) num_orders = std::atoll(argv[3]);
    if (argc > 4) client_id = static_cast<uint64_t>(std::atoll(argv[4]));

    std::cout << "Connecting to " << host << ":" << port << "\n"
              << "Sending " << num_orders << " orders (client_id=" << client_id << ")\n";

    asio::io_context io;
    tcp::socket socket(io);
    tcp::resolver resolver(io);
    asio::connect(socket, resolver.resolve(host, std::to_string(port)));

    std::mt19937 rng(42);
    std::uniform_int_distribution<int> side_dist(0, 1);
    std::uniform_int_distribution<int64_t> price_dist(9900, 10100);
    std::uniform_int_distribution<int64_t> qty_dist(1, 100);
    uint32_t seq = 1;

    Stats stats;
    auto start = std::chrono::steady_clock::now();

    for (int64_t i = 0; i < num_orders; ++i) {
        Side side = side_dist(rng) == 0 ? Side::BUY : Side::SELL;
        int64_t raw_price = price_dist(rng) * Price::SCALE / 100;
        int64_t qty = qty_dist(rng);

        auto bytes = Encoder::encode_new_order(
            seq++, static_cast<uint64_t>(i + 1), client_id,
            raw_price, qty, side, OrderType::LIMIT);

        std::error_code ec;
        asio::write(socket, asio::buffer(bytes), ec);
        if (ec) {
            std::cerr << "Write error at order " << i << ": " << ec.message() << "\n";
            stats.errors++;
            break;
        }
        stats.orders_sent++;

        // Periodically drain responses to avoid TCP backpressure
        if (i % 100 == 0) {
            drain_responses(socket, stats);
        }
    }

    // Drain remaining responses
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    drain_responses(socket, stats);

    auto end = std::chrono::steady_clock::now();
    auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    double elapsed_s = static_cast<double>(elapsed_ms) / 1000.0;

    std::cout << "\n=== Results ===\n"
              << "Orders sent:     " << stats.orders_sent << "\n"
              << "Acks received:   " << stats.acks_received << "\n"
              << "Trades received: " << stats.trades_received << "\n"
              << "Errors:          " << stats.errors << "\n"
              << "Elapsed:         " << elapsed_s << "s\n";

    if (elapsed_s > 0) {
        std::cout << "Throughput:      "
                  << static_cast<int64_t>(stats.orders_sent / elapsed_s)
                  << " orders/sec\n";
    }

    std::error_code ec;
    socket.close(ec);
    return 0;
}

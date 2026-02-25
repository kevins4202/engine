#include "gateway/server.hpp"
#include "gateway/request_queue.hpp"
#include "orderbook/matching_engine.hpp"
#include "protocol/encoder.hpp"
#include "protocol/decoder.hpp"

#include <asio.hpp>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <thread>

using namespace engine;
using namespace engine::protocol;

static std::atomic<bool> running{true};

static void signal_handler(int) {
    running = false;
}

static const char* status_str(OrderStatus s) {
    switch (s) {
        case OrderStatus::NEW:       return "NEW";
        case OrderStatus::PARTIAL:   return "PARTIAL";
        case OrderStatus::FILLED:    return "FILLED";
        case OrderStatus::CANCELLED: return "CANCELLED";
        case OrderStatus::REJECTED:  return "REJECTED";
    }
    return "UNKNOWN";
}

static const char* side_str(Side s) {
    return s == Side::BUY ? "BUY" : "SELL";
}

int main(int argc, char* argv[]) {
    uint16_t port = 9000;
    if (argc > 1) {
        port = static_cast<uint16_t>(std::atoi(argv[1]));
    }

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    MatchingEngine engine;
    RequestQueue<EngineRequest> request_queue;
    uint32_t out_seq = 1;

    asio::io_context io;
    GatewayServer gateway(io, port, request_queue);
    gateway.start();

    // Run ASIO on a separate thread to handle network I/O
    std::thread io_thread([&io] {
        auto guard = asio::make_work_guard(io);
        io.run();
    });

    std::cout << "Exchange listening on port " << port << "\n";
    std::cout << "Press Ctrl+C to stop.\n";

    // Main matching loop: single-threaded, pulls from the request queue
    while (running) {
        auto maybe_req = request_queue.try_pop();
        if (!maybe_req) {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            continue;
        }

        auto& req = *maybe_req;

        std::visit([&](auto&& msg) {
            using T = std::decay_t<decltype(msg)>;

            if constexpr (std::is_same_v<T, DecodedNewOrder>) {
                std::cout << "[ORDER] seq=" << msg.sequence_number
                          << " client=" << msg.client_id.value()
                          << " side=" << side_str(msg.side)
                          << " price=" << msg.price.to_double()
                          << " qty=" << msg.quantity.value()
                          << "\n";

                auto result = engine.process(msg.side, msg.price, msg.quantity,
                                             msg.type, msg.client_id);

                // Send order ack
                auto ack = Encoder::encode_order_ack(
                    out_seq++,
                    result.resting_order_id.value_or(OrderId{0}).value(),
                    result.status);
                gateway.send_to(req.session_id, ack);

                std::cout << "  -> " << status_str(result.status);
                if (result.resting_order_id) {
                    std::cout << " resting_id=" << result.resting_order_id->value();
                }
                std::cout << " trades=" << result.trades.size() << "\n";

                // Send execution reports for each trade
                for (const auto& trade : result.trades) {
                    auto exec = Encoder::encode_execution(
                        out_seq++,
                        trade.aggressive_order_id.value(),
                        trade.passive_order_id.value(),
                        trade.price.raw(),
                        trade.quantity.value(),
                        msg.side);
                    gateway.send_to(req.session_id, exec);

                    std::cout << "  [TRADE] " << trade.quantity.value()
                              << " @ " << trade.price.to_double()
                              << " (aggressor=" << trade.aggressive_order_id.value()
                              << " passive=" << trade.passive_order_id.value() << ")\n";
                }

            } else if constexpr (std::is_same_v<T, DecodedCancel>) {
                std::cout << "[CANCEL] seq=" << msg.sequence_number
                          << " order_id=" << msg.order_id.value()
                          << "\n";

                auto result = engine.cancel(msg.order_id);

                auto ack = Encoder::encode_order_ack(
                    out_seq++, msg.order_id.value(), result.status);
                gateway.send_to(req.session_id, ack);

                std::cout << "  -> " << status_str(result.status) << "\n";

            } else {
                // Execution and OrderAck are outbound-only; ignore if received
            }
        }, req.message);
    }

    std::cout << "\nShutting down...\n";
    request_queue.stop();
    gateway.stop();
    io.stop();
    io_thread.join();

    std::cout << "Book state: "
              << engine.book().bid_levels() << " bid levels, "
              << engine.book().ask_levels() << " ask levels\n";

    return 0;
}

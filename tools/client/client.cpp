#include "protocol/encoder.hpp"
#include "protocol/decoder.hpp"
#include "protocol/messages.hpp"

#include <asio.hpp>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <atomic>

using namespace engine;
using namespace engine::protocol;
using asio::ip::tcp;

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

class ExchangeClient {
public:
    ExchangeClient(asio::io_context& io, const std::string& host, uint16_t port)
        : socket_(io) {
        tcp::resolver resolver(io);
        auto endpoints = resolver.resolve(host, std::to_string(port));
        asio::connect(socket_, endpoints);
        std::cout << "Connected to " << host << ":" << port << "\n";
    }

    void send_new_order(Side side, double price, int64_t quantity,
                        OrderType type, uint64_t client_id) {
        auto bytes = Encoder::encode_new_order(
            seq_++,
            client_order_id_++,
            client_id,
            Price::from_double(price).raw(),
            quantity,
            side,
            type);
        asio::write(socket_, asio::buffer(bytes));
    }

    void send_cancel(uint64_t order_id, uint64_t client_id) {
        auto bytes = Encoder::encode_cancel_order(seq_++, order_id, client_id);
        asio::write(socket_, asio::buffer(bytes));
    }

    // Read one response from the server. Returns false on error.
    bool read_response() {
        // Read header
        std::array<uint8_t, sizeof(MessageHeader)> header_buf{};
        std::error_code ec;
        asio::read(socket_, asio::buffer(header_buf), ec);
        if (ec) {
            std::cerr << "Read error: " << ec.message() << "\n";
            return false;
        }

        auto header = Decoder::peek_header(
            std::span<const uint8_t>(header_buf.data(), header_buf.size()));
        if (!header) return false;

        // Read body
        size_t remaining = header->message_length - sizeof(MessageHeader);
        std::vector<uint8_t> full_msg(header_buf.begin(), header_buf.end());
        if (remaining > 0) {
            std::vector<uint8_t> body(remaining);
            asio::read(socket_, asio::buffer(body), ec);
            if (ec) return false;
            full_msg.insert(full_msg.end(), body.begin(), body.end());
        }

        auto decoded = Decoder::decode(
            std::span<const uint8_t>(full_msg.data(), full_msg.size()));
        if (!decoded) return false;

        std::visit([](auto&& msg) {
            using T = std::decay_t<decltype(msg)>;
            if constexpr (std::is_same_v<T, DecodedOrderAck>) {
                std::cout << "  [ACK] order_id=" << msg.order_id.value()
                          << " status=" << status_str(msg.status) << "\n";
            } else if constexpr (std::is_same_v<T, DecodedExecution>) {
                std::cout << "  [EXEC] " << msg.quantity.value()
                          << " @ " << msg.price.to_double()
                          << " order=" << msg.order_id.value()
                          << " contra=" << msg.contra_order_id.value()
                          << " side=" << side_str(msg.side) << "\n";
            } else {
                std::cout << "  [???] Unknown response type\n";
            }
        }, *decoded);

        return true;
    }

    void close() {
        std::error_code ec;
        socket_.close(ec);
    }

private:
    tcp::socket socket_;
    uint32_t seq_{1};
    uint64_t client_order_id_{1};
};

static void print_help() {
    std::cout << "\nCommands:\n"
              << "  buy  <price> <qty> [limit|market|ioc|fok]  - Place buy order\n"
              << "  sell <price> <qty> [limit|market|ioc|fok]  - Place sell order\n"
              << "  cancel <order_id>                          - Cancel order\n"
              << "  read                                       - Read next response\n"
              << "  help                                       - Show this help\n"
              << "  quit                                       - Disconnect\n\n";
}

static OrderType parse_order_type(const std::string& s) {
    if (s == "market") return OrderType::MARKET;
    if (s == "ioc")    return OrderType::IOC;
    if (s == "fok")    return OrderType::FOK;
    return OrderType::LIMIT;
}

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    uint16_t port = 9000;
    uint64_t client_id = 1;

    if (argc > 1) host = argv[1];
    if (argc > 2) port = static_cast<uint16_t>(std::atoi(argv[2]));
    if (argc > 3) client_id = static_cast<uint64_t>(std::atoll(argv[3]));

    asio::io_context io;
    ExchangeClient client(io, host, port);

    std::cout << "Client ID: " << client_id << "\n";
    print_help();

    std::string line;
    while (true) {
        std::cout << "> ";
        if (!std::getline(std::cin, line)) break;
        if (line.empty()) continue;

        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        if (cmd == "quit" || cmd == "q") {
            break;

        } else if (cmd == "help" || cmd == "h") {
            print_help();

        } else if (cmd == "buy" || cmd == "sell") {
            double price = 0;
            int64_t qty = 0;
            std::string type_str = "limit";

            iss >> price >> qty;
            if (iss.fail() || qty <= 0) {
                std::cout << "Usage: " << cmd << " <price> <qty> [limit|market|ioc|fok]\n";
                continue;
            }
            iss >> type_str;

            Side side = (cmd == "buy") ? Side::BUY : Side::SELL;
            OrderType type = parse_order_type(type_str);

            std::cout << "Sending " << cmd << " " << qty << " @ " << price
                      << " (" << type_str << ")\n";
            client.send_new_order(side, price, qty, type, client_id);

            // Read the ack (and any execution reports)
            client.read_response();
            // Try reading more responses (executions) non-blockingly isn't
            // straightforward with sync reads, so we read in a simple loop.
            // The user can use "read" to drain additional responses.

        } else if (cmd == "cancel") {
            uint64_t order_id = 0;
            iss >> order_id;
            if (iss.fail()) {
                std::cout << "Usage: cancel <order_id>\n";
                continue;
            }

            std::cout << "Cancelling order " << order_id << "\n";
            client.send_cancel(order_id, client_id);
            client.read_response();

        } else if (cmd == "read" || cmd == "r") {
            client.read_response();

        } else {
            std::cout << "Unknown command: " << cmd << ". Type 'help' for usage.\n";
        }
    }

    client.close();
    std::cout << "Disconnected.\n";
    return 0;
}

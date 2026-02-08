#pragma once

#include "protocol/decoder.hpp"
#include "protocol/encoder.hpp"
#include "gateway/request_queue.hpp"
#include <asio.hpp>
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace engine {

// Represents a request from a client to the matching engine.
struct EngineRequest {
    uint64_t session_id;
    protocol::DecodedMessage message;
};

// Represents a response from the matching engine back to a client.
struct EngineResponse {
    std::vector<uint8_t> data;
};

class Session : public std::enable_shared_from_this<Session> {
public:
    Session(asio::ip::tcp::socket socket, uint64_t session_id,
            RequestQueue<EngineRequest>& request_queue)
        : socket_(std::move(socket))
        , session_id_(session_id)
        , request_queue_(request_queue) {}

    void start() {
        read_header();
    }

    void send(const std::vector<uint8_t>& data) {
        auto self = shared_from_this();
        asio::async_write(socket_, asio::buffer(data),
            [self](std::error_code ec, std::size_t /*length*/) {
                if (ec) {
                    self->close();
                }
            });
    }

    void close() {
        std::error_code ec;
        socket_.close(ec);
    }

    [[nodiscard]] uint64_t session_id() const { return session_id_; }

private:
    void read_header() {
        auto self = shared_from_this();
        asio::async_read(socket_, asio::buffer(header_buf_),
            [self](std::error_code ec, std::size_t /*length*/) {
                if (ec) {
                    self->close();
                    return;
                }
                self->on_header();
            });
    }

    void on_header() {
        auto header = protocol::Decoder::peek_header(
            std::span<const uint8_t>(header_buf_.data(), header_buf_.size()));
        if (!header || header->message_length < sizeof(protocol::MessageHeader)) {
            close();
            return;
        }

        // Read the remaining bytes of the message
        size_t remaining = header->message_length - sizeof(protocol::MessageHeader);
        if (remaining == 0) {
            // Header-only message (shouldn't happen with our protocol, but handle it)
            process_message(std::vector<uint8_t>(header_buf_.begin(), header_buf_.end()));
            return;
        }

        body_buf_.resize(remaining);
        auto self = shared_from_this();
        asio::async_read(socket_, asio::buffer(body_buf_),
            [self](std::error_code ec, std::size_t /*length*/) {
                if (ec) {
                    self->close();
                    return;
                }
                self->on_body();
            });
    }

    void on_body() {
        // Combine header + body into one buffer
        std::vector<uint8_t> full_msg;
        full_msg.reserve(header_buf_.size() + body_buf_.size());
        full_msg.insert(full_msg.end(), header_buf_.begin(), header_buf_.end());
        full_msg.insert(full_msg.end(), body_buf_.begin(), body_buf_.end());

        process_message(full_msg);
    }

    void process_message(const std::vector<uint8_t>& data) {
        auto decoded = protocol::Decoder::decode(
            std::span<const uint8_t>(data.data(), data.size()));
        if (!decoded) {
            close();
            return;
        }

        request_queue_.push(EngineRequest{
            .session_id = session_id_,
            .message = std::move(*decoded),
        });

        // Read next message
        read_header();
    }

    asio::ip::tcp::socket socket_;
    uint64_t session_id_;
    RequestQueue<EngineRequest>& request_queue_;
    std::array<uint8_t, sizeof(protocol::MessageHeader)> header_buf_{};
    std::vector<uint8_t> body_buf_;
};

} // namespace engine

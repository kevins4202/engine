#pragma once

#include "gateway/session.hpp"
#include "gateway/request_queue.hpp"
#include <asio.hpp>
#include <memory>
#include <unordered_map>

namespace engine {

class GatewayServer {
public:
    GatewayServer(asio::io_context& io, uint16_t port,
                  RequestQueue<EngineRequest>& request_queue)
        : acceptor_(io, asio::ip::tcp::endpoint(asio::ip::tcp::v4(), port))
        , request_queue_(request_queue) {}

    void start() {
        accept();
    }

    void stop() {
        acceptor_.close();
        std::lock_guard lock(sessions_mutex_);
        for (auto& [id, session] : sessions_) {
            session->close();
        }
        sessions_.clear();
    }

    // Send a response to a specific session by ID.
    void send_to(uint64_t session_id, const std::vector<uint8_t>& data) {
        std::lock_guard lock(sessions_mutex_);
        auto it = sessions_.find(session_id);
        if (it != sessions_.end()) {
            it->second->send(data);
        }
    }

private:
    void accept() {
        acceptor_.async_accept(
            [this](std::error_code ec, asio::ip::tcp::socket socket) {
                if (ec) return;

                uint64_t id = next_session_id_++;
                auto session = std::make_shared<Session>(
                    std::move(socket), id, request_queue_);

                {
                    std::lock_guard lock(sessions_mutex_);
                    sessions_[id] = session;
                }

                session->start();
                accept();
            });
    }

    asio::ip::tcp::acceptor acceptor_;
    RequestQueue<EngineRequest>& request_queue_;
    std::unordered_map<uint64_t, std::shared_ptr<Session>> sessions_;
    std::mutex sessions_mutex_;
    uint64_t next_session_id_{1};
};

} // namespace engine

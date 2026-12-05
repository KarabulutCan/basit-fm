#pragma once
#include <cstdint>
#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace fm::net {
using Packet = std::vector<std::uint8_t>;
inline constexpr std::size_t maxPacketBytes = 65536;
struct Traffic {
    std::uint64_t bytesSent=0,bytesReceived=0;
    std::optional<std::chrono::microseconds> roundTrip;
};

class Socket {
public:
    Socket() = default;
    explicit Socket(std::uintptr_t handle) : handle_(handle) {}
    ~Socket();
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    std::uintptr_t get() const { return handle_; }
    bool open() const { return handle_ != ~std::uintptr_t{0}; }
    void close();
private:
    std::uintptr_t handle_ = ~std::uintptr_t{0};
};

class Connection {
public:
    static Connection connect(const std::string& ipv4, std::uint16_t port);
    bool open() const { return socket_.open(); }
    void close() { socket_.close(); }
    bool queue(std::span<const std::uint8_t> message);
    std::vector<Packet> poll();
    const Traffic& traffic() const { return traffic_; }
private:
    friend class Listener;
    explicit Connection(Socket socket);
    bool append(std::uint32_t header,std::span<const std::uint8_t> body);
    bool control(std::uint32_t header,std::uint32_t nonce);
    Socket socket_;
    Packet output_, input_;
    std::size_t sent_ = 0;
    Traffic traffic_{};
    std::uint32_t nonce_ = 0;
    std::chrono::steady_clock::time_point lastProbe_{};
    bool waiting_ = false;
};

class Listener {
public:
    Listener(const std::string& ipv4, std::uint16_t port);
    std::optional<Connection> accept();
    std::uint16_t port() const { return port_; }
private:
    Socket socket_;
    std::uint16_t port_ = 0;
};
}

#include "tcp.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

namespace fm::net {
namespace {
constexpr std::uint32_t ping=0xfffffff0u,pong=0xfffffff1u;
std::uint32_t readWord(const std::uint8_t* bytes) {
    std::uint32_t value=0;
    for(int i=0;i<4;++i) value=(value<<8)|bytes[i];
    return value;
}
void fail(const char* operation, int code = WSAGetLastError()) {
    throw std::runtime_error(std::string(operation)+" (Winsock "+std::to_string(code)+")");
}
struct Winsock {
    Winsock() { WSADATA data{}; const int error=WSAStartup(MAKEWORD(2,2),&data); if(error) fail("WSAStartup",error); }
    ~Winsock() { WSACleanup(); }
};
void nonblocking(SOCKET socket) {
    u_long flag=1;
    if(ioctlsocket(socket,FIONBIO,&flag)) fail("ioctlsocket");
}
Socket makeSocket() {
    static Winsock winsock;
    Socket result(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));
    if(!result.open()) fail("socket");
    nonblocking(result.get());
    return result;
}
sockaddr_in address(const std::string& ip, std::uint16_t port) {
    sockaddr_in a{}; a.sin_family=AF_INET; a.sin_port=htons(port);
    if(inet_pton(AF_INET,ip.c_str(),&a.sin_addr)!=1) throw std::invalid_argument("Invalid IPv4 address");
    return a;
}
}
Socket::~Socket() { close(); }
void Socket::close() {
    if(open()) { closesocket(handle_); handle_=INVALID_SOCKET; }
}
Socket::Socket(Socket&& other) noexcept : handle_(std::exchange(other.handle_,INVALID_SOCKET)) {}
Socket& Socket::operator=(Socket&& other) noexcept {
    if(this!=&other) { close(); handle_=std::exchange(other.handle_,INVALID_SOCKET); }
    return *this;
}
Listener::Listener(const std::string& ip, std::uint16_t port) : socket_(makeSocket()) {
    auto a=address(ip,port);
    BOOL exclusive=TRUE;
    if(setsockopt(socket_.get(),SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<char*>(&exclusive),sizeof(exclusive)))
        fail("SO_EXCLUSIVEADDRUSE");
    if(bind(socket_.get(),reinterpret_cast<sockaddr*>(&a),sizeof(a))) fail("bind");
    if(listen(socket_.get(),SOMAXCONN)) fail("listen");
    int size=sizeof(a);
    if(getsockname(socket_.get(),reinterpret_cast<sockaddr*>(&a),&size)) fail("getsockname");
    port_=ntohs(a.sin_port);
}
std::optional<Connection> Listener::accept() {
    Socket accepted(::accept(socket_.get(),nullptr,nullptr));
    if(!accepted.open()) {
        if(WSAGetLastError()==WSAEWOULDBLOCK) return std::nullopt;
        fail("accept");
    }
    nonblocking(accepted.get());
    return Connection(std::move(accepted));
}
Connection::Connection(Socket socket) : socket_(std::move(socket)) {}
Connection Connection::connect(const std::string& ip, std::uint16_t port) {
    auto socket=makeSocket();
    const auto a=address(ip,port);
    if(::connect(socket.get(),reinterpret_cast<const sockaddr*>(&a),sizeof(a))==SOCKET_ERROR) {
        if(WSAGetLastError()!=WSAEWOULDBLOCK) fail("connect");
        fd_set writable,failed; FD_ZERO(&writable); FD_ZERO(&failed);
        FD_SET(socket.get(),&writable); FD_SET(socket.get(),&failed);
        timeval timeout{3,0};
        const int ready=select(0,nullptr,&writable,&failed,&timeout);
        if(ready==0) fail("connect timeout",WSAETIMEDOUT);
        if(ready<0) fail("select");
        int error=0, len=sizeof(error);
        if(getsockopt(socket.get(),SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&len)) fail("getsockopt");
        if(error) fail("connect",error);
    }
    return Connection(std::move(socket));
}
bool Connection::queue(std::span<const std::uint8_t> message) {
    return message.size()<=maxPacketBytes && append(static_cast<std::uint32_t>(message.size()),message);
}
bool Connection::append(std::uint32_t header,std::span<const std::uint8_t> message) {
    if(!open() ||
       output_.size()-sent_+4+message.size()>4*(maxPacketBytes+4)) return false;
    if(sent_) { output_.erase(output_.begin(),output_.begin()+sent_); sent_=0; }
    for (int shift : {24,16,8,0}) output_.push_back(static_cast<std::uint8_t>(header>>shift));
    output_.insert(output_.end(),message.begin(),message.end());
    return true;
}
bool Connection::control(std::uint32_t header,std::uint32_t nonce) {
    const std::uint8_t bytes[]={static_cast<std::uint8_t>(nonce>>24),static_cast<std::uint8_t>(nonce>>16),
                                static_cast<std::uint8_t>(nonce>>8),static_cast<std::uint8_t>(nonce)};
    return append(header,bytes);
}
std::vector<Packet> Connection::poll() {
    std::vector<Packet> messages;
    if(!open()) return messages;
    const auto now=std::chrono::steady_clock::now();
    if(now-lastProbe_>=std::chrono::seconds(waiting_?5:1) && control(ping,nonce_+1)) {
        ++nonce_; lastProbe_=now; waiting_=true;
    }
    if(sent_<output_.size()) {
        const int count=send(socket_.get(),reinterpret_cast<const char*>(output_.data()+sent_),
                             static_cast<int>(output_.size()-sent_),0);
        if(count>0) { sent_+=count; traffic_.bytesSent+=count; }
        else if(count==0 || WSAGetLastError()!=WSAEWOULDBLOCK) { socket_.close(); return messages; }
        if(sent_==output_.size()) { output_.clear(); sent_=0; }
    }
    std::array<char,8192> scratch;
    for(int reads=0; reads<8; ++reads) {
        const int n=recv(socket_.get(),scratch.data(),static_cast<int>(scratch.size()),0);
        if(n<=0) {
            if(n==0 || WSAGetLastError()!=WSAEWOULDBLOCK) socket_.close();
            break;
        }
        input_.insert(input_.end(),scratch.data(),scratch.data()+n);
        traffic_.bytesReceived+=n;
    }
    std::size_t offset=0;
    while(input_.size()-offset>=4) {
        const auto length=readWord(input_.data()+offset);
        if(length==ping || length==pong) {
            if(input_.size()-offset<8) break;
            const auto token=readWord(input_.data()+offset+4);
            if(length==ping) control(pong,token);
            else if(waiting_ && token==nonce_) {
                waiting_=false;
                traffic_.roundTrip=std::chrono::duration_cast<std::chrono::microseconds>(now-lastProbe_);
            }
            offset+=8;
            continue;
        }
        if(length>maxPacketBytes) { socket_.close(); input_.clear(); return messages; }
        if(input_.size()-offset-4<length) break;
        messages.emplace_back(input_.begin()+offset+4,input_.begin()+offset+4+length);
        offset+=4+length;
    }
    input_.erase(input_.begin(),input_.begin()+offset);
    return messages;
}
}

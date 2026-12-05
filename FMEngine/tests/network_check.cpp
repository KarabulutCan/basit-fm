#include <network/tcp.hpp>
#include <windows.h>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace std::chrono_literals;
using fm::net::Packet;
std::vector<Packet> samples() {
    Packet large(fm::net::maxPacketBytes);
    for(std::size_t i=0;i<large.size();++i) large[i]=static_cast<std::uint8_t>(i*31);
    return {{},std::move(large),{42,0,17}};
}
int peer(std::uint16_t port) {
    auto channel=fm::net::Connection::connect("127.0.0.1",port);
    const auto expected=samples();
    if(channel.queue(Packet(fm::net::maxPacketBytes+1))) return 2;
    for(auto& packet:expected) if(!channel.queue(packet)) return 3;
    std::vector<Packet> replies;
    const auto until=std::chrono::steady_clock::now()+5s;
    while(channel.open() && (replies.size()<expected.size() || !channel.traffic().roundTrip) &&
          std::chrono::steady_clock::now()<until) {
        for(auto& reply:channel.poll()) replies.push_back(std::move(reply));
        std::this_thread::sleep_for(1ms);
    }
    return replies==expected && channel.traffic().roundTrip && channel.traffic().bytesReceived>=fm::net::maxPacketBytes ? 0 : 4;
}
int host() {
    fm::net::Listener listener("127.0.0.1",0);
    wchar_t exe[32768]{};
    if(!GetModuleFileNameW(nullptr,exe,32768)) throw std::runtime_error("Missing test executable");
    auto cmd=L"\""+std::wstring(exe)+L"\" --peer "+std::to_wstring(listener.port());
    STARTUPINFOW startup{}; startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process))
        throw std::runtime_error("Could not start TCP peer");
    CloseHandle(process.hThread);
    std::optional<fm::net::Connection> connection;
    std::vector<Packet> received;
    DWORD status=STILL_ACTIVE;
    const auto until=std::chrono::steady_clock::now()+8s;
    while(status==STILL_ACTIVE && std::chrono::steady_clock::now()<until) {
        if(!connection) connection=listener.accept();
        if(connection) for(auto& packet:connection->poll()) {
            if(!connection->queue(packet)) break;
            received.push_back(std::move(packet));
        }
        std::this_thread::sleep_for(1ms);
        GetExitCodeProcess(process.hProcess,&status);
    }
    if(status==STILL_ACTIVE) { TerminateProcess(process.hProcess,5); WaitForSingleObject(process.hProcess,1000); }
    CloseHandle(process.hProcess);
    if(status || received!=samples()) throw std::runtime_error("Two-process framed TCP round trip failed");
    std::cout<<"Two native processes exchanged empty, 65536-byte and short frames in order\n";
    return 0;
}
}
int wmain(int argc,wchar_t** argv) {
    try { return argc==3 && std::wstring(argv[1])==L"--peer" ? peer(static_cast<std::uint16_t>(std::stoul(argv[2]))) : host(); }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

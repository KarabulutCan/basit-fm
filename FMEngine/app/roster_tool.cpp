#include <player_profile.hpp>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        if (argc != 3) throw std::invalid_argument("Usage: fm_roster template <seed> | validate <file> | upgrade <file>");
        const std::filesystem::path command(argv[1]);
        if (command == "template") {
            const auto arg = std::filesystem::path(argv[2]).string();
            std::uint32_t seed;
            const auto [end, error] = std::from_chars(arg.data(), arg.data() + arg.size(), seed);
            if (error != std::errc{} || end != arg.data()+arg.size()) throw std::invalid_argument("Invalid seed");
            fm::writeRoster(std::cout, fm::generateRoster(seed));
        } else if (command == "validate" || command=="upgrade") {
            std::ifstream in{std::filesystem::path(argv[2])};
            const auto roster=fm::readRoster(in);
            if(command=="upgrade") fm::writeRoster(std::cout,roster);
            else std::cout<<roster.size()<<" players, "<<roster.size()*fm::attributeCount<<" ratings OK\n";
        } else throw std::invalid_argument("Unknown roster command");
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}

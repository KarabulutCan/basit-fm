#include "assets.hpp"
#include <fstream>
#include <stdexcept>
namespace fm::assets {
std::vector<std::uint8_t> readBytes(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open asset: "+path.string());
    const auto size=file.tellg();
    if (size<0) throw std::runtime_error("Cannot measure asset: "+path.string());
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))
        throw std::runtime_error("Cannot read asset: "+path.string());
    return bytes;
}
}

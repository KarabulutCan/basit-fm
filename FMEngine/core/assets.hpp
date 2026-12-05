#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstdint>
#include <utility>

namespace fm::assets {
// A retained handle keeps its resource alive even after removal from the cache.
template<class T> class Cache {
public:
    template<class Loader>
    std::shared_ptr<const T> load(const std::string& key, Loader&& loader) {
        const auto found=entries_.find(key);
        if (found!=entries_.end()) return found->second;
        auto resource=std::make_shared<const T>(std::forward<Loader>(loader)());
        return entries_.emplace(key,std::move(resource)).first->second;
    }
    bool unload(const std::string& key) { return entries_.erase(key)!=0; }
    std::size_t size() const { return entries_.size(); }
private:
    std::unordered_map<std::string,std::shared_ptr<const T>> entries_;
};
std::vector<std::uint8_t> readBytes(const std::filesystem::path& path);
}

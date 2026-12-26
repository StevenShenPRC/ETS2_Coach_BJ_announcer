#pragma once
#include <filesystem>
#include <vector>
#include <cstdint>

namespace coach::voices {
namespace fs = std::filesystem;
bool select(const fs::path& root, const std::string& id);
std::vector<fs::path> list(const fs::path& root, const std::string& id, const std::string& folder);
std::vector<int16_t> decode(const fs::path& path, size_t limit, unsigned& rate);
}

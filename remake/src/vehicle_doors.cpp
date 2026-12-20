#include "vehicle_doors.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string_view>

namespace coach {
namespace {

constexpr std::size_t max_doors_file_bytes = 256 * 1024;

std::string_view trim(std::string_view text) {
    constexpr std::string_view spaces{" \r\t"};
    const auto begin = text.find_first_not_of(spaces);
    return begin == std::string_view::npos
        ? std::string_view{}
        : text.substr(begin, text.find_last_not_of(spaces) - begin + 1);
}

std::string lower_ascii(std::string_view text) {
    std::string result(text);
    for (auto& ch : result) {
        const auto uch = static_cast<unsigned char>(ch);
        if (uch >= 'A' && uch <= 'Z') {
            ch = static_cast<char>(uch - 'A' + 'a');
        }
    }
    return result;
}

// 支持 '*' 通配符（匹配任意长度字节序列），大小写已在加载/查询前规范化。
bool wildcard_match(std::string_view pattern, std::string_view text) {
    std::size_t p = 0;
    std::size_t t = 0;
    std::size_t star = std::string_view::npos;
    std::size_t mark = 0;
    while (t < text.size()) {
        if (p < pattern.size() && pattern[p] == text[t]) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            mark = t;
        } else if (star != std::string_view::npos) {
            p = star + 1;
            t = ++mark;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

} // namespace

VehicleDoors::VehicleDoors(std::filesystem::path directory) {
    if (!directory.empty()) {
        file_ = std::move(directory) / "vehicle-doors.tsv";
        reload();
    }
}

void VehicleDoors::reload() {
    rules_.clear();
    if (file_.empty()) {
        return;
    }
    std::error_code error;
    if (!std::filesystem::is_regular_file(file_, error)) {
        return;
    }
    const auto size = std::filesystem::file_size(file_, error);
    if (error || size > max_doors_file_bytes) {
        return;
    }
    std::ifstream input(file_, std::ios::binary);
    if (!input) {
        return;
    }
    std::string bytes(size, '\0');
    if (size && !input.read(bytes.data(), static_cast<std::streamsize>(size))) {
        return;
    }
    if (bytes.starts_with("\xef\xbb\xbf")) {
        bytes.erase(0, 3);
    }
    std::istringstream lines(std::move(bytes));
    for (std::string line; std::getline(lines, line);) {
        const auto view = trim(std::string_view(line).substr(0, line.find_first_of("#;")));
        if (view.empty()) {
            continue;
        }
        auto sep = view.find('\t');
        if (sep == std::string_view::npos) {
            sep = view.find_last_of(' ');
        }
        if (sep == std::string_view::npos) {
            continue;
        }
        const auto pattern = lower_ascii(trim(view.substr(0, sep)));
        const auto doors_text = trim(view.substr(sep + 1));
        if (pattern.empty() || doors_text.size() != 1) {
            continue;
        }
        const char digit = doors_text[0];
        if (digit != '2' && digit != '3' && digit != '4') {
            continue;
        }
        rules_.push_back({std::move(pattern), static_cast<std::uint32_t>(digit - '0')});
    }
}

std::uint32_t VehicleDoors::match(const VehicleInfo& info) const {
    if (rules_.empty()) {
        return 2;
    }
    std::vector<std::string> candidates;
    const auto push = [&](std::string value) {
        value = lower_ascii(trim(value));
        if (!value.empty()) {
            candidates.push_back(std::move(value));
        }
    };
    if (!info.brand_id.empty() && !info.id.empty()) {
        push(info.brand_id + "." + info.id);
    }
    push(info.id);
    push(info.brand_id);
    if (!info.brand.empty() && !info.name.empty()) {
        push(info.brand + " " + info.name);
    }
    push(info.name);
    push(info.brand);

    if (candidates.empty()) {
        return 2;
    }
    for (const auto& rule : rules_) {
        for (const auto& candidate : candidates) {
            if (wildcard_match(rule.pattern, candidate)) {
                return rule.doors;
            }
        }
    }
    return 2;
}

} // namespace coach

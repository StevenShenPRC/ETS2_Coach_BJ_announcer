#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace coach {

struct VehicleInfo {
    std::string brand_id;
    std::string brand;
    std::string id;
    std::string name;
};

struct DoorRule {
    std::string pattern;
    std::uint32_t doors{2};
};

// 从 vehicle-doors.tsv 读取车型与车门数量映射，并根据 SDK 车型信息自动匹配 2/3/4 门规则。
class VehicleDoors {
public:
    explicit VehicleDoors(std::filesystem::path directory = {});

    void reload();
    std::uint32_t match(const VehicleInfo& info) const;
    std::size_t rule_count() const { return rules_.size(); }

private:
    std::filesystem::path file_;
    std::vector<DoorRule> rules_;
};

} // namespace coach

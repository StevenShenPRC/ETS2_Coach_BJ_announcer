#include "vehicle_doors.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

void check(bool ok, const char* msg) {
    if (!ok) {
        throw std::runtime_error(msg);
    }
}

} // namespace

int main() {
    const auto dir = std::filesystem::temp_directory_path() / "coach-vehicle-doors-test";
    std::filesystem::create_directories(dir);
    {
        std::ofstream out(dir / "vehicle-doors.tsv", std::ios::binary | std::ios::trunc);
        out << "# 测试车门配置清单\n"
            << "*capacity*\t4\n"
            << "*citaro*\t3\n"
            << "*tourismo*\t2\n";
    }

    coach::VehicleDoors table(dir);
    check(table.rule_count() == 3, "expected 3 door rules");

    // 精确/子串匹配及 4 门优先生效（CapaCity 不会错误落入后面规则）
    check(table.match({"mercedes", "Mercedes-Benz", "mb.capacity_l", "CapaCity L"}) == 4, "4-door rule failed");
    check(table.match({"mercedes", "Mercedes-Benz", "citaro_c2", "Citaro"}) == 3, "3-door rule failed");
    check(table.match({"mercedes", "Mercedes-Benz", "tourismo_16", "Tourismo"}) == 2, "2-door rule failed");
    check(table.match({"unknown", "Custom", "bus_x", "Unknown Bus"}) == 2, "default 2-door fallback failed");

    std::filesystem::remove_all(dir);
    std::cout << "PASS: vehicle-doors.tsv matching verified.\n";
    return 0;
}

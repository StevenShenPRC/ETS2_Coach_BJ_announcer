#include "rencloud.hpp"
#include <string>

int main() {
    const auto name = std::string("Local\\BeijingBusTest") + std::to_string(GetCurrentProcessId());
    RenCloud reader(name.c_str());
    if (reader.sample()) return 1;
    auto h = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                SCS_PLUGIN_MMF_SIZE, name.c_str());
    if (!h || GetLastError() == ERROR_ALREADY_EXISTS) return 2;
    auto m = static_cast<scsTelemetryMap_t*>(MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, 0));
    if (!m) return 3;
    m->sdkActive = true;
    m->renderTime = 1;
    m->scs_values.telemetry_plugin_revision = PLUGIN_REVID + 1;
    if (reader.sample()) return 4;
    m->scs_values.telemetry_plugin_revision = PLUGIN_REVID;
    m->truck_f.speed = 7;
    auto sample = reader.sample();
    if (!sample || sample->truck_f.speed != 7 || reader.sample()) return 5;
    m->renderTime++;
    m->paused = true;
    if (reader.sample()) return 6;
    m->paused = false;
    if (!reader.sample()) return 7;
    UnmapViewOfFile(m);
    CloseHandle(h);
}

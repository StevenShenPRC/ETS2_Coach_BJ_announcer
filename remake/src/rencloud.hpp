#pragma once
#define NOMINMAX
#include <windows.h>
#include "scs-telemetry-common.hpp"

class RenCloud {
    const scsTelemetryMap_t* view{};
    unsigned long long previous{};
    LPCTSTR name;
public:
    explicit RenCloud(LPCTSTR mapping = SCS_PLUGIN_MMF_NAME) : name(mapping) {}
    RenCloud(const RenCloud&) = delete;
    RenCloud& operator=(const RenCloud&) = delete;
    ~RenCloud() { if (view) UnmapViewOfFile(view); }

    // Same-process frame_end callback. Fall back to native channels on stale data.
    const scsTelemetryMap_t* sample() noexcept {
        if (!view) {
            auto handle = OpenFileMapping(FILE_MAP_READ, FALSE, name);
            if (!handle) return nullptr;
            view = static_cast<const scsTelemetryMap_t*>(
                MapViewOfFile(handle, FILE_MAP_READ, 0, 0, sizeof(scsTelemetryMap_t)));
            CloseHandle(handle);
        }
        if (!view || !view->sdkActive || view->paused ||
            view->scs_values.telemetry_plugin_revision != PLUGIN_REVID ||
            view->renderTime == previous) return nullptr;
        previous = view->renderTime;
        return view;
    }
};

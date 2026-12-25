#pragma once

#include "route.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <optional>
#include <string_view>
#include <vector>

namespace coach {

enum class ClipKind { generic, named, assembled, multilingual };

struct Clip {
    std::vector<std::int16_t> samples;
    ClipKind kind{ClipKind::generic};
    bool terminal_fallback{};
    bool muted{};
};

struct BroadcastRequest {
    std::string_view voice_pack{"xiaolijun"};
    std::string_view language{"all"};
    Action action{Action::welcome};
    std::string station;
    std::string next_station;
    std::string terminal_station;
    std::string route_number;
    std::uint32_t doors{2};
    std::filesystem::path slogan_path;
    int volume{65};
    bool terminal_before_arrival{};
    std::string origin_station;
    bool last_leg{};
    std::string ticket_mode{"auto"};
    bool suffix_line{false}, suffix_tourist{false}, suffix_viewpoint{false};
    bool tourist_job{};
    std::string viewpoint_id{};
    // An empty JSON preset uses the bundled default. No value means a legacy caller.
    std::optional<std::string_view> preset{};
};

Clip load_clip(const std::filesystem::path& directory, Action action,
               const std::string& station, int volume, bool terminal_before_arrival = false);

// 保持完整渲染到单一缓冲，确保停止与排队语义的原子性。
Clip load_broadcast(const std::filesystem::path& audio_root, std::string_view language,
                    Action action, const std::string& station, int volume,
                    bool terminal_before_arrival = false);

Clip load_broadcast(const std::filesystem::path& audio_root, const BroadcastRequest& request);

} // namespace coach

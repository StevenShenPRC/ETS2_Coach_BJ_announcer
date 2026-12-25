#pragma once

#include "panel_snapshot.hpp"

#include <array>
#include <filesystem>
#include <string>
#include <memory>
#include <optional>
#include <string_view>

namespace coach {

struct Chord {
    unsigned char key{};
    unsigned char modifiers{};
    bool operator==(const Chord&) const = default;
};

struct Settings {
    int volume{65};
    int approach_metres{1000};
    bool auto_next{true};
    bool auto_finish{true};
    std::array<Chord, 4> keys{{{0x61, 0}, {0x62, 0}, {0x63, 0}, {0x65, 0}}};
    std::string voice_pack{"xiaolijun"};
    std::string route_number;
    std::string ticket_mode{"auto"};
    bool suffix_line{false}, suffix_tourist{false}, suffix_viewpoint{false};
    std::string door_mode{"auto"};
    std::string slogan_mode{"alternate"};
    unsigned invalid_entries{};
    int revision{};
    std::string preset;
};

std::string chord_label(Chord chord);

// The store spans the DLL session. Each connection gets an independent draft.
struct ConfigSession {
    bool ready{};
    std::string draft;
};

class SettingsStore {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit SettingsStore(const std::filesystem::path& directory);
    ~SettingsStore();
    Settings snapshot() const;
    std::optional<Settings> changes_since(int revision) const;
    panel::Result update(const panel::Command& command);
    std::string request(ConfigSession& session, std::string_view message);
    bool writable() const;
};
} // namespace coach

#include "settings.hpp"
#include "config_json.hpp"
#include <mutex>
#include <climits>
#include "route.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#include <sys/file.h>
#include <fcntl.h>
#endif

namespace coach {
namespace {
constexpr std::size_t max_settings_bytes = 8192;
std::string_view trim(std::string_view text) {
    constexpr std::string_view spaces{" \r\t"};
    const auto begin = text.find_first_not_of(spaces);
    return begin == std::string_view::npos ? std::string_view{} :
        text.substr(begin, text.find_last_not_of(spaces) - begin + 1);
}

std::string upper(std::string_view text) {
    std::string result(text);
    for (auto& ch : result) {
        if (ch >= 'a' && ch <= 'z') {
            ch -= 'a' - 'A';
        }
    }
    return result;
}

std::optional<int> number(std::string_view text) {
    int value{};
    if (text.empty()) {
        return std::nullopt;
    }
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec == std::errc{} && end == text.data() + text.size()) {
        return value;
    }
    return std::nullopt;
}

unsigned char key_code(std::string_view token) {
    if (token.size() == 1 && ((token[0] >= 'A' && token[0] <= 'Z')
                              || (token[0] >= '0' && token[0] <= '9'))) {
        return static_cast<unsigned char>(token[0]);
    }
    if (token.starts_with("F")) {
        if (const auto code = number(token.substr(1)); code && *code >= 1 && *code <= 24) {
            return static_cast<unsigned char>(0x70 + *code - 1);
        }
    }
    if (token.size() == 4 && token.starts_with("NUM") && token[3] >= '0' && token[3] <= '9') {
        return static_cast<unsigned char>(0x60 + token[3] - '0');
    }
    if (token == "END") return 0x23;
    if (token == "HOME") return 0x24;
    if (token == "INSERT") return 0x2d;
    if (token == "PAGEUP") return 0x21;
    if (token == "PAGEDOWN") return 0x22;
    return 0;
}

bool contains_any(std::string_view value, const auto& choices) {
    for (const auto* choice : choices) {
        if (value == choice) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> clean_route_number(std::string_view text) {
    const auto trimmed = trim(text);
    if (trimmed.size() > 63) {
        return std::nullopt;
    }
    for (const unsigned char ch : trimmed) {
        if (ch < 0x20 || ch == 0x7f || ch == ';' || ch == '#') {
            return std::nullopt;
        }
    }
    return std::string(trimmed);
}

std::optional<Chord> parse_chord(std::string_view text) {
    Chord chord{};
    if (upper(trim(text)) == "OFF") {
        return chord;
    }
    for (;;) {
        const auto plus = text.find('+');
        const auto token = upper(trim(text.substr(0, plus)));
        if (plus == std::string_view::npos) {
            chord.key = key_code(token);
            return chord.key ? std::optional<Chord>(chord) : std::nullopt;
        }
        const unsigned char modifier = token == "CTRL" ? 1 : token == "SHIFT" ? 2 : token == "ALT" ? 4 : 0;
        if (modifier == 0 || (chord.modifiers & modifier)) {
            return std::nullopt;
        }
        chord.modifiers |= modifier;
        text.remove_prefix(plus + 1);
    }
}

} // namespace

static Settings parse_ini(std::string bytes, wire::Object* extra = nullptr) {
    Settings settings;
    static constexpr const char* legacy_fields[] = {
        "VOICE_PACK", "ROUTE_NUMBER", "TICKET_MODE", "SUFFIX_LINE", "SUFFIX_TOURIST",
        "SUFFIX_VIEWPOINT", "DOOR_MODE", "SLOGAN_MODE", "VOLUME", "AUTO_NEXT",
        "AUTO_FINISH", "AUTO_APPROACH_M", "WELCOME", "NEXT", "APPROACHING", "FINISH"
    };
    std::istringstream lines(std::move(bytes));
    for (std::string line; std::getline(lines, line);) {
        const auto view = trim(std::string_view(line).substr(0, line.find_first_of(";#")));
        if (view.empty()) {
            continue;
        }
        const auto split = view.find('=');
        if (split != std::string_view::npos) {
            const auto field = upper(trim(view.substr(0, split)));
            const auto value = trim(view.substr(split + 1));
            if (extra && !field.empty() && !contains_any(field, legacy_fields)) {
                (*extra)[std::string(trim(view.substr(0, split)))] = wire::quote(value);
                continue;
            }
            if (field == "VOICE_PACK") {
                if (value == "original") {
                    settings.voice_pack = "xiaolijun";
                    continue;
                }
                if (contains_any(value, panel::voice_packs)) {
                    settings.voice_pack = value;
                    continue;
                }
            }
            if (field == "ROUTE_NUMBER") {
                if (const auto route = clean_route_number(value)) {
                    settings.route_number = *route;
                    continue;
                }
            }
            if (field == "TICKET_MODE" && (value == "auto" || value == "normal" || value == "semi")) {
                settings.ticket_mode = value;
                continue;
            }
            if (value == "on" || value == "off") {
                if (field == "SUFFIX_LINE") { settings.suffix_line = value == "on"; continue; }
                if (field == "SUFFIX_TOURIST") { settings.suffix_tourist = value == "on"; continue; }
                if (field == "SUFFIX_VIEWPOINT") { settings.suffix_viewpoint = value == "on"; continue; }
            }
            if (field == "DOOR_MODE" && contains_any(value, panel::door_modes)) {
                settings.door_mode = value;
                continue;
            }
            if (field == "SLOGAN_MODE" && contains_any(value, panel::slogan_modes)) {
                settings.slogan_mode = value;
                continue;
            }
            if (field == "VOLUME") {
                if (const auto volume = number(value); volume && *volume >= 0 && *volume <= 100) {
                    settings.volume = *volume;
                    continue;
                }
            }
            if (field == "AUTO_NEXT" || field == "AUTO_FINISH") {
                if (value == "on" || value == "off") {
                    (field == "AUTO_NEXT" ? settings.auto_next : settings.auto_finish) = value == "on";
                    continue;
                }
            }
            if (field == "AUTO_APPROACH_M") {
                if (const auto metres = number(value);
                    metres && (*metres == 0 || (*metres >= 300 && *metres <= 25000))) {
                    settings.approach_metres = *metres;
                    continue;
                }
            }
            bool parsed = false;
            for (std::size_t i = 0; i < settings.keys.size(); ++i) {
                if (field == upper(action_names[i])) {
                    if (const auto chord = parse_chord(value)) {
                        settings.keys[i] = *chord;
                        parsed = true;
                    }
                    break;
                }
            }
            if (parsed) continue;
        }
        settings.invalid_entries++;
    }
    const auto requested = settings.keys;
    for (std::size_t i = 0; i < settings.keys.size(); ++i) {
        if (requested[i].key && std::ranges::count(requested, requested[i]) > 1) {
            settings.keys[i] = {};
            settings.invalid_entries++;
        }
    }
    return settings;
}

std::string chord_label(Chord chord) {
    if (!chord.key) return "Off";
    std::string label;
    if (chord.modifiers & 1) label += "Ctrl+";
    if (chord.modifiers & 2) label += "Shift+";
    if (chord.modifiers & 4) label += "Alt+";
    if (chord.key >= 0x60 && chord.key <= 0x69) return label + "Num" + std::to_string(chord.key - 0x60);
    if (chord.key >= 0x70 && chord.key <= 0x87) return label + "F" + std::to_string(chord.key - 0x6f);
    switch (chord.key) {
        case 0x21: return label + "PageUp";
        case 0x22: return label + "PageDown";
        case 0x23: return label + "End";
        case 0x24: return label + "Home";
        case 0x2d: return label + "Insert";
        default: return label + static_cast<char>(chord.key);
    }
}

namespace {
struct Change {
    std::string_view field;
    std::string value;
};

bool atomic_save(const std::filesystem::path& directory, const std::string& clean) {
    const auto path = directory / "settings.json";
    std::error_code error;
    static std::atomic<unsigned> next_write{};
#ifdef _WIN32
    const auto pid = GetCurrentProcessId();
#else
    const auto pid = getpid();
#endif
    const auto temporary = directory / ("settings.json.coach-tmp-" + std::to_string(pid)
        + "-" + std::to_string(++next_write));
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out.write(clean.data(), static_cast<std::streamsize>(clean.size()));
    out.close();
    if (out) {
#ifdef _WIN32
        if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
#else
        std::filesystem::rename(temporary, path, error);
        if (!error) return true;
#endif
    }
    std::filesystem::remove(temporary, error);
    return false;
}
} // namespace

using wire::Object;
using wire::Reader;
using wire::require;
using wire::quote;
constexpr std::size_t config_limit = 900 * 1024;
constexpr std::size_t preset_limit = 262144;

namespace {
std::optional<std::string> read_file(const std::filesystem::path& path, std::size_t limit) {
    if (!std::filesystem::exists(path)) return {};
    require(std::filesystem::file_size(path) <= limit);
    std::ifstream input(path, std::ios::binary);
    require(input.is_open());
    std::string bytes(limit+1, '\0');
    input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    bytes.resize(static_cast<std::size_t>(input.gcount()));
    require(!input.bad() && bytes.size() <= limit);
    if (bytes.starts_with("\xef\xbb\xbf")) bytes.erase(0, 3);
    return bytes;
}

Object fields_for(const Settings& s) {
    auto boolean = [](bool v) { return v ? "true" : "false"; };
    Object fields{
        {"schema", "2"}, {"revision", std::to_string(s.revision)}, {"preset", quote(s.preset)},
        {"volume", std::to_string(s.volume)}, {"auto_approach_m", std::to_string(s.approach_metres)},
        {"voice_pack", quote(s.voice_pack)}, {"route_number", quote(s.route_number)},
        {"door_mode", quote(s.door_mode)}, {"ticket_mode", quote(s.ticket_mode)},
        {"slogan_mode", quote(s.slogan_mode)}, {"auto_next", boolean(s.auto_next)},
        {"auto_finish", boolean(s.auto_finish)}, {"suffix_line", boolean(s.suffix_line)},
        {"suffix_tourist", boolean(s.suffix_tourist)}, {"suffix_viewpoint", boolean(s.suffix_viewpoint)}
    };
    for (std::size_t i=0; i<s.keys.size(); ++i) fields[action_names[i]] = quote(chord_label(s.keys[i]));
    return fields;
}

std::size_t utf16_length(std::string_view s) {
    std::size_t n{};
    for (unsigned char c : s) {
        if ((c & 0xc0) != 0x80) ++n;
        if (c >= 0xf0) ++n;
    }
    return n;
}

void validate_preset(const std::string& preset) {
    if (preset.empty()) return;
    require(preset.size() <= preset_limit);
    std::istringstream lines(preset);
    std::string line;
    require(std::getline(lines, line) && (line == "BJ-1" || line == "BJ-1\r"));
    for (const auto key : action_names) {
        const auto prefix = std::string(key) + "=";
        require(std::getline(lines, line) && line.starts_with(prefix));
        std::istringstream tokens(line.substr(prefix.size()));
        for (std::string token; tokens >> token;) {
            const auto colon = token.find(':');
            require(colon != std::string::npos);
            const auto gap = number(std::string_view(token).substr(0, colon));
            require(gap && *gap >= 0 && *gap <= 60000);
            auto id = std::string_view(token).substr(colon+1);
            if (id.starts_with('@')) id.remove_prefix(1);
            require(!id.empty() && id.front() != '/' && id.back() != '/' && id.find("//") == id.npos &&
                id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/") == id.npos);
        }
    }
    while (std::getline(lines, line)) require(line.empty() || line == "\r");
}

Settings decode(const Object& data) {
    require(data.at("schema") == "2");
    const int revision = number(data.at("revision")).value_or(0);
    require(revision >= 1);
    const auto preset = Reader(data.at("preset")).text();
    validate_preset(preset);
    if (data.contains("metadata")) {
        for (const auto& [key, value] : Reader(data.at("metadata")).parse())
            require(utf16_length(key) <= 512 && utf16_length(Reader(value).text()) <= 1024);
    }
    // Reuse the legacy parser for value ranges, enums and key conflicts.
    std::string lines;
    for (const auto& [key, example] : fields_for(Settings{})) {
        if (key == "schema" || key == "revision" || key == "preset") continue;
        const auto& raw = data.at(key);
        std::string value;
        if (example.front() == '"') {
            value = Reader(raw).text();
            require(value.find_first_of(";\r\n#") == std::string::npos && trim(value) == value);
        } else if (example == "true" || example == "false") {
            require(raw == "true" || raw == "false");
            value = raw == "true" ? "on" : "off";
        } else {
            require(number(raw).has_value());
            value = raw;
        }
        lines += key + "=" + value + "\n";
    }
    require(Reader(data.at("voice_pack")).text() != "original");
    auto result = parse_ini(std::move(lines));
    require(!result.invalid_entries);
    result.revision = revision;
    result.preset = preset;
    return result;
}

void backup(const std::filesystem::path& source) {
    auto destination = source;
    destination += ".bak";
    if (!std::filesystem::exists(destination)) std::filesystem::copy_file(source, destination);
}

class FileLock {
#ifdef _WIN32
    HANDLE file = INVALID_HANDLE_VALUE;
#else
    int fd = -1;
#endif
public:
    explicit FileLock(const std::filesystem::path& path) {
#ifdef _WIN32
        // An offline save may already have the lock as the game starts.
        for (int i=0; i<40; ++i) {
            file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file != INVALID_HANDLE_VALUE || GetLastError() != ERROR_SHARING_VIOLATION) break;
            Sleep(25);
        }
#else
        fd = open(path.c_str(), O_RDWR | O_CREAT, 0600);
        if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB)) { close(fd); fd = -1; }
#endif
    }
    bool held() const {
#ifdef _WIN32
        return file != INVALID_HANDLE_VALUE;
#else
        return fd >= 0;
#endif
    }
    ~FileLock() {
#ifdef _WIN32
        if (held()) CloseHandle(file);
#else
        if (held()) close(fd);
#endif
    }
};
} // namespace

struct SettingsStore::Impl {
    std::filesystem::path directory;
    FileLock lock;
    mutable std::mutex guard;
    Object data;
    Settings current;
    bool valid{};

    explicit Impl(const std::filesystem::path& dir) : directory(dir), lock(dir / "settings.lock") {
        try {
            const auto existing = read_file(dir / "settings.json", config_limit);
            if (existing) {
                data = Reader(*existing).parse();
                current = decode(data);
                valid = lock.held();
            } else {
                const auto ini = dir / "settings.ini";
                const auto active = dir / "audio" / "active.bjp";
                const auto legacy = read_file(ini, max_settings_bytes);
                const auto preset = read_file(active, preset_limit);
                Object extra;
                if (legacy) {
                    current = parse_ini(*legacy, &extra);
                    require(!current.invalid_entries);
                }
                if (preset) {
                    validate_preset(*preset);
                    current.preset = *preset;
                }
                current.revision = 1;
                data = fields_for(current);
                if (!extra.empty()) data["legacy"] = wire::encode(extra);
                const auto encoded = wire::encode(data);
                require(encoded.size() <= config_limit);
                decode(Reader(encoded).parse());
                if (lock.held()) {
                    if (legacy) backup(ini);
                    if (preset) backup(active);
                    valid = atomic_save(dir, encoded);
                }
            }
            if (!valid) ++current.invalid_entries;
        } catch (const std::exception&) {
            // Invalid or unreadable JSON is never replaced by migration or reset.
            ++current.invalid_entries;
            valid = false;
        }
    }

    panel::Result commit(Object fields) {
        if (!valid || current.revision >= INT_MAX) return panel::Result::write_failed;
        fields["revision"] = std::to_string(current.revision+1);
        const auto encoded = wire::encode(fields);
        if (encoded.size() > config_limit) return panel::Result::invalid;
        auto next = decode(Reader(encoded).parse());
        if (!atomic_save(directory, encoded)) return panel::Result::write_failed;
        current = std::move(next);
        data = std::move(fields);
        return panel::Result::applied;
    }
};

SettingsStore::SettingsStore(const std::filesystem::path& directory) : impl(std::make_unique<Impl>(directory)) {}
SettingsStore::~SettingsStore() = default;
bool SettingsStore::writable() const { return impl->valid; }

Settings SettingsStore::snapshot() const {
    std::lock_guard guard(impl->guard);
    return impl->current;
}

std::optional<Settings> SettingsStore::changes_since(int revision) const {
    std::unique_lock guard(impl->guard, std::try_to_lock);
    if (!guard || revision == impl->current.revision) return std::nullopt;
    return impl->current;
}

std::string SettingsStore::request(ConfigSession& session, std::string_view message) {
    std::lock_guard guard(impl->guard);
    const auto respond = [&](std::string_view error, const Object& data, bool changed = false) {
        Object response{{"protocol", "1"}, {"ok", error.empty() ? "true" : "false"},
                        {"config", wire::encode(data)}};
        if (!error.empty()) response["error"] = quote(error);
        if (changed) response["event"] = quote("config.changed");
        return wire::encode(response);
    };
    auto& data = impl->data;
    if (!impl->valid) return respond("write_failed", {});
    try {
        const auto request = Reader(message).parse();
        const auto op = Reader(request.at("op")).text();
        if (op == "hello") {
            session = {};
            session.ready = request.contains("protocol") && request.at("protocol") == "1";
            return respond(session.ready ? "" : "protocol", data);
        }
        if (!session.ready) return respond("protocol", data);
        if (op == "config.get")
            return respond("", data, request.contains("revision") && request.at("revision") != data.at("revision"));
        if (request.at("revision") != data.at("revision")) {
            session.draft.clear();
            return respond("conflict", data);
        }
        if (op == "config.patch") {
            session.draft.clear();
            auto next = data;
            for (const auto& [key, val] : Reader(request.at("patch")).parse()) {
                require(key != "schema" && key != "revision");
                next[key] = val;
            }
            decode(next);
            auto encoded = wire::encode(next);
            require(encoded.size() <= config_limit);
            session.draft = std::move(encoded);
            return respond("", next);
        }
        if (op == "config.save" && !session.draft.empty()) {
            auto next = Reader(session.draft).parse();
            if (next.at("revision") != data.at("revision")) {
                session.draft.clear();
                return respond("conflict", data);
            }
            const auto result = impl->commit(std::move(next));
            if (result == panel::Result::applied) session.draft.clear();
            return respond(result == panel::Result::applied ? "" :
                result == panel::Result::invalid ? "invalid" : "write_failed", data, result == panel::Result::applied);
        }
    } catch (const std::exception&) { session.draft.clear(); }
    return respond("invalid", data);
}

panel::Result SettingsStore::update(const panel::Command& command) {
    std::lock_guard guard(impl->guard);
    const auto& settings = impl->current;
    using panel::Operation;
    using panel::Result;
    std::vector<Change> changes;
    const auto value = command.value;
    switch (command.operation) {
        case Operation::volume:
            if (value > 100) return Result::invalid;
            changes.push_back({"volume", std::to_string(value)});
            break;
        case Operation::auto_next:
        case Operation::auto_finish:
            if (value > 1) return Result::invalid;
            changes.push_back({command.operation == Operation::auto_next ? "auto_next" : "auto_finish",
                               value ? "on" : "off"});
            break;
        case Operation::approach:
            if (value && (value < 300 || value > 25000)) return Result::invalid;
            changes.push_back({"auto_approach_m", std::to_string(value)});
            break;
        case Operation::binding: {
            if (value >= settings.keys.size()) return Result::invalid;
            const auto chord = parse_chord(command.text);
            if (!chord) return Result::invalid;
            const auto& current = settings;
            for (std::size_t i = 0; i < current.keys.size(); ++i) {
                if (i != value && chord->key && current.keys[i] == *chord) return Result::invalid;
            }
            changes.push_back({action_names[value], chord_label(*chord)});
            break;
        }
        case Operation::voice_pack:
            if (value >= std::size(panel::voice_packs)) return Result::invalid;
            changes.push_back({"voice_pack", panel::voice_packs[value]});
            break;
        case Operation::route_number: {
            const auto route = clean_route_number(command.text);
            if (!route) return Result::invalid;
            changes.push_back({"route_number", *route});
            break;
        }
        case Operation::door_mode:
            if (value >= std::size(panel::door_modes)) return Result::invalid;
            changes.push_back({"door_mode", panel::door_modes[value]});
            break;
        case Operation::slogan_mode:
            if (value >= std::size(panel::slogan_modes)) return Result::invalid;
            changes.push_back({"slogan_mode", panel::slogan_modes[value]});
            break;
        case Operation::ticket_mode:
            if (value >= std::size(panel::ticket_modes)) return Result::invalid;
            changes.push_back({"ticket_mode", panel::ticket_modes[value]});
            break;
        case Operation::suffix_line:
            if (value > 1) return Result::invalid;
            changes.push_back({"suffix_line", value ? "on" : "off"});
            break;
        case Operation::suffix_tourist:
            if (value > 1) return Result::invalid;
            changes.push_back({"suffix_tourist", value ? "on" : "off"});
            break;
        case Operation::suffix_viewpoint:
            if (value > 1) return Result::invalid;
            changes.push_back({"suffix_viewpoint", value ? "on" : "off"});
            break;
        case Operation::reset: {
            const Settings defaults;
            changes = {{"volume", std::to_string(defaults.volume)},
                       {"auto_next", defaults.auto_next ? "on" : "off"},
                       {"auto_finish", defaults.auto_finish ? "on" : "off"},
                       {"auto_approach_m", std::to_string(defaults.approach_metres)},
                       {"voice_pack", defaults.voice_pack}, {"route_number", defaults.route_number},
                       {"door_mode", defaults.door_mode}, {"ticket_mode", defaults.ticket_mode},
                       {"suffix_line", defaults.suffix_line ? "on" : "off"},
                       {"suffix_tourist", defaults.suffix_tourist ? "on" : "off"},
                       {"suffix_viewpoint", defaults.suffix_viewpoint ? "on" : "off"},
                       {"slogan_mode", defaults.slogan_mode}};
            for (std::size_t i = 0; i < defaults.keys.size(); ++i) {
                changes.push_back({action_names[i], chord_label(defaults.keys[i])});
            }
            break;
        }
        default: return Result::invalid;
    }
    try {
        auto next = impl->data;
        for (const auto& [key, v] : changes) {
            const bool flag = key == "auto_next" || key == "auto_finish" || key.starts_with("suffix_");
            next[std::string(key)] = key == "volume" || key == "auto_approach_m" ? v :
                flag ? (v == "on" ? "true" : "false") : wire::quote(v);
        }
        return impl->commit(std::move(next));
    } catch (const std::exception&) { return Result::invalid; }
}

} // namespace coach

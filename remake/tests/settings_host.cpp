#include "settings.hpp"
#include "config_json.hpp"
#include "config_pipe.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace coach;
using namespace coach::wire;

namespace {
void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
std::string read(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
struct Fixture {
    fs::path dir = fs::temp_directory_path() /
        ("bj-settings-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() {
        check(fs::create_directory(dir), "temp directory already exists");
        fs::create_directory(dir / "audio");
    }
    ~Fixture() { std::error_code ec; fs::remove_all(dir, ec); }
};

#ifdef _WIN32
void pipe_test(SettingsStore& store) {
    auto pipe = std::make_unique<ConfigPipe>(store);
    if (!pipe->running()) throw std::runtime_error("failed to create pipe " + std::to_string(GetLastError()));
    const auto name = L"\\\\.\\pipe\\BeijingBus-Settings-" + std::to_wstring(GetCurrentProcessId());
    auto connect = [&] {
        DWORD error{};
        for (int attempt = 0; attempt < 100; ++attempt) {
            auto client = CreateFileW(name.c_str(), GENERIC_READ|GENERIC_WRITE, 0, nullptr,
                                      OPEN_EXISTING, 0, nullptr);
            if (client != INVALID_HANDLE_VALUE) return client;
            error = GetLastError();
            if (error != ERROR_PIPE_BUSY && error != ERROR_FILE_NOT_FOUND) break;
            Sleep(20);
        }
        throw std::runtime_error("pipe open failed " + std::to_string(error));
    };
    auto client = connect();
    DWORD count{};
    for (std::string request : {R"({"op":"hello","protocol":1})", R"({"op":"config.get"})"}) {
        DWORD size = static_cast<DWORD>(request.size());
        check(WriteFile(client, &size, 4, &count, nullptr) && count == 4, "header write");
        check(WriteFile(client, request.data(), size, &count, nullptr) && count == size, "body write");
        check(ReadFile(client, &size, 4, &count, nullptr) && count == 4 && size <= 1048576, "header read");
        std::string response(size, '\0');
        check(ReadFile(client, response.data(), size, &count, nullptr) && count == size, "body read");
        check(Reader(response).parse().at("ok") == "true", "handshake/get rejected");
    }
    DWORD bad = 1048577;
    check(WriteFile(client, &bad, 4, &count, nullptr) != FALSE, "large header write");
    check(!ReadFile(client, &bad, 4, &count, nullptr), "large frame not disconnected");
    CloseHandle(client);
    client = connect();
    check(WriteFile(client, &bad, 1, &count, nullptr) != FALSE, "partial header write");
    pipe.reset(); // Must cancel a stalled client during DLL shutdown.
    CloseHandle(client);
}
#endif
} // namespace

int main(int argc, char** argv) try {
    if (argc == 3 && std::string_view(argv[1]) == "--serve") {
        SettingsStore store{fs::path(argv[2])};
        check(store.writable(), "failed to acquire config");
        ConfigPipe pipe(store);
        check(pipe.running(), "failed to start pipe");
        std::cout << "ready" << std::endl;
        std::string line;
        std::getline(std::cin, line);
        return 0;
    }
    Fixture f;
    const auto ini = f.dir / "settings.ini";
    const auto preset = f.dir / "audio" / "active.bjp";
    const auto path = f.dir / "settings.json";
    std::ofstream(ini) << "volume=500\n";
    check(!SettingsStore(f.dir).writable() && !fs::exists(path), "invalid legacy data replaced");
    std::ofstream(ini) << "volume=48\nauto_next=off\nvoice_pack=original\nfuture=保留\n";
    std::ofstream(preset, std::ios::binary) << "BJ-1\nwelcome=\nnext=0:@next\napproaching=\nfinish=\n";
    {
        SettingsStore store(f.dir);
        const auto config = store.snapshot();
        check(store.writable() && config.volume == 48 && !config.auto_next && config.preset == read(preset),
              "legacy migration failed");
        check(read(ini) == read(f.dir / "settings.ini.bak") && read(preset) == read(f.dir / "audio" / "active.bjp.bak"),
              "missing backups");
        check(!SettingsStore(f.dir).writable(), "second writer accepted");
        ConfigSession session;
        auto query = [&](std::string_view message) {
            return Reader(store.request(session, message)).parse();
        };
        check(query(R"({"op":"hello","protocol":2})").at("error") == quote("protocol"), "protocol mismatch");
        check(query(R"({"op":"hello","protocol":1})").at("ok") == "true", "hello");
        check(query(R"({"op":"config.patch","revision":1,"patch":{"volume":101}})").at("ok") == "false", "bad range");
        check(query(R"({"op":"config.patch","revision":1,"patch":{"auto_next":"off"}})").at("ok") == "false", "bad type");
        check(query(R"({"op":"config.patch","revision":1,"patch":{"next":"Num1"}})").at("ok") == "false", "key conflict");
        check(query(R"({"op":"config.patch","revision":1,"patch":{"preset":"BJ-1\nwelcome=0:../bad\nnext=\napproaching=\nfinish=\n"}})").at("ok") == "false", "bad preset");
        check(query(R"({"op":"config.patch","revision":1,"patch":{"volume":71}})").at("ok") == "true", "patch");
        check(store.snapshot().volume == 48, "draft changed active value");
        panel::Command cmd{};
        cmd.operation = panel::Operation::volume;
        cmd.value = 60;
        check(store.update(cmd) == panel::Result::applied, "panel update");
        check(query(R"({"op":"config.save","revision":1})").at("error") == quote("conflict"), "stale save accepted");
        check(query(R"({"op":"config.patch","revision":2,"patch":{"route_number":"\u4e13\u4e03\u5341\u4e09\u8def","meta":{"x":[1234567890123456789]},"metadata":{"x":"a"},"preset":""}})").at("ok") == "true", "extensions");
        check(query(R"({"op":"config.save","revision":2})").at("ok") == "true", "save");
        check(store.snapshot().route_number == "专七十三路", "unicode");
        check(store.changes_since(2).value().revision == 3 && !store.changes_since(3), "game sync");
        check(query(R"({"op":"config.get","revision":2})").at("event") == quote("config.changed"), "change event");
        check(store.update(cmd) == panel::Result::applied, "panel update after client");
        check(read(path).find("1234567890123456789") != std::string::npos && read(path).find("保留") != std::string::npos,
              "lost unknown fields");
#ifdef _WIN32
        auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        check(file != INVALID_HANDLE_VALUE, "lock file");
        cmd.value = 73;
        check(store.update(cmd) == panel::Result::write_failed && store.snapshot().volume == 60, "failed save leaked");
        CloseHandle(file);
        pipe_test(store);
#endif
    }
    std::ofstream(ini) << "volume=2\n";
    {
        SettingsStore store(f.dir);
        check(store.writable() && store.snapshot().volume == 60 && store.snapshot().preset.empty(), "re-migrated");
    }
    for (const char* bad : {"{", "{}", R"({"x":1,"x":2})", R"({"x":"\ud800"})"}) {
        std::ofstream(path) << bad;
        SettingsStore store(f.dir);
        check(!store.writable() && read(path) == bad, "corrupt JSON overwritten");
    }
    std::cout << "settings migration, lock, conflict and persistence passed\n";
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}

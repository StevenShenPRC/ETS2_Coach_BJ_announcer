#include "config_pipe.hpp"
#include "settings.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <thread>
#include <stdexcept>

namespace coach {
namespace {
struct Handle {
    HANDLE value{};
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

// Use Windows' per-process default ACL (which also handles restricted tokens).
// Before accepting any JSON, verify the identity attached to the first read.
// A client-supplied PID, account name or SID is never used for access control.
struct Identity {
    alignas(TOKEN_USER) unsigned char bytes[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{};
    PSID user(HANDLE token) {
        DWORD size{};
        if (!GetTokenInformation(token, TokenUser, bytes, sizeof(bytes), &size)) return nullptr;
        return reinterpret_cast<TOKEN_USER*>(bytes)->User.Sid;
    }
};

bool same_user(HANDLE pipe) {
    Handle owner, client;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &owner.value)) return false;
    if (!ImpersonateNamedPipeClient(pipe)) return false;
    const bool opened = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &client.value) != FALSE;
    if (!RevertToSelf()) throw std::runtime_error("could not restore pipe thread identity");
    if (!opened) return false;
    Identity a, b;
    auto us = a.user(owner.value);
    auto them = b.user(client.value);
    return us && them && EqualSid(us, them);
}

HANDLE create_pipe() {
    const auto name = L"\\\\.\\pipe\\BeijingBus-Settings-" + std::to_wstring(GetCurrentProcessId());
    return CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 65536, 65536, 0, nullptr);
}
} // namespace

struct ConfigPipe::Server {
    SettingsStore& store;
    Handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    Handle done{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    Handle pipe{create_pipe()};
    std::thread worker;

    explicit Server(SettingsStore& settings) : store(settings) {
        if (stop.value && done.value && pipe.value != INVALID_HANDLE_VALUE)
            worker = std::thread([this] { run(); });
    }
    ~Server() {
        if (!worker.joinable()) return;
        SetEvent(stop.value);
        worker.join();
    }

    bool wait(OVERLAPPED& op, DWORD& count, DWORD timeout) {
        const HANDLE events[]{stop.value, done.value};
        if (WaitForMultipleObjects(2, events, FALSE, timeout) != WAIT_OBJECT_0 + 1) {
            CancelIoEx(pipe.value, &op);
            GetOverlappedResult(pipe.value, &op, &count, TRUE);
            return false;
        }
        return GetOverlappedResult(pipe.value, &op, &count, FALSE) != FALSE;
    }
    bool transfer(void* buffer, DWORD size, bool write) {
        auto data = static_cast<char*>(buffer);
        while (size) {
            if (WaitForSingleObject(stop.value, 0) != WAIT_TIMEOUT) return false;
            OVERLAPPED op{};
            op.hEvent = done.value;
            ResetEvent(done.value);
            DWORD count{};
            const auto ready = write ? WriteFile(pipe.value, data, size, &count, &op) :
                                       ReadFile(pipe.value, data, size, &count, &op);
            if (!ready && (GetLastError() != ERROR_IO_PENDING || !wait(op, count, 30000))) return false;
            if (!count || count > size) return false;
            size -= count;
            data += count;
        }
        return true;
    }
    void serve() {
        ConfigSession session;
        constexpr DWORD limit = 1024 * 1024;
        for (;;) {
            DWORD size{};
            if (!transfer(&size, sizeof(size), false) || !size || size > limit) return;
            if (!session.ready && !same_user(pipe.value)) return;
            std::string message(size, '\0');
            if (!transfer(message.data(), size, false)) return;
            auto reply = store.request(session, message);
            if (reply.size() > limit) return;
            size = static_cast<DWORD>(reply.size());
            if (!transfer(&size, sizeof(size), true) || !transfer(reply.data(), size, true)) return;
        }
    }
    void run() noexcept {
        while (WaitForSingleObject(stop.value, 0) == WAIT_TIMEOUT) {
            OVERLAPPED op{};
            op.hEvent = done.value;
            ResetEvent(done.value);
            DWORD count{};
            bool connected = ConnectNamedPipe(pipe.value, &op) != FALSE;
            if (!connected) {
                const auto err = GetLastError();
                connected = err == ERROR_PIPE_CONNECTED || (err == ERROR_IO_PENDING && wait(op, count, INFINITE));
            }
            if (connected) {
                try { serve(); } catch (...) { DisconnectNamedPipe(pipe.value); return; }
            }
            DisconnectNamedPipe(pipe.value);
            if (!connected) WaitForSingleObject(stop.value, 100);
        }
    }
};

ConfigPipe::ConfigPipe(SettingsStore& store) {
    if (store.writable()) server = std::make_unique<Server>(store);
}
bool ConfigPipe::running() const { return server && server->worker.joinable(); }
#else
namespace coach {
bool ConfigPipe::running() const { return false; }
struct ConfigPipe::Server {};
ConfigPipe::ConfigPipe(SettingsStore&) {}
#endif
ConfigPipe::~ConfigPipe() = default;
} // namespace coach

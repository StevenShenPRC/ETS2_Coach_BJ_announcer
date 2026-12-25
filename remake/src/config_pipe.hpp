#pragma once

#include <memory>

namespace coach {
class SettingsStore;
class ConfigPipe {
    struct Server;
    std::unique_ptr<Server> server;
public:
    explicit ConfigPipe(SettingsStore& store);
    ~ConfigPipe();
    bool running() const;
};
} // namespace coach

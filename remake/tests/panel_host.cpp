#include "panel_snapshot.hpp"
#include <SPF_Config_API.h>

#include <SPF_KeyBinds_API.h>
#include <SPF_Localization_API.h>
#include <SPF_Manifest_API.h>
#include <SPF_Plugin.h>
#include <SPF_UI_API.h>
#include <scssdk_telemetry.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {
using namespace std::chrono_literals;
using coach::panel::Command;
using coach::panel::Operation;
using coach::panel::Read;
using coach::panel::Result;
using coach::panel::Snapshot;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Module {
    explicit Module(const char* path) {
#ifdef _WIN32
        handle = LoadLibraryA(path);
        if (!handle) throw std::runtime_error(std::string("LoadLibraryA failed: ") + path);
#else
        handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!handle) throw std::runtime_error(dlerror());
#endif
    }
    ~Module() {
        if (!handle) return;
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
    }
    template<class Fn>
    Fn get(const char* name) const {
#ifdef _WIN32
        const auto addr = GetProcAddress(handle, name);
        check(addr != nullptr, name);
        Fn fn{};
        static_assert(sizeof(fn) == sizeof(addr));
        std::memcpy(&fn, &addr, sizeof(fn));
        return fn;
#else
        const auto result = reinterpret_cast<Fn>(dlsym(handle, name));
        check(result != nullptr, name);
        return result;
#endif
    }
#ifdef _WIN32
    HMODULE handle{};
#else
    void* handle{};
#endif
};

struct ManifestState {
    bool desc_key{};
    bool desc_literal{};
    bool window_meta{};
    bool keybind_meta{};
    bool localization_policy{};
    bool settings_policy{};
    bool settings_json{};
    bool standard_lang_meta{};
    bool default_lang_zh{};
    int custom_setting_count{};
} manifest_state;

struct ConfigStore {
    std::map<std::string, std::string> strings;
    std::map<std::string, std::int32_t> ints;
    std::map<std::string, bool> bools;
} cfg_store;

SPF_Config_API mock_config() {
    SPF_Config_API cfg{};
    cfg.Cfg_GetContext = [](const char* plugin) {
        check(plugin && std::strcmp(plugin, "CoachAnnouncerPanel") == 0, "unexpected config plugin name");
        return reinterpret_cast<SPF_Config_Handle*>(&cfg_store);
    };
    cfg.Cfg_GetString = [](SPF_Config_Handle*, const char* key, const char* fallback, char* out, int size) {
        const auto it = cfg_store.strings.find(key ? key : "");
        const std::string val = it != cfg_store.strings.end() ? it->second : (fallback ? fallback : "");
        const auto len = std::min(val.size(), size > 0 ? static_cast<std::size_t>(size - 1) : 0);
        if (out && size > 0) {
            if (len) std::memcpy(out, val.data(), len);
            out[len] = '\0';
        }
        return static_cast<int>(len);
    };
    cfg.Cfg_GetInt32 = [](SPF_Config_Handle*, const char* key, std::int32_t fallback) {
        const auto it = cfg_store.ints.find(key ? key : "");
        return it != cfg_store.ints.end() ? it->second : fallback;
    };
    cfg.Cfg_GetBool = [](SPF_Config_Handle*, const char* key, bool fallback) {
        const auto it = cfg_store.bools.find(key ? key : "");
        return it != cfg_store.bools.end() ? it->second : fallback;
    };
    cfg.Cfg_SetString = [](SPF_Config_Handle*, const char* key, const char* value) {
        if (key && value) cfg_store.strings[key] = value;
    };
    cfg.Cfg_SetInt32 = [](SPF_Config_Handle*, const char* key, std::int32_t value) {
        if (key) cfg_store.ints[key] = value;
    };
    cfg.Cfg_SetBool = [](SPF_Config_Handle*, const char* key, bool value) {
        if (key) cfg_store.bools[key] = value;
    };
    return cfg;
}

struct LocState {
    const char* plugin_lang{"en"};
    const char* framework_lang{"en"};
    bool return_plugin_lang{true};
} loc_state;

struct SPFMock {
    bool visible{true}; // Simulate persisted open state from a prior game run.
    bool focused{};
    bool click_change{};
    bool rebind_called{};
    bool choose_stop{};
    bool change_auto{};
    bool disable{};
    unsigned dots{};
    void (*toggle)(){};
    SPF_DrawCallback draw{};
    std::string rendered;
} spf;

struct SdkCallbacks {
    scs_telemetry_event_callback_t events[7]{};
    scs_context_t context{};
} sdk;

SCSAPI_RESULT register_event(scs_event_t event, scs_telemetry_event_callback_t callback,
                             scs_context_t context) {
    sdk.events[event] = callback;
    sdk.context = context;
    return SCS_RESULT_ok;
}

SCSAPI_RESULT unregister_event(scs_event_t event) {
    sdk.events[event] = nullptr;
    return SCS_RESULT_ok;
}

scs_named_value_t str(const char* key, const char* value, scs_u32_t index = SCS_U32_NIL) {
    scs_named_value_t field{};
    field.name = key;
    field.index = index;
    field.value.type = SCS_VALUE_TYPE_string;
    field.value.value_string.value = value;
    return field;
}

scs_named_value_t u32(const char* key, scs_u32_t value) {
    scs_named_value_t field{};
    field.name = key;
    field.index = SCS_U32_NIL;
    field.value.type = SCS_VALUE_TYPE_u32;
    field.value.value_u32.value = value;
    return field;
}

void set_stop(scs_u32_t current) {
    const scs_named_value_t bus[]{
        str("bus_job.market", "company_job"),
        u32("bus.stages.count", 2), u32("bus.stages.current", current),
        str("source_stop.id", "helsinki", 0), str("source_stop.name", "赫尔辛基", 0),
        str("destination_stop.id", "tallinn", 0), str("destination_stop.name", "塔林", 0),
        str("source_stop.id", "tallinn", 1), str("source_stop.name", "塔林", 1),
        str("destination_stop.id", "parnu", 1), str("destination_stop.name", "派尔努", 1),
        {}
    };
    const scs_telemetry_configuration_t cfg{"bus_job", bus};
    sdk.events[SCS_TELEMETRY_EVENT_configuration](SCS_TELEMETRY_EVENT_configuration, &cfg, sdk.context);
}

void write_tiny_wav(const std::filesystem::path& path) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const unsigned char header[46]{
        'R','I','F','F', 38,0,0,0, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0, 1,0, 1,0, 0x22,0x56,0,0, 0x44,0xAC,0,0, 2,0, 16,0,
        'd','a','t','a', 2,0,0,0, 0,0
    };
    out.write(reinterpret_cast<const char*>(header), sizeof(header));
}

SPF_Manifest_Builder_API mock_manifest_builder() {
    SPF_Manifest_Builder_API api{};
    api.Info_SetName = [](SPF_Manifest_Builder_Handle*, const char*) {};
    api.Info_SetVersion = [](SPF_Manifest_Builder_Handle*, const char*) {};
    api.Info_SetAuthor = [](SPF_Manifest_Builder_Handle*, const char*) {};
    api.Info_SetMinFrameworkVersion = [](SPF_Manifest_Builder_Handle*, const char*) {};
    api.Info_SetDescriptionKey = [](SPF_Manifest_Builder_Handle*, const char* key) {
        if (key && std::strcmp(key, "plugin.description") == 0) manifest_state.desc_key = true;
    };
    api.Info_SetDescriptionLiteral = [](SPF_Manifest_Builder_Handle*, const char* desc) {
        if (desc && desc[0] != '\0') manifest_state.desc_literal = true;
    };
    api.Policy_SetAllowUserConfig = [](SPF_Manifest_Builder_Handle*, bool) {};
    api.Policy_AddConfigurableSystem = [](SPF_Manifest_Builder_Handle*, const char* sys) {
        if (!sys) return;
        if (std::strcmp(sys, "localization") == 0) manifest_state.localization_policy = true;
        if (std::strcmp(sys, "settings") == 0) manifest_state.settings_policy = true;
    };
    api.Settings_SetJson = [](SPF_Manifest_Builder_Handle*, const char* json) {
        if (json && std::strstr(json, "\"voice_pack\"") && std::strstr(json, "\"auto_approach_m\"")) {
            manifest_state.settings_json = true;
        }
    };
    api.Meta_AddCustomSetting = [](SPF_Manifest_Builder_Handle*, const char* key, const char* title,
                                   const char* desc, const char*, const char*, bool) {
        if (key && title && desc) ++manifest_state.custom_setting_count;
    };
    api.Meta_AddStandardSetting = [](SPF_Manifest_Builder_Handle*, const char* sys, const char* key,
                                     const char* title, const char* desc) {
        if (sys && key && title && desc
            && std::strcmp(sys, "localization") == 0 && std::strcmp(key, "language") == 0) {
            manifest_state.standard_lang_meta = true;
        }
    };
    api.Defaults_SetLocalization = [](SPF_Manifest_Builder_Handle*, const char* lang) {
        if (lang && std::strcmp(lang, "zh") == 0) manifest_state.default_lang_zh = true;
    };
    api.Defaults_AddWindow = [](SPF_Manifest_Builder_Handle*, const char*, bool, bool, int, int, int, int, bool, bool) {};
    api.Defaults_AddKeybind = [](SPF_Manifest_Builder_Handle*, const char*, const char*, const char*, const char*, const char*) {};
    api.Meta_AddWindow = [](SPF_Manifest_Builder_Handle*, const char* id, const char* title, const char*) {
        if (id && title && std::strcmp(id, "QuickSettings") == 0 && std::strcmp(title, "panel.title") == 0) {
            manifest_state.window_meta = true;
        }
    };
    api.Meta_AddKeybind = [](SPF_Manifest_Builder_Handle*, const char*, const char*, const char* title, const char*) {
        if (title && std::strcmp(title, "shortcut.title") == 0) manifest_state.keybind_meta = true;
    };
    return api;
}

SPF_Localization_API mock_localization() {
    SPF_Localization_API loc{};
    loc.Loc_GetContext = [](const char* plugin) {
        check(plugin && std::strcmp(plugin, "CoachAnnouncerPanel") == 0, "unexpected loc plugin name");
        return reinterpret_cast<SPF_Localization_Handle*>(&loc_state);
    };
    loc.Loc_GetString = [](SPF_Localization_Handle*, const char* key, char* out, int size) {
        if (!loc_state.return_plugin_lang || !key || std::strcmp(key, "panel.language") != 0 || !out || size <= 0) {
            return 0;
        }
        const auto len = std::strlen(loc_state.plugin_lang);
        if (static_cast<int>(len) + 1 > size) return 0;
        std::memcpy(out, loc_state.plugin_lang, len + 1);
        return static_cast<int>(len);
    };
    loc.Loc_GetFrameworkLanguage = []() { return loc_state.framework_lang; };
    return loc;
}

SPF_UI_API mock_ui() {
    SPF_UI_API ui{};
    ui.UI_RegisterDrawCallback = [](const char* plugin, const char* window, SPF_DrawCallback cb, void*) {
        check(std::strcmp(plugin, "CoachAnnouncerPanel") == 0, "unexpected owner");
        check(std::strcmp(window, "QuickSettings") == 0, "unexpected window ID");
        spf.draw = cb;
    };
    ui.UI_GetWindowHandle = [](const char*, const char*) {
        return reinterpret_cast<SPF_Window_Handle*>(&spf);
    };
    ui.UI_SetVisibility = [](SPF_Window_Handle*, bool show) { spf.visible = show; };
    ui.UI_IsVisible = [](SPF_Window_Handle*) { return spf.visible; };
    ui.UI_SetFocus = [](SPF_Window_Handle*) { spf.focused = true; };
    ui.UI_BeginTabBar = [](const char*, SPF_TabBarFlags) { return true; };
    ui.UI_EndTabBar = [] {};
    ui.UI_BeginTabItem = [](const char* title, bool*, SPF_TabItemFlags) {
        spf.rendered += title;
        return true;
    };
    ui.UI_EndTabItem = [] {};
    ui.UI_TextWrapped = [](const char* text) { spf.rendered += std::string(text) + '\n'; };
    ui.UI_TextColored = [](float, float, float, float, const char* text) {
        spf.rendered += std::string(text) + '\n';
    };
    ui.UI_Button = [](const char* text, float, float) {
        return spf.click_change && std::strcmp(text, "Change panel shortcut") == 0;
    };
    ui.UI_GetTextLineHeight = [] { return 16.0f; };
    ui.UI_GetTextLineHeightWithSpacing = [] { return 24.0f; };
    ui.UI_PushStyleVarVec2 = [](SPF_StyleVar, float, float) {};
    ui.UI_PushStyleVarFloat = [](SPF_StyleVar, float) {};
    ui.UI_PushStyleColor = [](SPF_StyleColor, float, float, float, float) {};
    ui.UI_PopStyleVar = [](int) {};
    ui.UI_PopStyleColor = [](int) {};
    ui.UI_BeginChild = [](const char*, float, float, bool, SPF_WindowFlags) { return true; };
    ui.UI_EndChild = [] {};
    ui.UI_GetContentRegionAvail = [](float* w, float* h) { *w = 570; *h = 480; };
    ui.UI_GetCursorScreenPos = [](float* x, float* y) { *x = *y = 0; };
    ui.UI_GetWindowDrawList = [] { return reinterpret_cast<SPF_DrawList_Handle>(&spf); };
    ui.UI_GetItemRectMin = [](float* x, float* y) { *x = *y = 0; };
    ui.UI_GetItemRectMax = [](float* x, float* y) { *x = 120; *y = 32; };
    ui.UI_CalcTextSize = [](const char*, float* w, float* h) { *w = 60; *h = 16; };
    ui.UI_Dummy = [](float, float) {};
    ui.UI_SameLine = [](float, float) {};
    ui.UI_DrawList_AddLine = [](SPF_DrawList_Handle, float, float, float, float, std::uint32_t, float) {};
    ui.UI_DrawList_AddCircleFilled = [](SPF_DrawList_Handle, float, float, float, std::uint32_t, int) { ++spf.dots; };
    ui.UI_DrawList_AddCircle = [](SPF_DrawList_Handle, float, float, float, std::uint32_t, int, float) {};
    ui.UI_DrawList_AddRect = [](SPF_DrawList_Handle, float, float, float, float, std::uint32_t, float, SPF_DrawFlags, float) {};
    ui.UI_DrawList_AddRectFilled = [](SPF_DrawList_Handle, float, float, float, float, std::uint32_t, float, SPF_DrawFlags) {};
    ui.UI_DrawList_AddTriangleFilled = [](SPF_DrawList_Handle, float, float, float, float, float, float, std::uint32_t) {};
    ui.UI_ProgressBar = [](float, float, float, const char*) {};
    ui.UI_BeginDisabled = [](bool disabled) { spf.disable = disabled; };
    ui.UI_EndDisabled = [] { spf.disable = false; };
    ui.UI_SetNextItemWidth = [](float) {};
    ui.UI_SetClipboardText = [](const char*) {};
    ui.UI_Combo = [](const char* id, int* index, const char* const[], int count) {
        if (spf.disable || !spf.choose_stop || std::strcmp(id, "##stop-choice") != 0) return false;
        check(count == 3, "unexpected station choices");
        *index = 2;
        spf.choose_stop = false;
        return true;
    };
    ui.UI_Checkbox = [](const char* id, bool* checked) {
        if (spf.disable || !spf.change_auto || std::strcmp(id, "Next stop on departure") != 0) return false;
        *checked = false;
        spf.change_auto = false;
        return true;
    };
    ui.UI_SliderInt = [](const char*, int*, int, int, const char*, SPF_SliderFlags) { return false; };
    ui.UI_InputTextWithHint = [](const char*, const char*, char*, size_t, SPF_InputTextFlags) { return false; };
    ui.UI_IsItemActive = [] { return false; };
    ui.UI_IsItemDeactivatedAfterEdit = [] { return false; };
    return ui;
}

SPF_KeyBinds_API mock_keys() {
    SPF_KeyBinds_API keys{};
    keys.Kbind_GetContext = [](const char*) { return reinterpret_cast<SPF_KeyBinds_Handle*>(&spf); };
    keys.Kbind_Register = [](SPF_KeyBinds_Handle*, const char* action, void (*cb)()) {
        check(std::strcmp(action, "Panel.toggle") == 0, "wrong action ID");
        spf.toggle = cb;
    };
    keys.Kbind_GetBindingCount = [](SPF_KeyBinds_Handle*, const char*) { return 1; };
    keys.Kbind_GetBindingDisplayName = [](SPF_KeyBinds_Handle*, const char*, int, char* out, int size) {
        const char text[] = "Left Ctrl + Left Shift + F8";
        check(size >= static_cast<int>(sizeof(text)), "binding buffer too small");
        std::memcpy(out, text, sizeof(text));
        return static_cast<int>(sizeof(text) - 1);
    };
    keys.Kbind_OpenRebindPopup = [](SPF_KeyBinds_Handle*, const char* action, int index) {
        check(std::strcmp(action, "Panel.toggle") == 0 && index == 0, "wrong rebind target");
        spf.rebind_called = true;
    };
    return keys;
}

void rendered(SPF_UI_API& ui, const char* expected) {
    check(spf.visible && spf.draw, "window must be visible");
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    do {
        spf.rendered.clear();
        spf.draw(&ui, nullptr);
        if (spf.rendered.find(expected) != std::string::npos) return;
        std::this_thread::sleep_for(20ms);
    } while (std::chrono::steady_clock::now() < deadline);
    std::cerr << spf.rendered << '\n';
    throw std::runtime_error(std::string("missing rendered text: ") + expected);
}
} // namespace

int main(int argc, char** argv) {
    try {
        check(argc == 3, "expected core and panel module paths");
        const auto log_env = std::getenv("COACH_PROBE_TEST_DIR");
        check(log_env && *log_env, "COACH_PROBE_TEST_DIR is required");
        const auto data_dir = std::filesystem::path(log_env).parent_path();

        Module panel(argv[2]);
        SPF_Manifest_API manifest{};
        check(panel.get<SPF_GetManifestAPI_Func>("SPF_GetManifestAPI")(&manifest) && manifest.BuildManifest,
              "manifest export missing");
        auto builder_api = mock_manifest_builder();
        int dummy_builder{};
        manifest.BuildManifest(reinterpret_cast<SPF_Manifest_Builder_Handle*>(&dummy_builder), &builder_api);
        check(manifest_state.desc_key && manifest_state.desc_literal && manifest_state.window_meta
              && manifest_state.keybind_meta && manifest_state.localization_policy
              && manifest_state.settings_policy && manifest_state.settings_json
              && manifest_state.standard_lang_meta && manifest_state.default_lang_zh
              && manifest_state.custom_setting_count == 12,
              "manifest missing required localization or settings metadata");

        SPF_Plugin_Exports exports{};
        check(panel.get<decltype(&SPF_GetPlugin)>("SPF_GetPlugin")(&exports), "plugin export failed");
        check(exports.OnSettingChanged != nullptr, "OnSettingChanged export missing");
        auto ui = mock_ui();
        auto keys = mock_keys();
        auto loc = mock_localization();
        auto cfg = mock_config();
        SPF_Core_API api{};
        api.ui = &ui;
        api.keybinds = &keys;
        api.localization = &loc;
        api.config = &cfg;
        SPF_Load_API load{};
        load.config = &cfg;
        exports.OnLoad(&load);
        exports.OnActivated(&api);
        exports.OnRegisterUI(&ui);
        check(spf.toggle && !spf.visible, "window started visible");

        // 隐藏悬浮窗状态下验证 SPF 主设置面板的双向同步与钳位
        {
            Module core_hidden(argv[1]);
            const auto init = core_hidden.get<decltype(&scs_telemetry_init)>("scs_telemetry_init");
            const auto shutdown = core_hidden.get<decltype(&scs_telemetry_shutdown)>("scs_telemetry_shutdown");
            const auto read = core_hidden.get<coach::panel::Reader>(coach::panel::export_name);
            scs_telemetry_init_params_v101_t params{};
            params.common = {"Euro Truck Simulator 2", "eut2", SCS_MAKE_VERSION(1, 21), 0, nullptr};
            params.register_for_event = register_event;
            params.unregister_from_event = unregister_event;
            check(init(SCS_TELEMETRY_VERSION_1_01, &params) == SCS_RESULT_ok, "SCS init (hidden) failed");

            const auto wait_sync = std::chrono::steady_clock::now() + 2s;
            while (std::chrono::steady_clock::now() < wait_sync) {
                exports.OnUpdate();
                if (cfg_store.strings.count("settings.voice_pack") && cfg_store.ints.count("settings.volume")) break;
                std::this_thread::sleep_for(20ms);
            }
            check(!spf.visible, "window should stay hidden during main settings sync");
            check(cfg_store.strings["settings.voice_pack"] == "xiaolijun"
                  && cfg_store.ints["settings.volume"] == 65
                  && cfg_store.ints["settings.auto_approach_m"] == 1000
                  && cfg_store.bools["settings.auto_next"] == true
                  && cfg_store.bools["settings.auto_finish"] == true
                  && cfg_store.bools["settings.suffix_line"] == false
                  && cfg_store.bools["settings.suffix_tourist"] == false
                  && cfg_store.bools["settings.suffix_viewpoint"] == false,
                  "initial core settings did not sync back to SPF config");

            auto* cfg_handle = reinterpret_cast<SPF_Config_Handle*>(&cfg_store);
            cfg_store.strings["settings.voice_pack"] = "xiaoyuan";
            exports.OnSettingChanged(cfg_handle, "settings.voice_pack");
            cfg_store.strings["settings.ticket_mode"] = "semi";
            exports.OnSettingChanged(cfg_handle, "settings.ticket_mode");
            cfg_store.bools["settings.suffix_line"] = true;
            exports.OnSettingChanged(cfg_handle, "settings.suffix_line");
            cfg_store.ints["settings.volume"] = 42;
            exports.OnSettingChanged(cfg_handle, "settings.volume");
            cfg_store.ints["settings.auto_approach_m"] = 120; // should clamp to 300
            exports.OnSettingChanged(cfg_handle, "settings.auto_approach_m");

            Snapshot snap{};
            const auto wait_apply = std::chrono::steady_clock::now() + 3s;
            while (std::chrono::steady_clock::now() < wait_apply) {
                exports.OnUpdate();
                if (read(&snap, sizeof(snap)) == Read::ready
                    && std::strcmp(snap.audio.voice_pack, "xiaoyuan") == 0
                    && std::strcmp(snap.audio.ticket_mode, "semi") == 0
                    && snap.audio.suffix_line == 1
                    && snap.audio.volume == 42
                    && snap.audio.approach_metres == 300) {
                    break;
                }
                std::this_thread::sleep_for(20ms);
            }
            check(std::strcmp(snap.audio.voice_pack, "xiaoyuan") == 0
                  && std::strcmp(snap.audio.ticket_mode, "semi") == 0
                  && snap.audio.suffix_line == 1
                  && snap.audio.volume == 42
                  && snap.audio.approach_metres == 300
                  && cfg_store.ints["settings.auto_approach_m"] == 300,
                  "SPF main settings changes did not apply or clamp while window was hidden");

            std::ifstream saved_hidden(data_dir / "settings.json");
            std::string ini_hidden((std::istreambuf_iterator<char>(saved_hidden)), {});
            check(ini_hidden.find("\"voice_pack\":\"xiaoyuan\"") != std::string::npos
                  && ini_hidden.find("\"ticket_mode\":\"semi\"") != std::string::npos
                  && ini_hidden.find("\"suffix_line\":true") != std::string::npos
                  && ini_hidden.find("\"volume\":42") != std::string::npos
                  && ini_hidden.find("\"auto_approach_m\":300") != std::string::npos,
                  "SPF main settings changes were not persisted");
            shutdown();
        }
        // Reset core settings.json so the rest of the test runs from known state.
        std::error_code rm_err;
        std::filesystem::remove(data_dir / "settings.json", rm_err);
        std::filesystem::create_directories(data_dir / "audio");
        std::ofstream(data_dir / "audio" / "active.bjp") << "BJ-1\nwelcome=\nnext=\napproaching=\nfinish=\n";
        cfg_store = {};

        spf.toggle();
        exports.OnUpdate();
        check(spf.focused, "opened without focus");

        // 0. 插件本地化键缺失且框架语言为空 → 默认中文界面
        loc_state = {"zh", "", false};
        rendered(ui, "未载入 CoachAnnouncer.dll");

        // 1. 插件本地化返回 en → 英文界面
        loc_state = {"en", "en", true};
        rendered(ui, "CoachAnnouncer.dll is not loaded");

        // 2. 插件本地化返回 zh → 中文界面
        loc_state = {"zh", "en", true};
        rendered(ui, "未载入 CoachAnnouncer.dll");

        // 3. 插件本地化键缺失（返回 0）但框架为 zh_CN → 自动回退中文
        loc_state = {"en", "zh_CN", false};
        rendered(ui, "CoachAnnouncer 客运广播");

        // 切回英文继续验证交互
        loc_state = {"en", "en", true};
        rendered(ui, "CoachAnnouncer.dll is not loaded");

        spf.click_change = true;
        rendered(ui, "Left Ctrl + Left Shift + F8");
        check(spf.rebind_called, "did not request SPF key capture");
        spf.click_change = false;

        {
            Module core(argv[1]);
            const auto init = core.get<decltype(&scs_telemetry_init)>("scs_telemetry_init");
            const auto shutdown = core.get<decltype(&scs_telemetry_shutdown)>("scs_telemetry_shutdown");
            const auto read = core.get<coach::panel::Reader>(coach::panel::export_name);
            const auto send = core.get<coach::panel::Sender>(coach::panel::command_export);
            Snapshot snapshot;
            check(read(&snapshot, sizeof(snapshot) - 1) == Read::bad_size, "reject incompatible buffer");
            rendered(ui, "Waiting for the SCS telemetry session");
            scs_telemetry_init_params_v101_t params{};
            params.common = {"Euro Truck Simulator 2", "eut2", SCS_MAKE_VERSION(1, 21), 0, nullptr};
            params.register_for_event = register_event;
            params.unregister_from_event = unregister_event;
            check(init(SCS_TELEMETRY_VERSION_1_01, &params) == SCS_RESULT_ok, "SCS init failed");

            set_stop(0);
            {
                const scs_named_value_t truck[]{
                    str("brand_id", "mercedes"),
                    str("brand", "Mercedes-Benz"),
                    str("id", "citaro_g"),
                    str("name", "Citaro G"),
                    {}
                };
                const scs_telemetry_configuration_t cfg{"truck", truck};
                sdk.events[SCS_TELEMETRY_EVENT_configuration](SCS_TELEMETRY_EVENT_configuration, &cfg, sdk.context);
            }
            rendered(ui, "Next stop\n塔林");
            check(spf.rendered.find("Terminal\n派尔努") != std::string::npos
               && spf.rendered.find("赫尔辛基") != std::string::npos
               && spf.rendered.find("Company service") != std::string::npos && spf.dots >= 3,
               "actual route data missing");
            spf.choose_stop = true;
            rendered(ui, "Manual target: 派尔努");
            spf.change_auto = true;
            const auto deadline = std::chrono::steady_clock::now() + 2s;
            do {
                spf.draw(&ui, nullptr);
                if (read(&snapshot, sizeof(snapshot)) == Read::ready && !snapshot.audio.auto_next) break;
                std::this_thread::sleep_for(20ms);
            } while (std::chrono::steady_clock::now() < deadline);
            check(!snapshot.audio.auto_next, "checkbox did not update worker settings");
            check(std::strcmp(snapshot.audio.vehicle_name, "Mercedes-Benz Citaro G") == 0,
                  "truck configuration did not update vehicle snapshot");

            const auto send_sync = [&](Operation op, unsigned val, const char* txt = "") {
                Command cmd{snapshot.session, ++snapshot.ticket + 100, snapshot.route_revision, op, val, {}};
                if (txt && *txt) std::snprintf(cmd.text, sizeof(cmd.text), "%s", txt);
                auto st = send(&cmd, sizeof(cmd));
                for (unsigned i = 0; st == Result::busy && i < 25; ++i) {
                    std::this_thread::sleep_for(20ms);
                    st = send(&cmd, sizeof(cmd));
                }
                check(st == Result::accepted, "command submit failed");
                const auto wait_end = std::chrono::steady_clock::now() + 2s;
                while (std::chrono::steady_clock::now() < wait_end) {
                    if (read(&snapshot, sizeof(snapshot)) == Read::ready && snapshot.ticket == cmd.ticket) {
                        check(snapshot.command_result == Result::applied, "command was not applied");
                        return;
                    }
                    std::this_thread::sleep_for(20ms);
                }
                throw std::runtime_error("command ack timed out");
            };

            // 验证 v4 新命令与字段持久化（仅保留 xiaolijun/xiaoyuan）
            send_sync(Operation::voice_pack, 0);
            send_sync(Operation::route_number, 0, "专73路");
            send_sync(Operation::door_mode, 3);
            send_sync(Operation::slogan_mode, 2);
            send_sync(Operation::ticket_mode, 2); // semi
            send_sync(Operation::suffix_line, 1);
            send_sync(Operation::suffix_tourist, 1);
            send_sync(Operation::suffix_viewpoint, 1);
            check(snapshot.audio.effective_doors == 4, "manual 4-door mode did not apply");
            check(std::strcmp(snapshot.audio.ticket_mode, "semi") == 0, "ticket_mode snapshot mismatch");
            check(snapshot.audio.suffix_line == 1 && snapshot.audio.suffix_tourist == 1
                  && snapshot.audio.suffix_viewpoint == 1, "suffix flags snapshot mismatch");
            rendered(ui, "4 doors active");

            // 验证音频扫描适配新版 stations_base 与 active.bjp
            write_tiny_wav(data_dir / "audio" / "xiaolijun" / "stations_base" / "dover.wav");
            send_sync(Operation::refresh_audio, 0);
            check(snapshot.audio.pack_stations[0] == 1, "stations_base wav scan failed");
            check(snapshot.audio.active_preset == 1, "active.bjp detection failed");

            std::ifstream saved(data_dir / "settings.json");
            std::string ini((std::istreambuf_iterator<char>(saved)), {});
            check(ini.find("\"auto_next\":false") != std::string::npos
                  && ini.find("\"voice_pack\":\"xiaolijun\"") != std::string::npos
                  && ini.find("\"route_number\":\"专73路\"") != std::string::npos
                  && ini.find("\"door_mode\":\"4\"") != std::string::npos
                  && ini.find("\"slogan_mode\":\"every_stop\"") != std::string::npos
                  && ini.find("\"ticket_mode\":\"semi\"") != std::string::npos
                  && ini.find("\"suffix_line\":true") != std::string::npos
                  && ini.find("\"suffix_tourist\":true") != std::string::npos
                  && ini.find("\"suffix_viewpoint\":true") != std::string::npos,
                  "v4 settings were not persisted");

            const auto route_revision = snapshot.route_revision;
            set_stop(1);
            rendered(ui, "Next stop\n派尔努");
            check(spf.rendered.find("Manual target:") == std::string::npos, "override survived leg change");
            Command stale{snapshot.session, 9000, route_revision, Operation::clear_override};
            const auto invalid = send(&stale, sizeof(stale) - 1);
            check(invalid == Result::invalid, "malformed command size accepted");
            auto status = send(&stale, sizeof(stale));
            for (unsigned i = 0; status == Result::busy && i < 25; ++i) {
                std::this_thread::sleep_for(20ms);
                status = send(&stale, sizeof(stale));
            }
            check(status == Result::accepted, "command could not reach worker");
            const auto stale_deadline = std::chrono::steady_clock::now() + 2s;
            while (std::chrono::steady_clock::now() < stale_deadline) {
                if (read(&snapshot, sizeof(snapshot)) == Read::ready && snapshot.ticket == 9000) break;
                std::this_thread::sleep_for(20ms);
            }
            check(snapshot.ticket == 9000 && snapshot.command_result == Result::stale, "old route command executed");
            const scs_named_value_t empty[]{ {} };
            const scs_telemetry_gameplay_event_t cancel{"bus_job.cancelled", empty};
            sdk.events[SCS_TELEMETRY_EVENT_gameplay](SCS_TELEMETRY_EVENT_gameplay, &cancel, sdk.context);
            rendered(ui, "No active passenger contract");
            check(spf.rendered.find("塔林") == std::string::npos, "stale route");
            shutdown();
            check(read(&snapshot, sizeof(snapshot)) == Read::inactive, "session still reported live");
            rendered(ui, "Waiting for the SCS telemetry session");
        }
        rendered(ui, "CoachAnnouncer.dll is not loaded");

        spf.toggle();
        exports.OnUpdate();
        check(!spf.visible, "shortcut did not hide the window");
        exports.OnUnload();
        std::cout << "PASS: SPF lifecycle, manifest/i18n fallback, v4 settings/audio scan, route override, stale commands and unload.\n";
    } catch (const std::exception& err) {
        std::cerr << err.what() << '\n';
        return 1;
    }
}

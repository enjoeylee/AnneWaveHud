#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>

#include "EngineBridge.h"
#include "Settings.h"

// Official l4n 2.50.0 public plugin ABI (bin/neko/plugins/l4n_plugin.h).
class IL4NPluginV1 {
public:
    virtual ~IL4NPluginV1() = default;
    virtual unsigned int GetInterfaceVersion() { return 2; }
    virtual const char* GetName() { return "MyPlugin"; }
    virtual const char* GetVersion() { return "1.0"; }
    virtual void OnModuleLoaded(const char*, std::uintptr_t) {}
    virtual void OnGameLaunch() {}
    virtual void OnD3DCreated(void*) {}
    virtual void OnD3DDeviceCreated(void*, bool) {}
};

class IL4NPlugin : public IL4NPluginV1 {
public:
    virtual const char* RequestHudMenu(bool) { return nullptr; }
};

namespace {

constexpr const char* kPluginVersion = "1.10.0";

std::wstring g_iniPath;
std::wstring g_logPath;
bool g_pathsReady = false;
anne_wave::SettingsManager g_settings;
anne_wave::EngineBridge g_bridge;

void WriteLog(const char* fmt, ...) {
    if (g_logPath.empty()) return;
    char detail[1536]{};
    va_list args;
    va_start(args, fmt);
    _vsnprintf_s(detail, sizeof(detail), _TRUNCATE, fmt, args);
    va_end(args);

    char line[1792]{};
    const int n = _snprintf_s(line, sizeof(line), _TRUNCATE,
        "tick=%llu pid=%lu %s\r\n", GetTickCount64(), GetCurrentProcessId(), detail);
    if (n <= 0) return;

    HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wrote = 0;
    WriteFile(h, line, static_cast<DWORD>(n), &wrote, nullptr);
    CloseHandle(h);
}

void EnsureInit() {
    if (!g_pathsReady) {
        HMODULE self = nullptr;
        wchar_t buf[MAX_PATH]{};
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&EnsureInit), &self)) {
            const DWORD len = GetModuleFileNameW(self, buf, MAX_PATH);
            if (len > 0 && len < MAX_PATH) {
                wchar_t* slash = std::wcsrchr(buf, L'\\');
                if (slash) {
                    *slash = 0;
                    g_iniPath = std::wstring(buf) + L"\\AnneWaveHud.ini";
                    g_logPath = std::wstring(buf) + L"\\AnneWaveHud.log";
                    g_pathsReady = true;
                    g_settings.Init(g_iniPath, &WriteLog);
                    g_bridge.Attach(&g_settings, &WriteLog);
                    WriteLog("PLUGIN_INIT version=%s abi=2", kPluginVersion);
                }
            }
        }
    }
    if (g_pathsReady) {
        g_bridge.TryInstall();
    }
}

const char* __cdecl MenuStatusCallback(void*) {
    static std::string s_status;
    s_status = g_bridge.FormatStatusMenu();
    return s_status.c_str();
}

const char* __cdecl MenuToggleFallbackCallback(void*) {
    g_settings.ToggleEnabledFallback();
    return nullptr;
}

class AnneWaveHudPlugin final : public IL4NPlugin {
public:
    unsigned int GetInterfaceVersion() override { return 2; }
    const char* GetName() override { return "AnneWaveHud"; }
    const char* GetVersion() override { return kPluginVersion; }

    void OnModuleLoaded(const char*, std::uintptr_t) override {
        EnsureInit();
    }

    void OnGameLaunch() override {
        EnsureInit();
    }

    const char* RequestHudMenu(bool requestTitle) override {
        EnsureInit();
        if (requestTitle) return u8"Anne下一波特感HUD";

        static char menu[2048]{};
        const unsigned long long statusPtr = static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&MenuStatusCallback));
        if (g_settings.ControlsReady()) {
            _snprintf_s(menu, sizeof(menu), _TRUNCATE,
                "\"%s\" {"
                " \"%s\" { \"cvar\" \"l4n_anne_wave_hud\" \"min\" \"0\" \"max\" \"1\" \"delta\" \"1\" }"
                " \"%s\" { \"cvar\" \"l4n_anne_wave_only_survivor\" \"min\" \"0\" \"max\" \"1\" \"delta\" \"1\" }"
                " \"%s\" { \"cvar\" \"l4n_anne_wave_x\" \"min\" \"0\" \"max\" \"0.95\" \"delta\" \"0.02\" }"
                " \"%s\" { \"cvar\" \"l4n_anne_wave_y\" \"min\" \"0\" \"max\" \"0.95\" \"delta\" \"0.02\" }"
                " \"%s\" { \"cvar\" \"l4n_anne_wave_scale\" \"min\" \"0.7\" \"max\" \"2.0\" \"delta\" \"0.1\" }"
                " \"%s\" { \"cvar\" \"l4n_anne_wave_bg\" \"min\" \"0\" \"max\" \"1\" \"delta\" \"1\" }"
                " \"%s\" { \"cvar\" \"l4n_anne_wave_debug\" \"min\" \"0\" \"max\" \"1\" \"delta\" \"1\" }"
                " \"%s\" { \"callback\" \"0x%llx\" }"
                " }",
                u8"Anne下一波特感HUD",
                u8"显示开关（0关／1开）",
                u8"仅生还者显示（0=旁观也可对照）",
                u8"水平位置 X",
                u8"垂直位置 Y",
                u8"字体缩放",
                u8"半透明背景框",
                u8"诊断日志（写AnneWaveHud.log）",
                u8"查看当前识别状态",
                statusPtr);
            return menu;
        }

        const unsigned long long togglePtr = static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&MenuToggleFallbackCallback));
        const bool on = g_settings.Snapshot().enabled;
        _snprintf_s(menu, sizeof(menu), _TRUNCATE,
            "\"%s\" {"
            " \"%s\" { \"callback\" \"0x%llx\" }"
            " \"%s\" { \"callback\" \"0x%llx\" }"
            " }",
            u8"Anne下一波特感HUD",
            on ? u8"当前：开启（点击关闭）" : u8"当前：关闭（点击开启）",
            togglePtr,
            u8"查看当前状态",
            statusPtr);
        return menu;
    }

    ~AnneWaveHudPlugin() override {
        g_bridge.Shutdown();
    }
};

AnneWaveHudPlugin g_plugin;

} // namespace

extern "C" IL4NPlugin* __cdecl GetL4NPluginInstance() {
    EnsureInit();
    return &g_plugin;
}

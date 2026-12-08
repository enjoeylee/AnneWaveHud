#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>

namespace anne_wave {

// Public L4D2 x86 VEngineCvar007 / ConVar ABI (zero host-private addresses).
// Matches hl2sdk l4d2 branch and verified against local l4n 2.50.0 plugins.
namespace cvar_abi {

template<class F>
inline F Virtual(void* object, unsigned slot) {
    return reinterpret_cast<F>((*static_cast<void***>(object))[slot]);
}

inline bool Executable(const void* address) {
    MEMORY_BASIC_INFORMATION info{};
    return address && VirtualQuery(address, &info, sizeof(info)) == sizeof(info) &&
        info.State == MEM_COMMIT &&
        !(info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
        (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

inline bool SwapSlot(void** slot, void* expected, void* replacement) {
    DWORD protection = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection)) return false;
    void* old = InterlockedCompareExchangePointer(slot, replacement, expected);
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), protection, &ignored);
    return old == expected;
}

struct Color { unsigned char rgba[4]; };

struct IVariable {
    virtual void SetValue(const char*) = 0;
    virtual void SetValue(float) = 0;
    virtual void SetValue(int) = 0;
    virtual void SetValue(Color) = 0;
    virtual const char* GetName() const = 0;
    virtual const char* GetBaseName() const = 0;
    virtual bool IsFlagSet(int) const = 0;
    virtual int GetSplitScreenPlayerSlot() const = 0;
};

inline int g_dllIdentifier = -1;

struct CommandBase {
    virtual ~CommandBase() = default;
    virtual bool IsCommand() const { return false; }
    virtual bool IsFlagSet(int f) const { return (flags & f) != 0; }
    virtual void AddFlags(int f) { flags |= f; }
    virtual void RemoveFlags(int f) { flags &= ~f; }
    virtual int GetFlags() const { return flags; }
    virtual const char* GetName() const { return name; }
    virtual const char* GetHelpText() const { return help; }
    virtual bool IsRegistered() const { return registered; }
    virtual int GetDLLIdentifier() const { return g_dllIdentifier; }
    virtual void Create(const char* n, const char* h, int f) { name = n; help = h; flags = f; }
    virtual void Init() {}

    CommandBase* next = nullptr;
    bool registered = false;
    const char* name = nullptr;
    const char* help = "AnneWaveHud setting; saved in AnneWaveHud.ini";
    int flags = 1 << 19; // FCVAR_RELEASE; keep out of config.cfg
};

struct Variable : CommandBase, IVariable {
    using Callback = void (*)(IVariable*, const char*, float);

    bool IsFlagSet(int f) const override { return CommandBase::IsFlagSet(f); }
    const char* GetName() const override { return name; }
    const char* GetBaseName() const override { return name; }
    int GetSplitScreenPlayerSlot() const override { return 0; }

    void SetValue(const char* value) override { InternalSetValue(value); }
    void SetValue(float value) override { InternalSetFloatValue(value); }
    void SetValue(int value) override { InternalSetIntValue(value); }
    void SetValue(Color value) override { InternalSetColorValue(value); }

    virtual void InternalSetValue(const char* value) {
        if (!value) return;
        char* end = nullptr;
        const float parsed = std::strtof(value, &end);
        if (end != value && std::isfinite(parsed)) Update(parsed);
    }
    virtual void InternalSetFloatValue(float value) {
        if (std::isfinite(value)) Update(value);
    }
    virtual void InternalSetIntValue(int value) {
        Update(static_cast<float>(value));
    }
    virtual void InternalSetColorValue(Color value) {
        Update(static_cast<float>(value.rgba[0]));
    }
    virtual bool ClampValue(float& value) {
        const float old = value;
        if (hasMin && value < minValue) value = minValue;
        if (hasMax && value > maxValue) value = maxValue;
        return old != value;
    }
    virtual void ChangeStringValue(const char*, float) {}
    virtual void Create(const char* n, const char* def, int f, const char* h,
                        bool low, float minV, bool high, float maxV, Callback cb) {
        CommandBase::Create(n, h, f);
        defaultValue = def;
        hasMin = low; minValue = minV;
        hasMax = high; maxValue = maxV;
        callback = cb;
    }

    void FormatString(float v, bool isBool) {
        if (!stringValue || stringLength < 2) return;
        if (isBool) {
            stringValue[0] = (v > 0.5f) ? '1' : '0';
            stringValue[1] = '\0';
        } else {
            _snprintf_s(stringValue, static_cast<size_t>(stringLength), _TRUNCATE, "%.2f", v);
        }
    }

    void Update(float value) {
        ClampValue(value);
        const bool isBool = (hasMin && hasMax && minValue == 0.0f && maxValue == 1.0f && stringLength == 2);
        if (isBool) value = (value > 0.5f) ? 1.0f : 0.0f;
        if (std::fabs(value - floatValue) < 1e-5f) return;

        char oldBuf[32]{};
        if (stringValue) strncpy_s(oldBuf, sizeof(oldBuf), stringValue, _TRUNCATE);
        const float oldFloat = floatValue;

        floatValue = value;
        intValue = static_cast<int>(std::lround(value));
        FormatString(value, isBool);

        if (callback) callback(this, oldBuf, oldFloat);
    }

    Variable* parent = this;
    const char* defaultValue = "1";
    char* stringValue = nullptr;
    int stringLength = 16;
    float floatValue = 1.0f;
    int intValue = 1;
    bool hasMin = true;
    float minValue = 0.0f;
    bool hasMax = true;
    float maxValue = 1.0f;
    Callback callback = nullptr;
};

static_assert(sizeof(CommandBase) == 0x18 && sizeof(Variable) == 0x48, "L4D2 x86 ConVar ABI");

} // namespace cvar_abi

struct PluginSettings {
    bool enabled = true;
    bool onlySurvivor = true;
    float posX = 0.78f;
    float posY = 0.14f;
    float scale = 1.0f;
    bool showBg = false;
    bool debugLog = false;
};

class SettingsManager {
public:
    using Logger = void (*)(const char*, ...);

    static constexpr int kVarCount = 7;

    enum VarId {
        VarEnabled = 0,
        VarOnlySurvivor = 1,
        VarPosX = 2,
        VarPosY = 3,
        VarScale = 4,
        VarShowBg = 5,
        VarDebugLog = 6
    };

    bool Init(const std::wstring& iniPath, Logger logFn) {
        iniPath_ = iniPath;
        logger_ = logFn;
        LoadFromIni();
        return true;
    }

    bool RegisterConVars(void* cvarSystem) {
        if (registeredAny_) return true;
        if (!cvarSystem) return false;

        void** vtable = *static_cast<void***>(cvarSystem);
        for (unsigned slot : { 5u, 6u, 7u, 12u, 18u }) {
            if (!cvar_abi::Executable(vtable[slot])) return false;
        }
        cvarSystem_ = cvarSystem;
        cvar_abi::g_dllIdentifier = cvar_abi::Virtual<int (__thiscall*)(void*)>(cvarSystem_, 5)(cvarSystem_);

        struct Spec {
            const char* name;
            const char* def;
            const char* help;
            float minV;
            float maxV;
            bool isBool;
        };
        static const Spec kSpecs[kVarCount] = {
            { "l4n_anne_wave_hud",           "1",    "Anne next-wave HUD: 0=off, 1=on", 0.0f, 1.0f, true },
            { "l4n_anne_wave_only_survivor", "1",    "1=only show for survivors when server hides wave HUD; 0=always show (spectator comparison)", 0.0f, 1.0f, true },
            { "l4n_anne_wave_x",             "0.78", "HUD X position ratio (0.00..0.95)", 0.0f, 0.95f, false },
            { "l4n_anne_wave_y",             "0.14", "HUD Y position ratio (0.00..0.95)", 0.0f, 0.95f, false },
            { "l4n_anne_wave_scale",         "1.00", "HUD font scale (0.70..2.00)", 0.70f, 2.00f, false },
            { "l4n_anne_wave_bg",            "0",    "HUD translucent backdrop: 0=transparent, 1=on", 0.0f, 1.0f, true },
            { "l4n_anne_wave_debug",         "0",    "Write diagnostic logs to AnneWaveHud.log: 0=off, 1=on", 0.0f, 1.0f, true },
        };

        using FindFn = cvar_abi::Variable* (__thiscall*)(void*, const char*);
        using RegFn  = void (__thiscall*)(void*, cvar_abi::CommandBase*);

        s_instance_ = this;
        for (int i = 0; i < kVarCount; ++i) {
            if (cvar_abi::Virtual<FindFn>(cvarSystem_, 12)(cvarSystem_, kSpecs[i].name)) {
                if (logger_) logger_("CVAR_COLLISION name=%s", kSpecs[i].name);
                continue;
            }
            auto& v = vars_[i];
            v.name = kSpecs[i].name;
            v.defaultValue = kSpecs[i].def;
            v.help = kSpecs[i].help;
            v.hasMin = true; v.minValue = kSpecs[i].minV;
            v.hasMax = true; v.maxValue = kSpecs[i].maxV;
            v.stringValue = strings_[i];
            v.stringLength = kSpecs[i].isBool ? 2 : 16;
            v.callback = &SettingsManager::OnVarChangedStatic;

            const float cur = CurrentFloat(static_cast<VarId>(i));
            v.floatValue = cur;
            v.intValue = static_cast<int>(std::lround(cur));
            v.FormatString(cur, kSpecs[i].isBool);

            cvar_abi::Virtual<RegFn>(cvarSystem_, 6)(cvarSystem_, &v);
            varReady_[i] = (cvar_abi::Virtual<FindFn>(cvarSystem_, 12)(cvarSystem_, kSpecs[i].name) == &v);
            if (varReady_[i]) registeredAny_ = true;
        }
        if (logger_) logger_("CVARS_READY registered=%d", registeredAny_ ? 1 : 0);
        return registeredAny_;
    }

    void Shutdown() {
        if (cvarSystem_) {
            using UnregFn = void (__thiscall*)(void*, cvar_abi::CommandBase*);
            for (int i = 0; i < kVarCount; ++i) {
                if (varReady_[i]) {
                    cvar_abi::Virtual<UnregFn>(cvarSystem_, 7)(cvarSystem_, &vars_[i]);
                    varReady_[i] = false;
                }
            }
        }
        cvarSystem_ = nullptr;
        registeredAny_ = false;
    }

    PluginSettings Snapshot() const {
        PluginSettings s;
        s.enabled      = enabled_.load();
        s.onlySurvivor = onlySurvivor_.load();
        s.posX         = posX_.load();
        s.posY         = posY_.load();
        s.scale        = scale_.load();
        s.showBg       = showBg_.load();
        s.debugLog     = debugLog_.load();
        return s;
    }

    bool ControlsReady() const { return varReady_[VarEnabled]; }
    bool LastSaveFailed() const { return saveFailed_.load(); }

    void ToggleEnabledFallback() {
        const bool next = !enabled_.load();
        enabled_.store(next);
        if (varReady_[VarEnabled]) vars_[VarEnabled].SetValue(next ? 1 : 0);
        else SaveToIni();
    }

    bool SaveToIni() {
        if (iniPath_.empty()) return false;
        const PluginSettings s = Snapshot();
        char body[512]{};
        const int len = _snprintf_s(body, sizeof(body), _TRUNCATE,
            "[AnneWaveHud]\r\n"
            "Enabled=%d\r\n"
            "OnlySurvivor=%d\r\n"
            "PosX=%.2f\r\n"
            "PosY=%.2f\r\n"
            "Scale=%.2f\r\n"
            "ShowBg=%d\r\n"
            "DebugLog=%d\r\n",
            s.enabled ? 1 : 0,
            s.onlySurvivor ? 1 : 0,
            s.posX, s.posY, s.scale,
            s.showBg ? 1 : 0,
            s.debugLog ? 1 : 0);
        if (len <= 0) return false;

        const std::wstring tmp = iniPath_ + L".tmp";
        DeleteFileW(tmp.c_str());
        HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) {
            saveFailed_.store(true);
            return false;
        }
        DWORD wrote = 0;
        bool ok = WriteFile(f, body, static_cast<DWORD>(len), &wrote, nullptr) != FALSE && wrote == static_cast<DWORD>(len);
        if (ok) ok = FlushFileBuffers(f) != FALSE;
        CloseHandle(f);
        if (ok) ok = MoveFileExW(tmp.c_str(), iniPath_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        if (!ok) DeleteFileW(tmp.c_str());
        saveFailed_.store(!ok);
        return ok;
    }

    void LoadFromIni() {
        if (iniPath_.empty()) return;
        enabled_.store(GetPrivateProfileIntW(L"AnneWaveHud", L"Enabled", 1, iniPath_.c_str()) != 0);
        onlySurvivor_.store(GetPrivateProfileIntW(L"AnneWaveHud", L"OnlySurvivor", 1, iniPath_.c_str()) != 0);
        showBg_.store(GetPrivateProfileIntW(L"AnneWaveHud", L"ShowBg", 0, iniPath_.c_str()) != 0);
        debugLog_.store(GetPrivateProfileIntW(L"AnneWaveHud", L"DebugLog", 0, iniPath_.c_str()) != 0);

        posX_.store(ReadIniFloat(L"PosX", 0.78f, 0.0f, 0.95f));
        posY_.store(ReadIniFloat(L"PosY", 0.14f, 0.0f, 0.95f));
        scale_.store(ReadIniFloat(L"Scale", 1.00f, 0.70f, 2.00f));
    }

private:
    float ReadIniFloat(const wchar_t* key, float def, float lo, float hi) const {
        wchar_t buf[32]{};
        GetPrivateProfileStringW(L"AnneWaveHud", key, L"", buf, 32, iniPath_.c_str());
        if (!buf[0]) return def;
        wchar_t* end = nullptr;
        const float v = std::wcstof(buf, &end);
        if (end == buf || !std::isfinite(v)) return def;
        return std::clamp(v, lo, hi);
    }

    float CurrentFloat(VarId id) const {
        switch (id) {
            case VarEnabled:      return enabled_.load() ? 1.0f : 0.0f;
            case VarOnlySurvivor: return onlySurvivor_.load() ? 1.0f : 0.0f;
            case VarPosX:         return posX_.load();
            case VarPosY:         return posY_.load();
            case VarScale:        return scale_.load();
            case VarShowBg:       return showBg_.load() ? 1.0f : 0.0f;
            case VarDebugLog:     return debugLog_.load() ? 1.0f : 0.0f;
        }
        return 0.0f;
    }

    static void OnVarChangedStatic(cvar_abi::IVariable* var, const char* oldStr, float oldVal) {
        if (s_instance_) s_instance_->OnVarChanged(var, oldStr, oldVal);
    }

    void OnVarChanged(cvar_abi::IVariable* var, const char* oldStr, float oldVal) {
        for (int i = 0; i < kVarCount; ++i) {
            if (var != static_cast<cvar_abi::IVariable*>(&vars_[i])) continue;
            const float fv = vars_[i].floatValue;
            switch (static_cast<VarId>(i)) {
                case VarEnabled:      enabled_.store(fv > 0.5f); break;
                case VarOnlySurvivor: onlySurvivor_.store(fv > 0.5f); break;
                case VarPosX:         posX_.store(std::clamp(fv, 0.0f, 0.95f)); break;
                case VarPosY:         posY_.store(std::clamp(fv, 0.0f, 0.95f)); break;
                case VarScale:        scale_.store(std::clamp(fv, 0.70f, 2.00f)); break;
                case VarShowBg:       showBg_.store(fv > 0.5f); break;
                case VarDebugLog:     debugLog_.store(fv > 0.5f); break;
            }
            SaveToIni();
            if (cvarSystem_ && vars_[i].registered) {
                using NotifyFn = void (__thiscall*)(void*, cvar_abi::Variable*, const char*, float);
                cvar_abi::Virtual<NotifyFn>(cvarSystem_, 18)(cvarSystem_, &vars_[i], oldStr, oldVal);
            }
            if (logger_) logger_("SETTING_CHANGED name=%s val=%.2f", vars_[i].name, fv);
            break;
        }
    }

    static inline SettingsManager* s_instance_ = nullptr;
    std::wstring iniPath_;
    Logger logger_ = nullptr;
    void* cvarSystem_ = nullptr;
    bool registeredAny_ = false;
    cvar_abi::Variable vars_[kVarCount]{};
    char strings_[kVarCount][16]{};
    bool varReady_[kVarCount]{};

    std::atomic<bool> enabled_{ true };
    std::atomic<bool> onlySurvivor_{ true };
    std::atomic<float> posX_{ 0.78f };
    std::atomic<float> posY_{ 0.14f };
    std::atomic<float> scale_{ 1.00f };
    std::atomic<bool> showBg_{ false };
    std::atomic<bool> debugLog_{ false };
    std::atomic<bool> saveFailed_{ false };
};

} // namespace anne_wave

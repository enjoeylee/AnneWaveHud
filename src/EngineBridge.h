#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <unordered_map>

#include "HudParser.h"
#include "Settings.h"
#include "WaveStateMachine.h"

namespace anne_wave {

// Public L4D2 x86 RecvTable / Engine / VGUI interfaces.
// Every vtable slot is verified against local Build 10097 engine/client/vgui2/vguimatsurface
// and matches _work/si_shared/ABI.md. No hardcoded host or entity offsets.
class EngineBridge {
public:
    using Logger = void (*)(const char*, ...);

    struct RecvTable;
    struct RecvProp {
        const char* name;
        int type;
        int flags;
        int stringSize;
        bool inArray;
        unsigned char pad[3];
        void* extra;
        RecvProp* arrayProp;
        void* arrayLengthProxy;
        void* proxy;
        void* tableProxy;
        RecvTable* table;
        int offset;
        int stride;
        int elements;
        const char* parentArray;
    };
    struct RecvTable {
        RecvProp* props;
        int count;
        void* decoder;
        const char* name;
        bool initialized;
        bool mainList;
    };
    struct ClientClass {
        void* create;
        void* createEvent;
        const char* name;
        RecvTable* table;
        ClientClass* next;
        int id;
    };
    static_assert(sizeof(RecvProp) == 60 && offsetof(RecvProp, tableProxy) == 36 &&
                  offsetof(RecvProp, table) == 40 && offsetof(RecvProp, offset) == 44,
                  "L4D2 x86 RecvProp ABI");

    struct PlayerInfo {
        std::uint64_t xuid;
        char name[32];
        int userId;
        char guid[33];
        unsigned char pad1[3];
        std::uint32_t friendsId;
        char friendsName[32];
        bool fakePlayer;
        bool isHltv;
        unsigned char pad2[2];
        std::uint32_t customFiles[4];
        unsigned char filesDownloaded;
        unsigned char pad3[7];
    };
    static_assert(sizeof(PlayerInfo) == 0x90 && offsetof(PlayerInfo, userId) == 0x28 &&
                  offsetof(PlayerInfo, fakePlayer) == 0x74,
                  "L4D2 x86 player_info_t ABI");

    using DataTableProxyFn = void (__cdecl*)(const RecvProp*, void**, void*, int);
    using PaintFn = void (__thiscall*)(void*, unsigned, bool, bool);
    using StudioShutdownFn = void (__thiscall*)(void*);

    EngineBridge() {
        InitializeCriticalSection(&lock_);
    }

    ~EngineBridge() {
        DeleteCriticalSection(&lock_);
    }

    void Attach(SettingsManager* settings, Logger logFn) {
        settings_ = settings;
        logger_ = logFn;
        s_instance_ = this;
    }

    void TryInstall() {
        if (stopping_) return;

        // Register public ConVars as soon as vstdlib is present
        if (settings_ && !settings_->ControlsReady()) {
            HMODULE vstdlib = GetModuleHandleA("vstdlib.dll");
            if (vstdlib) {
                void* cv = CreateInterface(vstdlib, "VEngineCvar007");
                if (cv) settings_->RegisterConVars(cv);
            }
        }

        // Hook VStudioRender026::Shutdown (slot 4) for clean teardown on process exit
        if (!shutdownSlot_) {
            HMODULE studio = GetModuleHandleA("studiorender.dll");
            if (studio) {
                void* sr = CreateInterface(studio, "VStudioRender026");
                if (sr) {
                    void** slot = *static_cast<void***>(sr) + 4;
                    if (cvar_abi::Executable(*slot)) {
                        previousShutdown_ = reinterpret_cast<StudioShutdownFn>(*slot);
                        if (cvar_abi::SwapSlot(slot, reinterpret_cast<void*>(previousShutdown_),
                                               reinterpret_cast<void*>(&OnStudioShutdownStatic))) {
                            shutdownSlot_ = slot;
                            Log("LIFECYCLE_READY");
                        }
                    }
                }
            }
        }

        if (installed_) return;

        HMODULE cl = GetModuleHandleA("client.dll");
        HMODULE en = GetModuleHandleA("engine.dll");
        HMODULE pa = GetModuleHandleA("vgui2.dll");
        HMODULE su = GetModuleHandleA("vguimatsurface.dll");
        if (!cl || !en || !pa || !su) return;

        client_   = CreateInterface(cl, "VClient016");
        entities_ = CreateInterface(cl, "VClientEntityList003");
        engine_   = CreateInterface(en, "VEngineClient013");
        events_   = CreateInterface(en, "GAMEEVENTSMANAGER002");
        panel_    = CreateInterface(pa, "VGUI_Panel009");
        surface_  = CreateInterface(su, "VGUI_Surface031");

        if (!client_ || !entities_ || !engine_ || !events_ || !panel_ || !surface_) return;

        void** pTable = *static_cast<void***>(panel_);
        if (!pTable || !cvar_abi::Executable(pTable[41])) {
            Log("ABI_REJECT invalid VGUI_Panel009::PaintTraverse");
            return;
        }
        panelTable_ = pTable;
        previousPaint_ = reinterpret_cast<PaintFn>(pTable[41]);

        if (!RegisterEvents()) {
            if (!loggedEventsReject_) {
                const ULONGLONG nowMs = GetTickCount64();
                if (firstEventRetryMs_ == 0) firstEventRetryMs_ = nowMs;
                else if (nowMs - firstEventRetryMs_ >= 5000) {
                    loggedEventsReject_ = true;
                    Log("EVENTS_REJECT failed to register game event listeners");
                }
            }
            return;
        }

        if (!cvar_abi::SwapSlot(panelTable_ + 41, reinterpret_cast<void*>(previousPaint_),
                                reinterpret_cast<void*>(&OnPaintStatic))) {
            UnregisterEvents();
            Log("PAINT_HOOK_FAILED");
            return;
        }

        installed_ = true;
        Log("BRIDGE_READY client=%p entities=%p engine=%p panel=%p surface=%p",
            client_, entities_, engine_, panel_, surface_);
    }

    void Shutdown() {
        if (stopping_) return;
        stopping_ = true;

        if (shutdownSlot_ && previousShutdown_) {
            cvar_abi::SwapSlot(shutdownSlot_, reinterpret_cast<void*>(&OnStudioShutdownStatic),
                               reinterpret_cast<void*>(previousShutdown_));
            shutdownSlot_ = nullptr;
        }
        if (installed_ && panelTable_ && previousPaint_) {
            cvar_abi::SwapSlot(panelTable_ + 41, reinterpret_cast<void*>(&OnPaintStatic),
                               reinterpret_cast<void*>(previousPaint_));
            installed_ = false;
        }
        UnregisterEvents();
        if (settings_) settings_->Shutdown();
        Log("BRIDGE_SHUTDOWN");
    }

    bool IsReady() const { return installed_; }

    // Safe snapshot for l4n menu status callback
    std::string FormatStatusMenu() {
        EnterCriticalSection(&lock_);
        const WaveDisplay disp = machine_.GetDisplay(gameClock_);
        const ParsedHudInfo hud = lastHud_;
        const bool inGame = wasInGame_;
        const bool ready = installed_;
        const bool resAliveOk = everSawInfectedResourceAlive_;
        const bool grOk = (gameRulesProp_ != nullptr && gameRulesProp_->tableProxy != nullptr);
        const bool saveFail = settings_ ? settings_->LastSaveFailed() : false;
        LeaveCriticalSection(&lock_);

        const char* phaseName = "--";
        switch (disp.phase) {
            case WavePhase::Idle:         phaseName = u8"安全屋/未开波"; break;
            case WavePhase::Syncing:      phaseName = u8"同步中(等待下一波)"; break;
            case WavePhase::KillPhase:    phaseName = u8"击杀阶段"; break;
            case WavePhase::Countdown:    phaseName = u8"倒计时"; break;
            case WavePhase::AntiBaitHold: phaseName = u8"Anti-Bait拦截中"; break;
        }

        char buf[768]{};
        if (saveFail) {
            _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                u8"\"状态：INI保存失败，请检查 plugins 目录写入权限\" { }");
        } else if (!ready) {
            _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                u8"\"状态：接口等待中(进图后自动就绪)\" { }");
        } else if (!inGame) {
            _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                u8"\"状态：已就绪(未在局内) | GameRules=%d\" { }", grOk ? 1 : 0);
        } else {
            _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                u8"\"状态：%s | %d特%d秒 | AI:%d | 场上%d/%d | Wave#%d | ResAlive=%d\" { }",
                phaseName,
                hud.siLimit, hud.spawnInterval, hud.aiLevel,
                disp.aliveSpecials, disp.siLimit, disp.waveIndex,
                resAliveOk ? 1 : 0);
        }
        return std::string(buf);
    }

private:
    class EventSink {
    public:
        virtual ~EventSink() = default;
        virtual void FireGameEvent(void* event) {
            if (s_instance_) s_instance_->OnGameEvent(event);
        }
        virtual int GetEventDebugID() { return 42; }
    };

    struct PlayerFields {
        int health = -1;
        int maxHealth = -1;
        int lifeState = -1;
        int zombieClass = -1;
        int isGhost = -1;
        int teamNum = -1;
        int ragdoll = -1;
        int origin = -1;
        int reviveCount = -1;
        int isIncap = -1;
        int isHanging = -1;
        int isFalling = -1;
        int tongueOwner = -1;
        int pounceAttacker = -1;
        int jockeyAttacker = -1;
        int carryAttacker = -1;
        int pummelAttacker = -1;
        int itTimestamp = -1;
    };

    struct ResourceFields {
        int hasLeftSafeArea = -1;
        int isFinale = -1;
        int connected[kMaxClientSlots]{};
        int alive[kMaxClientSlots]{};
        int team[kMaxClientSlots]{};
        int maxHealth[kMaxClientSlots]{};
        int isGhost[kMaxClientSlots]{};
        int isIncap[kMaxClientSlots]{};
        int firstAidSlot[kMaxClientSlots]{};
        int pillsSlot[kMaxClientSlots]{};

        void Reset() {
            hasLeftSafeArea = -1;
            isFinale = -1;
            for (int i = 0; i < kMaxClientSlots; ++i) {
                connected[i] = alive[i] = team[i] = maxHealth[i] =
                isGhost[i] = isIncap[i] = firstAidSlot[i] = pillsSlot[i] = -1;
            }
        }
    };

    template<class F>
    static F V(void* obj, unsigned slot) {
        return reinterpret_cast<F>((*static_cast<void***>(obj))[slot]);
    }

    static void* CreateInterface(HMODULE mod, const char* name) {
        if (!mod) return nullptr;
        auto fn = reinterpret_cast<void* (__cdecl*)(const char*, int*)>(GetProcAddress(mod, "CreateInterface"));
        return fn ? fn(name, nullptr) : nullptr;
    }

    void Log(const char* fmt, ...) {
        if (!logger_) return;
        char msg[1024]{};
        va_list ap;
        va_start(ap, fmt);
        _vsnprintf_s(msg, sizeof(msg), _TRUNCATE, fmt, ap);
        va_end(ap);
        logger_("%s", msg);
    }

    void DebugLog(const char* fmt, ...) {
        if (!logger_ || !settings_ || !settings_->Snapshot().debugLog) return;
        char msg[1024]{};
        va_list ap;
        va_start(ap, fmt);
        _vsnprintf_s(msg, sizeof(msg), _TRUNCATE, fmt, ap);
        va_end(ap);
        logger_("[DBG] %s", msg);
    }

    // ---- RecvTable helpers ----
    static bool HasTable(RecvTable* t, const char* name, int depth = 0) {
        if (!t || depth > 24 || t->count < 0 || t->count > 2048) return false;
        if (t->name && std::strcmp(t->name, name) == 0) return true;
        for (int i = 0; i < t->count; ++i) {
            if (HasTable(t->props[i].table, name, depth + 1)) return true;
        }
        return false;
    }

    static int FindPropOffset(RecvTable* t, const char* name, int depth = 0) {
        if (!t || depth > 24 || t->count < 0 || t->count > 2048) return -1;
        for (int i = 0; i < t->count; ++i) {
            const RecvProp& p = t->props[i];
            if (p.name && std::strcmp(p.name, name) == 0) return p.offset;
        }
        for (int i = 0; i < t->count; ++i) {
            const RecvProp& p = t->props[i];
            if (p.table && p.offset >= 0) {
                const int sub = FindPropOffset(p.table, name, depth + 1);
                if (sub >= 0) return p.offset + sub;
            }
        }
        return -1;
    }

    static const RecvProp* FindPropPtr(RecvTable* t, const char* name, int depth = 0) {
        if (!t || depth > 24 || t->count < 0 || t->count > 2048) return nullptr;
        for (int i = 0; i < t->count; ++i) {
            const RecvProp& p = t->props[i];
            if (p.name && std::strcmp(p.name, name) == 0) return &p;
        }
        for (int i = 0; i < t->count; ++i) {
            if (t->props[i].table) {
                if (const RecvProp* hit = FindPropPtr(t->props[i].table, name, depth + 1)) return hit;
            }
        }
        return nullptr;
    }

    static int FindNestedPropOffset(RecvTable* t, const char* parentName, const char* childName) {
        const RecvProp* parent = FindPropPtr(t, parentName);
        if (!parent || !parent->table || parent->offset < 0) return -1;
        const int sub = FindPropOffset(parent->table, childName);
        return (sub >= 0) ? (parent->offset + sub) : -1;
    }

    static void FindArrayOffsets(RecvTable* t, const char* arrayName, int* outOffsets, int maxCount,
                                 int* outStrSizes = nullptr, int baseOff = 0, int depth = 0) {
        if (!t || depth > 24 || t->count < 0 || t->count > 2048) return;
        for (int i = 0; i < t->count; ++i) {
            const RecvProp& p = t->props[i];
            if (!p.table) continue;
            const int curBase = baseOff + std::max(0, p.offset);
            if (p.name && std::strcmp(p.name, arrayName) == 0) {
                RecvTable* arr = p.table;
                if (arr && arr->count > 0 && arr->count <= 512) {
                    for (int j = 0; j < arr->count; ++j) {
                        const RecvProp& elem = arr->props[j];
                        if (!elem.name || !std::isdigit(static_cast<unsigned char>(elem.name[0]))) continue;
                        const int idx = std::atoi(elem.name);
                        if (idx >= 0 && idx < maxCount) {
                            outOffsets[idx] = curBase + elem.offset;
                            if (outStrSizes) outStrSizes[idx] = elem.stringSize;
                        }
                    }
                }
                return;
            }
            FindArrayOffsets(p.table, arrayName, outOffsets, maxCount, outStrSizes, curBase, depth + 1);
        }
    }

    static const RecvProp* FindPropPtrWithBase(RecvTable* t, const char* name, int& outBase,
                                               int baseOff = 0, int depth = 0) {
        if (!t || depth > 24 || t->count < 0 || t->count > 2048) return nullptr;
        for (int i = 0; i < t->count; ++i) {
            const RecvProp& p = t->props[i];
            if (p.name && std::strcmp(p.name, name) == 0) {
                outBase = baseOff;
                return &p;
            }
        }
        for (int i = 0; i < t->count; ++i) {
            const RecvProp& p = t->props[i];
            if (p.table) {
                const int subBase = baseOff + std::max(0, p.offset);
                if (const RecvProp* hit = FindPropPtrWithBase(p.table, name, outBase, subBase, depth + 1)) {
                    return hit;
                }
            }
        }
        return nullptr;
    }

    static void FindStringArrayOffsets(RecvTable* t, const char* arrayName, const char* elem0Name,
                                       int* outOffsets, int maxCount, int* outStrSizes) {
        FindArrayOffsets(t, arrayName, outOffsets, maxCount, outStrSizes);
        if (maxCount > 0 && outOffsets[0] >= 0) return;

        int arrBase = 0;
        const RecvProp* arrProp = FindPropPtrWithBase(t, arrayName, arrBase);
        int elemBase = 0;
        const RecvProp* elem0 = FindPropPtrWithBase(t, elem0Name, elemBase);
        if (!elem0 && arrProp && arrProp->arrayProp) {
            elem0 = arrProp->arrayProp;
            elemBase = arrBase;
        }
        if (!elem0 || elem0->offset < 0) return;

        int stride = (arrProp && arrProp->stride > 0) ? arrProp->stride : elem0->stringSize;
        if (stride <= 0) stride = 128;
        const int count = (arrProp && arrProp->elements > 0) ? std::min(maxCount, arrProp->elements) : maxCount;
        const int strSize = (elem0->stringSize > 0) ? std::min(elem0->stringSize, stride) : stride;
        for (int i = 0; i < count; ++i) {
            outOffsets[i] = elemBase + elem0->offset + i * stride;
            if (outStrSizes) outStrSizes[i] = strSize;
        }
    }

    static int ReadInt(const void* base, int off, int fallback = 0) {
        return (base && off >= 0) ? *reinterpret_cast<const int*>(static_cast<const char*>(base) + off) : fallback;
    }
    static bool ReadBool(const void* base, int off) {
        return (base && off >= 0) && (*reinterpret_cast<const unsigned char*>(static_cast<const char*>(base) + off) != 0);
    }
    static float ReadFloat(const void* base, int off, float fallback = 0.0f) {
        return (base && off >= 0) ? *reinterpret_cast<const float*>(static_cast<const char*>(base) + off) : fallback;
    }
    static void ReadVec3(const void* base, int off, float out[3]) {
        if (!base || off < 0) { out[0] = out[1] = out[2] = 0.0f; return; }
        std::memcpy(out, static_cast<const char*>(base) + off, 12);
    }

    void* GetEntity(int index) const {
        return V<void* (__thiscall*)(void*, int)>(entities_, 3)(entities_, index);
    }
    static ClientClass* GetEntityClass(void* entity) {
        void* net = static_cast<char*>(entity) + 8;
        return V<ClientClass* (__thiscall*)(void*)>(net, 1)(net);
    }
    static bool IsDormant(void* entity) {
        void* net = static_cast<char*>(entity) + 8;
        return V<bool (__thiscall*)(void*)>(net, 7)(net);
    }

    void ResolveClasses() {
        playerClasses_.clear();
        resourceClass_ = nullptr;
        resourceFields_.Reset();
        finaleTriggerClass_ = nullptr;
        finaleTriggerStateOff_ = -1;
        finaleTriggerEntIdx_ = -1;
        lastFinaleScanMs_ = 0;
        gameRulesProp_ = nullptr;
        for (int i = 0; i < 15; ++i) { hudSlotOff_[i] = -1; hudSlotSize_[i] = 0; }

        ClientClass* c = V<ClientClass* (__thiscall*)(void*)>(client_, 7)(client_);
        for (int n = 0; c && n < 2048; ++n, c = c->next) {
            if (!c->table) continue;

            if (HasTable(c->table, "DT_TerrorGameRulesProxy")) {
                const RecvProp* grProp = FindPropPtr(c->table, "terror_gamerules_data");
                if (grProp && grProp->table && cvar_abi::Executable(grProp->tableProxy)) {
                    gameRulesProp_ = grProp;
                    FindStringArrayOffsets(grProp->table, "m_szScriptedHUDStringSet", "m_szScriptedHUDStringSet[0]",
                                           hudSlotOff_, 15, hudSlotSize_);
                    Log("RESOLVE_GAMERULES tableProxy=%p slot0=%x slot1=%x size1=%d",
                        grProp->tableProxy, hudSlotOff_[0], hudSlotOff_[1], hudSlotSize_[1]);
                }
            }

            if (HasTable(c->table, "DT_TerrorPlayerResource")) {
                resourceClass_ = c;
                resourceFields_.hasLeftSafeArea = FindPropOffset(c->table, "m_hasAnySurvivorLeftSafeArea");
                resourceFields_.isFinale        = FindPropOffset(c->table, "m_isFinale");
                FindArrayOffsets(c->table, "m_bConnected",      resourceFields_.connected,    kMaxClientSlots);
                FindArrayOffsets(c->table, "m_bAlive",          resourceFields_.alive,        kMaxClientSlots);
                FindArrayOffsets(c->table, "m_iTeam",           resourceFields_.team,         kMaxClientSlots);
                FindArrayOffsets(c->table, "m_maxHealth",       resourceFields_.maxHealth,    kMaxClientSlots);
                FindArrayOffsets(c->table, "m_isGhost",         resourceFields_.isGhost,      kMaxClientSlots);
                FindArrayOffsets(c->table, "m_isIncapacitated", resourceFields_.isIncap,      kMaxClientSlots);
                FindArrayOffsets(c->table, "m_firstAidSlot",    resourceFields_.firstAidSlot, kMaxClientSlots);
                FindArrayOffsets(c->table, "m_pillsSlot",       resourceFields_.pillsSlot,    kMaxClientSlots);
                Log("RESOLVE_RESOURCE class=%s leftSafe=%x finale=%x team1=%x alive1=%x maxhp1=%x",
                    c->name, resourceFields_.hasLeftSafeArea, resourceFields_.isFinale,
                    resourceFields_.team[1], resourceFields_.alive[1], resourceFields_.maxHealth[1]);
            }

            if (HasTable(c->table, "DT_FinaleTrigger")) {
                finaleTriggerClass_ = c;
                finaleTriggerStateOff_ = FindPropOffset(c->table, "m_triggerState");
                Log("RESOLVE_FINALE_TRIGGER class=%s state=%x", c->name, finaleTriggerStateOff_);
            }

            if (HasTable(c->table, "DT_TerrorPlayer")) {
                PlayerFields f;
                f.health         = FindPropOffset(c->table, "m_iHealth");
                f.maxHealth      = FindPropOffset(c->table, "m_iMaxHealth");
                f.lifeState      = FindPropOffset(c->table, "m_lifeState");
                f.zombieClass    = FindPropOffset(c->table, "m_zombieClass");
                f.isGhost        = FindPropOffset(c->table, "m_isGhost");
                f.teamNum        = FindPropOffset(c->table, "m_iTeamNum");
                f.ragdoll        = FindPropOffset(c->table, "m_bClientSideRagdoll");
                f.origin         = FindPropOffset(c->table, "m_vecOrigin");
                f.reviveCount    = FindPropOffset(c->table, "m_currentReviveCount");
                f.isIncap        = FindPropOffset(c->table, "m_isIncapacitated");
                f.isHanging      = FindPropOffset(c->table, "m_isHangingFromLedge");
                f.isFalling      = FindPropOffset(c->table, "m_isFallingFromLedge");
                f.tongueOwner    = FindPropOffset(c->table, "m_tongueOwner");
                f.pounceAttacker = FindPropOffset(c->table, "m_pounceAttacker");
                f.jockeyAttacker = FindPropOffset(c->table, "m_jockeyAttacker");
                f.carryAttacker  = FindPropOffset(c->table, "m_carryAttacker");
                f.pummelAttacker = FindPropOffset(c->table, "m_pummelAttacker");
                f.itTimestamp    = FindNestedPropOffset(c->table, "m_itTimer", "m_timestamp");
                if (playerClasses_.empty()) {
                    Log("RESOLVE_PLAYER class=%s hp=%x life=%x zc=%x ghost=%x itTs=%x",
                        c->name, f.health, f.lifeState, f.zombieClass, f.isGhost, f.itTimestamp);
                }
                playerClasses_.emplace(c, f);
            }
        }
    }

    void* FindPlayerResourceEntity() const {
        if (!resourceClass_) return nullptr;
        const int highest = std::min(4095, V<int (__thiscall*)(void*)>(entities_, 6)(entities_));
        for (int i = 1; i <= highest; ++i) {
            void* e = GetEntity(i);
            if (e && GetEntityClass(e) == resourceClass_) return e;
        }
        return nullptr;
    }

    // Mirror Anne event_pressure.inc's HookSingleEntityOutput(trigger_finale, "UseStart")
    // using the public client-networked DT_FinaleTrigger::m_triggerState prop:
    //   0=STATE_READY_FOR_FIRST_USE, 1=STATE_DELAY_BETWEEN_USES (1st E pressed / radio dialogue),
    //   2=STATE_READY_FOR_FINALE_USE (can be initial state on 1-press finales),
    //   3=STATE_DELAY_BEFORE_FINALE (2nd E pressed), 4=STATE_USED (finale running).
    bool IsFinaleTriggerUsed(ULONGLONG tickMs) {
        if (!finaleTriggerClass_ || finaleTriggerStateOff_ < 0) return false;
        void* e = (finaleTriggerEntIdx_ > 0) ? GetEntity(finaleTriggerEntIdx_) : nullptr;
        if (!e || GetEntityClass(e) != finaleTriggerClass_) {
            finaleTriggerEntIdx_ = -1;
            if (lastFinaleScanMs_ != 0 && (tickMs - lastFinaleScanMs_) < 500) return false;
            lastFinaleScanMs_ = tickMs;
            const int highest = std::min(4095, V<int (__thiscall*)(void*)>(entities_, 6)(entities_));
            for (int i = 1; i <= highest; ++i) {
                void* cand = GetEntity(i);
                if (cand && GetEntityClass(cand) == finaleTriggerClass_) {
                    finaleTriggerEntIdx_ = i;
                    e = cand;
                    break;
                }
            }
        }
        if (!e) return false;
        const int state = ReadInt(e, finaleTriggerStateOff_, 0);
        return state == 1 || state == 3 || state == 4;
    }

    void* GetGameRulesPtr() const {
        if (!gameRulesProp_ || !cvar_abi::Executable(gameRulesProp_->tableProxy)) return nullptr;
        void* gr = nullptr;
        reinterpret_cast<DataTableProxyFn>(gameRulesProp_->tableProxy)(gameRulesProp_, &gr, nullptr, 0);
        return gr;
    }

    ParsedHudInfo ReadServerHudSlots() {
        ParsedHudInfo info;
        void* gr = GetGameRulesPtr();
        if (!gr) return info;

        char bufs[15][128]{};
        const char* ptrs[15]{};
        for (int i = 0; i < 15; ++i) {
            if (hudSlotOff_[i] >= 0) {
                const int cap = (hudSlotSize_[i] > 0 && hudSlotSize_[i] < 128) ? hudSlotSize_[i] : 127;
                const char* src = static_cast<const char*>(gr) + hudSlotOff_[i];
                std::memcpy(bufs[i], src, static_cast<size_t>(cap));
                bufs[i][cap] = '\0';
            }
            ptrs[i] = bufs[i];
        }
        return ParseAllHudSlots(ptrs);
    }

    // ---- Game Events ----
    bool RegisterEvents() {
        static const char* const kEvents[] = {
            "round_start", "round_end", "mission_lost", "finale_win", "map_transition",
            "player_left_start_area", "player_left_safe_area",
            "player_spawn", "player_death", "tank_spawn",
            "player_now_it", "player_no_longer_it",
            "lunge_pounce", "tongue_grab", "charger_charge_start", "jockey_ride",
            "player_incapacitated", "player_ledge_grab", "player_hurt",
            "create_panic_event", "panic_event_finished", "triggered_car_alarm",
            "finale_start", "finale_radio_start", "gauntlet_finale_start"
        };
        using AddFn = bool (__thiscall*)(void*, EventSink*, const char*, bool);
        bool okAny = false;
        for (const char* ev : kEvents) {
            if (V<AddFn>(events_, 3)(events_, &eventSink_, ev, false)) okAny = true;
        }
        eventsRegistered_ = okAny;
        return okAny;
    }

    void UnregisterEvents() {
        if (eventsRegistered_ && events_) {
            V<void (__thiscall*)(void*, EventSink*)>(events_, 5)(events_, &eventSink_);
        }
        eventsRegistered_ = false;
    }

    void OnGameEvent(void* event) {
        if (!event || stopping_) return;
        const char* name = V<const char* (__thiscall*)(void*)>(event, 1)(event);
        if (!name) return;

        EnterCriticalSection(&lock_);
        if (engine_ && wasInGame_) AdvanceClock();
        const double now = gameClock_;

        if (std::strcmp(name, "round_start") == 0) {
            machine_.OnRoundStart();
            finaleTriggerEntIdx_ = -1;
            lastFinaleScanMs_ = 0;
            DebugLog("EVENT round_start t=%.2f", now);
        } else if (std::strcmp(name, "round_end") == 0 ||
                   std::strcmp(name, "mission_lost") == 0 ||
                   std::strcmp(name, "finale_win") == 0 ||
                   std::strcmp(name, "map_transition") == 0) {
            machine_.OnRoundEnd();
            finaleTriggerEntIdx_ = -1;
            lastFinaleScanMs_ = 0;
            DebugLog("EVENT %s t=%.2f", name, now);
        } else if (std::strcmp(name, "player_left_start_area") == 0) {
            machine_.OnLeftSafeArea(now);
            DebugLog("EVENT player_left_start_area t=%.2f", now);
        } else if (std::strcmp(name, "player_left_safe_area") == 0) {
            machine_.OnLeftSafeAreaHint(now);
            DebugLog("EVENT player_left_safe_area t=%.2f", now);
        } else if (std::strcmp(name, "create_panic_event") == 0) {
            machine_.OnPanicEventStart(now);
            DebugLog("EVENT create_panic_event t=%.2f", now);
        } else if (std::strcmp(name, "triggered_car_alarm") == 0) {
            machine_.OnAlarmCarStart(now);
            DebugLog("EVENT triggered_car_alarm t=%.2f", now);
        } else if (std::strcmp(name, "panic_event_finished") == 0) {
            machine_.OnPanicEventFinished();
            DebugLog("EVENT panic_event_finished t=%.2f", now);
        } else if (std::strcmp(name, "finale_start") == 0 ||
                   std::strcmp(name, "finale_radio_start") == 0 ||
                   std::strcmp(name, "gauntlet_finale_start") == 0) {
            machine_.OnFinaleStart(now);
            DebugLog("EVENT %s t=%.2f", name, now);
        } else if (std::strcmp(name, "tank_spawn") == 0) {
            const int uid = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "userid", 0);
            const int slot = (uid > 0 && engine_) ? V<int (__thiscall*)(void*, int)>(engine_, 9)(engine_, uid) : 0;
            if (slot > 0) machine_.OnTankSpawn(slot, uid, now);
            DebugLog("EVENT tank_spawn uid=%d slot=%d t=%.2f", uid, slot, now);
        } else if (std::strcmp(name, "player_spawn") == 0) {
            const int uid = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "userid", 0);
            const int slot = (uid > 0 && engine_) ? V<int (__thiscall*)(void*, int)>(engine_, 9)(engine_, uid) : 0;
            if (slot > 0 && slot < kMaxClientSlots) {
                HandlePlayerSpawnEvent(slot, uid, now);
            } else if (uid > 0) {
                machine_.OnUnresolvedPlayerSpawn(uid, now);
                DebugLog("EVENT player_spawn UNRESOLVED uid=%d t=%.2f", uid, now);
            }
        } else if (std::strcmp(name, "player_now_it") == 0) {
            const int uid = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "userid", 0);
            const int slot = (uid > 0 && engine_) ? V<int (__thiscall*)(void*, int)>(engine_, 9)(engine_, uid) : 0;
            if (slot > 0 && slot < kMaxClientSlots) {
                machine_.OnPlayerBiled(slot, now);
                DebugLog("EVENT player_now_it uid=%d slot=%d t=%.2f", uid, slot, now);
            }
        } else if (std::strcmp(name, "player_no_longer_it") == 0) {
            const int uid = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "userid", 0);
            const int slot = (uid > 0 && engine_) ? V<int (__thiscall*)(void*, int)>(engine_, 9)(engine_, uid) : 0;
            if (slot > 0 && slot < kMaxClientSlots) {
                machine_.OnPlayerNoLongerBiled(slot);
                DebugLog("EVENT player_no_longer_it uid=%d slot=%d t=%.2f", uid, slot, now);
            }
        } else if (std::strcmp(name, "lunge_pounce") == 0 ||
                   std::strcmp(name, "tongue_grab") == 0 ||
                   std::strcmp(name, "charger_charge_start") == 0 ||
                   std::strcmp(name, "jockey_ride") == 0 ||
                   std::strcmp(name, "player_incapacitated") == 0 ||
                   std::strcmp(name, "player_ledge_grab") == 0) {
            machine_.OnLureEngaged(now);
            DebugLog("EVENT %s t=%.2f", name, now);
        } else if (std::strcmp(name, "player_hurt") == 0) {
            const int dmg = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "dmg_health", 0);
            if (dmg > 0) {
                const int uid = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "userid", 0);
                const int att = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "attacker", 0);
                const int vSlot = (uid > 0 && engine_) ? V<int (__thiscall*)(void*, int)>(engine_, 9)(engine_, uid) : 0;
                const int aSlot = (att > 0 && engine_) ? V<int (__thiscall*)(void*, int)>(engine_, 9)(engine_, att) : 0;
                if (vSlot > 0 && vSlot < kMaxClientSlots) {
                    machine_.OnPlayerHurt(vSlot, aSlot, dmg, now);
                }
            }
        } else if (std::strcmp(name, "player_death") == 0) {
            const bool aborted = V<bool (__thiscall*)(void*, const char*, bool)>(event, 5)(event, "abort", false);
            if (!aborted) {
                const int uid = V<int (__thiscall*)(void*, const char*, int)>(event, 6)(event, "userid", 0);
                const int slot = (uid > 0 && engine_) ? V<int (__thiscall*)(void*, int)>(engine_, 9)(engine_, uid) : 0;
                if (slot > 0 && slot < kMaxClientSlots) {
                    machine_.OnPlayerDeath(slot, uid, now);
                    DebugLog("EVENT player_death uid=%d slot=%d t=%.2f alive=%d",
                             uid, slot, now, machine_.CountAliveNormalSi());
                }
            }
        }

        LeaveCriticalSection(&lock_);
    }

    void HandlePlayerSpawnEvent(int slot, int uid, double now) {
        bool isInfected = false;
        bool isTank = false;
        bool isGhost = false;
        int zc = 0;

        // 1. Check GetPlayerInfo bot name first ("Smoker", "(1)Hunter", "Tank", etc.)
        // because on fresh SI spawn ticks DT_TerrorPlayerResource::m_iTeam may still be transiently 0/1.
        int inferredFromName = 0;
        PlayerInfo pinfo{};
        const bool infoOk = V<bool (__thiscall*)(void*, int, PlayerInfo*)>(engine_, 8)(engine_, slot, &pinfo);
        if (infoOk) {
            if (pinfo.fakePlayer) {
                inferredFromName = InferSiClassFromBotName(pinfo.name);
                if (inferredFromName >= 1 && inferredFromName <= 6) {
                    isInfected = true;
                    zc = inferredFromName;
                } else if (inferredFromName == 8) {
                    isInfected = true;
                    isTank = true;
                    zc = 8;
                }
            }
        }

        const bool isNonSurvivorBot = infoOk && pinfo.fakePlayer && !IsKnownSurvivorBotName(pinfo.name);

        // 2. Check entity if present
        bool explicitNonInfected = false;
        if (void* e = GetEntity(slot)) {
            auto it = playerClasses_.find(GetEntityClass(e));
            if (it != playerClasses_.end()) {
                const PlayerFields& f = it->second;
                const bool dormant = IsDormant(e);
                const int team = ReadInt(e, f.teamNum, 0);
                if (team == 3) isInfected = true;
                else if (team == 2 && inferredFromName == 0) {
                    explicitNonInfected = true;
                    machine_.OnPlayerSpawn(slot, uid, false, false, false, now);
                    return;
                } else if (team == 1 && inferredFromName == 0 && (!isNonSurvivorBot || !dormant)) {
                    explicitNonInfected = true;
                    machine_.OnPlayerSpawn(slot, uid, false, false, false, now);
                    return;
                }
                const int eZc = ReadInt(e, f.zombieClass, 0);
                if (eZc >= 1 && eZc <= 8) zc = eZc;
                if (zc == 8) isTank = true;
                if (!dormant) {
                    if ((zc == 0 || zc == 8) && ReadInt(e, f.maxHealth, 0) >= 1500) isTank = true;
                    isGhost = ReadBool(e, f.isGhost);
                }
            }
        }

        // 3. Check DT_TerrorPlayerResource (do NOT read m_maxHealth here: Valve does not clear
        //    DT_TerrorPlayerResource::m_maxHealth across Tank bot disconnects or mission_lost
        //    restarts, which falsely tags a normal SI reusing an old Tank slot as a phantom Tank).
        if (void* res = FindPlayerResourceEntity()) {
            const int team = ReadInt(res, resourceFields_.team[slot], 0);
            if (team == 3) isInfected = true;
            else if (team == 2 && !isInfected && inferredFromName == 0) {
                explicitNonInfected = true;
                machine_.OnPlayerSpawn(slot, uid, false, false, false, now);
                return;
            } else if (team == 1 && !isInfected && inferredFromName == 0 && !isNonSurvivorBot) {
                explicitNonInfected = true;
                machine_.OnPlayerSpawn(slot, uid, false, false, false, now);
                return;
            }
            if (resourceFields_.isGhost[slot] >= 0 && ReadBool(res, resourceFields_.isGhost[slot])) {
                isGhost = true;
            }
        }

        // 4. Bridge L4D2's ~0.3-0.4s CTerrorPlayerResource broadcast interval on wave bursts:
        //    when player_spawn arrives for a brand-new bot slot whose team is still transiently 0
        //    (not Survivor/Spectator), count it immediately instead of lagging 0.4s behind Server.
        if (!isInfected && !explicitNonInfected) {
            if (infoOk && pinfo.fakePlayer && !IsKnownSurvivorBotName(pinfo.name)) {
                isInfected = true;
            } else if (!infoOk && machine_.HasActiveRoundOrLeftSafe()) {
                isInfected = true;
            }
        }

        if (isInfected) {
            // Reconcile slots immediately BEFORE handling the spawn event so that a
            // same-frame KickClient("Teleport SI") + L4D2_SpawnSpecial pair always queues
            // its teleport token before HandleNormalSiSpawn runs (eliminates 50ms poll race).
            if (!isTank && !isGhost) {
                QuickReconcileBeforeSpawn(slot, uid, now);
            }
            machine_.OnPlayerSpawn(slot, uid, true, isTank, isGhost, now, zc);
            DebugLog("EVENT player_spawn SI slot=%d uid=%d zc=%d tank=%d ghost=%d t=%.2f alive=%d",
                     slot, uid, zc, isTank ? 1 : 0, isGhost ? 1 : 0, now, machine_.CountAliveNormalSi());
        }
    }

    void QuickReconcileBeforeSpawn(int spawningSlot, int spawningUid, double now) {
        if (!engine_) return;
        void* res = FindPlayerResourceEntity();
        const int maxClients = std::clamp(V<int (__thiscall*)(void*)>(engine_, 21)(engine_), 1, kMaxClientSlots - 1);
        SlotObservation obs[kMaxClientSlots]{};
        for (int i = 1; i <= maxClients; ++i) {
            PlayerInfo pinfo{};
            const bool infoOk = V<bool (__thiscall*)(void*, int, PlayerInfo*)>(engine_, 8)(engine_, i, &pinfo);
            const bool resConn = res && resourceFields_.connected[i] >= 0 && ReadBool(res, resourceFields_.connected[i]);
            obs[i].connected = infoOk || resConn;
            if (!obs[i].connected) continue;
            if (infoOk) {
                obs[i].userId = pinfo.userId;
                obs[i].fakePlayer = pinfo.fakePlayer;
                const int inferred = InferSiClassFromBotName(pinfo.name);
                if (inferred != 0) obs[i].zombieClass = inferred;
                else if (pinfo.fakePlayer && IsKnownSurvivorBotName(pinfo.name)) obs[i].team = 2;
            }
            if (res && !IsStaleResourceRow(infoOk, pinfo.fakePlayer, resourceFields_.connected[i] >= 0, resConn)) {
                const int rTeam = ReadInt(res, resourceFields_.team[i], 0);
                if (rTeam != 0) obs[i].team = rTeam;
                // Read DT_TerrorPlayerResource::m_bAlive for OTHER slots too so deaths that occurred
                // between 50ms polls are recorded as deaths (lastDeathTime) rather than teleports.
                if (i != spawningSlot && rTeam == 3 && resourceFields_.alive[i] >= 0) {
                    const bool rAlive = ReadBool(res, resourceFields_.alive[i]);
                    if (rAlive) everSawInfectedResourceAlive_ = true;
                    if (everSawInfectedResourceAlive_) {
                        obs[i].knownAlive = true;
                        obs[i].alive = rAlive;
                        if (resourceFields_.isGhost[i] >= 0) {
                            obs[i].knownGhost = true;
                            obs[i].ghost = ReadBool(res, resourceFields_.isGhost[i]);
                        }
                    }
                }
            }
            // Don't prematurely emit a duplicate spawn for the slot about to be passed to OnPlayerSpawn;
            // only let ReconcileSlots detect disappeared slots (including an old bot replaced in spawningSlot).
            if (i == spawningSlot && obs[i].userId == spawningUid) {
                obs[i].knownAlive = true;
                obs[i].alive = false;
            }
        }
        machine_.ReconcileSlots(obs, maxClients, now, lastHud_.killFeedActive, everSawInfectedResourceAlive_);
    }

    // ---- Tick & State Update ----
    bool AdvanceClock() {
        const double plat = static_cast<double>(V<float (__thiscall*)(void*)>(engine_, 14)(engine_));
        const float srvTs = V<float (__thiscall*)(void*)>(engine_, 15)(engine_);
        const bool enginePaused = V<bool (__thiscall*)(void*)>(engine_, 87)(engine_);

        if (!hasLastPlat_) {
            lastPlat_ = plat;
            lastSrvTs_ = srvTs;
            lastSrvTsChangePlat_ = plat;
            srvClock_ = gameClock_;
            hasLastPlat_ = true;
        }

        if (std::fabs(srvTs - lastSrvTs_) > 1e-4f) {
            const double ds = static_cast<double>(srvTs - lastSrvTs_);
            if (ds > 0.0 && ds <= 2.0) {
                // Anchor gameClock_ directly to server curtime increments so server micro-stutters
                // (e.g. 10-SI wave spawns) never desynchronize our 1.0s check grid from Timer_CheckSpawnWindow.
                srvClock_ += ds;
            }
            lastSrvTs_ = srvTs;
            lastSrvTsChangePlat_ = plat;
        }
        const bool tsStalled = (plat - lastSrvTsChangePlat_) > 0.45;
        const bool paused = enginePaused || tsStalled;

        double dt = plat - lastPlat_;
        lastPlat_ = plat;
        if (dt < 0.0) dt = 0.0;
        if (dt > 0.25) dt = 0.25;
        if (!paused) {
            if (srvTs > 0.0f) {
                // Keep state-machine clock strictly on received server curtime (srvClock_) so
                // StepServerSecondTick never runs speculatively ahead of unreceived player_death
                // packets or freezes on a jitter high-water mark.
                if (srvClock_ > gameClock_) gameClock_ = srvClock_;
                const double renderExtra = std::clamp(plat - lastSrvTsChangePlat_, 0.0, 0.010);
                const double dispCand = gameClock_ + renderExtra;
                if (dispCand > displayClock_) displayClock_ = dispCand;
            } else {
                gameClock_ += dt;
                displayClock_ = gameClock_;
            }
        } else {
            displayClock_ = gameClock_;
        }
        return paused;
    }

    void UpdateStateFromWorld(const PluginSettings& cfg) {
        const bool paused = AdvanceClock();
        const float srvTs = lastSrvTs_;

        // Detect level transitions cleanly
        const char* lvl = V<const char* (__thiscall*)(void*)>(engine_, 52)(engine_);
        if (lvl && lastLevel_ != lvl) {
            lastLevel_ = lvl;
            machine_.Reset();
            everSawInfectedResourceAlive_ = false;
            finaleTriggerEntIdx_ = -1;
            lastFinaleScanMs_ = 0;
            srvClock_ = gameClock_;
            displayClock_ = gameClock_;
            lastSrvTsChangePlat_ = lastPlat_;
            Log("LEVEL_CHANGE map=%s", lvl);
        }

        // Poll world at ~50 Hz (20ms), and wake IMMEDIATELY when a 1.0s check tick is due
        // so StepServerSecondTick never overshoots and retroactively absorbs post-tick kills.
        const ULONGLONG tickMs = GetTickCount64();
        if ((tickMs - lastPollMs_) < 20 && !machine_.IsCheckTickDue(gameClock_)) return;
        lastPollMs_ = tickMs;

        // 1. Read Server Scripted HUD slots (HUD1 progress, HUD2 [N特M秒]/[AI:难度]/mode, source 7 detection)
        const ParsedHudInfo parsed = ReadServerHudSlots();
        const bool hudChanged = (parsed.isAnne != lastHud_.isAnne ||
                                 parsed.siLimit != lastHud_.siLimit ||
                                 parsed.spawnInterval != lastHud_.spawnInterval ||
                                 parsed.aiLevel != lastHud_.aiLevel ||
                                 parsed.serverSentWaveHud != lastHud_.serverSentWaveHud);
        lastHud_ = parsed;
        if (hudChanged) {
            DebugLog("HUD_SYNC anne=%d mode=%d si=%d int=%d ai=%d flow=%d srvWave=%d kf=%d",
                     parsed.isAnne ? 1 : 0, static_cast<int>(parsed.mode),
                     parsed.siLimit, parsed.spawnInterval, parsed.aiLevel,
                     parsed.maxFlowPct, parsed.serverSentWaveHud ? 1 : 0, parsed.killFeedActive ? 1 : 0);
        }
        if (parsed.isAnne) {
            ServerWaveConfig wcfg = machine_.Config();
            wcfg.isAnne = true;
            wcfg.usesDirectorSpawn = parsed.usesDirectorSpawn;
            wcfg.antiBaitEnabled = parsed.antiBaitDefault;
            wcfg.isAllCharger = (parsed.mode == AnneModeKind::AllCharger);
            if (parsed.hasTiming) {
                wcfg.siLimit = parsed.siLimit;
                wcfg.spawnInterval = static_cast<double>(parsed.spawnInterval);
            }
            if (parsed.hasAiLevel) {
                wcfg.aiLevel = parsed.aiLevel;
            }
            machine_.SetConfig(wcfg);
        }

        // 2. Gather DT_TerrorPlayerResource + GetPlayerInfo + C_TerrorPlayer observations
        void* res = FindPlayerResourceEntity();
        const int maxClients = std::clamp(V<int (__thiscall*)(void*)>(engine_, 21)(engine_), 1, kMaxClientSlots - 1);

        SlotObservation obs[kMaxClientSlots]{};
        WorldSnapshot snap{};
        snap.now = gameClock_;
        snap.paused = paused;
        snap.hasLeftSafeArea = res ? ReadBool(res, resourceFields_.hasLeftSafeArea) : false;
        snap.isFinale = (res ? ReadBool(res, resourceFields_.isFinale) : false) ||
                        (!machine_.IsFinaleActive() && IsFinaleTriggerUsed(tickMs));
        snap.maxFlowPct = parsed.hasProgress ? parsed.maxFlowPct : -1;
        snap.killFeedActive = parsed.killFeedActive;

        float tankPos[4][3]{};
        int tankPosCount = 0;

        for (int i = 1; i <= maxClients; ++i) {
            PlayerInfo pinfo{};
            const bool infoOk = V<bool (__thiscall*)(void*, int, PlayerInfo*)>(engine_, 8)(engine_, i, &pinfo);
            const bool resConn = res && resourceFields_.connected[i] >= 0 && ReadBool(res, resourceFields_.connected[i]);

            obs[i].connected = infoOk || resConn;
            if (!obs[i].connected) continue;

            if (infoOk) {
                obs[i].userId = pinfo.userId;
                obs[i].fakePlayer = pinfo.fakePlayer;
                const int inferred = InferSiClassFromBotName(pinfo.name);
                if (inferred != 0) obs[i].zombieClass = inferred;
                else if (pinfo.fakePlayer && IsKnownSurvivorBotName(pinfo.name)) obs[i].team = 2;
            }

            if (res && !IsStaleResourceRow(infoOk, pinfo.fakePlayer, resourceFields_.connected[i] >= 0, resConn)) {
                const int rTeam = ReadInt(res, resourceFields_.team[i], 0);
                if (rTeam != 0) obs[i].team = rTeam;

                if (rTeam == 3 && resourceFields_.alive[i] >= 0) {
                    const bool rAlive = ReadBool(res, resourceFields_.alive[i]);
                    if (rAlive) everSawInfectedResourceAlive_ = true;
                    if (resourceFields_.isGhost[i] >= 0) {
                        obs[i].knownGhost = true;
                        obs[i].ghost = ReadBool(res, resourceFields_.isGhost[i]);
                    }
                    if (everSawInfectedResourceAlive_ || (infoOk && !pinfo.fakePlayer)) {
                        obs[i].knownAlive = true;
                        obs[i].alive = rAlive;
                    }
                }
            }

            void* e = GetEntity(i);
            if (e) {
                auto it = playerClasses_.find(GetEntityClass(e));
                if (it != playerClasses_.end()) {
                    const PlayerFields& f = it->second;
                    const int eTeam = ReadInt(e, f.teamNum, 0);
                    if (eTeam != 0) obs[i].team = eTeam;
                    const int eZc = ReadInt(e, f.zombieClass, 0);
                    if (eZc >= 1 && eZc <= 8) obs[i].zombieClass = eZc;

                    const bool dormant = IsDormant(e);
                    if (!dormant) {
                        if ((obs[i].zombieClass == 0 || obs[i].zombieClass == 8) &&
                            obs[i].team == 3 && ReadInt(e, f.maxHealth, 0) >= 1500) {
                            obs[i].zombieClass = 8;
                        }
                        const bool eAlive = !ReadBool(e, f.lifeState) && !ReadBool(e, f.ragdoll) && ReadInt(e, f.health, 1) > 0;
                        const bool eGhost = ReadBool(e, f.isGhost);
                        obs[i].knownAlive = true;
                        obs[i].alive = eAlive;
                        obs[i].entityConfirmedDead = !eAlive;
                        obs[i].entityConfirmedAlive = eAlive;
                        obs[i].knownGhost = true;
                        obs[i].ghost = eGhost;

                        if (obs[i].team == 3 && obs[i].zombieClass == 8 && eAlive && !eGhost && tankPosCount < 4) {
                            ReadVec3(e, f.origin, tankPos[tankPosCount++]);
                        }
                    }

                    // Collect Survivor snapshot (survivors are networked team-wide)
                    if (obs[i].team == 2 && snap.survivorCount < kMaxSurvivors) {
                        SurvivorState& ss = snap.survivors[snap.survivorCount++];
                        const bool rAlive = (res && resourceFields_.alive[i] >= 0) ? ReadBool(res, resourceFields_.alive[i]) : true;
                        ss.alive = dormant ? rAlive : (!ReadBool(e, f.lifeState) && !ReadBool(e, f.ragdoll));
                        ss.incap = ReadBool(e, f.isIncap) ||
                                   (res && resourceFields_.isIncap[i] >= 0 && ReadBool(res, resourceFields_.isIncap[i]));
                        ss.hanging = ReadBool(e, f.isHanging) || ReadBool(e, f.isFalling);
                        ss.pinned = IsValidHandle(ReadInt(e, f.tongueOwner, -1)) ||
                                    IsValidHandle(ReadInt(e, f.pounceAttacker, -1)) ||
                                    IsValidHandle(ReadInt(e, f.jockeyAttacker, -1)) ||
                                    IsValidHandle(ReadInt(e, f.carryAttacker, -1)) ||
                                    IsValidHandle(ReadInt(e, f.pummelAttacker, -1));
                        ss.health = ReadInt(e, f.health, 100);
                        ss.reviveCount = ReadInt(e, f.reviveCount, 0);
                        ss.biled = ((f.itTimestamp >= 0) && (ReadFloat(e, f.itTimestamp, 0.0f) > srvTs)) ||
                                   machine_.IsSlotBiledByEvent(i, gameClock_);
                        if (res) {
                            const int med1 = (resourceFields_.firstAidSlot[i] >= 0) ? ReadInt(res, resourceFields_.firstAidSlot[i], 0) : 0;
                            const int med2 = (resourceFields_.pillsSlot[i] >= 0) ? ReadInt(res, resourceFields_.pillsSlot[i], 0) : 0;
                            ss.hasHealItem = (med1 > 0 || med2 > 0);
                        }
                        if (!dormant && f.origin >= 0) {
                            ReadVec3(e, f.origin, ss.pos);
                            ss.hasPos = true;
                        }
                    }
                }
            } else if (obs[i].team == 2 && res && snap.survivorCount < kMaxSurvivors) {
                SurvivorState& ss = snap.survivors[snap.survivorCount++];
                ss.alive = (resourceFields_.alive[i] >= 0) ? ReadBool(res, resourceFields_.alive[i]) : false;
                ss.incap = (resourceFields_.isIncap[i] >= 0) ? ReadBool(res, resourceFields_.isIncap[i]) : false;
                ss.biled = machine_.IsSlotBiledByEvent(i, gameClock_);
                const int med1 = (resourceFields_.firstAidSlot[i] >= 0) ? ReadInt(res, resourceFields_.firstAidSlot[i], 0) : 0;
                const int med2 = (resourceFields_.pillsSlot[i] >= 0) ? ReadInt(res, resourceFields_.pillsSlot[i], 0) : 0;
                ss.hasHealItem = (med1 > 0 || med2 > 0);
            }
        }

        // Compute shortest live Tank distance to any live Survivor (for inf_antibait_tank_pressure_dist = 1200)
        float minTankDist = -1.0f;
        for (int t = 0; t < tankPosCount; ++t) {
            for (int s = 0; s < snap.survivorCount; ++s) {
                if (!snap.survivors[s].alive || !snap.survivors[s].hasPos) continue;
                const float dx = tankPos[t][0] - snap.survivors[s].pos[0];
                const float dy = tankPos[t][1] - snap.survivors[s].pos[1];
                const float dz = tankPos[t][2] - snap.survivors[s].pos[2];
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (minTankDist < 0.0f || d < minTankDist) minTankDist = d;
            }
        }

        // Track local player team
        const int localIdx = V<int (__thiscall*)(void*)>(engine_, 12)(engine_);
        if (localIdx > 0 && localIdx < kMaxClientSlots) {
            localTeam_ = obs[localIdx].team;
        }

        machine_.ReconcileSlots(obs, maxClients, gameClock_, parsed.killFeedActive, everSawInfectedResourceAlive_);
        snap.aliveTanks = std::max(tankPosCount, machine_.CountAliveTanks());
        snap.minTankDist = minTankDist;
        machine_.Update(snap);
        if (cfg.debugLog && parsed.serverSentWaveHud) LogServerComparison(parsed);

        if (cfg.debugLog && (tickMs - lastDiagLogMs_) >= 2000) {
            lastDiagLogMs_ = tickMs;
            const WaveDisplay d = machine_.GetDisplay(gameClock_);
            int biledCount = 0;
            for (int s = 0; s < snap.survivorCount; ++s) {
                if (snap.survivors[s].biled) ++biledCount;
            }
            DebugLog("STATE phase=%d rem=%.1f alive=%d/%d wave=%d ab=%d leftSafe=%d flow=%d team=%d srvWave=%d resAlive=%d tp=%d carry=%d biled=%d",
                     static_cast<int>(d.phase), d.remaining, d.aliveSpecials, d.siLimit, d.waveIndex,
                     static_cast<int>(machine_.GetAntiBaitState()),
                     snap.hasLeftSafeArea ? 1 : 0, snap.maxFlowPct, localTeam_,
                     parsed.serverSentWaveHud ? 1 : 0, everSawInfectedResourceAlive_ ? 1 : 0,
                     machine_.PendingTeleportCount(), machine_.CarryoverQueueEstimate(), biledCount);
        }
    }

    // With `l4n_anne_wave_debug 1` and the server's own wave HUD on screen (nexthud / spectator), write every
    // disagreement to the log, so accuracy can be checked after a session.
    void LogServerComparison(const ParsedHudInfo& hud) {
        if (hud.serverWave == ServerWaveText::None) return;
        const WaveDisplay d = machine_.GetDisplay(gameClock_);
        ServerWaveText est = ServerWaveText::Idle;
        if (d.phase == WavePhase::KillPhase) est = ServerWaveText::Kill;
        else if (d.phase == WavePhase::Countdown) est = ServerWaveText::Countdown;
        else if (d.phase == WavePhase::AntiBaitHold) est = ServerWaveText::Hold;

        double diff = 0.0;
        bool off = (est != hud.serverWave);
        if (!off && est == ServerWaveText::Countdown) {
            diff = d.remaining - hud.serverRemaining;
            off = std::fabs(diff) > 0.35;
        }
        if (off && cmpOffSince_ < 0.0) cmpOffSince_ = gameClock_;
        if (!off) {
            if (cmpOffLogged_) DebugLog("CMP ok t=%.2f lasted=%.2f", gameClock_, gameClock_ - cmpOffSince_);
            cmpOffSince_ = -1.0;
            cmpOffLogged_ = false;
            cmpOffKey_ = -1;
            return;
        }
        // The server text refreshes ~8 times a second, so ignore anything shorter than 0.35s.
        if (gameClock_ - cmpOffSince_ < 0.35) return;
        const int key = static_cast<int>(hud.serverWave) * 10 + static_cast<int>(est);
        if (key == cmpOffKey_) return;
        cmpOffKey_ = key;
        cmpOffLogged_ = true;
        static const char* const kNames[] = { "none", "idle", "kill", "cd", "hold" };
        DebugLog("CMP off t=%.2f srv=%s %.1f n=%d | est=%s %.1f n=%d | d=%+.2f ab=%d wave=%d",
                 gameClock_, kNames[static_cast<int>(hud.serverWave)], hud.serverRemaining, hud.serverAlive,
                 kNames[static_cast<int>(est)], d.remaining, d.aliveSpecials, diff,
                 static_cast<int>(machine_.GetAntiBaitState()), d.waveIndex);
    }

    static bool IsValidHandle(int h) {
        return h != -1 && h != 0 && (h & 0xFFF) != 0xFFF;
    }

    // ---- Rendering ----
    void EnsureFont(int screenHeight, float scale) {
        const int wantTall = std::clamp(static_cast<int>(std::lround(21.0f * (screenHeight / 1080.0f) * scale)), 12, 48);
        if (font_ != 0 && fontTall_ == wantTall) return;

        const unsigned h = V<unsigned (__thiscall*)(void*)>(surface_, 63)(surface_);
        if (!h) return;
        // Public ISurface::SetFontGlyphSet (slot 64): ANTIALIAS (0x10) | DROPSHADOW (0x80), full Unicode (0, 0)
        const bool ok = V<bool (__thiscall*)(void*, unsigned, const char*, int, int, int, int, int, int, int)>(surface_, 64)(
            surface_, h, "Microsoft YaHei", wantTall, 600, 0, 0, 0x010 | 0x080, 0, 0);
        if (ok) {
            font_ = h;
            fontTall_ = wantTall;
        }
    }

    void DrawFilledRect(int x0, int y0, int x1, int y1, int r, int g, int b, int a) const {
        V<void (__thiscall*)(void*, int, int, int, int)>(surface_, 11)(surface_, r, g, b, a);
        V<void (__thiscall*)(void*, int, int, int, int)>(surface_, 12)(surface_, x0, y0, x1, y1);
    }

    void MeasureText(const wchar_t* text, int& w, int& h) const {
        w = h = 0;
        V<void (__thiscall*)(void*, unsigned, const wchar_t*, int&, int&)>(surface_, 72)(surface_, font_, text, w, h);
    }

    void DrawTextLine(const wchar_t* text, int x, int y, int r, int g, int b, int a) const {
        V<void (__thiscall*)(void*, unsigned)>(surface_, 17)(surface_, font_);
        V<void (__thiscall*)(void*, int, int, int, int)>(surface_, 19)(surface_, r, g, b, a);
        V<void (__thiscall*)(void*, int, int)>(surface_, 20)(surface_, x, y);
        V<void (__thiscall*)(void*, const wchar_t*, int, int)>(surface_, 22)(
            surface_, text, static_cast<int>(std::wcslen(text)), 0);
    }

    void DrawHud() {
        const bool inGame = V<bool (__thiscall*)(void*)>(engine_, 26)(engine_);
        if (!inGame) {
            if (wasInGame_) {
                EnterCriticalSection(&lock_);
                wasInGame_ = false;
                machine_.Reset();
                lastHud_ = ParsedHudInfo{};
                lastLevel_.clear();
                hasLastPlat_ = false;
                srvClock_ = 0.0;
                gameClock_ = 0.0;
                displayClock_ = 0.0;
                everSawInfectedResourceAlive_ = false;
                finaleTriggerEntIdx_ = -1;
                lastFinaleScanMs_ = 0;
                localTeam_ = 0;
                font_ = 0;
                fontTall_ = 0;
                LeaveCriticalSection(&lock_);
                Log("SESSION_CLEAR");
            }
            return;
        }

        if (!wasInGame_) {
            EnterCriticalSection(&lock_);
            ResolveClasses();
            wasInGame_ = true;
            LeaveCriticalSection(&lock_);
        }

        const PluginSettings cfg = settings_ ? settings_->Snapshot() : PluginSettings{};

        EnterCriticalSection(&lock_);
        UpdateStateFromWorld(cfg);
        const WaveDisplay disp = machine_.GetDisplay(displayClock_);
        const bool serverAlreadySent = lastHud_.serverSentWaveHud;
        const bool isDirectorMode = lastHud_.usesDirectorSpawn;
        const int team = localTeam_;
        LeaveCriticalSection(&lock_);

        if (!cfg.enabled) return;
        if (isDirectorMode) return; // AnneCoop / AnneRealism / AnneMutation4 don't use infected_control WaveDecider
        if (cfg.onlySurvivor && (team != 2 || serverAlreadySent)) return;

        int sw = 0, sh = 0;
        V<void (__thiscall*)(void*, int&, int&)>(engine_, 5)(engine_, sw, sh);
        if (sw <= 0 || sh <= 0) return;

        EnsureFont(sh, cfg.scale);
        if (!font_) return;

        wchar_t line1[64]{};
        wchar_t line2[64]{};

        switch (disp.phase) {
            case WavePhase::Idle:
                wcscpy_s(line1, L"下一波 --");
                break;
            case WavePhase::Syncing:
                wcscpy_s(line1, L"下一波 同步中...");
                break;
            case WavePhase::KillPhase:
                wcscpy_s(line1, L"下一波 击杀阶段");
                break;
            case WavePhase::Countdown:
                swprintf_s(line1, L"下一波 %.1fs", disp.remaining >= 0.0 ? disp.remaining : 0.0);
                break;
            case WavePhase::AntiBaitHold:
                wcscpy_s(line1, L"下一波 Anti-Bait 拦截中");
                break;
        }

        if (disp.siLimit > 0) {
            swprintf_s(line2, L"场上 %d/%d", disp.aliveSpecials, disp.siLimit);
        } else {
            swprintf_s(line2, L"场上 %d", disp.aliveSpecials);
        }

        int w1 = 0, h1 = 0, w2 = 0, h2 = 0;
        MeasureText(line1, w1, h1);
        MeasureText(line2, w2, h2);
        if (h1 <= 0) h1 = fontTall_;
        if (h2 <= 0) h2 = fontTall_;

        const int padX = cfg.showBg ? std::max(6, fontTall_ / 2) : 0;
        const int padY = cfg.showBg ? std::max(4, fontTall_ / 3) : 0;
        const int gapY = std::max(2, fontTall_ / 6);
        const int boxW = std::max(w1, w2) + padX * 2;
        const int boxH = h1 + gapY + h2 + padY * 2;

        int x = static_cast<int>(std::lround(sw * cfg.posX));
        int y = static_cast<int>(std::lround(sh * cfg.posY));
        if (x + boxW > sw - 4) x = std::max(4, sw - boxW - 4);
        if (y + boxH > sh - 4) y = std::max(4, sh - boxH - 4);

        if (cfg.showBg) {
            DrawFilledRect(x, y, x + boxW, y + boxH, 14, 18, 24, 165);
            // Subtle 1px border
            DrawFilledRect(x, y, x + boxW, y + 1, 255, 255, 255, 90);
            DrawFilledRect(x, y + boxH - 1, x + boxW, y + boxH, 255, 255, 255, 45);
            DrawFilledRect(x, y, x + 1, y + boxH, 255, 255, 255, 45);
            DrawFilledRect(x + boxW - 1, y, x + boxW, y + boxH, 255, 255, 255, 45);
        }

        DrawTextLine(line1, x + padX, y + padY, 255, 255, 255, 255);
        DrawTextLine(line2, x + padX, y + padY + h1 + gapY, 255, 255, 255, 255);
    }

    static void __fastcall OnPaintStatic(void* self, void*, unsigned panelId, bool force, bool allow) {
        if (!s_instance_) return;
        s_instance_->previousPaint_(self, panelId, force, allow);
        if (s_instance_->stopping_) return;
        const char* name = V<const char* (__thiscall*)(void*, unsigned)>(s_instance_->panel_, 36)(s_instance_->panel_, panelId);
        if (!name || std::strcmp(name, "FocusOverlayPanel") != 0) return;
        V<void (__thiscall*)(void*, unsigned, bool)>(s_instance_->surface_, 8)(s_instance_->surface_, panelId, false);
        s_instance_->DrawHud();
        V<void (__thiscall*)(void*, unsigned)>(s_instance_->surface_, 9)(s_instance_->surface_, panelId);
    }

    static void __fastcall OnStudioShutdownStatic(void* self, void*) {
        StudioShutdownFn orig = s_instance_ ? s_instance_->previousShutdown_ : nullptr;
        if (s_instance_) s_instance_->Shutdown();
        if (orig) orig(self);
    }

    static inline EngineBridge* s_instance_ = nullptr;
    CRITICAL_SECTION lock_{};

    SettingsManager* settings_ = nullptr;
    Logger logger_ = nullptr;

    void* client_ = nullptr;
    void* entities_ = nullptr;
    void* engine_ = nullptr;
    void* events_ = nullptr;
    void* panel_ = nullptr;
    void* surface_ = nullptr;

    void** panelTable_ = nullptr;
    PaintFn previousPaint_ = nullptr;
    void** shutdownSlot_ = nullptr;
    StudioShutdownFn previousShutdown_ = nullptr;

    EventSink eventSink_{};
    bool installed_ = false;
    bool eventsRegistered_ = false;
    bool stopping_ = false;
    bool wasInGame_ = false;
    ULONGLONG firstEventRetryMs_ = 0;
    bool loggedEventsReject_ = false;

    std::unordered_map<ClientClass*, PlayerFields> playerClasses_;
    ClientClass* resourceClass_ = nullptr;
    ResourceFields resourceFields_{};
    ClientClass* finaleTriggerClass_ = nullptr;
    int finaleTriggerStateOff_ = -1;
    int finaleTriggerEntIdx_ = -1;
    ULONGLONG lastFinaleScanMs_ = 0;
    const RecvProp* gameRulesProp_ = nullptr;
    int hudSlotOff_[15]{};
    int hudSlotSize_[15]{};

    WaveStateMachine machine_{};
    ParsedHudInfo lastHud_{};
    std::string lastLevel_;
    bool hasLastPlat_ = false;
    double lastPlat_ = 0.0;
    float lastSrvTs_ = 0.0f;
    double lastSrvTsChangePlat_ = 0.0;
    double srvClock_ = 0.0;
    double gameClock_ = 0.0;
    double displayClock_ = 0.0;
    ULONGLONG lastPollMs_ = 0;
    ULONGLONG lastDiagLogMs_ = 0;
    double cmpOffSince_ = -1.0;
    bool cmpOffLogged_ = false;
    int cmpOffKey_ = -1;
    bool everSawInfectedResourceAlive_ = false;
    int localTeam_ = 0;

    unsigned font_ = 0;
    int fontTall_ = 0;
};

} // namespace anne_wave

#pragma once
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>

namespace anne_wave {

enum class AnneModeKind {
    Unknown = 0,
    AnneHappy,
    AnneHardcore,
    AnneShotgun,
    AllCharger,
    WitchParty,
    Alone,
    OneVsHunters,
    AnneDirectorSpawn // AnneCoop / AnneRealism / AnneMutation4
};

// What the server's own wave HUD (source 7) says, when it is being sent to this client. Debug log only.
enum class ServerWaveText { None = 0, Idle, Kill, Countdown, Hold };

struct ParsedHudInfo {
    bool isAnne = false;
    bool usesDirectorSpawn = false;
    bool antiBaitDefault = true;
    AnneModeKind mode = AnneModeKind::Unknown;

    bool hasTiming = false;
    int siLimit = 6;
    int spawnInterval = 16;

    bool hasAiLevel = false;
    int aiLevel = 3; // Anne default fallback (inf_ai_difficulty_fallback_level = 3)

    bool hasProgress = false;
    int maxFlowPct = -1;

    bool serverSentWaveHud = false; // True if any HUD slot already carries source 7 ("下一波 " / "Next SI " etc.)
    ServerWaveText serverWave = ServerWaveText::None;
    float serverRemaining = -1.0f;
    int serverAlive = -1;
    bool killFeedActive = false;    // True if slots 8..14 contain server CS killfeed lines
};

namespace detail {

inline bool ParseUint(const char* p, const char** endOut, int& outVal) {
    if (!p || !std::isdigit(static_cast<unsigned char>(*p))) return false;
    long v = 0;
    while (std::isdigit(static_cast<unsigned char>(*p))) {
        v = v * 10 + (*p - '0');
        if (v > 100000) return false;
        ++p;
    }
    outVal = static_cast<int>(v);
    if (endOut) *endOut = p;
    return true;
}

inline bool StartsWith(const char* s, const char* prefix) {
    return s && prefix && std::strncmp(s, prefix, std::strlen(prefix)) == 0;
}

inline void SkipSpaces(const char*& p) {
    while (p && (*p == ' ' || *p == '\t')) ++p;
}

// Parse "[6特16秒]", "[6 SI / 16s]", "[6특 16초]" anywhere in text.
inline bool ParseTimingTag(const char* text, int& siLimit, int& interval) {
    if (!text) return false;
    for (const char* p = text; *p; ++p) {
        if (*p != '[') continue;
        const char* cur = p + 1;
        SkipSpaces(cur);
        int n = 0;
        if (!ParseUint(cur, &cur, n) || n <= 0 || n > 64) continue;
        SkipSpaces(cur);

        // Chinese / Traditional Chinese / Japanese: "[6特16秒]"
        if (StartsWith(cur, u8"特")) {
            cur += std::strlen(u8"特");
            SkipSpaces(cur);
            int sec = 0;
            if (!ParseUint(cur, &cur, sec) || sec < 0 || sec > 300) continue;
            SkipSpaces(cur);
            if (StartsWith(cur, u8"秒")) {
                cur += std::strlen(u8"秒");
                SkipSpaces(cur);
                if (*cur == ']') {
                    siLimit = n;
                    interval = sec;
                    return true;
                }
            }
            continue;
        }

        // English / Vietnamese: "[6 SI / 16s]"
        if ((cur[0] == 'S' || cur[0] == 's') && (cur[1] == 'I' || cur[1] == 'i')) {
            cur += 2;
            SkipSpaces(cur);
            if (*cur == '/') ++cur;
            SkipSpaces(cur);
            int sec = 0;
            if (!ParseUint(cur, &cur, sec) || sec < 0 || sec > 300) continue;
            SkipSpaces(cur);
            if (*cur == 's' || *cur == 'S') {
                ++cur;
                SkipSpaces(cur);
                if (*cur == ']') {
                    siLimit = n;
                    interval = sec;
                    return true;
                }
            }
            continue;
        }

        // Korean: "[6특 16초]"
        if (StartsWith(cur, u8"특")) {
            cur += std::strlen(u8"특");
            SkipSpaces(cur);
            int sec = 0;
            if (!ParseUint(cur, &cur, sec) || sec < 0 || sec > 300) continue;
            SkipSpaces(cur);
            if (StartsWith(cur, u8"초")) {
                cur += std::strlen(u8"초");
                SkipSpaces(cur);
                if (*cur == ']') {
                    siLimit = n;
                    interval = sec;
                    return true;
                }
            }
        }
    }
    return false;
}

// Parse "[AI:简单/普通/困难/专家/极限/音理]" (or numeric "[AI:1..6]") from HUD2/hostname.
inline bool ParseAiLevelTag(const char* text, int& level) {
    if (!text) return false;
    const char* p = std::strstr(text, "[AI:");
    if (!p) return false;
    p += 4;
    SkipSpaces(p);

    struct Entry { const char* tag; int level; };
    static const Entry kLevels[] = {
        { u8"简单", 1 }, { u8"簡單", 1 }, { "Easy", 1 },
        { u8"普通", 2 }, { "Normal", 2 },
        { u8"困难", 3 }, { u8"困難", 3 }, { "Hard", 3 },
        { u8"专家", 4 }, { u8"專家", 4 }, { "Expert", 4 },
        { u8"极限", 5 }, { u8"極限", 5 }, { "Extreme", 5 }, { "Insane", 5 },
        { u8"音理", 6 }, { "Yinli", 6 },
    };
    for (const auto& e : kLevels) {
        if (StartsWith(p, e.tag)) {
            level = e.level;
            return true;
        }
    }
    int num = 0;
    if (ParseUint(p, nullptr, num) && num >= 1 && num <= 6) {
        level = num;
        return true;
    }
    return false;
}

inline void ParseModeTag(const char* text, ParsedHudInfo& out) {
    if (!text) return;
    if (std::strstr(text, u8"[普通药役]")) {
        out.isAnne = true; out.usesDirectorSpawn = false; out.antiBaitDefault = true;
        out.mode = AnneModeKind::AnneHappy;
    } else if (std::strstr(text, u8"[硬核药役]")) {
        out.isAnne = true; out.usesDirectorSpawn = false; out.antiBaitDefault = true;
        out.mode = AnneModeKind::AnneHardcore;
    } else if (std::strstr(text, u8"[喷子药役]")) {
        out.isAnne = true; out.usesDirectorSpawn = false; out.antiBaitDefault = true;
        out.mode = AnneModeKind::AnneShotgun;
    } else if (std::strstr(text, u8"[牛牛冲刺]")) {
        out.isAnne = true; out.usesDirectorSpawn = false; out.antiBaitDefault = true;
        out.mode = AnneModeKind::AllCharger;
    } else if (std::strstr(text, u8"[女巫派对]")) {
        out.isAnne = true; out.usesDirectorSpawn = false; out.antiBaitDefault = true;
        out.mode = AnneModeKind::WitchParty;
    } else if (std::strstr(text, u8"[单人装逼]")) {
        out.isAnne = true; out.usesDirectorSpawn = false; out.antiBaitDefault = false;
        out.mode = AnneModeKind::Alone;
    } else if (std::strstr(text, u8"[HT训练]")) {
        out.isAnne = true; out.usesDirectorSpawn = false; out.antiBaitDefault = false;
        out.mode = AnneModeKind::OneVsHunters;
    } else if (std::strstr(text, u8"[Anne战役]") || std::strstr(text, u8"[Anne写实]") || std::strstr(text, u8"[Anne绝境]")) {
        out.isAnne = true; out.usesDirectorSpawn = true; out.antiBaitDefault = false;
        out.mode = AnneModeKind::AnneDirectorSpawn;
    }
}

// Parse "进度: [ 45% ]" from HUD1.
inline bool ParseProgressTag(const char* text, int& pct) {
    if (!text) return false;
    const char* p = std::strstr(text, u8"进度:");
    if (!p) p = std::strstr(text, u8"進度:");
    if (!p) p = std::strstr(text, "Progress:");
    if (!p) return false;
    const char* lb = std::strchr(p, '[');
    if (!lb) return false;
    const char* cur = lb + 1;
    SkipSpaces(cur);
    int v = 0;
    if (!ParseUint(cur, &cur, v) || v < 0 || v > 100) return false;
    SkipSpaces(cur);
    if (*cur != '%') return false;
    pct = v;
    return true;
}

inline bool LooksLikeWaveHudSlot(const char* text) {
    if (!text || !*text) return false;
    return std::strstr(text, u8"下一波 ") != nullptr
        || std::strstr(text, "Next SI ") != nullptr
        || std::strstr(text, u8"次波 ") != nullptr
        || std::strstr(text, u8"다음 파 ") != nullptr
        || std::strstr(text, u8"Đợt sau ") != nullptr;
}

// "下一波 12.3s" / "下一波 击杀阶段" / "下一波 Anti-Bait ..." / "下一波 --", then "场上 3/10".
inline void ParseServerWaveText(const char* text, ParsedHudInfo& out) {
    const char* p = std::strstr(text, u8"下一波 ");
    if (!p) return;
    p += std::strlen(u8"下一波 ");
    SkipSpaces(p);
    if (std::isdigit(static_cast<unsigned char>(*p))) {
        out.serverWave = ServerWaveText::Countdown;
        out.serverRemaining = static_cast<float>(std::atof(p));
    } else if (StartsWith(p, "--")) {
        out.serverWave = ServerWaveText::Idle;
    } else if (StartsWith(p, "Anti")) {
        out.serverWave = ServerWaveText::Hold;
    } else if (StartsWith(p, u8"击杀")) {
        out.serverWave = ServerWaveText::Kill;
    } else {
        return;
    }
    if (const char* n = std::strstr(p, u8"场上 ")) {
        int alive = 0;
        if (ParseUint(n + std::strlen(u8"场上 "), nullptr, alive)) out.serverAlive = alive;
    }
}

inline bool HasNonSpaceText(const char* text) {
    if (!text) return false;
    for (const char* p = text; *p; ++p) {
        if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') return true;
    }
    return false;
}

} // namespace detail

inline void ParseHudSlotText(const char* text, int slotIndex, ParsedHudInfo& out) {
    if (!text || !*text) return;

    detail::ParseModeTag(text, out);

    int siLimit = 0, interval = 0;
    if (detail::ParseTimingTag(text, siLimit, interval)) {
        out.hasTiming = true;
        out.isAnne = true;
        out.siLimit = siLimit;
        out.spawnInterval = interval;
    }

    int aiLevel = 0;
    if (detail::ParseAiLevelTag(text, aiLevel)) {
        out.hasAiLevel = true;
        out.aiLevel = aiLevel;
    }

    int pct = -1;
    if (detail::ParseProgressTag(text, pct)) {
        out.hasProgress = true;
        out.maxFlowPct = pct;
    }

    if (detail::LooksLikeWaveHudSlot(text)) {
        out.serverSentWaveHud = true;
        detail::ParseServerWaveText(text, out);
    }

    // Slots 8..14 are shared with personal CS kill feed (HUD_FAR_RIGHT .. HUD_SCORE_4).
    if (slotIndex >= 8 && slotIndex <= 14 && detail::HasNonSpaceText(text)) {
        if (std::strstr(text, "[") != nullptr || std::strstr(text, u8"杀") != nullptr || std::strstr(text, " - ") != nullptr) {
            out.killFeedActive = true;
        }
    }
}

// Parse all 15 scripted HUD slots (0..14).
inline ParsedHudInfo ParseAllHudSlots(const char* const slots[15]) {
    ParsedHudInfo info;
    if (!slots) return info;
    for (int i = 0; i < 15; ++i) {
        ParseHudSlotText(slots[i], i, info);
    }
    return info;
}

// Identify AI SI class from L4D2 bot display name when m_zombieClass isn't networked yet.
// Returns 1..6 for normal SI, 8 for Tank, 0 if unknown/human.
inline int InferSiClassFromBotName(const char* name) {
    if (!name || !*name) return 0;
    // Strip leading "(N)" suffix prefix e.g. "(1)Smoker" or "(2)Hunter"
    const char* p = name;
    if (*p == '(') {
        const char* rb = std::strchr(p, ')');
        if (rb && rb[1] != '\0') p = rb + 1;
    }
    while (*p == ' ') ++p;
    if (std::strstr(p, "Tank") || std::strstr(p, "tank")) return 8;
    if (std::strstr(p, "Smoker") || std::strstr(p, "smoker")) return 1;
    if (std::strstr(p, "Boomer") || std::strstr(p, "boomer")) return 2;
    if (std::strstr(p, "Hunter") || std::strstr(p, "hunter")) return 3;
    if (std::strstr(p, "Spitter") || std::strstr(p, "spitter")) return 4;
    if (std::strstr(p, "Jockey") || std::strstr(p, "jockey")) return 5;
    if (std::strstr(p, "Charger") || std::strstr(p, "charger")) return 6;
    return 0;
}

inline bool IsKnownSurvivorBotName(const char* name) {
    if (!name || !*name) return false;
    static const char* const kNames[] = {
        "Bill", "Zoey", "Francis", "Louis",
        "Nick", "Rochelle", "Coach", "Ellis"
    };
    for (const char* s : kNames) {
        if (std::strcmp(name, s) == 0) return true;
    }
    return false;
}

} // namespace anne_wave

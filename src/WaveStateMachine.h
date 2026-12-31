#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace anne_wave {

// Exact Anne infected_control constants (supports both 2026-12 and 2027-01 upstream).
// 2027-01 converged dynamic AI difficulty to 4 active HUD tiers: 普通(2)=14s, 困难(3)=10s, 专家(4)=8s, 音理(6)=6s.
// Legacy/archive tiers 简单(1)=16s and 极限(5)=6s only appear on 26-07/26-08/2026-12 servers, so keeping
// indices 1 & 5 at their 6-tier values matches BOTH 2027-01 and archived 6-tier servers simultaneously.
static constexpr int kMaxClientSlots = 33; // 1..32
static constexpr int kMaxSurvivors = 16;
static constexpr double kAiWaveCheckTime[7]   = { 0.0, 16.0, 14.0, 10.0, 8.0, 6.0, 6.0 };
static constexpr double kAiWaveLowSiRatio[7]  = { 0.0, 0.12, 0.20, 0.27, 0.34, 0.50, 0.50 };

static constexpr double kAntiBaitGrace          = 8.0;
static constexpr double kAntiBaitWindow         = 12.0;
static constexpr int    kAntiBaitProgressPct    = 4;
static constexpr float  kAntiBaitProgressDist   = 1000.0f;
static constexpr double kAntiBaitRecover        = 4.0;
static constexpr double kAntiBaitArmBefore      = 4.0;
static constexpr double kAntiBaitHoldConfirm    = 2.0;
static constexpr double kAntiBaitReleaseConfirm = 2.0;
static constexpr double kAntiBaitSpreadConfirm  = 3.0;
static constexpr double kAntiBaitLureTimeout    = 8.0;  // 2027-01 inf_antibait_lure_timeout default
static constexpr float  kAntiBaitClusterDist    = 800.0f;
static constexpr float  kAntiBaitTeamDist       = 1500.0f;
static constexpr float  kAntiBaitPairDist       = 800.0f;
static constexpr float  kAntiBaitIsolateDist    = 1200.0f;
static constexpr float  kAntiBaitTankDist       = 1200.0f;
static constexpr int    kAntiBaitLowHp          = 40;
static constexpr double kPanicEventHoldSecs     = 60.0;
static constexpr double kAlarmCarHoldSecs       = 10.0;
// Upstream TeleportQueue has no expiration timeout (teleported SI wait until a valid nav spot opens,
// e.g. 3-8s in elevators or tight holds). 12s safely covers elevator/hold retries without leaking across waves.
static constexpr double kTeleportTokenTtl       = 12.0;
static constexpr double kBileEventFallbackSecs  = 22.0;
// Lead time between the server's StartWave() (Timer_CheckSpawnWindow tick) and the client receiving the first
// SI player_spawn of that wave. Re-measured over 304 releases in live games: the first
// spawn lands 0.035s (p5..p95 = -0.02..+0.07s) after the true tick, for wave 1 as well. The old 0.06s / 0.10s
// left our 1.0s check grid 0.02-0.09s early, so a kill inside that gap missed our tick but not the server's
// and Countdown started one whole second late (8 of the 171 low-SI triggers in that sample).
static constexpr double kDefaultWaveSpawnLead   = 0.035;
static constexpr double kWave1SpawnLead         = 0.035;
// Predicted deadline -> "kill phase" on screen when no spawn has arrived yet and no Anti-Bait hold is expected.
static constexpr double kDeadlineDisplayGrace   = 0.15;
// Field data, 303 releases: the first SI is on the client within 0.2s of the deadline 98% of the
// time; the only later ones were waves stuck without a spawn spot in the c8m4 lift. So a missing first SI is the
// best hint there is for an Anti-Bait hold, far better than any guess about the team's flow.
static constexpr double kHoldInferDelay         = 0.35; // no SI this long after the deadline: hold, if the team could be held
static constexpr double kHoldDisplayDelay       = 0.20; // a predicted hold stays "0.0s" this long (12 of 21 were released at once)
static constexpr double kMarginalKillWindow     = 0.06; // a kill this close before our check tick may have missed the server's
// Field data, 448 low-SI triggers: of the kills seen within 0.02s AFTER our check tick the server
// still counted 12 of 15, of those 0.02-0.04s after it none of 3. So look at a tick a little late; 0.010-0.015s gave
// the fewest countdowns one second off in simulation (0.02s and more start others too early).
static constexpr double kKillTickSlack          = 0.015;
// inf_spawn_nav_band_timeout: without a spawn spot in range (lift, closed gate) every class searches this long before
// it falls back to a Director spot, so the wave's first SI are 3.0s late and come as a trickle: at most one per
// class, the next of a class 3s later. All 600 ordinary waves of that sample had 8 of 10 SI out within 0.32s.
static constexpr double kNavBandTimeout         = 3.0;
static constexpr double kFullBurstSpan          = 0.50; // 80% of a release is out by then, of a trickle never
static constexpr double kStragglerGap           = 0.20; // longer than any pause inside a release
static constexpr double kSpawnBlockedMemory     = 15.0; // a lift ride this recent explains a wave without spawns
static constexpr double kLateNavMax             = 8.0;  // latest a blocked wave may still date from its deadline
// Tolerance for integer-second threshold checks on the 1.0s check grid; prevents IEEE-754 1-ULP
// rounding across power-of-2 clock boundaries (e.g. 2048s/4096s/8192s) from turning an 8.0s
// CheckWindow or 16.0s Countdown into 9.0s / 17.0s.
static constexpr double kTimeEps                = 1e-3;
// Short display/burst bridge for brand-new SI bots whose player_spawn GameEvent arrives
// 0.2-0.4s before userinfo stringtable + DT_TerrorPlayerResource replicate their slot.
static constexpr double kUnresolvedSpawnTtl     = 0.85;
// Grace window to ignore stale DT_TerrorPlayerResource::m_bAlive==0 / m_bConnected==0 right after
// player_spawn fires on a reused slot (CTerrorPlayerResource only broadcasts at ~2.5 Hz).
// For AI SI bots when player_death is live (!killFeedActive), allow 2 broadcast cycles (0.80s)
// so heavy 10-14 SI wave bursts don't briefly dip N -> N-1 -> N before m_bAlive==1 replicates.
static constexpr double kFreshSpawnResourceGrace    = 0.45;
static constexpr double kFreshSpawnBotResourceGrace = 0.80;
// Same idea for a live entity that still reads dead right after player_spawn (a reused slot whose new
// C_TerrorPlayer state has not replicated), used only while player_death is not known to reach this client.
static constexpr double kFreshSpawnEntityGrace      = 0.12;

enum class WavePhase {
    Idle = 0,         // Saferoom / round not started ("--")
    Syncing,          // Joined mid-round; waiting for next wave spawn burst to lock phase
    KillPhase,        // WD_EarlyCheck ("击杀阶段")
    Countdown,        // WD_TimerRunning ("X.Xs")
    AntiBaitHold      // WD_IntensiveCheck ("Anti-Bait 拦截中")
};

enum class AntiBaitState {
    Off = 0,
    Grace,
    Observe,
    Pressure,
    Recover,
    Paused
};

struct ServerWaveConfig {
    bool isAnne = true;
    bool usesDirectorSpawn = false;
    bool antiBaitEnabled = true;
    bool isAllCharger = false;
    int siLimit = 6;
    double spawnInterval = 16.0;
    int aiLevel = 3; // 1..6
    int survivorLimit = 4;

    double CheckWindow() const {
        const int lvl = std::clamp(aiLevel, 1, 6);
        if (spawnInterval <= 1.0) return std::max(0.0, spawnInterval);
        return std::clamp(kAiWaveCheckTime[lvl], 1.0, spawnInterval);
    }

    int LowSiThreshold() const {
        const int lvl = std::clamp(aiLevel, 1, 6);
        const double ratio = kAiWaveLowSiRatio[lvl];
        if (ratio <= 0.0 || siLimit <= 0) return 0;
        int thr = static_cast<int>(std::floor(static_cast<double>(siLimit) * ratio));
        if (thr < 1) thr = 1;
        if (thr > siLimit) thr = siLimit;
        return thr;
    }
};

struct SurvivorState {
    bool alive = false;
    bool incap = false;
    bool hanging = false;
    bool pinned = false;
    bool biled = false;
    int health = 100;
    int reviveCount = 0;
    bool hasHealItem = false;
    bool hasPos = false;
    float pos[3] = { 0.0f, 0.0f, 0.0f };
};

// A joining player gets its slot (and userinfo) 10-20s before its entity exists. Until then the server does not write
// that row of CTerrorPlayerResource: m_bConnected is 0 and m_iTeam / m_bAlive still describe the SI that had the slot
// before (one SI too many until the player was in the game).
inline bool IsStaleResourceRow(bool infoOk, bool fakePlayer, bool hasConnectedField, bool resourceConnected) {
    return infoOk && !fakePlayer && hasConnectedField && !resourceConnected;
}

// Per-slot client observation gathered from GetPlayerInfo + DT_TerrorPlayerResource + C_TerrorPlayer.
struct SlotObservation {
    bool connected = false;
    int userId = 0;
    int team = 0;                 // 1=spec, 2=survivor, 3=infected, 0=unknown
    bool fakePlayer = false;
    int zombieClass = 0;          // 1..6 normal SI, 8=Tank, 0=unknown
    bool knownAlive = false;      // true if DT_TerrorPlayerResource or entity confirms alive/dead
    bool alive = false;
    bool knownGhost = false;
    bool ghost = false;
    bool entityConfirmedDead = false; // true only when live non-dormant C_TerrorPlayer confirms dead
    bool entityConfirmedAlive = false; // true only when live non-dormant C_TerrorPlayer confirms alive
};

struct WorldSnapshot {
    double now = 0.0;             // Monotonic unpaused game time (seconds)
    bool paused = false;
    bool hasLeftSafeArea = false;
    bool isFinale = false;
    int maxFlowPct = -1;          // From HUD1 if available
    int aliveTanks = 0;
    float minTankDist = -1.0f;    // Shortest 3D distance from any live Tank to any live survivor (-1 if unknown)
    bool killFeedActive = false;  // True if server CS killfeed suppresses player_death for this client
    int survivorCount = 0;
    SurvivorState survivors[kMaxSurvivors]{};
};

struct WaveDisplay {
    WavePhase phase = WavePhase::Idle;
    double remaining = -1.0;      // Valid in Countdown (>= 0)
    int aliveSpecials = 0;
    int siLimit = 6;
    int waveIndex = 0;
    bool antiBaitPredictedHold = false;
    bool eventPressureActive = false;
};

class WaveStateMachine {
public:
    WaveStateMachine() { Reset(); }

    void Reset() {
        phase_ = WavePhase::Idle;
        waveIndex_ = 0;
        waveStartTime_ = 0.0;
        timerStartTime_ = 0.0;
        nextCheckTick_ = 0.0;
        checkGridOrigin_ = 0.0;
        checkGridStep_ = 0;
        hasCheckGrid_ = false;
        saferoomLeftAt_ = -1.0;
        saferoomLeftFromEvent_ = false;
        saferoomLeftHint_ = false;
        lastObservedLeftSafe_ = false;
        hasFirstSnapshot_ = false;
        hasInitializedSlots_ = false;
        awaitingNextRound_ = false;
        everSawResourceAlive_ = false;
        wave1SyntheticNoSpawn_ = false;

        waveSpawnedCount_ = 0;
        waveQueueSpawnedCount_ = 0;
        expectedWaveBudget_ = 0;
        waveBurstDone_ = false;
        waveStartedFromDeadlineFallback_ = false;
        ClearStartDoubt();
        lastWaveSpawnTime_ = 0.0;
        waveAliveBeforeStart_ = 0;
        peakAliveInWave_ = 0;
        carryoverQueueEstimate_ = 0;
        gridConfirmCount_ = 0;
        lateGridResidual_ = -1.0;
        deadlineHoldPlausible_ = false;
        holdDeadline_ = -1.0;
        holdInferred_ = false;
        marginalTrigger_ = false;
        holdDoubted_ = false;
        prevWaveBlocked_ = false;
        carryoverDoubtful_ = false;
        pressureStartedAt_ = -1.0;
        lastLiftMoveAt_ = -1.0;
        abTightSince_ = -1.0;
        ClearLureState();
        ClearAbsorbedBurst();
        teamHistoryHead_ = 0;
        teamHistoryCount_ = 0;
        teamNow_ = TeamSample{};

        idleBurstCount_ = 0;
        idleBurstFirstTime_ = 0.0;
        idleBurstLastTime_ = 0.0;
        idleBurstAliveBefore_ = 0;

        midBurstCount_ = 0;
        midBurstFirstTime_ = 0.0;
        midBurstLastTime_ = 0.0;
        midBurstAliveBefore_ = 0;

        antiBaitBurstCount_ = 0;
        antiBaitBurstFirstTime_ = 0.0;
        antiBaitBurstLastTime_ = 0.0;
        antiBaitBurstAliveBefore_ = 0;

        syncBurstCount_ = 0;
        syncBurstFirstTime_ = 0.0;
        syncBurstLastTime_ = 0.0;
        syncBurstAliveBefore_ = 0;

        pressureObserved_ = false;
        holdReleaseSince_ = 0.0;
        deadlineReachedAt_ = -1.0;

        panicUntil_ = 0.0;
        finaleActive_ = false;
        finiteHordeActive_ = false;
        hadLiveDeathEvent_ = false;

        pendingTeleportExpiries_.clear();
        pendingUnresolvedSpawns_.clear();
        for (int i = 0; i < kMaxClientSlots; ++i) {
            slots_[i] = TrackedSlot{};
            biledUntil_[i] = 0.0;
        }

        ResetAntiBait();
    }

    void SetConfig(const ServerWaveConfig& cfg) {
        cfg_ = cfg;
        if (cfg_.siLimit < 0) cfg_.siLimit = 0;
        if (cfg_.spawnInterval < 0.0) cfg_.spawnInterval = 0.0;
        cfg_.aiLevel = std::clamp(cfg_.aiLevel, 1, 6);
        if (cfg_.survivorLimit < 1) cfg_.survivorLimit = 4;
    }

    const ServerWaveConfig& Config() const { return cfg_; }

    // Game events
    void OnRoundStart() {
        Reset();
        // A live round_start event proves this client did NOT late-join mid-round.
        // Ignore stale DT_TerrorPlayerResource::m_hasAnySurvivorLeftSafeArea==1 during the
        // round-restart black screen until it replicates 0, then wait for a real 0->1 transition.
        hasFirstSnapshot_ = true;
        lastObservedLeftSafe_ = true;
    }
    void OnRoundEnd() {
        Reset();
        awaitingNextRound_ = true;
    }

    void OnPlayerBiled(int slot, double now) {
        if (slot <= 0 || slot >= kMaxClientSlots) return;
        biledUntil_[slot] = now + kBileEventFallbackSecs;
    }

    void OnPlayerNoLongerBiled(int slot) {
        if (slot <= 0 || slot >= kMaxClientSlots) return;
        biledUntil_[slot] = 0.0;
    }

    bool IsSlotBiledByEvent(int slot, double now) const {
        if (slot <= 0 || slot >= kMaxClientSlots) return false;
        return biledUntil_[slot] > now;
    }

    void OnLeftSafeArea(double now) {
        if (phase_ == WavePhase::Idle && (saferoomLeftAt_ < 0.0 || saferoomLeftHint_)) {
            saferoomLeftAt_ = now;
            saferoomLeftFromEvent_ = true;
            saferoomLeftHint_ = false;
            lastObservedLeftSafe_ = true;
            idleBurstCount_ = 0;
        }
    }

    // player_left_safe_area (Director's first survivor out). Unlike player_left_start_area it never starts a
    // wave by itself (it also fires while the server is still waiting for players); it only dates the start so
    // a Wave 1 whose first SI needs 1-4s to find a spot is anchored to the real server start.
    void OnLeftSafeAreaHint(double now) {
        if (phase_ == WavePhase::Idle && saferoomLeftAt_ < 0.0) {
            saferoomLeftAt_ = now;
            saferoomLeftFromEvent_ = false;
            saferoomLeftHint_ = true;
            idleBurstCount_ = 0;
        }
    }

    void OnPanicEventStart(double now) {
        if (!IsEventPressureActive(now)) pressureStartedAt_ = now;
        panicUntil_ = std::max(panicUntil_, now + kPanicEventHoldSecs);
        OnEventPressureStarted(now);
    }

    void OnAlarmCarStart(double now) {
        if (!IsEventPressureActive(now)) pressureStartedAt_ = now;
        panicUntil_ = std::max(panicUntil_, now + kAlarmCarHoldSecs);
        OnEventPressureStarted(now);
    }

    void OnPanicEventFinished() {
        panicUntil_ = 0.0;
    }

    void OnFinaleStart(double now) {
        if (!IsEventPressureActive(now)) pressureStartedAt_ = now;
        finaleActive_ = true;
        OnEventPressureStarted(now);
    }

    bool IsFinaleActive() const { return finaleActive_; }

    void OnFiniteHordeState(bool active, double now) {
        if (active && !IsEventPressureActive(now)) pressureStartedAt_ = now;
        finiteHordeActive_ = active;
        if (active) OnEventPressureStarted(now);
    }

    // Called from IGameEventListener2 ("player_spawn") when GetPlayerForUserID(uid) is still 0
    // (brand-new AI SI bot whose userinfo stringtable entry has not arrived yet during an active round).
    void OnUnresolvedPlayerSpawn(int userId, double now) {
        if (userId <= 0 || !HasActiveRoundOrLeftSafe()) return;
        PruneUnresolvedSpawns(now);
        for (int i = 1; i < kMaxClientSlots; ++i) {
            if ((slots_[i].activeNormalSi || slots_[i].isTank) && slots_[i].userId == userId) return;
        }
        for (const auto& p : pendingUnresolvedSpawns_) {
            if (p.userId == userId) return;
        }
        const int cap = (cfg_.siLimit > 0) ? cfg_.siLimit : 16;
        if (static_cast<int>(pendingUnresolvedSpawns_.size()) < cap) {
            pendingUnresolvedSpawns_.push_back({ userId, now, now + kUnresolvedSpawnTtl });
        }
    }

    // Called from IGameEventListener2 ("player_spawn").
    void OnPlayerSpawn(int slot, int userId, bool isInfected, bool isTank, bool isGhost, double now, int zombieClass = 0) {
        if (slot <= 0 || slot >= kMaxClientSlots) return;
        ConsumeUnresolvedSpawnByUid(userId);
        TrackedSlot& s = slots_[slot];
        if (!isInfected) {
            s.activeNormalSi = false;
            s.isTank = false;
            s.isGhost = false;
            s.isLureProbe = false;
            s.zombieClass = 0;
            return;
        }
        if (isTank) {
            s.activeNormalSi = false;
            s.isTank = true;
            s.isGhost = isGhost;
            s.isLureProbe = false;
            s.zombieClass = 8;
            s.userId = userId;
            s.spawnTime = now;
            return;
        }
        if (isGhost) {
            s.activeNormalSi = false;
            s.isTank = false;
            s.isGhost = true;
            s.isLureProbe = false;
            s.zombieClass = zombieClass;
            s.userId = userId;
            return;
        }
        // Duplicate guard for identical live slot/userid firing twice in <0.35s
        if (s.activeNormalSi && s.userId == userId && (now - s.spawnTime) < 0.35) {
            if (zombieClass >= 1 && zombieClass <= 6) s.zombieClass = zombieClass;
            return;
        }
        s.activeNormalSi = true;
        s.isTank = false;
        s.isGhost = false;
        s.isLureProbe = false;
        s.zombieClass = zombieClass;
        s.wasNormalSiAtDeath = false;
        s.deathFromEvent = false;
        s.seenResourceAlive = false;
        s.seenEntityAlive = false;
        s.seenResourceConnected = false;
        s.userId = userId;
        s.spawnTime = now;
        HandleNormalSiSpawn(now, slot, zombieClass);
    }

    // Called from IGameEventListener2 ("lunge_pounce", "tongue_grab", "charger_charge_start",
    // "jockey_ride", "player_incapacitated", "player_ledge_grab") for 2027-01 Anti-Bait Lure release.
    void OnLureEngaged(double now) {
        if (phase_ != WavePhase::AntiBaitHold || !lureActive_) return;
        if (holdDeadline_ >= 0.0 && (now - holdDeadline_) < 0.35) return;
        const int prevLure = lureSpawnedCount_;
        const int curAlive = CountAliveNormalSi();
        StartWaveOffGrid(now, 0, curAlive);
        expectedWaveBudget_ = std::max(1, cfg_.siLimit - std::max(curAlive, prevLure));
        waveQueueSpawnedCount_ = (cfg_.siLimit > 0) ? std::min(cfg_.siLimit, prevLure) : prevLure;
        waveStartedFromDeadlineFallback_ = true;
    }

    // Called from IGameEventListener2 ("player_hurt"): damaging a tracked Lure probe releases Main Wave at once.
    void OnPlayerHurt(int victimSlot, int attackerSlot, int dmgHealth, double now) {
        if (dmgHealth <= 0 || victimSlot <= 0 || victimSlot >= kMaxClientSlots) return;
        if (!lureActive_ || phase_ != WavePhase::AntiBaitHold) return;
        if (!slots_[victimSlot].isLureProbe) return;
        if (attackerSlot > 0 && attackerSlot < kMaxClientSlots &&
            (slots_[attackerSlot].activeNormalSi || slots_[attackerSlot].isTank)) {
            return;
        }
        OnLureEngaged(now);
    }

    // Called from IGameEventListener2 ("tank_spawn").
    void OnTankSpawn(int slot, int userId, double now) {
        if (slot <= 0 || slot >= kMaxClientSlots) return;
        ConsumeUnresolvedSpawnByUid(userId);
        TrackedSlot& s = slots_[slot];
        if (s.activeNormalSi && (now - s.spawnTime) < 0.25 && phase_ == WavePhase::KillPhase && waveSpawnedCount_ > 0) {
            --waveSpawnedCount_;
        }
        s.activeNormalSi = false;
        s.isTank = true;
        s.isGhost = false;
        s.wasNormalSiAtDeath = false;
        s.userId = userId;
        s.spawnTime = now;
    }

    // Called from IGameEventListener2 ("player_death").
    void OnPlayerDeath(int slot, int userId, double now) {
        if (slot <= 0 || slot >= kMaxClientSlots) return;
        ConsumeUnresolvedSpawnByUid(userId);
        hadLiveDeathEvent_ = true;
        TrackedSlot& s = slots_[slot];
        if (userId == 0 || s.userId == 0 || s.userId == userId) {
            if (s.activeNormalSi || s.isTank) {
                const bool wasLure = s.isLureProbe;
                deathEventsReachClient_ = true;
                s.wasNormalSiAtDeath = s.activeNormalSi && !s.isTank && !s.isGhost;
                s.activeNormalSi = false;
                s.isTank = false;
                s.isGhost = false;
                s.isLureProbe = false;
                s.deathFromEvent = true;
                s.lastDeathTime = now;
                if (wasLure && lureActive_) {
                    OnLureEngaged(now);
                }
            }
        }
    }

    // Reconcile tracked slots against periodic GetPlayerInfo + DT_TerrorPlayerResource + EntityList observations.
    void ReconcileSlots(const SlotObservation obs[kMaxClientSlots], int maxSlot, double now,
                        bool killFeedActive, bool resourceAliveReliable = false) {
        const int limit = std::min(maxSlot, kMaxClientSlots - 1);
        PruneTeleports(now);
        PruneUnresolvedSpawns(now);
        if (resourceAliveReliable) everSawResourceAlive_ = true;
        for (int i = 1; i <= limit; ++i) {
            if (obs[i].connected && obs[i].team == 3 && obs[i].knownAlive && obs[i].alive) {
                everSawResourceAlive_ = true;
            }
        }

        if (!hasInitializedSlots_) {
            hasInitializedSlots_ = true;
            for (int i = 1; i <= limit; ++i) {
                const SlotObservation& o = obs[i];
                TrackedSlot& s = slots_[i];
                if (!o.connected || o.team != 3) continue;
                const bool isTank = (o.zombieClass == 8);
                const bool isGhost = o.knownGhost && o.ghost;
                const bool isAlive = !o.knownAlive || o.alive;
                if (isTank && isAlive && !isGhost) {
                    s.isTank = true;
                    s.userId = o.userId;
                    s.spawnTime = now;
                } else if (!isTank && isAlive && !isGhost &&
                           ((o.zombieClass >= 1 && o.zombieClass <= 6) ||
                            (o.zombieClass == 0 && o.knownAlive && o.alive))) {
                    s.activeNormalSi = true;
                    s.userId = o.userId;
                    s.spawnTime = now;
                }
            }
            return;
        }

        for (int i = 1; i <= limit; ++i) {
            const SlotObservation& o = obs[i];
            TrackedSlot& s = slots_[i];

            const bool slotStillSameInfected =
                o.connected && (o.team == 3 || o.team == 0) &&
                (s.userId == 0 || o.userId == 0 || o.userId == s.userId);

            if (s.activeNormalSi) {
                const double freshGrace = (o.fakePlayer && !killFeedActive)
                    ? kFreshSpawnBotResourceGrace
                    : kFreshSpawnResourceGrace;
                if (o.connected && (o.team == 0 || o.team == 3) &&
                    (s.userId == 0 || o.userId == 0 || o.userId == s.userId)) {
                    s.seenResourceConnected = true;
                    // Keep the two sources apart: an entity seen alive must not make a stale
                    // DT_TerrorPlayerResource::m_bAlive==0 (2.5 Hz) look like a 1->0 death. That used to
                    // drop about half of every wave for 0.4s right after it spawned.
                    if (o.team == 3 && o.knownAlive && o.alive) {
                        if (o.entityConfirmedAlive) s.seenEntityAlive = true;
                        else s.seenResourceAlive = true;
                    }
                }

                if (!o.connected && !s.seenResourceConnected && (now - s.spawnTime) < freshGrace) {
                    // Brand-new SI bot whose player_spawn arrived before CTerrorPlayerResource/userinfo replicated.
                    continue;
                }

                if (o.connected && o.team == 1 && o.fakePlayer &&
                    !s.seenResourceAlive && !o.entityConfirmedDead &&
                    (s.userId == 0 || o.userId == 0 || o.userId == s.userId) &&
                    (now - s.spawnTime) < freshGrace) {
                    // Brand-new SI bot whose CTerrorPlayerResource::m_iTeam still holds stale 1 (Spectator)
                    // before ChangeClientTeam(3) replicates on the 2.5 Hz resource broadcast.
                    continue;
                }

                if (!o.connected || (o.team != 0 && o.team != 3) || (s.userId != 0 && o.userId != 0 && o.userId != s.userId)) {
                    // Normal SI vanished from slot!
                    const bool wasLure = s.isLureProbe;
                    s.activeNormalSi = false;
                    s.wasNormalSiAtDeath = false;
                    s.seenResourceAlive = false;
                    s.seenResourceConnected = false;
                    s.isLureProbe = false;
                    const bool diedRecently = (s.lastDeathTime > 0.0 && (now - s.lastDeathTime) <= 1.5);
                    // On Anne servers, Event_PlayerDeath waits 0.5s before Timer_KickBot, so
                    // DT_TerrorPlayerResource::m_bAlive flips 1->0 well before disconnect even when
                    // CS Killfeed suppresses player_death. KickClient("Teleport SI") disconnects live bots immediately.
                    // Never emit a teleport token when a slot explicitly switched to Survivor/Spectator.
                    const bool switchedToNonInfected = o.connected && (o.team == 1 || o.team == 2);
                    const bool canDistinguishDeath = hadLiveDeathEvent_ || !killFeedActive || everSawResourceAlive_;
                    if (phase_ != WavePhase::Idle && !diedRecently && !switchedToNonInfected && canDistinguishDeath) {
                        if (cfg_.siLimit <= 0 || static_cast<int>(pendingTeleportExpiries_.size()) < cfg_.siLimit) {
                            pendingTeleportExpiries_.push_back({ now, now + kTeleportTokenTtl });
                        }
                    }
                    if (wasLure && lureActive_ && !HasActiveLureProbe()) {
                        OnLureEngaged(now);
                    }
                    // If a brand-new bot already occupies this exact slot in the same poll, handle below.
                } else if (o.knownGhost && o.ghost) {
                    s.wasNormalSiAtDeath = false;
                    s.activeNormalSi = false;
                    s.seenResourceAlive = false;
                    s.isGhost = true;
                } else if (o.knownAlive && !o.alive) {
                    // Ignore stale DT_TerrorPlayerResource::m_bAlive==0 (and a C_TerrorPlayer that still
                    // reads dead) during the fresh-spawn grace window after player_spawn on a reused slot,
                    // unless that same source already reported this bot alive. Real deaths in that window
                    // arrive as player_death anyway.
                    const double entityGrace =
                        (deathEventsReachClient_ || !killFeedActive) ? freshGrace : kFreshSpawnEntityGrace;
                    const bool deathBelievable = o.entityConfirmedDead
                        ? (s.seenEntityAlive || (now - s.spawnTime) >= entityGrace)
                        : (s.seenResourceAlive || (now - s.spawnTime) >= freshGrace);
                    if (deathBelievable) {
                        const bool wasLure = s.isLureProbe;
                        s.deathFromEvent = false;
                        s.wasNormalSiAtDeath = true;
                        s.activeNormalSi = false;
                        s.seenResourceAlive = false;
                        s.seenResourceConnected = false;
                        s.isLureProbe = false;
                        s.lastDeathTime = now;
                        if (wasLure && lureActive_) {
                            OnLureEngaged(now);
                        }
                    }
                } else if (o.zombieClass == 8) {
                    s.wasNormalSiAtDeath = false;
                    s.activeNormalSi = false;
                    s.seenResourceAlive = false;
                    s.isTank = true;
                }
            }

            if (s.isTank) {
                if (!slotStillSameInfected || (o.knownAlive && !o.alive)) {
                    s.isTank = false;
                    s.wasNormalSiAtDeath = false;
                    s.lastDeathTime = now;
                } else if (o.zombieClass >= 1 && o.zombieClass <= 6) {
                    // Authoritative class (entity/bot name) proves this slot is a normal SI, not a Tank;
                    // downgrade immediately so a phantom Tank can never block ShouldEarlyTrigger.
                    s.isTank = false;
                    s.wasNormalSiAtDeath = false;
                }
            }

            if ((s.activeNormalSi || s.isTank) && o.connected && o.userId != 0 &&
                (s.userId == 0 || o.userId == s.userId)) {
                ConsumeUnresolvedSpawnByUid(o.userId);
            }

            // Promote pending pre-userinfo player_spawn as soon as userinfo assigns its slot/userId,
            // without waiting ~400ms for CTerrorPlayerResource to broadcast team=3 & alive=1.
            if (!s.activeNormalSi && !s.isTank && o.connected && o.userId != 0 &&
                HasPendingUnresolvedSpawn(o.userId)) {
                if (o.team == 2) {
                    ConsumeUnresolvedSpawnByUid(o.userId);
                } else if (o.zombieClass == 8) {
                    double spawnT = now;
                    TakePendingUnresolvedSpawn(o.userId, spawnT);
                    if (!(s.userId == o.userId && s.lastDeathTime > 0.0 && (now - s.lastDeathTime) < 0.4)) {
                        s.isTank = true;
                        s.isGhost = (o.knownGhost && o.ghost);
                        s.wasNormalSiAtDeath = false;
                        s.userId = o.userId;
                        s.spawnTime = now;
                    }
                } else if (o.team == 3 || (o.zombieClass >= 1 && o.zombieClass <= 6) ||
                           (o.fakePlayer && o.team != 2)) {
                    const bool isGhost = o.knownGhost && o.ghost;
                    double spawnT = now;
                    TakePendingUnresolvedSpawn(o.userId, spawnT);
                    if (!isGhost && !o.entityConfirmedDead &&
                        !(s.userId == o.userId && s.lastDeathTime > 0.0 && (now - s.lastDeathTime) < 0.4)) {
                        s.activeNormalSi = true;
                        s.isTank = false;
                        s.isGhost = false;
                        s.isLureProbe = false;
                        s.zombieClass = o.zombieClass;
                        s.wasNormalSiAtDeath = false;
                        s.deathFromEvent = false;
                        s.seenEntityAlive = o.entityConfirmedAlive;
                        s.seenResourceAlive = (o.team == 3 && o.knownAlive && o.alive && !o.entityConfirmedAlive);
                        s.seenResourceConnected = true;
                        s.userId = o.userId;
                        s.spawnTime = now;
                        HandleNormalSiSpawn(spawnT, i, o.zombieClass);
                    }
                }
            }

            // Detect newly appeared alive normal SI (e.g. Traitor dematerialize->materialize, missed event,
            // or DT_TerrorPlayerResource replicating team=3 & alive=1 before userinfo bot name arrives).
            if (!s.activeNormalSi && !s.isTank && o.connected && o.team == 3) {
                const bool isTank = (o.zombieClass == 8);
                const bool isGhost = o.knownGhost && o.ghost;
                const bool isAlive = o.knownAlive ? o.alive : false;
                const bool isNormal = (o.zombieClass >= 1 && o.zombieClass <= 6) ||
                                      (o.zombieClass == 0 && o.knownAlive && o.alive && !isGhost);
                if (isTank && isAlive && !isGhost) {
                    if (!(s.userId == o.userId && s.lastDeathTime > 0.0 && (now - s.lastDeathTime) < 0.4)) {
                        s.isTank = true;
                        s.isGhost = false;
                        s.wasNormalSiAtDeath = false;
                        s.userId = o.userId;
                        s.spawnTime = now;
                    }
                } else if (!isTank && isNormal && isAlive && !isGhost) {
                    // Avoid resurrecting a slot we literally just recorded dying in the last 0.4s with same userId.
                    // A bot whose player_death event we received stays dead (its m_bAlive==1 is only stale).
                    const bool sameUser = (s.userId == o.userId);
                    const double deadFor = now - s.lastDeathTime;
                    const bool sameBotKilledByEvent = sameUser && o.userId != 0 && o.fakePlayer &&
                                                      s.deathFromEvent && deadFor < 3.0;
                    if (!sameBotKilledByEvent && !(sameUser && s.lastDeathTime > 0.0 && deadFor < 0.4)) {
                        if (o.userId == 0) PopOldestUnresolvedSpawn(now);
                        // Same bot alive again without a player_death: the earlier "death" was a misread, so
                        // this is not a new spawn (counting it twice ends the wave's spawn burst too early).
                        const bool misreadDeath = sameUser && o.userId != 0 && o.fakePlayer && s.wasNormalSiAtDeath;
                        s.activeNormalSi = true;
                        s.isGhost = false;
                        s.isLureProbe = false;
                        s.zombieClass = o.zombieClass;
                        s.wasNormalSiAtDeath = false;
                        s.deathFromEvent = false;
                        s.seenEntityAlive = o.entityConfirmedAlive;
                        s.seenResourceAlive = (o.knownAlive && o.alive && !o.entityConfirmedAlive);
                        s.seenResourceConnected = o.connected;
                        s.userId = o.userId;
                        s.spawnTime = now;
                        if (!misreadDeath) HandleNormalSiSpawn(now, i, o.zombieClass);
                    }
                }
            }
        }
    }

    // Main per-frame update (call once per frame when in game).
    void Update(const WorldSnapshot& snap) {
        if (snap.paused) return;
        const double now = snap.now;
        RecordTeamSample(snap);

        if (snap.isFinale && !finaleActive_) {
            OnFinaleStart(now);
        }

        // After round_end/mission_lost, hasLeftSafeArea stays true briefly during fade-out.
        // Stay Idle ("--") instead of flashing Syncing until the next round resets it.
        if (awaitingNextRound_) {
            if (!snap.hasLeftSafeArea) {
                awaitingNextRound_ = false;
                hasFirstSnapshot_ = true;
                lastObservedLeftSafe_ = false;
            }
            return;
        }

        // First snapshot after connecting: distinguish saferoom idle vs late-join mid-round
        if (!hasFirstSnapshot_) {
            hasFirstSnapshot_ = true;
            lastObservedLeftSafe_ = snap.hasLeftSafeArea;
            if (snap.hasLeftSafeArea && phase_ == WavePhase::Idle) {
                phase_ = WavePhase::Syncing;
            }
        } else {
            if (!lastObservedLeftSafe_ && snap.hasLeftSafeArea && phase_ == WavePhase::Idle) {
                // The 2.5 Hz poll trails player_left_safe_area; keep the event's date when we have it.
                if (!(saferoomLeftHint_ && (now - saferoomLeftAt_) <= 1.0)) {
                    saferoomLeftAt_ = now;
                    saferoomLeftFromEvent_ = false;
                    saferoomLeftHint_ = false;
                }
                idleBurstCount_ = 0;
            }
            lastObservedLeftSafe_ = snap.hasLeftSafeArea;
        }

        // Only arm synthetic Wave 1 when the real player_left_start_area GameEvent fired
        // (matching server's 0.1s Timer_SpawnFirstWave), NOT from a potentially pre-start
        // m_hasAnySurvivorLeftSafeArea poll on open-start Chapter 1 maps (e.g. c2m1_highway [缺人]).
        // Mark the synthetic start doubtful so if round-settle delays the real Wave 1 full burst
        // by >0.8s (e.g. c4m1 black-screen player_left_start_area), MoveWaveToFullBurst re-anchors it.
        if (phase_ == WavePhase::Idle && saferoomLeftFromEvent_ && saferoomLeftAt_ >= 0.0 &&
            (now - saferoomLeftAt_) >= 0.25) {
            StartWave(saferoomLeftAt_ + 0.1, false);
            if (waveIndex_ == 1 && waveSpawnedCount_ == 0 && CountAliveNormalSi() == 0) {
                wave1SyntheticNoSpawn_ = true;
                DoubtWaveStart(true);
            }
        }

        if (phase_ == WavePhase::Idle || phase_ == WavePhase::Syncing) return;

        // Track peak alive in current wave (used for carryover SpawnQueue estimate)
        const int aliveNow = CountAliveNormalSi();
        if (phase_ == WavePhase::KillPhase && aliveNow > peakAliveInWave_) {
            peakAliveInWave_ = aliveNow;
        }

        // Step server's 1.0s Timer_CheckSpawnWindow cadence using origin + integer step
        // (avoids cumulative floating-point drift across repeated += 1.0 increments).
        if (nextCheckTick_ <= 0.0) {
            checkGridOrigin_ = waveStartTime_;
            checkGridStep_ = 1;
            nextCheckTick_ = checkGridOrigin_ + 1.0;
        }
        int guard = 0;
        while (now >= nextCheckTick_ + kKillTickSlack && guard++ < 60) {
            const double tickTime = nextCheckTick_;
            ++checkGridStep_;
            nextCheckTick_ = checkGridOrigin_ + static_cast<double>(checkGridStep_);
            StepServerSecondTick(snap, tickTime);
        }

        // Mark wave spawn burst completed at current `now` (after catching up earlier ticks so
        // spawns arriving strictly after an earlier tickTime can never retroactively arm it).
        UpdateWaveBurstCompletion(now);

        // In a lift the first SI are late for lack of a spawn spot, so their absence does not mean the hold goes on:
        // trust our own copy of Anti-Bait (c4m2 lift: "hold" stayed 3.5s too long).
        if (phase_ == WavePhase::AntiBaitHold && holdReleaseSince_ > 0.0 &&
            (antiBaitBurstCount_ == 0 || now - antiBaitBurstLastTime_ > 1.5)) {
            const double released = holdReleaseSince_ + kAntiBaitReleaseConfirm;
            if (now - released >= kHoldInferDelay && SpawnsLookBlocked(released)) {
                StartWave(released, 0, aliveNow);
                DoubtWaveStart(true);
            }
        }

        // The countdown is over and no new wave has shown up yet. The server decided at the deadline: either it
        // opened the wave (its SI normally arrive within 0.2s) or Anti-Bait holds it.
        // 1) All M specials already alive: the wave opened on time but cannot spawn until a slot frees up.
        // 2) A wave-sized burst was booked as leftovers of the previous wave: that was the wave, go back to it.
        // 3) The team could be held (clustered, nobody vulnerable, not 1000u away from where it was 14s ago):
        //    no SI means a hold.
        // 4) A lift ride / a previous wave that could not spawn either explains the missing SI: keep the deadline.
        // 5) Otherwise wait up to 5.5s, then assume the kill phase and let the next burst re-anchor it.
        if (phase_ == WavePhase::Countdown && deadlineReachedAt_ >= 0.0) {
            const int curAlive = CountAliveNormalSi();
            const double deadline = deadlineReachedAt_;
            // A kill right before our check tick may have missed the server's: then it is one second behind us.
            const double pastDeadline = now - deadline - (marginalTrigger_ ? 1.0 : 0.0);
            const bool blocked = SpawnsLookBlocked(now);
            // Upstream anti_baiter.inc only suppresses Anti-Bait when a Tank is within kAntiBaitTankDist
            // (1200u), already checked by IsAntiBaitEventBlocked(snap). A far-away Tank does NOT block hold.
            const bool eligible = !blocked && !IsAntiBaitEventBlocked(snap) && IsHoldFormation(now);
            const double stalled = now - std::min(std::min(abLastProgressTime_, abLastMoveTime_), LastLastingProgress());
            deadlineHoldPlausible_ = eligible && stalled - (now - deadline) >= kAntiBaitWindow + kAntiBaitHoldConfirm - 0.15;
            if (cfg_.siLimit > 0 && curAlive >= cfg_.siLimit && !ShouldHoldWave(now)) {
                StartWave(deadline, 0, curAlive);
            } else if (pastDeadline >= kHoldInferDelay && AbsorbedBurstWasAWave(now)) {
                const double anchored = AnchorToServerCheckGrid(absorbedAt_, true);
                StartWave(anchored, absorbedSpawns_, absorbedAliveBefore_, absorbedLast_);
            } else if (pastDeadline >= kHoldInferDelay && deadlineHoldPlausible_) {
                EnterAntiBaitHold(deadline, true);
            } else if (pastDeadline >= 1.4 && eligible && stalled - (now - deadline) >= kAntiBaitWindow - 1.0) {
                EnterAntiBaitHold(deadline, true);
            } else if (blocked && pastDeadline >= 1.5) {
                // Spawns stay queued until the doors open; the wave itself is on time, so its CheckWindow is too.
                const bool holdDoubted = holdDoubted_;
                StartWave(deadline, 0, curAlive);
                if (holdDoubted) DoubtWaveStart(false);
            } else if (pastDeadline >= 5.5) {
                StartWave(deadline, 0, curAlive);
                waveStartedFromDeadlineFallback_ = true;
            }
        }
    }

    WaveDisplay GetDisplay(double now) const {
        WaveDisplay d;
        d.phase = phase_;
        const int trackedAlive = CountAliveNormalSi();
        const int unresolved = CountPendingUnresolvedSpawns(now);
        d.aliveSpecials = (cfg_.siLimit > 0 && unresolved > 0)
            ? std::max(trackedAlive, std::min(cfg_.siLimit, trackedAlive + unresolved))
            : trackedAlive;
        d.siLimit = cfg_.siLimit;
        d.waveIndex = waveIndex_;
        d.antiBaitPredictedHold = ShouldHoldWave(now);
        d.eventPressureActive = IsEventPressureActive(now);
        if (phase_ == WavePhase::Countdown) {
            const double rem = cfg_.spawnInterval - (now - timerStartTime_);
            d.remaining = (rem > 0.0) ? rem : 0.0;
            // Deadline passed without a hold: the server is already in the next wave's kill phase even though
            // its first SI may need another 1-3s to find a spawn spot (wave timing stays on the deadline).
            if (deadlineReachedAt_ >= 0.0 &&
                (now - deadlineReachedAt_) >= kDeadlineDisplayGrace + (marginalTrigger_ ? 1.0 : 0.0) &&
                !deadlineHoldPlausible_) {
                d.phase = WavePhase::KillPhase;
                d.remaining = -1.0;
            }
        } else if (phase_ == WavePhase::AntiBaitHold && holdDeadline_ >= 0.0 &&
                   ((now - holdDeadline_) < kHoldDisplayDelay ||
                    (antiBaitBurstCount_ > 0 && (antiBaitBurstFirstTime_ - holdDeadline_) < 0.35 &&
                     (now - antiBaitBurstFirstTime_) < 0.35))) {
            // Predicted hold, but the wave may still come this instant: no "hold" flicker before its SI arrive.
            d.phase = WavePhase::Countdown;
            d.remaining = 0.0;
        } else {
            d.remaining = -1.0;
        }
        return d;
    }

    bool HasActiveRoundOrLeftSafe() const {
        return !awaitingNextRound_ &&
               (phase_ != WavePhase::Idle || saferoomLeftAt_ >= 0.0 || lastObservedLeftSafe_);
    }

    int CountAliveNormalSi() const {
        int n = 0;
        for (int i = 1; i < kMaxClientSlots; ++i) {
            if (slots_[i].activeNormalSi && !slots_[i].isTank && !slots_[i].isGhost) ++n;
        }
        return n;
    }

    int CountAliveTanks() const {
        int n = 0;
        for (int i = 1; i < kMaxClientSlots; ++i) {
            if (slots_[i].isTank && !slots_[i].isGhost) ++n;
        }
        return n;
    }

    AntiBaitState GetAntiBaitState() const { return abState_; }
    bool IsWaveBurstDone() const { return waveBurstDone_; }
    int PendingTeleportCount() const { return static_cast<int>(pendingTeleportExpiries_.size()); }
    int CarryoverQueueEstimate() const { return carryoverQueueEstimate_; }
    bool IsCheckTickDue(double now) const {
        if (phase_ == WavePhase::Idle || phase_ == WavePhase::Syncing) return false;
        return nextCheckTick_ > 0.0 && now >= nextCheckTick_ + kKillTickSlack;
    }

private:
    struct TrackedSlot {
        int userId = 0;
        int zombieClass = 0;
        bool activeNormalSi = false;
        bool isTank = false;
        bool isGhost = false;
        bool isLureProbe = false;
        bool wasNormalSiAtDeath = false;
        bool seenResourceAlive = false;
        bool seenEntityAlive = false;
        bool seenResourceConnected = false;
        bool deathFromEvent = false;
        double spawnTime = 0.0;
        double lastDeathTime = -100.0;
    };

    // Formation of the survivors at one moment (mirrors AntiBait_GetProgressSnapshot).
    struct TeamSample {
        double t = -1.0;
        bool blocked = false;     // AntiBait_IsEventBlocked
        int active = 0;
        int vulnerable = 0;
        bool holding = false;
        bool spread = true;       // attackable spread
        float spreadDist = 0.0f;
        float zRange = 0.0f;
        float center[3] = { 0.0f, 0.0f, 0.0f };
        int flowPct = -1;
    };

    // Count normal SI that were alive at `atTime` (prevents poll-overshoot / frame-hitch deaths that
    // occurred strictly AFTER `tickTime` from retroactively triggering an earlier 1.0s server tick).
    int CountAliveNormalSiAt(double atTime) const {
        int n = 0;
        for (int i = 1; i < kMaxClientSlots; ++i) {
            const TrackedSlot& s = slots_[i];
            if (s.activeNormalSi && !s.isTank && !s.isGhost) {
                if (s.spawnTime <= atTime + 0.015) ++n;
            } else if (s.wasNormalSiAtDeath && s.lastDeathTime > atTime + kKillTickSlack && s.spawnTime <= atTime + 0.015) {
                ++n;
            }
        }
        return n;
    }

    // The server's 1.0s Timer_CheckSpawnWindow (`gST.hCheck`) is created once per round and NEVER reset by
    // StartWave(), so its phase is one constant per round that every release re-measures (its first spawn lands
    // kDefaultWaveSpawnLead after a tick). `residual` is that measurement minus our grid.
    static double GridCorrection(double residual) {
        if (residual < -0.04) return residual * 0.8;              // SI cannot spawn before the release: we run late
        if (residual <= 0.08) return residual * 0.35;             // normal Nav-search jitter
        if (residual <= 0.40) return residual * 0.7;              // we run early
        return residual * 0.5;                                    // early grid or a slow Nav search
    }

    // Snap an observed wave-release firstSpawnTime onto the server's check grid.
    double AnchorToServerCheckGrid(double firstSpawnTime, bool allowExistingGridSnap) const {
        const double est = std::max(0.0, firstSpawnTime - kDefaultWaveSpawnLead);
        if (!allowExistingGridSnap || !hasCheckGrid_ || nextCheckTick_ <= 0.0) return est;
        const double nearest = nextCheckTick_ + std::round(est - nextCheckTick_);
        const double residual = est - nearest;
        if (std::fabs(residual) <= 0.16) return nearest + GridCorrection(residual);
        // Too far off to be jitter. A grid that several releases have confirmed wins over one spawn that may be
        // a straggler or a slow Nav search; an unconfirmed one follows the spawn.
        if (gridConfirmCount_ >= 1) return (residual > 0.0) ? nearest : nearest - 1.0;
        if (residual > 0.0) return nearest + residual * 0.35;
        return est;
    }

    // True when the grid is trustworthy and this first spawn lies clearly between two of its ticks. First spawns
    // land within 0.1s of a tick (or a whole retry later), so the release itself was not on a tick.
    bool IsBetweenCheckTicks(double firstSpawnTime) const {
        if (!hasCheckGrid_ || nextCheckTick_ <= 0.0 || gridConfirmCount_ < 1) return false;
        const double offset = firstSpawnTime - kDefaultWaveSpawnLead - nextCheckTick_;
        return std::fabs(offset - std::round(offset)) > 0.16;
    }

    // True when this first spawn fits a release on one of the server's check ticks (also when the grid is unknown).
    // Wave 1 dates the grid only to about 0.1s, so allow more until a second release has confirmed it.
    bool IsOnCheckTick(double firstSpawnTime) const {
        if (!hasCheckGrid_ || nextCheckTick_ <= 0.0) return true;
        const double slack = (gridConfirmCount_ < 1) ? 0.08 : 0.0;
        const double offset = firstSpawnTime - kDefaultWaveSpawnLead - nextCheckTick_;
        const double off = offset - std::round(offset);
        return off >= -0.07 - slack && off <= 0.17 + slack;
    }

    // SI had nowhere to spawn lately (lift ride, or the previous wave never got one out), so a wave without any
    // spawns says nothing about Anti-Bait.
    bool SpawnsLookBlocked(double now) const {
        return prevWaveBlocked_ || (lastLiftMoveAt_ >= 0.0 && (now - lastLiftMoveAt_) <= kSpawnBlockedMemory);
    }

    void ClearAbsorbedBurst() {
        absorbCount_ = 0;
        absorbFirst_ = 0.0;
        absorbLast_ = 0.0;
        absorbAliveBefore_ = 0;
        absorbedAt_ = 0.0;
        absorbedLast_ = 0.0;
        absorbedSpawns_ = 0;
        absorbedAliveBefore_ = 0;
    }

    // Waves start on a check tick (or at once when event pressure ends a hold); leftovers of the previous wave come
    // whenever a spot opens up.
    bool AbsorbedBurstWasAWave(double now) const {
        return absorbedAt_ > timerStartTime_ && absorbedAt_ > 0.0 &&
               LooksLikeRelease(absorbedAt_) && now >= absorbedAt_;
    }

    bool LooksLikeRelease(double firstSpawnTime) const {
        const double sincePressure = firstSpawnTime - pressureStartedAt_;
        return IsOnCheckTick(firstSpawnTime) || (pressureStartedAt_ >= 0.0 && sincePressure >= 0.0 && sincePressure <= 1.5);
    }

    // Same, for a grid that no second release has confirmed yet: anything goes.
    bool CouldBeRelease(double firstSpawnTime) const {
        return gridConfirmCount_ < 1 || LooksLikeRelease(firstSpawnTime);
    }

    // Mid-countdown spawns booked as teleports / leftovers of the previous wave. If they come as one wave-sized
    // burst, remember it: should nothing arrive at our deadline, that burst was the server's wave.
    void NoteAbsorbedSpawn(double now, int aliveNow) {
        if (absorbCount_ == 0 || (now - absorbLast_) > 1.5) {
            absorbCount_ = 1;
            absorbFirst_ = now;
            absorbAliveBefore_ = std::max(0, aliveNow - 1);
        } else {
            ++absorbCount_;
        }
        absorbLast_ = now;
        const int need = std::max(3, (cfg_.siLimit + 1) / 2);
        if (cfg_.siLimit >= 4 && absorbCount_ >= need && aliveNow >= absorbAliveBefore_ + need - 1) {
            absorbedAt_ = absorbFirst_;
            absorbedLast_ = now;
            absorbedSpawns_ = absorbCount_;
            absorbedAliveBefore_ = absorbAliveBefore_;
        }
    }

    // Wave start that is NOT on a check tick (event pressure ends a hold at once): keep the round's grid.
    void StartWaveOffGrid(double startTime, int initialSpawnedCount, int aliveBefore, double lastSpawnTime = -1.0) {
        const bool keep = hasCheckGrid_ && nextCheckTick_ > 0.0;
        const double gridTick = nextCheckTick_;
        startTime = std::max(0.0, startTime);
        StartWave(startTime, initialSpawnedCount, aliveBefore, lastSpawnTime);
        if (keep) {
            const double back = std::ceil(gridTick - (startTime + 0.02));
            checkGridOrigin_ = gridTick - back;
            if (checkGridOrigin_ <= startTime + 0.02) checkGridOrigin_ += 1.0;
            checkGridStep_ = 0;
            nextCheckTick_ = checkGridOrigin_;
        }
    }

    void PruneTeleports(double now) {
        size_t w = 0;
        for (size_t i = 0; i < pendingTeleportExpiries_.size(); ++i) {
            if (pendingTeleportExpiries_[i].expiry > now) pendingTeleportExpiries_[w++] = pendingTeleportExpiries_[i];
        }
        pendingTeleportExpiries_.resize(w);
    }

    int CountPendingTeleportsAt(double atTime) const {
        int n = 0;
        for (const auto& tp : pendingTeleportExpiries_) {
            if (tp.queuedAt <= atTime + kKillTickSlack && tp.expiry > atTime) ++n;
        }
        return n;
    }

    void PruneUnresolvedSpawns(double now) {
        size_t w = 0;
        for (size_t i = 0; i < pendingUnresolvedSpawns_.size(); ++i) {
            if (pendingUnresolvedSpawns_[i].expiry > now) pendingUnresolvedSpawns_[w++] = pendingUnresolvedSpawns_[i];
        }
        pendingUnresolvedSpawns_.resize(w);
    }

    void ConsumeUnresolvedSpawnByUid(int userId) {
        if (userId <= 0 || pendingUnresolvedSpawns_.empty()) return;
        size_t w = 0;
        for (size_t i = 0; i < pendingUnresolvedSpawns_.size(); ++i) {
            if (pendingUnresolvedSpawns_[i].userId != userId) {
                pendingUnresolvedSpawns_[w++] = pendingUnresolvedSpawns_[i];
            }
        }
        pendingUnresolvedSpawns_.resize(w);
    }

    bool HasPendingUnresolvedSpawn(int userId) const {
        if (userId <= 0 || pendingUnresolvedSpawns_.empty()) return false;
        for (const auto& p : pendingUnresolvedSpawns_) {
            if (p.userId == userId) return true;
        }
        return false;
    }

    bool TakePendingUnresolvedSpawn(int userId, double& outSpawnTime) {
        if (userId <= 0 || pendingUnresolvedSpawns_.empty()) return false;
        bool found = false;
        size_t w = 0;
        for (size_t i = 0; i < pendingUnresolvedSpawns_.size(); ++i) {
            if (!found && pendingUnresolvedSpawns_[i].userId == userId) {
                outSpawnTime = pendingUnresolvedSpawns_[i].spawnTime;
                found = true;
            } else {
                pendingUnresolvedSpawns_[w++] = pendingUnresolvedSpawns_[i];
            }
        }
        pendingUnresolvedSpawns_.resize(w);
        return found;
    }

    void PopOldestUnresolvedSpawn(double now) {
        PruneUnresolvedSpawns(now);
        if (!pendingUnresolvedSpawns_.empty()) {
            pendingUnresolvedSpawns_.erase(pendingUnresolvedSpawns_.begin());
        }
    }

    int CountPendingUnresolvedSpawns(double now) const {
        int n = 0;
        for (const auto& p : pendingUnresolvedSpawns_) {
            if (p.expiry > now) ++n;
        }
        return n;
    }

    bool ConsumeTeleportToken(double now) {
        PruneTeleports(now);
        if (pendingTeleportExpiries_.empty()) return false;
        pendingTeleportExpiries_.erase(pendingTeleportExpiries_.begin());
        return true;
    }

    void ClearLureState() {
        lureActive_ = false;
        lureMaxCount_ = 0;
        lureSpawnedCount_ = 0;
        lureFirstSpawnTime_ = 0.0;
        lureAliveBefore_ = 0;
        for (int i = 0; i < kMaxClientSlots; ++i) slots_[i].isLureProbe = false;
    }

    bool HasActiveLureProbe() const {
        for (int i = 1; i < kMaxClientSlots; ++i) {
            if (slots_[i].activeNormalSi && slots_[i].isLureProbe) return true;
        }
        return false;
    }

    static bool IsLureClass(int zc) { return zc == 1 || zc == 3; } // Smoker(1) or Hunter(3) only

    // Mirrors upstream wave_control.inc AntiBait_ComputeLureCount: ceil(siLimit / 4), keeping >= 1 slot for main wave.
    int ComputeMaxLureCount(int aliveBefore) const {
        if (cfg_.siLimit <= 1 || cfg_.isAllCharger) return 0;
        const int slotsLeft = cfg_.siLimit - aliveBefore;
        if (slotsLeft <= 1) return 0;
        const int want = (cfg_.siLimit + 3) / 4;
        return std::min(want, slotsLeft - 1);
    }

    void EnterAntiBaitHold(double deadline, bool inferred) {
        phase_ = WavePhase::AntiBaitHold;
        holdDeadline_ = deadline;
        holdInferred_ = inferred;
        holdReleaseSince_ = 0.0;
        antiBaitBurstCount_ = 0;
        antiBaitBurstFirstTime_ = 0.0;
        antiBaitBurstLastTime_ = 0.0;
        antiBaitBurstAliveBefore_ = CountAliveNormalSi();
        ClearLureState();
    }

    // ---- Waves whose start had to be guessed because their SI did not come at once ----
    static int FullBurstSize(int budget) { return std::max(4, (budget * 4 + 4) / 5); }
    // Scale burst span slightly for >11 SI servers under 2027-01 inf_max_spawns_per_frame = 1.
    double FullBurstSpan() const { return std::max(kFullBurstSpan, 0.045 * static_cast<double>(cfg_.siLimit)); }
    bool CanTellTrickle(int aliveBefore) const { return cfg_.siLimit - aliveBefore >= 4; }

    void ClearStartDoubt() {
        startDoubtful_ = false;
        doubtOffTick_ = false;
        lateBurstCount_ = 0;
        lateBurstFirst_ = 0.0;
        lateBurstLast_ = 0.0;
        lateBurstAliveBefore_ = 0;
    }

    // `offTickToo`: a burst between two check ticks may also be the release (unknown event pressure).
    void DoubtWaveStart(bool offTickToo, double burstFirst = 0.0, int burstCount = 0, int aliveBefore = 0, double burstLast = 0.0) {
        startDoubtful_ = true;
        doubtOffTick_ = offTickToo;
        lateBurstFirst_ = burstFirst;
        lateBurstCount_ = burstCount;
        lateBurstAliveBefore_ = aliveBefore;
        lateBurstLast_ = burstLast;
    }

    // The wave opened on the last check tick at least one band timeout before its first SI.
    double LateWaveStart(double earliest, double firstSpawn) const {
        double latest = firstSpawn - kNavBandTimeout + 0.03;
        if (hasCheckGrid_ && nextCheckTick_ > 0.0) latest = nextCheckTick_ + std::floor(latest - nextCheckTick_);
        return std::max(earliest, latest);
    }

    // One more SI of a wave with a guessed start. A whole wave at once means the server only released it now
    // (a hold we missed or ended too early); a trickle leaves the guess alone. True when the wave was moved.
    bool MoveWaveToFullBurst(double now, int aliveNow) {
        if (!startDoubtful_ || cfg_.siLimit < 4) return false;
        if (lateBurstCount_ == 0 || (now - lateBurstFirst_) > FullBurstSpan() ||
            ((now - lateBurstLast_) > kStragglerGap && !LooksLikeRelease(lateBurstFirst_) && LooksLikeRelease(now))) {
            lateBurstCount_ = 1;
            lateBurstFirst_ = now;
            lateBurstAliveBefore_ = std::max(0, aliveNow - 1);
        } else {
            ++lateBurstCount_;
        }
        lateBurstLast_ = now;
        // The last few of a trickle fill the cap too, so measure against everything this wave had to send.
        const int budget = std::max(expectedWaveBudget_, cfg_.siLimit - lateBurstAliveBefore_);
        if (lateBurstCount_ < FullBurstSize(budget)) return false;
        const double first = lateBurstFirst_;
        // In a lift / blocked-Nav zone, when <= 6 slots are open, all remaining SI can be distinct classes
        // hitting the exact 3.0s inf_spawn_nav_band_timeout together (c1m1 lift, 1:44:27).
        if (SpawnsLookBlocked(waveStartTime_) && (cfg_.siLimit - lateBurstAliveBefore_) <= 6 &&
            std::fabs((first - kDefaultWaveSpawnLead) - (waveStartTime_ + kNavBandTimeout)) <= 0.30) {
            return false;
        }
        if (!doubtOffTick_ && !LooksLikeRelease(first)) return false;
        const int count = lateBurstCount_, before = lateBurstAliveBefore_;
        if (waveIndex_ > 0) --waveIndex_;
        if (IsEventPressureActive(first) || IsBetweenCheckTicks(first)) {
            StartWaveOffGrid(first - kDefaultWaveSpawnLead, count, before, now);
        } else {
            const bool snapExisting = !(gridConfirmCount_ == 0 && (waveIndex_ == 0 || doubtOffTick_));
            StartWave(AnchorToServerCheckGrid(first, snapExisting), count, before, now);
        }
        return true;
    }

    void StartWave(double startTime, bool fromSpawn) {
        const int aliveNow = CountAliveNormalSi();
        const int aliveBefore = fromSpawn ? std::max(0, aliveNow - 1) : aliveNow;
        StartWave(startTime, fromSpawn ? 1 : 0, aliveBefore, startTime);
    }

    void StartWave(double startTime, int initialSpawnedCount, int aliveBefore, double lastSpawnTime = -1.0) {
        const int aliveNow = CountAliveNormalSi();
        waveAliveBeforeStart_ = std::max(0, aliveBefore);
        expectedWaveBudget_ = std::max(1, cfg_.siLimit - waveAliveBeforeStart_);
        if (expectedWaveBudget_ > cfg_.siLimit && cfg_.siLimit > 0) expectedWaveBudget_ = cfg_.siLimit;

        phase_ = WavePhase::KillPhase;
        ++waveIndex_;
        waveStartTime_ = startTime;
        timerStartTime_ = 0.0;
        checkGridOrigin_ = startTime;
        checkGridStep_ = 1;
        nextCheckTick_ = startTime + 1.0;
        hasCheckGrid_ = true;
        waveSpawnedCount_ = std::max(0, initialSpawnedCount);
        waveQueueSpawnedCount_ = (cfg_.siLimit > 0)
            ? std::min(cfg_.siLimit, std::max(0, initialSpawnedCount))
            : std::max(0, initialSpawnedCount);
        lastWaveSpawnTime_ = (initialSpawnedCount > 0) ? ((lastSpawnTime >= 0.0) ? lastSpawnTime : startTime) : 0.0;
        waveBurstDone_ = false;
        waveStartedFromDeadlineFallback_ = false;
        ClearStartDoubt();
        peakAliveInWave_ = aliveNow;
        carryoverQueueEstimate_ = 0;
        pressureObserved_ = false;
        holdReleaseSince_ = 0.0;
        deadlineReachedAt_ = -1.0;
        deadlineHoldPlausible_ = false;
        holdDeadline_ = -1.0;
        holdInferred_ = false;
        marginalTrigger_ = false;
        holdDoubted_ = false;
        ClearLureState();
        ClearAbsorbedBurst();
        idleBurstCount_ = 0;
        midBurstCount_ = 0;
        antiBaitBurstCount_ = 0;
        syncBurstCount_ = 0;
        saferoomLeftAt_ = -1.0;
        saferoomLeftFromEvent_ = false;
        saferoomLeftHint_ = false;
        wave1SyntheticNoSpawn_ = false;

        // Fresh Anti-Bait cycle on wave start (matching AntiBait_OnWaveStart)
        if (IsEventPressureActive(startTime)) {
            OnEventPressureStarted(startTime);
        } else {
            StartAntiBaitFresh(startTime);
        }
    }

    // Shared multi-SI release burst detector used during AntiBaitHold (and near-deadline AntiBait hold).
    // Prevents a single fast-teleported / admin Boomer from breaking Anti-Bait hold before the server's
    // fAntiBaitReleaseConfirm (2.0s) buffer finishes and releases the actual wave.
    bool HandleAntiBaitReleaseCandidate(double now, bool releaseConfirmReady) {
        const int aliveNow = CountAliveNormalSi();
        if (antiBaitBurstCount_ == 0 || (now - antiBaitBurstLastTime_) > 1.5) {
            antiBaitBurstCount_ = 1;
            antiBaitBurstFirstTime_ = now;
            antiBaitBurstAliveBefore_ = std::max(0, aliveNow - 1);
        } else {
            ++antiBaitBurstCount_;
        }
        antiBaitBurstLastTime_ = now;

        const int expectedBudget = std::max(1, cfg_.siLimit - antiBaitBurstAliveBefore_);
        int need = 1;
        if (expectedBudget <= 1) {
            need = 1;
        } else if (releaseConfirmReady) {
            // Release confirm buffer has already elapsed; 2 non-teleport spawns confirm wave start.
            need = 2;
        } else if (expectedBudget == 2) {
            need = 2;
        } else if (antiBaitBurstAliveBefore_ == 0) {
            // Nobody was left to be teleported, and a held server spawns nothing by itself: two SI are the wave, also
            // when they come as a trickle (c1m1 lift: 3 SI after 3.0s, "hold" for 7.9s).
            need = 2;
        } else {
            // Still holding or inside the 2.0s release buffer (e.g. just got Boomer-biled):
            // require a multi-SI wave burst (3+ for 3..8 budget, 4 for 9..12 budget) so 1-2 stray SI cannot exit hold.
            need = std::max(3, (expectedBudget + 2) / 3);
        }

        const bool netAliveGrew =
            (need <= 1 && (releaseConfirmReady || (cfg_.siLimit > 0 && aliveNow >= cfg_.siLimit))) ||
            (need >= 2 && ((aliveNow >= antiBaitBurstAliveBefore_ + need - 1) ||
                           (cfg_.siLimit > 0 && aliveNow >= cfg_.siLimit)));

        if (antiBaitBurstCount_ >= need && netAliveGrew) {
            const double deadline = (phase_ == WavePhase::Countdown) ? timerStartTime_ + cfg_.spawnInterval : holdDeadline_;
            const double sinceDeadline = antiBaitBurstFirstTime_ - deadline;
            if (deadline >= 0.0 && std::fabs(sinceDeadline) <= 0.35) {
                // The server did not hold after all: an ordinary release on the deadline.
                ReleaseFromCountdown(deadline, antiBaitBurstFirstTime_, antiBaitBurstCount_, antiBaitBurstAliveBefore_,
                                     now, false);
            } else if (deadline >= 0.0 && sinceDeadline > 0.35 && !IsEventPressureActive(now) &&
                       !IsOnCheckTick(antiBaitBurstFirstTime_) &&
                       ((SpawnsLookBlocked(deadline) && sinceDeadline <= kLateNavMax) ||
                        (holdInferred_ && sinceDeadline <= 4.5))) {
                // A hold ends on a check tick. This burst does not, and SI had nowhere to spawn: the wave opened on
                // the deadline and only its first SI are late, so its CheckWindow still counts from the deadline.
                StartWave(deadline, antiBaitBurstCount_, antiBaitBurstAliveBefore_, now);
            } else if (deadline >= 0.0 && sinceDeadline > kNavBandTimeout - 0.2 && !IsEventPressureActive(now) &&
                       CanTellTrickle(antiBaitBurstAliveBefore_)) {
                // Either the hold ends right here and the whole wave follows within half a second, or it ended (or
                // never began) 3s ago and these are the first SI without a spot. Assume the latter until the rest shows
                // up: the hold text is gone either way, only the CheckWindow differs (c1m1 lift, 2.9s late).
                const double first = antiBaitBurstFirstTime_;
                const int count = antiBaitBurstCount_, before = antiBaitBurstAliveBefore_;
                StartWave(LateWaveStart(deadline, first), count, before, now);
                DoubtWaveStart(true, first, count, before, now);
            } else if (IsEventPressureActive(now) || IsBetweenCheckTicks(antiBaitBurstFirstTime_)) {
                // Event pressure releases a hold instantly, between two check ticks.
                StartWaveOffGrid(antiBaitBurstFirstTime_ - kDefaultWaveSpawnLead, antiBaitBurstCount_,
                                 antiBaitBurstAliveBefore_, now);
            } else {
                const double anchoredStart = AnchorToServerCheckGrid(antiBaitBurstFirstTime_, true);
                StartWave(anchoredStart, antiBaitBurstCount_, antiBaitBurstAliveBefore_, now);
            }
            return true;
        }
        return false;
    }

    // Wave N+1 released at (or near) the predicted Countdown deadline; firstSpawnTime is its first SI.
    void ReleaseFromCountdown(double deadline, double firstSpawnTime, int spawnedCount, int aliveBefore,
                              double now, bool spawnMayBeStraggler) {
        double residual = firstSpawnTime - kDefaultWaveSpawnLead - deadline;
        // The kill that started this countdown fell right before our check tick and the server only saw it on its
        // next one: the whole countdown was one tick early. With late SI the band timeout tells the two ticks apart;
        // failing that, trust our tick only once another release has confirmed the grid.
        if (marginalTrigger_) {
            const bool fitsThis = std::fabs(residual - kNavBandTimeout) <= 0.17;
            const bool fitsNext = std::fabs(residual - 1.0 - kNavBandTimeout) <= 0.17;
            if (std::fabs(residual - 1.0) <= 0.25 ||
                (residual > 1.25 && !fitsThis && (fitsNext || gridConfirmCount_ == 0))) {
                deadline += 1.0;
                residual -= 1.0;
            }
        }
        double start = deadline;
        bool doubtful = false;
        if (residual > 0.80) {
            // WaveDecider already called StartWave() at `deadline`; its first SI is late because no Nav spot qualified
            // (inf_spawn_nav_band_timeout = 3.0s, c5m5 gate 4.5s). Keep `deadline` so CheckWindow stays aligned.
            // A whole number of seconds also fits a release we predicted some ticks too early: let a full burst move
            // the start, except for a small wave whose SI can all be first of their class.
            const bool wholeTicks = std::fabs(residual - std::round(residual)) <= 0.15;
            const bool smallTimeout = cfg_.siLimit - aliveBefore <= 6 && !deadlineHoldPlausible_ &&
                                      std::fabs(residual - kNavBandTimeout) <= 0.17;
            if (residual > 4.5 && !CanTellTrickle(aliveBefore)) {
                start = firstSpawnTime - kDefaultWaveSpawnLead; // genuine multi-second desync
            } else {
                // Allow any full burst > 0.80s late (unless smallTimeout) to re-anchor, even if
                // off-grid (!wholeTicks) after an unconfirmed Wave 1 offset (v3 2:04:09 -1.8s).
                doubtful = (!smallTimeout && (wholeTicks || gridConfirmCount_ == 0 || CanTellTrickle(aliveBefore))) ||
                           residual > 4.5;
            }
        } else if (!spawnMayBeStraggler) {
            if (residual < -0.5) {
                // We entered Countdown on a later check tick than the server did: same grid, whole ticks off.
                const double ticks = std::round(residual);
                const double rest = residual - ticks;
                if (std::fabs(rest) <= 0.25) start = deadline + ticks + GridCorrection(rest);
                else if (gridConfirmCount_ >= 2) start = deadline + std::floor(residual);
                else start = firstSpawnTime - kDefaultWaveSpawnLead;
            } else if (residual < -0.3) {
                start = firstSpawnTime - kDefaultWaveSpawnLead;
            } else if (residual <= 0.16 || gridConfirmCount_ < 2) {
                start = deadline + GridCorrection(residual);
                lateGridResidual_ = -1.0;
                if (std::fabs(residual) <= 0.16) ++gridConfirmCount_;
            } else if (lateGridResidual_ >= 0.0 && std::fabs(residual - lateGridResidual_) <= 0.12) {
                start = deadline + std::min(residual, lateGridResidual_); // late twice by the same amount
                lateGridResidual_ = -1.0;
                gridConfirmCount_ = 1;
            } else {
                lateGridResidual_ = residual; // the grid is confirmed: this Nav search was slow
            }
        }
        StartWave(std::max(0.0, start), spawnedCount, aliveBefore, now);
        if (doubtful) DoubtWaveStart(true, firstSpawnTime, spawnedCount, aliveBefore, now);
    }

    void HandleNormalSiSpawn(double now, int slot = 0, int zc = 0) {
        PruneTeleports(now);
        const int aliveNow = CountAliveNormalSi();

        if (phase_ == WavePhase::Idle) {
            if (awaitingNextRound_) return;
            // If survivors have not left the saferoom yet (saferoomLeftAt_ < 0, including during
            // round_start black-screen with stale hasLeftSafeArea==1), ignore a lone admin
            // `!z_spawn` while still starting Wave 1 immediately on a multi-SI wave burst.
            if (saferoomLeftAt_ < 0.0 && cfg_.siLimit >= 3) {
                if (idleBurstCount_ == 0 || (now - idleBurstLastTime_) > 1.5) {
                    idleBurstCount_ = 1;
                    idleBurstFirstTime_ = now;
                    idleBurstAliveBefore_ = std::max(0, aliveNow - 1);
                } else {
                    ++idleBurstCount_;
                }
                idleBurstLastTime_ = now;
                if (idleBurstCount_ >= 2 && aliveNow >= 2) {
                    const double wave1Start = std::max(0.0, idleBurstFirstTime_ - kWave1SpawnLead);
                    StartWave(wave1Start, idleBurstCount_, idleBurstAliveBefore_, now);
                }
                return;
            }
            // Wave 1 started: only clamp against [saferoomLeftAt_ + 0.10, saferoomLeftAt_ + 0.21]
            // when saferoomLeftAt_ came from the instant player_left_start_area event (NOT from a
            // 2.5 Hz DT_TerrorPlayerResource poll that can lag up to 400ms and push Wave 1 late).
            // Subtract the measured first-spawn lead (see kDefaultWaveSpawnLead) so the whole round's check
            // grid doesn't start 60-100ms early.
            double wave1Start = now;
            if (saferoomLeftFromEvent_ && saferoomLeftAt_ >= 0.0 &&
                now >= saferoomLeftAt_ && (now - saferoomLeftAt_) <= 0.85) {
                const double earliestFirstWave = saferoomLeftAt_ + 0.10;
                const double latestFirstWave   = saferoomLeftAt_ + 0.21; // 0.1s timer on SourceMod's 10 Hz think
                const double estFromSpawn      = std::max(0.0, now - kDefaultWaveSpawnLead);
                wave1Start = std::min(now, std::clamp(estFromSpawn, earliestFirstWave, latestFirstWave));
            } else if (saferoomLeftAt_ >= 0.0 && (now - saferoomLeftAt_) > 0.85 && (now - saferoomLeftAt_) <= 4.5) {
                // The server opened Wave 1 right after the team left, but its first SI needed 1-4s to find a
                // spot. The m_hasAnySurvivorLeftSafeArea poll itself trails by ~0.2s; the event does not.
                wave1Start = saferoomLeftAt_ + (saferoomLeftHint_ ? 0.15 : -0.05);
            } else {
                wave1Start = std::max(0.0, now - kWave1SpawnLead);
            }
            StartWave(wave1Start, 1, std::max(0, aliveNow - 1), now);
            return;
        }

        if (phase_ == WavePhase::Syncing) {
            if (ConsumeTeleportToken(now)) return;
            if (syncBurstCount_ == 0 || (now - syncBurstLastTime_) > 1.5) {
                syncBurstCount_ = 1;
                syncBurstFirstTime_ = now;
                syncBurstAliveBefore_ = std::max(0, aliveNow - 1);
            } else {
                ++syncBurstCount_;
            }
            syncBurstLastTime_ = now;
            const int need = (cfg_.siLimit <= 2) ? 1 : 2;
            if (syncBurstCount_ >= need) {
                const double anchoredStart = AnchorToServerCheckGrid(syncBurstFirstTime_, false);
                StartWave(anchoredStart, syncBurstCount_, syncBurstAliveBefore_, now);
            }
            return;
        }

        if (phase_ == WavePhase::KillPhase) {
            if (wave1SyntheticNoSpawn_) {
                wave1SyntheticNoSpawn_ = false;
                if ((now - waveStartTime_) <= 0.80) {
                    ClearStartDoubt();
                }
            }
            if (aliveNow > peakAliveInWave_) peakAliveInWave_ = aliveNow;
            // Self-heal if KillPhase was entered synthetically via the deadline fallback (0 spawns
            // arrived by deadline + 5.5s, e.g. missed Anti-Bait or earlier desync) and the real
            // wave burst finally arrives later: re-anchor waveStartTime_ onto the real wave!
            if (waveStartedFromDeadlineFallback_ && waveSpawnedCount_ == 0) {
                if (ConsumeTeleportToken(now)) return;
                if ((now - waveStartTime_) >= 1.5) {
                    const int before = std::max(0, aliveNow - 1);
                    const bool trickle = CanTellTrickle(before) && (now - waveStartTime_) > kNavBandTimeout - 0.2;
                    const double start = !trickle ? AnchorToServerCheckGrid(now, true)
                        : (now - waveStartTime_) <= kLateNavMax ? waveStartTime_ : LateWaveStart(waveStartTime_, now);
                    if (waveIndex_ > 0) --waveIndex_;
                    StartWave(start, 1, before, now);
                    if (trickle) DoubtWaveStart(true, now, 1, before, now);
                    return;
                }
                waveStartedFromDeadlineFallback_ = false;
            }
            // Still receiving the wave's initial spawn burst?
            // Also accept staggered Director-fallback spawns arriving within 3.5s of the previous
            // burst spawn (up to CheckWindow) after a 3.0s inf_spawn_nav_band_timeout delay.
            if (MoveWaveToFullBurst(now, aliveNow)) return;
            const bool inBurstWindow =
                ((now - waveStartTime_) <= 3.5) ||
                (waveSpawnedCount_ == 0 && (now - waveStartTime_) <= cfg_.CheckWindow()) ||
                (lastWaveSpawnTime_ > 0.0 && (now - lastWaveSpawnTime_) <= 3.5 &&
                 (now - waveStartTime_) <= cfg_.CheckWindow());
            if (!waveBurstDone_ && inBurstWindow && waveSpawnedCount_ < expectedWaveBudget_) {
                ++waveSpawnedCount_;
                if (cfg_.siLimit > 0 && waveQueueSpawnedCount_ < cfg_.siLimit) {
                    ++waveQueueSpawnedCount_;
                }
                lastWaveSpawnTime_ = now;
                return;
            }
            // Otherwise consume any pending teleport token; non-teleport spawns during KillPhase
            // still consume slots from Anne's gST.siQueueCount (which starts each wave at siLimit).
            if (!ConsumeTeleportToken(now) && cfg_.siLimit > 0 && waveQueueSpawnedCount_ < cfg_.siLimit) {
                ++waveQueueSpawnedCount_;
            }
            return;
        }

        if (phase_ == WavePhase::AntiBaitHold) {
            // Anti-Bait fast-teleport kicks and respawns single stuck SI while holding!
            if (ConsumeTeleportToken(now)) return;
            // 2027-01 upstream (5fe91e237d): when Anti-Bait holds, Server immediately dispatches up to
            // ceil(siLimit/4) Hunter/Smoker outer-ring lure probes while remaining in AntiBaitHold.
            if (holdDeadline_ >= 0.0 && (now - holdDeadline_) <= 1.5 && IsLureClass(zc) &&
                antiBaitBurstCount_ == 0) {
                if (!lureActive_) {
                    const int aliveBefore = std::max(0, aliveNow - 1);
                    const int maxLure = ComputeMaxLureCount(aliveBefore);
                    if (maxLure > 0) {
                        lureActive_ = true;
                        lureMaxCount_ = maxLure;
                        lureSpawnedCount_ = 1;
                        lureFirstSpawnTime_ = now;
                        lureAliveBefore_ = aliveBefore;
                        if (slot > 0 && slot < kMaxClientSlots) slots_[slot].isLureProbe = true;
                        return;
                    }
                } else if (lureSpawnedCount_ < lureMaxCount_) {
                    ++lureSpawnedCount_;
                    if (slot > 0 && slot < kMaxClientSlots) slots_[slot].isLureProbe = true;
                    return;
                }
            }
            if (lureActive_) {
                const int prevLure = lureSpawnedCount_;
                const double firstLureT = lureFirstSpawnTime_;
                const int beforeLure = lureAliveBefore_;
                if (holdDeadline_ >= 0.0 && (now - holdDeadline_) <= 0.85) {
                    // Normal deadline release whose initial SI happened to be Hunter/Smoker.
                    ReleaseFromCountdown(holdDeadline_, (firstLureT > 0.0) ? firstLureT : now,
                                         prevLure + 1, beforeLure, now, false);
                } else {
                    // Real 2027-01 Lure hold releasing its remaining Main Wave!
                    const int before = std::max(0, aliveNow - 1);
                    if (IsEventPressureActive(now) || IsBetweenCheckTicks(now)) {
                        StartWaveOffGrid(now - kDefaultWaveSpawnLead, 1, before, now);
                    } else {
                        StartWave(AnchorToServerCheckGrid(now, true), 1, before, now);
                    }
                    expectedWaveBudget_ = std::max(1, cfg_.siLimit - std::max(before, prevLure));
                    waveQueueSpawnedCount_ = (cfg_.siLimit > 0) ? std::min(cfg_.siLimit, prevLure + 1) : (prevLure + 1);
                }
                return;
            }
            const bool releaseConfirmReady =
                IsEventPressureActive(now) ||
                (holdReleaseSince_ > 0.0 && (now - holdReleaseSince_) >= (kAntiBaitReleaseConfirm - 0.5));
            HandleAntiBaitReleaseCandidate(now, releaseConfirmReady);
            return;
        }

        if (phase_ == WavePhase::Countdown) {
            const double deadline = timerStartTime_ + cfg_.spawnInterval;
            const double remaining = deadline - now;
            if (remaining <= 2.0) {
                // If Anti-Bait is armed and expected to hold at deadline, do NOT let a single
                // fast-teleported / stray Boomer or 2027-01 Hunter/Smoker lure probe cancel the hold!
                if (ShouldHoldWave(now)) {
                    if (ConsumeTeleportToken(now)) return;
                    if (remaining <= 0.35 && IsLureClass(zc)) {
                        const int aliveBefore = std::max(0, aliveNow - 1);
                        const int maxLure = ComputeMaxLureCount(aliveBefore);
                        if (maxLure > 0) {
                            EnterAntiBaitHold(deadline, false);
                            lureActive_ = true;
                            lureMaxCount_ = maxLure;
                            lureSpawnedCount_ = 1;
                            lureFirstSpawnTime_ = now;
                            lureAliveBefore_ = aliveBefore;
                            if (slot > 0 && slot < kMaxClientSlots) slots_[slot].isLureProbe = true;
                            return;
                        }
                    }
                    HandleAntiBaitReleaseCandidate(now, false);
                    return;
                }
                // Close to or past deadline (normal release expected)
                if (remaining > 0.12 && ConsumeTeleportToken(now)) return;
                const int aliveBefore = std::max(0, aliveNow - 1);
                const bool fewOpenSlots = cfg_.siLimit >= 4 && (cfg_.siLimit - aliveBefore) < 3;
                // Near-full cap: 1-2 respawns before the deadline are stragglers, never the next wave.
                if (fewOpenSlots && remaining > 0.12) return;

                // Wait for a 2nd spawn when one alone proves little: well before the deadline (stray/admin
                // SI, teleport swap), or after it while the server may be holding the wave.
                const bool ambiguousSingle =
                    (remaining > 0.12 && cfg_.siLimit >= 4) ||
                    (remaining < -0.6 && cfg_.siLimit >= 4 && !fewOpenSlots && IsHoldFormation(now) &&
                     (now - abLastProgressTime_) >= (kAntiBaitWindow - 5.0));
                if (ambiguousSingle) {
                    if (remaining < 0.0 && ConsumeTeleportToken(now)) return;
                    if (midBurstCount_ == 0 || (now - midBurstLastTime_) > 1.5) {
                        midBurstCount_ = 1;
                        midBurstFirstTime_ = now;
                        midBurstAliveBefore_ = aliveBefore;
                    } else {
                        ++midBurstCount_;
                    }
                    midBurstLastTime_ = now;
                    if (midBurstCount_ < 2 || aliveNow <= midBurstAliveBefore_ + 1) return;
                    ReleaseFromCountdown(deadline, midBurstFirstTime_, midBurstCount_, midBurstAliveBefore_, now, false);
                    return;
                }
                // A first spawn that came just before the deadline (held back above) dates the release.
                if (midBurstCount_ > 0 && midBurstFirstTime_ >= deadline - 0.35 &&
                    (now - midBurstLastTime_) <= 1.5 && aliveNow > midBurstAliveBefore_ + 1) {
                    ReleaseFromCountdown(deadline, midBurstFirstTime_, midBurstCount_ + 1, midBurstAliveBefore_,
                                         now, fewOpenSlots);
                    return;
                }
                ReleaseFromCountdown(deadline, now, 1, aliveBefore, now, fewOpenSlots);
                return;
            }

            // Mid-countdown (> 2.0s remaining): Anne's 16s timer is strictly rigid!
            // 1. Consume teleport tokens first (covers TeleportQueue respawns, incl. elevators).
            if (ConsumeTeleportToken(now)) {
                NoteAbsorbedSpawn(now, aliveNow);
                return;
            }

            // 2. Consume carryover SpawnQueue slots from the current wave if KillPhase ended via
            //    CheckWindow floor before all current-wave SI could spawn (e.g. inside an elevator).
            //    A wave we merely assumed after an unexplained silence may have no leftovers at all: booking them
            //    blindly swallowed the server's real wave, and every one after it for 4 minutes
            //    (c1m4). There, a burst that fits a release goes on to the resync check below.
            if (carryoverQueueEstimate_ > 0) {
                const double burstFirst =
                    (absorbCount_ > 0 && (now - absorbLast_) <= 1.5) ? absorbFirst_
                    : (midBurstCount_ > 0 && (now - midBurstLastTime_) <= 1.5) ? midBurstFirstTime_ : now;
                if (!(carryoverDoubtful_ && LooksLikeRelease(burstFirst))) {
                    --carryoverQueueEstimate_;
                    NoteAbsorbedSpawn(now, aliveNow);
                    return;
                }
            }

            // 3. Only resync out of a rigid Countdown if a genuinely wave-sized non-teleport burst
            //    causes a real net increase in alive specials (protects against simultaneous
            //    teleport swaps like 2 Jockeys 2/10 -> 2/10 while still resyncing real missed waves).
            //    A wave opens on a check tick and is out within half a second. Respawns of teleported SI are neither:
            //    5 of them in 1.1s broke off a countdown on c4m5.
            if (midBurstCount_ == 0 || (now - midBurstLastTime_) > 1.5 ||
                ((now - midBurstLastTime_) > kStragglerGap && !CouldBeRelease(midBurstFirstTime_) && CouldBeRelease(now))) {
                midBurstCount_ = 1;
                midBurstFirstTime_ = now;
                midBurstAliveBefore_ = std::max(0, aliveNow - 1);
            } else {
                ++midBurstCount_;
            }
            midBurstLastTime_ = now;

            const int expectedFresh = std::max(1, cfg_.siLimit - midBurstAliveBefore_);
            // When 4+ SI limit is active and <= 2 slots are open (e.g. 8/10 or 9/10 already alive),
            // 1-2 spawns mid-Countdown cannot be reliably distinguished from teleports/stragglers
            // and must NEVER abort a rigid 16s Countdown (fixes 8-9s jumps).
            if (cfg_.siLimit >= 4 && expectedFresh < 3) {
                return;
            }
            int resyncNeed = 1;
            if (cfg_.siLimit <= 1) {
                resyncNeed = 1;
            } else if (expectedFresh <= 2) {
                resyncNeed = expectedFresh;
            } else {
                resyncNeed = std::max(3, (expectedFresh + 1) / 2);
            }
            // In the first 2.0s right after entering Countdown (just past CheckWindow floor),
            // tail/teleport spawns from the previous wave frequently arrive; require a major
            // wave-sized burst (>= half cap) to abort a freshly started Countdown.
            if (cfg_.siLimit >= 4 && (now - timerStartTime_) < 2.0) {
                resyncNeed = std::max(resyncNeed, (cfg_.siLimit + 1) / 2);
            }

            const bool netAliveGrew =
                (aliveNow >= midBurstAliveBefore_ + resyncNeed - 1) ||
                (cfg_.siLimit > 0 && aliveNow >= cfg_.siLimit);
            const bool allowSingleResync = (cfg_.siLimit > 1) || ((now - timerStartTime_) >= 2.0);

            const bool wholeWave = cfg_.siLimit >= 4 && midBurstCount_ >= FullBurstSize(expectedFresh);
            const bool likeARelease = (now - midBurstFirstTime_) <= 0.9 &&
                                      (wholeWave || CouldBeRelease(midBurstFirstTime_));

            if (allowSingleResync && midBurstCount_ >= resyncNeed && netAliveGrew && likeARelease) {
                const double anchoredStart = AnchorToServerCheckGrid(midBurstFirstTime_, true);
                StartWave(anchoredStart, midBurstCount_, midBurstAliveBefore_, now);
            }
        }
    }

    void UpdateWaveBurstCompletion(double atTime) {
        if (waveBurstDone_ || phase_ != WavePhase::KillPhase) return;
        // Check ticks replayed after a late first spawn (wave anchored in the past) predate the burst: nobody
        // was alive yet, which must not read as "everyone already killed".
        if (lastWaveSpawnTime_ > atTime + 1e-6) return;
        const int alive = CountAliveNormalSiAt(atTime);
        if (waveSpawnedCount_ >= expectedWaveBudget_ || (cfg_.siLimit > 0 && alive >= cfg_.siLimit)) {
            waveBurstDone_ = true;
            return;
        }
        // Only fall back to quiet-window completion when at most 2 spawns are short (e.g. Traitor
        // budget reduction or a dropped event), and wait strictly longer than Anne's
        // inf_spawn_nav_band_timeout (3.0s) so tail SI still searching blocked Nav spots in
        // gST.siQueueCount (e.g. c5m5_bridge gate) don't trigger a false early Countdown.
        const int missing = expectedWaveBudget_ - waveSpawnedCount_;
        if (waveSpawnedCount_ > 0 && missing <= 2 && (atTime - lastWaveSpawnTime_) >= 3.5) {
            waveBurstDone_ = true;
            return;
        }
        if (missing <= 1 && (atTime - waveStartTime_) >= 3.5 &&
            (lastWaveSpawnTime_ <= 0.0 || (atTime - lastWaveSpawnTime_) >= 3.5)) {
            waveBurstDone_ = true;
        }
    }

    void StepServerSecondTick(const WorldSnapshot& snap, double tickTime) {
        UpdateWaveBurstCompletion(tickTime);
        UpdateAntiBait(tickTime);

        if (IsEventPressureActive(tickTime)) {
            OnEventPressureStarted(tickTime);
        }

        if (phase_ == WavePhase::KillPhase) {
            if (CountAliveNormalSi() > 0 || waveSpawnedCount_ > 0) {
                wave1SyntheticNoSpawn_ = false;
            }
            const double waveElapsed = tickTime - waveStartTime_;
            // If Wave 1 was armed synthetically after player_left_start_area (e.g. during [缺人],
            // ReadyUp, or sm_stopspawn) and literally ZERO SI spawned across the full CheckWindow,
            // the server never started Wave 1 (still "--"). Revert to Idle instead of running a
            // phantom Countdown and getting stuck in AntiBaitHold!
            if (wave1SyntheticNoSpawn_ && waveElapsed >= cfg_.CheckWindow() - kTimeEps) {
                phase_ = WavePhase::Idle;
                waveIndex_ = 0;
                waveStartTime_ = 0.0;
                timerStartTime_ = 0.0;
                nextCheckTick_ = 0.0;
                hasCheckGrid_ = false;
                wave1SyntheticNoSpawn_ = false;
                saferoomLeftAt_ = -1.0;
                saferoomLeftFromEvent_ = false;
                ResetAntiBait();
                return;
            }
            const bool early = ShouldEarlyTrigger(snap, tickTime);
            if (early || waveElapsed >= cfg_.CheckWindow() - kTimeEps) {
                phase_ = WavePhase::Countdown;
                timerStartTime_ = tickTime;
                deadlineReachedAt_ = -1.0;
                pressureObserved_ = false;
                midBurstCount_ = 0;
                ClearAbsorbedBurst();
                marginalTrigger_ = early && waveElapsed < cfg_.CheckWindow() - kTimeEps &&
                    CountAliveNormalSiAt(tickTime - kMarginalKillWindow) > cfg_.LowSiThreshold();
                // Nothing spawned although the wave was really open (lift, sealed room): see SpawnsLookBlocked().
                prevWaveBlocked_ = waveSpawnedCount_ == 0 && !waveStartedFromDeadlineFallback_ &&
                    waveAliveBeforeStart_ < cfg_.siLimit;
                // Mirror Anne's wave_control.inc: every StartWave() queues gCV.iSiLimit SI into
                // gST.siQueueCount (regardless of aliveBefore), and each actual spawn decrements it.
                // When KillPhase ends via CheckWindow floor (!early) before all siLimit spawns have
                // drained, the remaining queue carries over into Countdown and must NOT trigger a
                // false mid-Countdown resync when those SI pour out after slots or nav open up.
                carryoverDoubtful_ = waveStartedFromDeadlineFallback_ && waveSpawnedCount_ == 0;
                if (!early && cfg_.siLimit > 0 && waveQueueSpawnedCount_ < cfg_.siLimit) {
                    carryoverQueueEstimate_ = cfg_.siLimit - waveQueueSpawnedCount_;
                } else {
                    carryoverQueueEstimate_ = 0;
                }
            }
            return;
        }

        if (phase_ == WavePhase::Countdown) {
            const double timerElapsed = tickTime - timerStartTime_;
            pressureObserved_ = ShouldPrepareBreachWave();

            if (timerElapsed >= cfg_.spawnInterval - kTimeEps) {
                // The server takes this decision once, on the deadline tick. Right after a lift ride (or a wave
                // that could not spawn) our progress clock can be a tick off, so ask for one second of margin.
                const bool firstLook = deadlineReachedAt_ < 0.0;
                if (firstLook) deadlineReachedAt_ = tickTime;
                const double confirm = kAntiBaitHoldConfirm + (SpawnsLookBlocked(tickTime) ? 1.0 : 0.0);
                if (firstLook && pressureObserved_ && ShouldHoldWave(tickTime) && !AbsorbedBurstWasAWave(tickTime) &&
                    !(SpawnsLookBlocked(tickTime) && FollowersMayTrail(tickTime)) &&
                    (tickTime - abPressureSince_) >= confirm - kTimeEps) {
                    EnterAntiBaitHold(tickTime, false);
                } else if (firstLook) {
                    holdDoubted_ = ShouldHoldWave(tickTime); // a hold was possible, the lift made us decide against it
                }
                // Otherwise wait for the actual server spawn burst to lock Wave N+1
                // (or deadline grace fallback).
            }
            return;
        }

        if (phase_ == WavePhase::AntiBaitHold) {
            if (lureActive_) {
                // 2027-01 upstream (wave_decider.inc): Lure phase releases immediately (no 2.0s buffer)
                // on fAntiBaitLureTimeout (8.0s), formation change (!teamHolding), or hold cleared.
                const bool lureTimeout = (holdDeadline_ >= 0.0) &&
                    ((tickTime - holdDeadline_) >= kAntiBaitLureTimeout - kTimeEps);
                if (lureTimeout || !abTeamHolding_ || !ShouldHoldWave(tickTime)) {
                    const int prevLure = lureSpawnedCount_;
                    const int curAlive = CountAliveNormalSi();
                    StartWave(tickTime, 0, curAlive);
                    expectedWaveBudget_ = std::max(1, cfg_.siLimit - std::max(curAlive, prevLure));
                    waveQueueSpawnedCount_ = (cfg_.siLimit > 0) ? std::min(cfg_.siLimit, prevLure) : prevLure;
                    waveStartedFromDeadlineFallback_ = true;
                }
                return;
            }
            if (!ShouldHoldWave(tickTime)) {
                if (holdReleaseSince_ <= 0.0) {
                    holdReleaseSince_ = tickTime;
                } else if ((tickTime - holdReleaseSince_) >= kAntiBaitReleaseConfirm - kTimeEps) {
                    // Server's fAntiBaitReleaseConfirm (2.0s) buffer finished!
                    // If cap is already full (server cannot spawn new SI yet), advance cleanly to KillPhase.
                    const int curAlive = CountAliveNormalSi();
                    if (cfg_.siLimit > 0 && curAlive >= cfg_.siLimit) {
                        StartWave(tickTime, 0, curAlive);
                    }
                }
            } else {
                holdReleaseSince_ = 0.0;
            }
            // When slots are open (alive < siLimit), remain in AntiBaitHold until the server's
            // real wave spawn burst arrives and calls StartWave().
        }
    }

    bool IsSurvivorsHealthy(const WorldSnapshot& snap) const {
        int alive = 0;
        int healthy = 0;
        for (int i = 0; i < snap.survivorCount && i < kMaxSurvivors; ++i) {
            const SurvivorState& s = snap.survivors[i];
            if (!s.alive) continue;
            ++alive;
            if (s.incap || s.hanging || s.reviveCount >= 2 || s.health < 30 || s.pinned) continue;
            ++healthy;
        }
        if (alive <= 0) return false;
        return (healthy * 2) >= alive;
    }

    bool AreAtLeastHalfSurvivorsDownOrDead(const WorldSnapshot& snap) const {
        int down = 0;
        for (int i = 0; i < snap.survivorCount && i < kMaxSurvivors; ++i) {
            const SurvivorState& s = snap.survivors[i];
            if (!s.alive || s.incap || s.hanging) ++down;
        }
        const int survMax = std::max(1, std::max(cfg_.survivorLimit, snap.survivorCount));
        const int halfCeil = (survMax + 1) / 2;
        return down >= halfCeil;
    }

    bool ShouldEarlyTrigger(const WorldSnapshot& snap, double tickTime) const {
        if (!waveBurstDone_) return false;
        const int thr = cfg_.LowSiThreshold();
        // Mirrors upstream wave_decider.inc: gST.totalSI + TeleportQueue_Length() > threshold.
        // Only count pending teleport tokens when player_death reaches the client so CS killfeed
        // deaths can never masquerade as teleports and delay Countdown.
        const int telePending = (deathEventsReachClient_ && !snap.killFeedActive)
            ? CountPendingTeleportsAt(tickTime) : 0;
        if (thr <= 0 || CountAliveNormalSiAt(tickTime) + telePending > thr) return false;
        if (!IsSurvivorsHealthy(snap)) return false;
        if (snap.aliveTanks > 0 || CountAliveTanks() > 0) return false;
        if (AreAtLeastHalfSurvivorsDownOrDead(snap)) return false;
        return true;
    }

    // ---- Event Pressure ----
    bool IsEventPressureActive(double now) const {
        return (panicUntil_ > 0.0 && now < panicUntil_) || finaleActive_ || finiteHordeActive_;
    }

    void OnEventPressureStarted(double now) {
        pressureObserved_ = false;
        holdReleaseSince_ = 0.0;
        abEventSuppressed_ = true;
        abState_ = AntiBaitState::Off;
        abStateSince_ = now;
        abLastProgressTime_ = now;
        abLastMoveTime_ = now;
        abSpreadStallPressure_ = false;
        abSpreadSince_ = 0.0;
        if (phase_ == WavePhase::AntiBaitHold) {
            // WaveDecider::OnEventPressureStarted releases the wave at once. If its SI do not follow, the burst
            // that finally arrives re-anchors the wave (same as after the deadline fallback).
            StartWaveOffGrid(now, 0, CountAliveNormalSi());
            waveStartedFromDeadlineFallback_ = true;
        }
    }

    // ---- Anti-Bait Port (mirrors anti_baiter.inc) ----
    void ResetAntiBait() {
        abState_ = AntiBaitState::Off;
        abResumeState_ = AntiBaitState::Grace;
        abEventSuppressed_ = false;
        abBaselineCenterValid_ = false;
        abBaselineCenter_[0] = abBaselineCenter_[1] = abBaselineCenter_[2] = 0.0f;
        abBaselineMaxPct_ = -1;
        abStateSince_ = 0.0;
        abLastProgressTime_ = 0.0;
        abLastMoveTime_ = 0.0;
        abMoveCenter_[0] = abMoveCenter_[1] = abMoveCenter_[2] = 0.0f;
        abPressureSince_ = 0.0;
        abSpreadSince_ = 0.0;
        abBlockedSince_ = 0.0;
        abActiveCount_ = 0;
        abVulnerableCount_ = 0;
        abTeamHolding_ = false;
        abAttackableSpread_ = false;
        abSpreadStallPressure_ = false;
        abPrevCenterValid_ = false;
        abPrevCenter_[0] = abPrevCenter_[1] = abPrevCenter_[2] = 0.0f;
        abPrevCenterTime_ = 0.0;
        abSlowElevTicks_ = 0;
        abFlowProgressAt_ = -1.0;
        abDashPct_ = -1;
        abDashPrevProgress_ = 0.0;
    }

    void StartAntiBaitFresh(double now) {
        ResetAntiBait();
        abState_ = cfg_.antiBaitEnabled ? AntiBaitState::Grace : AntiBaitState::Off;
        abStateSince_ = now;
        abLastProgressTime_ = now;
        abLastMoveTime_ = now;
        // AntiBait_StartFresh takes its baseline at the wave start itself, not on the first check tick after it.
        const TeamSample* s = TeamAt(now);
        if (s && std::fabs(now - s->t) <= 1.5) {
            abActiveCount_ = s->active;
            abVulnerableCount_ = s->vulnerable;
            abTeamHolding_ = s->holding;
            abAttackableSpread_ = s->spread;
            abBaselineMaxPct_ = s->flowPct;
            if (s->active > 0) SetProgressBaseline(*s, true);
        }
    }

    void SetProgressBaseline(const TeamSample& s, bool alsoMove) {
        for (int k = 0; k < 3; ++k) {
            abBaselineCenter_[k] = s.center[k];
            if (alsoMove) abMoveCenter_[k] = s.center[k];
        }
        abBaselineCenterValid_ = true;
    }

    // ---- What the team looked like during the last ~12s (check ticks are sometimes replayed after the fact) ----
    void RecordTeamSample(const WorldSnapshot& snap) {
        TeamSample s = MakeTeamSample(snap);
        const bool first = teamHistoryCount_ == 0;
        const int last = (teamHistoryHead_ + kTeamHistory - 1) % kTeamHistory;
        if (!first && s.t < teamHistory_[last].t) teamHistoryCount_ = 0; // clock went back
        if (teamHistoryCount_ == 0 || s.t - teamHistory_[last].t >= 0.1 - 1e-6) {
            teamHistory_[teamHistoryHead_] = s;
            teamHistoryHead_ = (teamHistoryHead_ + 1) % kTeamHistory;
            teamHistoryCount_ = std::min(teamHistoryCount_ + 1, kTeamHistory);
        }
        teamNow_ = s;
    }

    const TeamSample* TeamAt(double t) const {
        if (teamNow_.t < 0.0) return nullptr;
        if (teamNow_.t <= t + 0.05) return &teamNow_;
        const TeamSample* oldest = &teamNow_;
        for (int i = 1; i <= teamHistoryCount_; ++i) {
            oldest = &teamHistory_[(teamHistoryHead_ + kTeamHistory - i) % kTeamHistory];
            if (oldest->t <= t + 0.05) return oldest;
        }
        return oldest;
    }

    void SetAntiBaitState(AntiBaitState next, double now) {
        if (abState_ == next) return;
        abState_ = next;
        abStateSince_ = now;
        if (next == AntiBaitState::Pressure) {
            abPressureSince_ = now;
            abSpreadSince_ = 0.0;
        } else {
            abSpreadStallPressure_ = false;
        }
    }

    bool IsAntiBaitArmWindowOpen(double now) const {
        if (phase_ == WavePhase::AntiBaitHold) return true;
        if (phase_ != WavePhase::Countdown || timerStartTime_ <= 0.0) return false;
        const double rem = cfg_.spawnInterval - (now - timerStartTime_);
        return rem <= kAntiBaitArmBefore;
    }

    bool IsTeamLowHpNoMeds(const WorldSnapshot& snap) const {
        int standing = 0;
        bool anyMed = false;
        for (int i = 0; i < snap.survivorCount && i < kMaxSurvivors; ++i) {
            const SurvivorState& s = snap.survivors[i];
            if (!s.alive) continue;
            if (s.hasHealItem) anyMed = true;
            if (s.incap || s.hanging) continue;
            ++standing;
            if (s.health >= kAntiBaitLowHp) return false;
        }
        return standing > 0 && !anyMed;
    }

    bool IsAllPinnedOrDown(const WorldSnapshot& snap) const {
        int alive = 0, pinned = 0;
        for (int i = 0; i < snap.survivorCount && i < kMaxSurvivors; ++i) {
            const SurvivorState& s = snap.survivors[i];
            if (!s.alive) continue;
            ++alive;
            if (s.pinned || s.incap) ++pinned;
        }
        return alive > 0 && pinned == alive;
    }

    bool IsTankPressureActive(const WorldSnapshot& snap) const {
        if (snap.aliveTanks <= 0 && CountAliveTanks() <= 0) return false;
        if (snap.minTankDist < 0.0f) return false; // Tank exists but not within known pressure dist yet
        return snap.minTankDist <= kAntiBaitTankDist;
    }

    bool IsAntiBaitEventBlocked(const WorldSnapshot& snap) const {
        if (!cfg_.antiBaitEnabled) return true;
        if (IsTankPressureActive(snap) || AreAtLeastHalfSurvivorsDownOrDead(snap)) return true;
        if (IsAllPinnedOrDown(snap)) return true;
        if (IsTeamLowHpNoMeds(snap)) return true;
        return false;
    }

    static float Dist3D(const float a[3], const float b[3]) {
        const float dx = a[0] - b[0];
        const float dy = a[1] - b[1];
        const float dz = a[2] - b[2];
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    TeamSample MakeTeamSample(const WorldSnapshot& snap) const {
        int activeCount = 0;
        int vulnerableCount = 0;
        float pos[kMaxSurvivors][3]{};
        float nearest[kMaxSurvivors]{};
        bool linked[kMaxSurvivors][kMaxSurvivors]{};
        float center[3] = { 0.0f, 0.0f, 0.0f };

        for (int i = 0; i < snap.survivorCount && i < kMaxSurvivors; ++i) {
            const SurvivorState& s = snap.survivors[i];
            if (!s.alive || s.incap || s.hanging || s.pinned) {
                ++vulnerableCount;
                continue;
            }
            if (s.biled) ++vulnerableCount;
            if (!s.hasPos) continue;
            pos[activeCount][0] = s.pos[0];
            pos[activeCount][1] = s.pos[1];
            pos[activeCount][2] = s.pos[2];
            center[0] += s.pos[0];
            center[1] += s.pos[1];
            center[2] += s.pos[2];
            nearest[activeCount] = 999999.0f;
            ++activeCount;
        }

        TeamSample out;
        out.t = snap.now;
        out.blocked = IsAntiBaitEventBlocked(snap);
        out.flowPct = snap.maxFlowPct;
        out.active = activeCount;
        out.vulnerable = vulnerableCount;
        if (activeCount <= 0) return out;

        center[0] /= static_cast<float>(activeCount);
        center[1] /= static_cast<float>(activeCount);
        center[2] /= static_cast<float>(activeCount);

        float spreadDist = 0.0f;
        for (int i = 0; i < activeCount; ++i) {
            for (int j = 0; j < activeCount; ++j) linked[i][j] = (i == j);
        }
        for (int i = 0; i < activeCount; ++i) {
            for (int j = i + 1; j < activeCount; ++j) {
                const float d = Dist3D(pos[i], pos[j]);
                if (d > spreadDist) spreadDist = d;
                if (d < nearest[i]) nearest[i] = d;
                if (d < nearest[j]) nearest[j] = d;
                if (d <= kAntiBaitPairDist) {
                    linked[i][j] = linked[j][i] = true;
                }
            }
        }

        int groupCount = 0;
        bool seen[kMaxSurvivors]{};
        int stack[kMaxSurvivors]{};
        for (int i = 0; i < activeCount; ++i) {
            if (seen[i]) continue;
            ++groupCount;
            int top = 0;
            stack[top++] = i;
            seen[i] = true;
            while (top > 0) {
                const int cur = stack[--top];
                for (int j = 0; j < activeCount; ++j) {
                    if (!seen[j] && linked[cur][j]) {
                        seen[j] = true;
                        stack[top++] = j;
                    }
                }
            }
        }

        int isolatedCount = 0;
        float avgNearestDist = 0.0f;
        if (activeCount > 1) {
            float sum = 0.0f;
            for (int i = 0; i < activeCount; ++i) {
                sum += nearest[i];
                if (nearest[i] >= kAntiBaitIsolateDist) ++isolatedCount;
            }
            avgNearestDist = sum / static_cast<float>(activeCount);
        }

        const bool teamHolding = (activeCount >= 2 && groupCount <= 1 && isolatedCount == 0) &&
            (spreadDist <= kAntiBaitClusterDist || (spreadDist <= kAntiBaitTeamDist && avgNearestDist <= kAntiBaitPairDist));
        const bool attackableSpread = (activeCount < 2) || (groupCount > 1) || (isolatedCount > 0) || (spreadDist >= kAntiBaitTeamDist);

        float zLo = pos[0][2], zHi = pos[0][2];
        for (int i = 1; i < activeCount; ++i) {
            zLo = std::min(zLo, pos[i][2]);
            zHi = std::max(zHi, pos[i][2]);
        }
        out.holding = teamHolding;
        out.spread = attackableSpread;
        out.spreadDist = spreadDist;
        out.zRange = zHi - zLo;
        for (int k = 0; k < 3; ++k) out.center[k] = center[k];
        return out;
    }

    void UpdateAntiBait(double now) {
        const TeamSample* sample = TeamAt(now);
        if (!sample) return;
        const TeamSample& team = *sample;
        if (IsEventPressureActive(now)) {
            OnEventPressureStarted(now);
            return;
        }
        if (abEventSuppressed_) {
            StartAntiBaitFresh(now);
        }
        if (!cfg_.antiBaitEnabled) {
            SetAntiBaitState(AntiBaitState::Off, now);
            return;
        }
        if (team.blocked) {
            if (abState_ != AntiBaitState::Paused) {
                abResumeState_ = (abState_ == AntiBaitState::Off) ? AntiBaitState::Grace : abState_;
                abBlockedSince_ = now;
                SetAntiBaitState(AntiBaitState::Paused, now);
            }
            return;
        }
        if (abState_ == AntiBaitState::Paused) {
            const double pausedFor = (abBlockedSince_ > 0.0) ? std::max(0.0, now - abBlockedSince_) : 0.0;
            abLastProgressTime_ += pausedFor;
            abLastMoveTime_ += pausedFor;
            abStateSince_ += pausedFor;
            if (abPressureSince_ > 0.0) abPressureSince_ += pausedFor;
            if (abSpreadSince_ > 0.0) abSpreadSince_ += pausedFor;
            abBlockedSince_ = 0.0;
            const AntiBaitState res = (abResumeState_ == AntiBaitState::Off || abResumeState_ == AntiBaitState::Paused)
                ? AntiBaitState::Grace : abResumeState_;
            SetAntiBaitState(res, now);
        }

        abActiveCount_ = team.active;
        abVulnerableCount_ = team.vulnerable;
        abTeamHolding_ = team.holding;
        abAttackableSpread_ = team.spread;
        if (team.active <= 0) return;
        const bool teamHolding = team.holding;
        const bool attackableSpread = team.spread;
        const float (&center)[3] = team.center;

        // Detect a lift ride (c1m1, c1m4, c4m2/c4m3 ~28 u/s, c8m4): everyone on one platform, moving (almost) only
        // vertically, for two ticks in a row. Stairs also change height quickly but carry the team sideways and
        // spread it over the steps. A lift does not stop Anti-Bait (c1m4 was held during the ride); it only leaves
        // SI without spawn spots, see SpawnsLookBlocked().
        bool liftTick = false;
        if (abPrevCenterValid_) {
            const double dt = now - abPrevCenterTime_;
            if (dt >= 0.5 && dt <= 2.5 && team.active >= 2 && team.spreadDist <= 320.0f && team.zRange <= 160.0f) {
                const float dz = std::fabs(center[2] - abPrevCenter_[2]) / static_cast<float>(dt);
                const float dxy = std::hypot(center[0] - abPrevCenter_[0], center[1] - abPrevCenter_[1]) /
                                  static_cast<float>(dt);
                liftTick = dz >= 20.0f && dxy <= std::min(60.0f, dz * 0.6f + 5.0f);
            }
        }
        if (team.active >= 2 && team.spreadDist <= 320.0f) {
            if (abTightSince_ < 0.0) abTightSince_ = now;
        } else {
            abTightSince_ = -1.0;
        }
        abSlowElevTicks_ = liftTick ? abSlowElevTicks_ + 1 : 0;
        if (abSlowElevTicks_ >= 2) lastLiftMoveAt_ = now;
        for (int k = 0; k < 3; ++k) abPrevCenter_[k] = center[k];
        abPrevCenterTime_ = now;
        abPrevCenterValid_ = true;

        if (!abBaselineCenterValid_) {
            SetProgressBaseline(team, true);
            abLastProgressTime_ = now;
            abLastMoveTime_ = now;
        }
        if (abBaselineMaxPct_ < 0 && team.flowPct >= 0) {
            abBaselineMaxPct_ = team.flowPct;
        }

        // Upstream wants the lower-median survivor's flow to grow by 4%. The client only knows the leader's (HUD1),
        // so flow progress is a guess; the team's way from its baseline is not. Keep a second clock that only
        // trusts the distance: it tells whether the server *could* be holding (see Update()).
        if (Dist3D(center, abMoveCenter_) >= kAntiBaitProgressDist) {
            for (int k = 0; k < 3; ++k) abMoveCenter_[k] = center[k];
            abLastMoveTime_ = now;
        }
        const float movedDist = Dist3D(center, abBaselineCenter_);
        const bool progressedByDist = movedDist >= kAntiBaitProgressDist;
        // Require teamHolding (so a single runner doesn't spoof team progress) when using the HUD1 flow delta.
        const bool progressedByFlow = (team.flowPct >= 0 && abBaselineMaxPct_ >= 0 && teamHolding &&
            (team.flowPct - abBaselineMaxPct_) >= kAntiBaitProgressPct);
        const bool progressed = progressedByDist || progressedByFlow;

        if (abState_ == AntiBaitState::Pressure && abSpreadStallPressure_ && teamHolding) {
            abSpreadStallPressure_ = false;
            abPressureSince_ = now;
        }

        if (progressed) {
            abDashPct_ = progressedByDist ? -1 : abBaselineMaxPct_;
            abDashPrevProgress_ = abLastProgressTime_;
            SetProgressBaseline(team, false);
            if (team.flowPct >= 0) abBaselineMaxPct_ = team.flowPct;
            abLastProgressTime_ = now;
            if (!progressedByDist) abFlowProgressAt_ = now;
            abSpreadStallPressure_ = false;
            abSpreadSince_ = 0.0;
            if (abState_ == AntiBaitState::Pressure) {
                SetAntiBaitState(AntiBaitState::Recover, now);
            } else if (abState_ == AntiBaitState::Recover && (now - abStateSince_) >= kAntiBaitRecover - kTimeEps) {
                SetAntiBaitState(AntiBaitState::Observe, now);
            }
            return;
        }

        if (abState_ == AntiBaitState::Pressure && !abSpreadStallPressure_) {
            if (attackableSpread) {
                if (abSpreadSince_ <= 0.0) {
                    abSpreadSince_ = now;
                } else if ((now - abSpreadSince_) >= kAntiBaitSpreadConfirm - kTimeEps) {
                    abSpreadSince_ = 0.0;
                    SetAntiBaitState(AntiBaitState::Recover, now);
                    return;
                }
            } else {
                abSpreadSince_ = 0.0;
            }
        }

        if (abState_ == AntiBaitState::Grace) {
            if ((now - abStateSince_) >= kAntiBaitGrace - kTimeEps) SetAntiBaitState(AntiBaitState::Observe, now);
            return;
        }

        if (abState_ == AntiBaitState::Recover) {
            if (IsAntiBaitArmWindowOpen(now) && teamHolding && (now - abLastProgressTime_) >= kAntiBaitWindow - kTimeEps) {
                SetAntiBaitState(AntiBaitState::Pressure, now);
                abSpreadStallPressure_ = false;
                abPressureSince_ = now - kAntiBaitHoldConfirm;
                return;
            }
            if ((now - abStateSince_) >= kAntiBaitRecover - kTimeEps) SetAntiBaitState(AntiBaitState::Observe, now);
            return;
        }

        if (abState_ == AntiBaitState::Observe) {
            const bool stalled = (now - abLastProgressTime_) >= kAntiBaitWindow - kTimeEps;
            if (!IsAntiBaitArmWindowOpen(now)) return;
            if (stalled && !teamHolding && attackableSpread) {
                SetAntiBaitState(AntiBaitState::Pressure, now);
                abSpreadStallPressure_ = true;
                return;
            }
            if (stalled && teamHolding) {
                abSpreadStallPressure_ = false;
                SetAntiBaitState(AntiBaitState::Pressure, now);
            }
        }
    }

    bool ShouldPrepareBreachWave() const {
        return cfg_.antiBaitEnabled && abState_ == AntiBaitState::Pressure;
    }

    // Clustered, unharmed team with nothing suppressing Anti-Bait: the server *could* be holding the wave.
    // Note: Tank proximity (<= 1200u) is enforced by IsAntiBaitEventBlocked -> abState_ == Paused; a far-away
    // Tank (> 1200u) does NOT suppress Anti-Bait (v2 0:42:03).
    bool IsHoldFormation(double now) const {
        return cfg_.antiBaitEnabled && !IsEventPressureActive(now) && abState_ != AntiBaitState::Paused &&
               abActiveCount_ >= 2 && abVulnerableCount_ == 0 && abTeamHolding_;
    }

    // The leader reached the lift earlier, while the followers caught up inside the lift later. The server waits
    // for the lower-median survivor, so its stall clock started only when the team gathered in the lift (< 14s ago)
    // even when HUD1 maxFlowPct had already peaked before the wave started (c1m1 lift, v4 1:47:58).
    bool FollowersMayTrail(double now) const {
        if (abTightSince_ < 0.0) return abFlowProgressAt_ >= 0.0;
        const bool gatheredLate = (abTightSince_ > waveStartTime_ + 1.0) ||
                                  (abFlowProgressAt_ >= 0.0 && abTightSince_ > abFlowProgressAt_);
        return gatheredLate &&
               (now - abTightSince_) < kAntiBaitWindow + kAntiBaitHoldConfirm - kTimeEps;
    }

    // The leader dashed 4% ahead and came back to the others: their median never got there, so the server's stall clock
    // still runs from the progress before that (c11m2: hold missed for 4s).
    double LastLastingProgress() const {
        const bool cameBack = abDashPct_ >= 0 && teamNow_.flowPct >= 0 &&
                              teamNow_.flowPct - abDashPct_ < kAntiBaitProgressPct;
        return cameBack ? abDashPrevProgress_ : abLastProgressTime_;
    }

    bool ShouldHoldWave(double now) const {
        if (!cfg_.antiBaitEnabled) return false;
        if (abState_ != AntiBaitState::Pressure || abSpreadStallPressure_) return false;
        if (abActiveCount_ < 2 || abVulnerableCount_ > 0) return false;
        if ((now - abLastProgressTime_) < kAntiBaitWindow - kTimeEps) return false;
        return (now - abPressureSince_) >= kAntiBaitHoldConfirm - kTimeEps;
    }

    ServerWaveConfig cfg_{};
    WavePhase phase_ = WavePhase::Idle;
    int waveIndex_ = 0;
    double waveStartTime_ = 0.0;
    double timerStartTime_ = 0.0;
    double nextCheckTick_ = 0.0;
    double checkGridOrigin_ = 0.0;
    int checkGridStep_ = 0;
    bool hasCheckGrid_ = false;
    double saferoomLeftAt_ = -1.0;
    bool saferoomLeftFromEvent_ = false;
    bool saferoomLeftHint_ = false;
    bool lastObservedLeftSafe_ = false;
    bool hasFirstSnapshot_ = false;
    bool hasInitializedSlots_ = false;
    bool awaitingNextRound_ = false;
    bool everSawResourceAlive_ = false;
    bool wave1SyntheticNoSpawn_ = false;

    int waveSpawnedCount_ = 0;
    int waveQueueSpawnedCount_ = 0;
    int expectedWaveBudget_ = 0;
    int waveAliveBeforeStart_ = 0;
    int peakAliveInWave_ = 0;
    int carryoverQueueEstimate_ = 0;
    int gridConfirmCount_ = 0;        // Releases this round that agreed with our check grid
    double lateGridResidual_ = -1.0;  // Last release's lag behind a confirmed grid (two alike = the grid is off)
    bool deadlineHoldPlausible_ = false;
    bool waveBurstDone_ = false;
    bool waveStartedFromDeadlineFallback_ = false;
    bool startDoubtful_ = false;       // The start of this wave is a guess; a full burst moves it
    bool doubtOffTick_ = false;
    int lateBurstCount_ = 0;
    double lateBurstFirst_ = 0.0;
    double lateBurstLast_ = 0.0;
    int lateBurstAliveBefore_ = 0;
    double lastWaveSpawnTime_ = 0.0;

    int idleBurstCount_ = 0;
    double idleBurstFirstTime_ = 0.0;
    double idleBurstLastTime_ = 0.0;
    int idleBurstAliveBefore_ = 0;

    int midBurstCount_ = 0;
    double midBurstFirstTime_ = 0.0;
    double midBurstLastTime_ = 0.0;
    int midBurstAliveBefore_ = 0;

    int antiBaitBurstCount_ = 0;
    double antiBaitBurstFirstTime_ = 0.0;
    double antiBaitBurstLastTime_ = 0.0;
    int antiBaitBurstAliveBefore_ = 0;

    int syncBurstCount_ = 0;
    double syncBurstFirstTime_ = 0.0;
    double syncBurstLastTime_ = 0.0;
    int syncBurstAliveBefore_ = 0;

    bool pressureObserved_ = false;
    double holdReleaseSince_ = 0.0;
    double deadlineReachedAt_ = -1.0;
    double holdDeadline_ = -1.0;       // Deadline at which the current hold began
    bool holdInferred_ = false;        // Hold concluded from missing spawns instead of the Anti-Bait port
    bool lureActive_ = false;          // 2027-01 Anti-Bait Hunter/Smoker perimeter lure probes active
    int lureMaxCount_ = 0;
    int lureSpawnedCount_ = 0;
    double lureFirstSpawnTime_ = 0.0;
    int lureAliveBefore_ = 0;
    bool marginalTrigger_ = false;     // Countdown began on a kill right before our check tick
    bool holdDoubted_ = false;         // Anti-Bait port said "hold" at the deadline, but SI had nowhere to spawn
    bool prevWaveBlocked_ = false;     // The previous wave got no SI out
    bool carryoverDoubtful_ = false;   // Leftovers of a wave that may never have existed
    double pressureStartedAt_ = -1.0;
    double lastLiftMoveAt_ = -1.0;

    int absorbCount_ = 0;              // Burst of mid-countdown spawns booked as teleports / leftovers
    double absorbFirst_ = 0.0;
    double absorbLast_ = 0.0;
    int absorbAliveBefore_ = 0;
    double absorbedAt_ = 0.0;          // ... once it was as big as a wave
    double absorbedLast_ = 0.0;
    int absorbedSpawns_ = 0;
    int absorbedAliveBefore_ = 0;

    static constexpr int kTeamHistory = 128; // 12.8s at 10 Hz
    TeamSample teamHistory_[kTeamHistory]{};
    TeamSample teamNow_{};
    int teamHistoryHead_ = 0;
    int teamHistoryCount_ = 0;

    double panicUntil_ = 0.0;
    bool finaleActive_ = false;
    bool finiteHordeActive_ = false;
    bool hadLiveDeathEvent_ = false;
    bool deathEventsReachClient_ = false; // Not cleared by Reset(): a per-client server setting

    struct PendingTeleport {
        double queuedAt = 0.0;
        double expiry = 0.0;
    };

    struct PendingUnresolvedSpawn {
        int userId = 0;
        double spawnTime = 0.0;
        double expiry = 0.0;
    };

    std::vector<PendingTeleport> pendingTeleportExpiries_;
    std::vector<PendingUnresolvedSpawn> pendingUnresolvedSpawns_;
    TrackedSlot slots_[kMaxClientSlots]{};
    double biledUntil_[kMaxClientSlots]{};

    AntiBaitState abState_ = AntiBaitState::Off;
    AntiBaitState abResumeState_ = AntiBaitState::Grace;
    bool abEventSuppressed_ = false;
    bool abBaselineCenterValid_ = false;
    float abBaselineCenter_[3] = { 0.0f, 0.0f, 0.0f };
    int abBaselineMaxPct_ = -1;
    double abStateSince_ = 0.0;
    double abLastProgressTime_ = 0.0;
    double abLastMoveTime_ = 0.0;      // Same, counting only the distance from abMoveCenter_
    float abMoveCenter_[3] = { 0.0f, 0.0f, 0.0f };
    double abPressureSince_ = 0.0;
    double abSpreadSince_ = 0.0;
    double abBlockedSince_ = 0.0;
    int abActiveCount_ = 0;
    int abVulnerableCount_ = 0;
    bool abTeamHolding_ = false;
    bool abAttackableSpread_ = false;
    bool abSpreadStallPressure_ = false;
    bool abPrevCenterValid_ = false;
    float abPrevCenter_[3] = { 0.0f, 0.0f, 0.0f };
    double abPrevCenterTime_ = 0.0;
    int abSlowElevTicks_ = 0;
    double abFlowProgressAt_ = -1.0;   // Last progress this wave seen only in the leader's flow
    double abTightSince_ = -1.0;       // Everyone within a lift's size since then
    int abDashPct_ = -1;               // Leader's flow before the last progress seen only there (-1: none)
    double abDashPrevProgress_ = 0.0;  // ... and the progress before that one
};

} // namespace anne_wave

// developed by morlock
// Everything specific to "Scam With Your Friends".
#pragma once
#include "mono.h"
#include <algorithm>

class Game {
public:
    static constexpr const wchar_t* kExe = L"Scam With Your Friends.exe";

    // User options
    bool god = false, freezeDay = false, speed = false, jump = false, gravity = false;
    float speedValue = 2.0f, jumpValue = 4.0f, gravityValue = -7.0f;

    // Live state, refreshed by Tick()
    bool attached = false, allowed = false;
    std::string status = "Waiting for the game...";
    long long money = 0, teamMoney = 0;
    int quota = 0, day = 0;
    float timeLeft = 0, health = 0;

    DWORD Pid() const { return proc.pid; }

    void Tick() {
        if (!proc.Alive()) {
            Detach();
            if (!proc.Open(kExe)) {
                status = GetLastError() == ERROR_ACCESS_DENIED ? "Access denied: run as administrator"
                                                              : "Waiting for the game...";
                return;
            }
        }
        if (!attached) {
            if (!mono.Init()) { status = mono.error; return; }
            attached = true;
        }
        Refresh();
        Apply();
    }

    // Shop money. The server save is the real value; the player field is the synced copy.
    bool AddMoney(long long amount) {
        if (!allowed || !player) return false;
        ptr save = RunSave(mono.Get<uint64_t>(player, "runSaveSteamId"));
        ptr real = mono.At(save, "SpendableMoney");
        if (!real) return false;
        long long v = std::clamp(proc.Read<long long>(real) + amount, 0LL, kMaxMoney);
        if (!proc.Write(real, v)) return false;
        return SetSynced(player, "spendableMoney", v, 2);
    }

    // Shared pool that counts towards the daily quota.
    bool AddTeamMoney(long long amount) {
        if (!allowed) return false;
        long long v = std::clamp(mono.Get<long long>(manager, "moneyPool") + amount, 0LL, kMaxMoney);
        return SetSynced(manager, "moneyPool", v, 8192);
    }

    bool AddTime(float seconds) {
        if (!allowed || timeLeft <= 0) return false;
        return SetSynced(manager, "dayTimeRemaining", timeLeft + seconds, 2097152);
    }

    // Puts every modified value back.
    void Restore() {
        god = freezeDay = speed = jump = gravity = false;
        if (proc.Alive() && attached) Apply(true);
    }

private:
    static constexpr long long kMaxMoney = 2000000000LL;
    static constexpr float kGodHealth = 1000000.0f;

    Process proc;
    Mono mono{proc};
    ptr manager = 0, player = 0, healthObj = 0, config = 0;

    // A float that is forced while a toggle is on and restored when it goes off.
    struct Patch { ptr addr = 0; float original = 0; bool on = false; };
    Patch pSpeedMin, pSpeedMax, pJump, pGravity, pMaxHealth;
    ptr frozenManager = 0;

    void Detach() {
        attached = allowed = false;
        manager = player = healthObj = config = frozenManager = 0;
        pSpeedMin = pSpeedMax = pJump = pGravity = pMaxHealth = {};
        god = freezeDay = speed = jump = gravity = false;
        money = teamMoney = 0; quota = day = 0; timeLeft = health = 0;
        proc.Close();
    }

    template <class T> T Static(const char* image, const char* klass, const char* field) {
        ptr a = mono.Static(mono.Class(image, klass), field);
        return a ? proc.Read<T>(a) : T{};
    }

    // Destroyed Unity objects keep their managed half but lose the native pointer.
    ptr Live(ptr o) { return o && mono.Get<ptr>(o, "m_CachedPtr") ? o : 0; }

    // Writes a Mirror SyncVar and flags it so the host sends it to the other players.
    template <class T> bool SetSynced(ptr o, const char* field, T v, uint64_t bit) {
        if (!mono.Set(o, field, v)) return false;
        ptr dirty = mono.At(o, "syncVarDirtyBits");
        return dirty && proc.Write(dirty, proc.Read<uint64_t>(dirty) | bit);
    }

    // Finds a sibling component on the same networked object.
    ptr Component(ptr behaviour, const char* klass) {
        ptr identity = Live(mono.Get<ptr>(behaviour, "<netIdentity>k__BackingField"));
        ptr arr = mono.Get<ptr>(identity, "<NetworkBehaviours>k__BackingField");
        int n = arr ? std::min(proc.Read<int>(arr + 0x18), 64) : 0;
        for (int i = 0; i < n; i++) {
            ptr c = proc.Read<ptr>(arr + 0x20 + 8ull * i);
            if (c && mono.FullName(mono.ClassOf(c)) == klass) return Live(c);
        }
        return 0;
    }

    // ScammerGameManager.serverRunSaves : Dictionary<ulong, KolkataOsPlayerRunSave>
    ptr RunSave(uint64_t steamId) {
        ptr dict = mono.Get<ptr>(manager, "serverRunSaves");
        ptr entries = mono.Get<ptr>(dict, "_entries");
        int count = mono.Get<int>(dict, "_count");
        if (!steamId || !entries || count <= 0 || count > 1024) return 0;
        struct Entry { int hash, next; uint64_t key; ptr value; };
        for (int i = 0; i < count; i++) {
            Entry e = proc.Read<Entry>(entries + 0x20 + sizeof(Entry) * i);
            if (e.hash >= 0 && e.key == steamId) return e.value;
        }
        return 0;
    }

    // Host only, never in a public lobby, never in the competitive mode.
    bool CheckAllowed() {
        if (!manager) { status = "Attached. Start or host a game"; return false; }
        if (!Static<uint8_t>("Mirror", "Mirror.NetworkServer", "<active>k__BackingField")) {
            status = "Disabled: you are not the host"; return false;
        }
        ptr mode = mono.At(manager, "runMode");
        if (!mode || proc.Read<uint8_t>(mode) == 2) { status = "Disabled in competitive mode"; return false; }
        ptr lobbyClass = mono.Class("ScriptsAssDef", "SteamCreateLobbyForServer");
        ptr lobby = Live(Static<ptr>("ScriptsAssDef", "SteamCreateLobbyForServer", "<Instance>k__BackingField"));
        if (lobby && mono.Get<uint64_t>(lobby, "m_Lobby")) {
            ptr type = mono.Static(lobbyClass, "hostLobbyMode");
            if (!type || proc.Read<int>(type) == 0) { status = "Disabled in public lobbies"; return false; }
        }
        status = "Ready";
        return true;
    }

    void Refresh() {
        manager = Live(Static<ptr>("ScriptsAssDef", "ScammerGameManager", "<Instance>k__BackingField"));
        player = Live(Static<ptr>("Assembly-CSharp", "KolkataOsPlayer", "<LocalPlayerInstance>k__BackingField"));
        healthObj = player ? Component(player, "PlayerHealth") : 0;
        ptr controller = Live(Static<ptr>("ScriptsAssDef", "Metater.MetaPlayerController", "<Instance>k__BackingField"));
        config = controller ? Live(mono.Get<ptr>(controller, "config")) : 0;

        allowed = CheckAllowed();
        money = player ? mono.Get<long long>(player, "spendableMoney") : 0;
        health = healthObj ? mono.Get<float>(healthObj, "currentHealth") : 0;
        teamMoney = manager ? mono.Get<long long>(manager, "moneyPool") : 0;
        quota = manager ? mono.Get<int>(manager, "quota") : 0;
        day = manager ? mono.Get<int>(manager, "currentDay") : 0;
        timeLeft = manager ? mono.Get<float>(manager, "dayTimeRemaining") : 0;
    }

    // Returns true on the tick in which the original value is put back.
    bool Drive(Patch& s, ptr addr, bool want, float value) {
        if (s.addr != addr) s = {addr, 0, false};   // new scene / respawn
        if (!addr) return false;
        if (want) {
            if (!s.on) { s.original = proc.Read<float>(addr); s.on = true; }
            if (proc.Read<float>(addr) != value) proc.Write(addr, value);
            return false;
        }
        if (!s.on) return false;
        s.on = false;
        return proc.Write(addr, s.original);
    }

    void Apply(bool forceOff = false) {
        bool ok = allowed && !forceOff;

        // The game clamps the speed multiplier to [min, max]; raising min sets the speed.
        ptr range = config ? mono.At(config, "additionalSpeedMultiplierRange") : 0;
        Drive(pSpeedMin, range, ok && speed, speedValue);
        Drive(pSpeedMax, range ? range + 4 : 0, ok && speed, std::max(4.0f, speedValue));
        Drive(pJump, config ? mono.At(config, "nominalJumpHeight") : 0, ok && jump, jumpValue);
        Drive(pGravity, config ? mono.At(config, "nominalGravity") : 0, ok && gravity, gravityValue);

        // God mode: a health pool far larger than any hit.
        ptr maxAddr = healthObj ? mono.At(healthObj, "maxHealth") : 0;
        if (Drive(pMaxHealth, maxAddr, ok && god, kGodHealth))
            SetSynced(healthObj, "currentHealth", pMaxHealth.original, 1);
        if (ok && god && healthObj && health < kGodHealth)
            SetSynced(healthObj, "currentHealth", kGodHealth, 1);

        // The game has its own "timer disabled" flag.
        if (frozenManager && frozenManager != manager) frozenManager = 0;
        if (ok && freezeDay && manager) {
            if (!mono.Get<uint8_t>(manager, "debugDayTimerDisabled"))
                SetSynced<uint8_t>(manager, "debugDayTimerDisabled", 1, 4194304);
            frozenManager = manager;
        } else if (frozenManager) {
            SetSynced<uint8_t>(manager, "debugDayTimerDisabled", 0, 4194304);
            frozenManager = 0;
        }
    }
};

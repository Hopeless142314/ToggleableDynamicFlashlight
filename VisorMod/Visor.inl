#include "SpecialLight.inl"
#include "Beam.inl"

#pragma comment(lib, "user32.lib")

int LetterKey(const wchar_t* name) {
    if (!name[0] || name[1]) return 0;
    int key = name[0];
    if (key >= 'a' && key <= 'z') key -= 'a' - 'A';
    return key >= 'A' && key <= 'Z' ? key : 0;
}

bool FreeKey(int key, const wchar_t* path) {
    wchar_t letter[] = {wchar_t(key), 0}, binding[256]{};
    // A missing entry is ambiguous. Only accept an explicitly empty slot.
    GetPrivateProfileStringW(L"Default", letter, L"?", binding, ARRAYSIZE(binding), path);
    return !binding[0];
}

int ResolveKey(int key) {
    if (!key) return 0;
    wchar_t path[MAX_PATH];
    DWORD n = ExpandEnvironmentStringsW(L"%APPDATA%\\BioshockHD\\Bioshock2\\User.ini", path, MAX_PATH);
    if (!n || n > MAX_PATH || !FreeKey(key, path)) {
        Log(L"Hotkey unavailable or already assigned in User.ini. Native bindings still work.");
        return 0;
    }
    wchar_t message[] = L"Hotkey enabled: X";
    message[ARRAYSIZE(message)-2] = wchar_t(key);
    Log(message);
    return key;
}

struct KeyState {
    bool armed = false;
    bool pressed(bool active, bool down) {
        const bool fire = active && armed && down;
        armed = active && !down;
        return fire;
    }
    bool poll(int key, bool active) {
        DWORD pid = 0;
        if (key && active) GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid != GetCurrentProcessId()) return pressed(false, false);
        bool modified = ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU) |
                         GetAsyncKeyState(VK_SHIFT) | GetAsyncKeyState(VK_LWIN) |
                         GetAsyncKeyState(VK_RWIN)) & 0x8000) != 0;
        return pressed(!modified, (GetAsyncKeyState(key) & 0x8000) != 0);
    }
};

struct Settings {
    int key = 0;
    bool three = true;
    bool sound = false;
    float gain = .50f;
    DWORD amber = 0xffFFBA00, red = 0xffE94545, green = 0xff77E846;
    UINT radius = 170, duration = 175, releaseMs = 300;
} cfg;

void LoadSettings() {
    if (!settingsPath[0]) return;
    const auto path = settingsPath;
    auto number = [&](const wchar_t* key, UINT fallback, UINT limit) {
        UINT v = GetPrivateProfileIntW(L"Visor", key, fallback, path);
        return v <= limit ? v : fallback;
    };
    wchar_t key[32]{};
    GetPrivateProfileStringW(L"Visor", L"ToggleKey", L"H", key, ARRAYSIZE(key), path);
    cfg.key = LetterKey(key);
    cfg.three = number(L"Colors", 3, 3) != 2;
    cfg.sound = number(L"FilterSound", 0, 1) != 0;
    if (cfg.sound) LoadFilterAudio(path);
    wchar_t volume[32];
    GetPrivateProfileStringW(L"Visor", L"FilterVolume", L"0.50", volume, ARRAYSIZE(volume), path);
    if (auto comma = std::wcschr(volume, L',')) *comma = L'.';
    wchar_t* end = nullptr;
    double gain = std::wcstod(volume, &end);
    if (end != volume && !*end && gain >= 0 && gain <= 1) cfg.gain = float(gain);
    cfg.radius = number(L"Radius", cfg.radius, 20000);
    cfg.releaseMs = number(L"CombatExitMs", cfg.releaseMs, 5000);
    cfg.duration = number(L"TransitionMs", cfg.duration, 2000);
    auto rgb = [&](const wchar_t* key, DWORD fallback) {
        return 0xff000000u | number(key, fallback & 0xffffff, 0xffffff);
    };
    cfg.amber = rgb(L"Amber", cfg.amber);
    cfg.red = rgb(L"Red", cfg.red);
    cfg.green = rgb(L"Green", cfg.green);
    Log(L"Toggleable Dynamic Flashlight beta 8, palette size", cfg.three ? 3 : 2);
    Log(L"Little Sister radius", cfg.radius);
    if (number(L"SoftBeam", 1, 1))
        Log(InstallBeam() ? L"Soft Beam ready for shader binding" : L"Soft Beam unavailable, keeping original textures");
    if (number(L"SpecialMeshLighting", 1, 1))
        Log(InstallLightFilter() ? L"Special mesh lighting enabled" : L"Unsupported light filter, using stock channels");
}

bool power = true, suspended, disabled;
thread_local bool scriptAction;
bool IsType(BYTE* actor, const wchar_t* type) {
    auto t = Read<BYTE*>(actor + ClassOffset);
    for (int i = 0; t && i < 32; ++i, t = Read<BYTE*>(t + 0x40))
        if (ObjectMatches(t, type)) return true;
    return false;
}

// Resolve script fields against the declaring class once per level.
// Do not assume a target pointer means that the AI can see the player.
struct SightFields { DWORD visible, attack; bool resolved; };
struct CombatSignals {
    SightFields fighter, turret, bot;
    DWORD fire[4];
    bool controls;
    BYTE *focused, *engaged, *candidate;
    float previousHP, playerHP;
    ULONGLONG inputUntil, candidateAt;
};

DWORD PropertyOffset(BYTE* object, const wchar_t* owner, const wchar_t* name,
                     const wchar_t* kind, DWORD limit) {
    auto field=FindMember(object,owner,name,kind);
    DWORD offset=field ? Read<DWORD>(field+0x74) : 0;
    return offset>=0x34 && offset<limit ? offset : 0;
}

bool AttackInput(BYTE* controller, CombatSignals& signals) {
    if (!signals.controls) {
        const wchar_t* keys[]={L"bFire",L"bAltFire",L"bHoldingFireWeapon",L"bHoldingFireAbility"};
        for (int i=0;i<4;i++)
            signals.fire[i]=PropertyOffset(controller,L"Controller",keys[i],L"ByteProperty",0xa9c);
        signals.controls=true;
    }
    for (auto off:signals.fire)
        if (off && controller[off]) return true;
    return false;
}

bool VisibleAttack(BYTE* action, BYTE* player, SightFields& fields,
                   const wchar_t* owner, const wchar_t* goalName, bool bot=false) {
    if (!fields.resolved) {
        fields.visible=PropertyOffset(action,owner,L"VisiblePawns",L"ArrayProperty",0x600);
        fields.attack=PropertyOffset(action,owner,goalName,L"ObjectProperty",0x600);
        fields.resolved=true;
    }
    if (!fields.attack || !fields.visible) return false;
    auto goal=Read<BYTE*>(action+fields.attack);
    if (!goal || (bot && !IsType(goal,L"BotAttackTargetGoal"))) return false;
    auto list=action+fields.visible;
    auto actors=Read<BYTE**>(list);
    int count=Read<int>(list+4);
    if (!actors || count<=0 || count>2048 || count>Read<int>(list+8)) return false;
    for (int i=0;i<count;++i)
        if (actors[i]==player) return true;
    return false;
}

struct Runtime {
    CombatSignals signals;
    KeyState hotkey;
    BYTE *level, *hands, *lamp;
    ULONGLONG ready, audit, scan, start, lastThreat;
    bool combat, nearby, incoming;
    ULONGLONG threatScan;
    DWORD from, target, visible;
} state;

const char* FilterEvent(ULONGLONG elapsed) {
    // The filter changes at the darkest frame. A reversal before that
    // point leaves the same filter in place and should stay silent.
    if (elapsed < (cfg.duration + 1) / 2 || state.visible == state.target) return nullptr;
    DWORD previous = state.visible;
    state.visible = state.target;
    if (!cfg.sound || cfg.gain <= 0 || !previous) return nullptr;
    return filterAudio.event;
}

void ManualPower(bool on) {
    beam::Forget();
    visorLamp.store(nullptr);
    power = on;
    suspended = false;
    state.lamp = nullptr;
    state.combat = false;
    state.signals = {};
    state.incoming = false;
    state.threatScan = 0;
    state.audit = 0;

}

bool Within(BYTE* player, BYTE* actor, float radius) {
    float d2 = 0;
    for (int j = 0x1ec; j < 0x1f8; j += 4) {
        float delta = Read<float>(actor + j) - Read<float>(player + j);
        d2 += delta * delta;
    }
    return d2 <= radius * radius;
}

bool Nearby(BYTE* player, BYTE* level, float radius) {
    auto actors = Read<BYTE**>(level + 0x44);
    int count = Read<int>(level + 0x48);
    if (!actors || count < 0 || count > 200000) return false;
    for (int i = 0; i < count; ++i) {
        BYTE* actor = actors[i];
        // RedLight also keeps hidden Gatherer actors in the level array.
        if (!actor || Read<DWORD>(actor + ActorFlagsOffset) & (0x400 | 0x40)) continue;
        if (Within(player, actor, radius) && IsType(actor, L"Gatherer") &&
            Read<float>(actor + 0x5dc) > 0) return true;
    }
    return false;
}

bool LivePawn(BYTE* actor, BYTE* player, BYTE* level) {
    return actor && actor != player && Read<BYTE*>(actor + LevelOffset) == level &&
           !(Read<DWORD>(actor + ActorFlagsOffset) & 0x440) && Read<float>(actor + 0x5dc) > 0;
}

bool EnemyCandidate(BYTE* actor, BYTE* player, BYTE* level) {
    if (!LivePawn(actor, player, level) || !IsType(actor, L"ShockAI")) return false;
    if (IsType(actor, L"SecurityElement") && (Read<DWORD>(actor + 0x1954) & 2)) return false;
    return !IsType(actor, L"Gatherer");
}

bool PlayerOpponent(BYTE* actor, BYTE* player, BYTE* level) {
    // Looking at a neutral Protector also populates CurrentEnemy. Only
    // its actual attack against the player counts, independently of aim.
    return EnemyCandidate(actor, player, level) && !IsType(actor, L"Protector");
}

BYTE* IncomingActor(BYTE* player, BYTE* level, BYTE* damageSource=nullptr) {
    // ShockAI.Commander -> AI_Goal.achievingAction. Only inspect the
    // target field on action types which actually declare it.
    auto info = Read<BYTE*>(player + 0x10c);
    if (!info) return nullptr;
    auto node = Read<BYTE*>(info + 0x788);
    BYTE* visible=nullptr;
    for (int i = 0; node && i < 2048; ++i, node = Read<BYTE*>(node + 0x4a8)) {
        auto ai = Read<BYTE*>(node + 0x478);
        if (!EnemyCandidate(ai, player, level) || Read<BYTE*>(ai + 0x478) != node) continue;
        auto goal = Read<BYTE*>(ai + 0xa30);
        auto action = goal ? Read<BYTE*>(goal + 0x64) : nullptr;
        if (!action) continue;
        // A recent health drop can confirm an attack before vision catches up.
        // Match a live controller and current target, never dereference history.
        if (visible && ai!=damageSource) continue;
        auto& signals=state.signals;
        if (IsType(action,L"EcologyFighterCommanderAction")) {
            if (Read<BYTE*>(action+0xfc)!=player) continue;
            if (ai==damageSource) return ai;
            if (VisibleAttack(action,player,signals.fighter,
                L"EcologyFighterCommanderAction",L"CurrentAttackTargetGoal")) visible=ai;
        } else if (IsType(action,L"TurretCommanderAction")) {
            if (Read<BYTE*>(action+0xfc)!=player) continue;
            if (ai==damageSource) return ai;
            if (VisibleAttack(action,player,signals.turret,
                L"TurretCommanderAction",L"CurrentAttackGoal")) visible=ai;
        } else if (IsType(action,L"BotBaseAction")) {
            if (Read<BYTE*>(action+0x94)!=player) continue;
            if (ai==damageSource) return ai;
            if (VisibleAttack(action,player,signals.bot,
                L"BotBaseAction",L"CurrentSubGoal",true)) visible=ai;
        }
        if (visible && !damageSource) break;
    }
    return visible;
}

bool ConfirmAttack(BYTE* player, BYTE* level, ULONGLONG now) {
    auto& signals=state.signals;
    const auto hp=Read<float>(player+0x5dc);
    auto source=(hp<signals.playerHP && hp>0) ? Read<BYTE*>(player+0x8a8) : nullptr;
    signals.playerHP=hp;
    auto attacker=IncomingActor(player,level,source);
    bool confirmed=attacker && (attacker==source ||
        (attacker==signals.candidate && now-signals.candidateAt<=250));
    signals.candidate=attacker;
    signals.candidateAt=now;
    return confirmed;
}

// CurrentEnemy can follow the crosshair for seconds after a fight.
// Allow the manager to sustain only the opponent we actually attacked.
bool PlayerEngaged(BYTE* pc, BYTE* player, BYTE* level, float requested, float value, ULONGLONG now) {
    auto& signals=state.signals;
    auto enemy=Read<BYTE*>(pc+0xa9c);
    if (!PlayerOpponent(enemy,player,level)) enemy=nullptr;
    auto hp=enemy ? Read<float>(enemy+0x5dc) : 0.f;
    if (signals.focused!=enemy) {
        signals.focused=enemy;
        signals.engaged=nullptr;
        signals.inputUntil=0;
        signals.previousHP=hp;
    }
    if (!enemy) return false;
    bool hit=hp<signals.previousHP && Read<BYTE*>(enemy+0x8a8)==player;
    signals.previousHP=hp;
    if (AttackInput(pc,signals) || hit) signals.inputUntil=now+200;
    if (requested>=.5f && now<signals.inputUntil) signals.engaged=enemy;
    if (!(requested>=.5f || value>=.1f)) signals.engaged=nullptr;
    return signals.engaged==enemy;
}

bool Combat(float value, float requested, bool opponent, ULONGLONG now, bool incoming = false) {
    // A real fight can have gaps in TargetValue while the player is still
    // facing the enemy. Value alone must never start or prolong a fight.
    if (incoming || (opponent && (requested >= .5f || (state.combat && value >= .1f)))) {
        state.combat = true;
        state.lastThreat = now;
    } else if (now - state.lastThreat >= cfg.releaseMs) {
        state.combat = false;
    }
    return state.combat;
}

DWORD SelectColor(bool combat, bool nearby) {
    return combat ? cfg.red : cfg.three && nearby ? cfg.green : cfg.amber;
}

// Close the filter, swap it at minimum brightness, then reopen.
DWORD Filter(DWORD from, DWORD to, ULONGLONG elapsed, UINT duration) {
    if (elapsed >= duration || from == to) return to;
    const float t = float(elapsed) / float(duration);
    DWORD rgb = t < .5f ? from : to;
    float gain = .35f + .65f * (t < .5f ? 1 - 2*t : 2*t - 1);
    DWORD result = 0xff000000;
    for (int shift = 0; shift <= 16; shift += 8)
        result |= DWORD(((rgb >> shift) & 255) * gain + .5f) << shift;
    return result;
}

BYTE* Reconcile(BYTE* player, BYTE* hands, BYTE* level, bool enabled) {
    auto actors = Read<BYTE**>(level + 0x44);
    const int count = Read<int>(level + 0x48);
    if (!actors || count <= 0 || count > 200000) return nullptr;
    auto first = FindAttachedLight(player, hands, level);
    if (enabled && first.actor && first.field == LightOffsets[1] &&
        !FindAttachedLight(player, hands, level, first.actor).actor) {
        // Recover a saved attachment without respawning it.
        *reinterpret_cast<BYTE**>(hands + first.field) = first.actor;
        return first.actor;
    }
    if (first.actor && (!HandleFlashlightContext(player, hands, level) ||
        FindAttachedLight(player, hands, level).actor)) return nullptr;
    if (!enabled) return nullptr;
    auto add = FindMember(hands, L"Hands", L"AddFlashlight", L"Function");
    auto dispatch = Read<BYTE*>(Read<BYTE*>(hands) + 0xc);
    if (!add || dispatch != game + ProcessEventRva) return nullptr;
    DWORD parameters = 0;
    reinterpret_cast<ProcessEvent>(dispatch)(hands, add, &parameters, nullptr);
    return Read<BYTE*>(hands + LightOffsets[1]);
}

// Legacy 27329463. LT_TextureLoop samples Player_Light_FlickerMap into
// all four channels after reading LightColor (RVA 0x6104a0).
// LT_Steady still uses ProjectedTexture, but refreshes RGB only on a
// render revision change. Never touch the renderer-owned cache directly.
void ApplyColor(BYTE* lamp, DWORD color) {
    constexpr BYTE steady = 1, textureLoop = 9;
    BYTE type = lamp[0x458];
    if (type != textureLoop && type != steady) return;
    if (type == steady && Read<DWORD>(lamp + 0x48) == color) return;
    *reinterpret_cast<DWORD*>(lamp + 0x48) = color;
    if (type == textureLoop) lamp[0x458] = steady;
    *reinterpret_cast<DWORD*>(lamp + ActorFlagsOffset) |= 0x10;
    lamp[0x424] = 0; // Same invalidation as the LightType setter at RVA 0x3a1180.
    ++*reinterpret_cast<DWORD*>(lamp + 0x428);
}

// A newly attached light may still have the spawn transform until the
// next movement of PlayerHands. Resolve the stock local -Z offset once.
bool AlignLamp(BYTE* lamp, BYTE* hands) {
    struct Vec { float x,y,z; };
    struct Rot { int pitch,yaw,roll; };
    auto rel=Read<Vec>(lamp+0x244);
    auto delta=Read<Rot>(lamp+0x250);
    auto rot=Read<Rot>(hands+0x1f8);
    // Rotator conversion can round a zero relative angle by one unit.
    auto zero = [](int v) { return v>=-1 && v<=1; };
    Rot stock{};
    if (rel.x!=0 || rel.y!=0 || rel.z!=-20.f ||
        !zero(delta.pitch) || !zero(delta.yaw) || !zero(delta.roll) ||
        (rot.roll & 65535) || memcmp(hands+0x680,&rel,sizeof rel) ||
        memcmp(hands+0x698,&stock,sizeof stock)) return false;
    auto origin=Read<Vec>(hands+0x1ec);
    auto before=Read<Vec>(lamp+0x1ec);
    auto old=Read<Rot>(lamp+0x1f8);
    constexpr float radians=6.28318530718f/65536.f;
    float pitch=(rot.pitch & 65535)*radians, yaw=(rot.yaw & 65535)*radians;
    float lateral=-rel.z*std::sin(pitch);
    Vec at{origin.x+lateral*std::cos(yaw),origin.y+lateral*std::sin(yaw),
           origin.z+rel.z*std::cos(pitch)};
    float error=std::fabs(at.x-before.x)+std::fabs(at.y-before.y)+std::fabs(at.z-before.z);
    if (!std::isfinite(error) || error>128.f) return false;
    if (error<.05f && !(((old.pitch^rot.pitch)|(old.yaw^rot.yaw)|(old.roll^rot.roll))&65535)) return false;
    memcpy(lamp+0x1ec,&at,sizeof at);
    memcpy(lamp+0x1f8,&rot,sizeof rot);
    lamp[0x424]=0;
    ++*reinterpret_cast<DWORD*>(lamp+0x428);
    return true;
}

void Update(BYTE* controller, ULONGLONG now, bool nativeOn=false) {
    auto p = Read<BYTE*>(controller + 0x478);
    if (!p || Read<BYTE*>(controller + 0x668) != p || !IsType(p, L"ShockPlayer") ||
        Read<BYTE*>(p + 0x478) != controller || !(Read<float>(p + 0x5dc) > 0)) return;
    auto level = Read<BYTE*>(p + LevelOffset);
    auto hands = Read<BYTE*>(p + HandsOffset);
    if (!level || !hands || Read<BYTE*>(hands + OwnerOffset) != p ||
        Read<BYTE*>(hands + LevelOffset) != level ||
        (Read<DWORD>(hands + ActorFlagsOffset) & 0x400) ||
        Read<BYTE*>(hands + LightClassOffsets[0]) ||
        !ObjectMatches(Read<BYTE*>(hands + LightClassOffsets[1]), L"FlashlightTwo")) return;
    if (state.hands != hands || state.level != level) {
        if (state.level && level != state.level) suspended = false;
        beam::Forget();
        visorLamp.store(nullptr);
        state = {};
        state.hands = hands;
        state.level = level;
        state.ready = now + 750;
        Log(L"PlayerTick detected, waiting for hands.");
    }
    // Check the live profile on the first player tick, after the game initializes it.
    bool toggled=false;
    if (!nativeOn && cfg.key) {
        static const int key = ResolveKey(cfg.key);
        if (state.hotkey.poll(key, now >= state.ready && !suspended && !scriptAction)) {
            const bool desired = !power;
            Reconcile(p, hands, level, desired);
            if (IsOn(p, hands, level) == desired) {
                ManualPower(desired);
                toggled=true;
                state.audit = now + 1000;
            } else {
                Log(L"Hotkey could not change the lamp.");
            }
        }
    }
    // Delay spawning and cleanup, but correct an existing saved lamp immediately.
    auto lamp = Read<BYTE*>(hands + LightOffsets[1]);
    if (!nativeOn && now >= state.ready && now >= state.audit) {
        state.audit = now + 1000;
        lamp = Reconcile(p, hands, level, power && !suspended);
    }
    if (!power || suspended || !lamp || Read<BYTE*>(lamp + BaseOffset) != hands ||
        Read<BYTE*>(lamp + LevelOffset) != level ||
        Read<BYTE*>(lamp + ClassOffset) != Read<BYTE*>(hands + LightClassOffsets[1]) ||
        (Read<DWORD>(lamp + ActorFlagsOffset) & NonRemovable)) {
        beam::Forget();
        visorLamp.store(nullptr);
        state.lamp = nullptr;
        if (toggled) { PlaySwitchSound(power); Log(power ? L"Hotkey on" : L"Hotkey off"); }
        return;
    }
    visorLamp.store(lamp, std::memory_order_relaxed);
    if (state.lamp != lamp) AlignLamp(lamp,hands);
    auto manager = Read<BYTE*>(p + 0x11c8);
    if (manager && !IsType(manager, L"CombatModeManager")) manager = nullptr;
    if (cfg.three && (now >= state.scan || state.lamp != lamp)) {
        state.scan = now + 100;
        state.nearby = Nearby(p, level, float(cfg.radius) * (state.nearby ? 1.125f : 1.f));
    }
    if (now >= state.threatScan || state.lamp != lamp) {
        state.threatScan = now + 50;
        state.incoming=ConfirmAttack(p,level,now);
    }
    const float requested = manager ? Read<float>(manager + 0x60) : 0.f;
    const float value = manager ? Read<float>(manager + 0x5c) : 0.f;
    bool opponent=PlayerEngaged(controller,p,level,requested,value,now);
    bool combat = Combat(value, requested, opponent, now, state.incoming);
    DWORD target = SelectColor(combat, state.nearby);
    DWORD current = Read<DWORD>(lamp + 0x48);
    const bool fresh = lamp != state.lamp;
    const bool changed = fresh || target != state.target;
    if (fresh) state.visible = target;
    if (changed) {
        state.from = lamp == state.lamp ? current : target;
        state.lamp = lamp;
        state.target = target;
        state.start = now;
    }
    // Complete both visual writes before any sound, texture work or file I/O.
    ApplyColor(lamp, Filter(state.from, target, now - state.start, cfg.duration));
    beam::Track(lamp);
    if (toggled) { PlaySwitchSound(true); Log(L"Hotkey on"); }
    if (changed && !fresh)
        Log(combat ? (state.incoming ? L"Red (confirmed incoming)" : L"Red (player engaged)")
                   : target == cfg.amber ? L"Amber" : L"Green");
    if (lamp[0x458] == 1) {
        if (auto event = FilterEvent(now - state.start))
            PlayHelmetEvent(event, cfg.gain, true);
    } else {
        state.visible = target;
    }
}

// The native AddFlashlight binding can run after PlayerTick. Finish the
// existing attachment before returning to the engine, without polling keys
// or calling Reconcile again from inside the script dispatch.
void NativeSwitch(BYTE* player, BYTE* hands, BYTE* level, bool on) {
    ManualPower(on);
    if (!on || disabled || state.hands!=hands || state.level!=level) return;
    __try {
        auto controller=Read<BYTE*>(player+0x478);
        if (controller && Read<BYTE*>(controller+0x478)==player &&
            IsType(controller,L"ShockPlayerController"))
            Update(controller,GetTickCount64(),true);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        beam::Forget();
        visorLamp.store(nullptr);
        state.lamp=nullptr;
        Log(L"Initial lamp update deferred to PlayerTick.");
    }
}

// Match only the first GetPlayerStatsManager().PlayerMovement context in
// ShockPlayerController.PlayerTick. EX_Context receives code after opcode 19.
bool VisorContext(BYTE* context, BYTE* frame, BYTE* code, void* result) {
    if (disabled || !code) return false;
    bool action = false;
    __try {
        if (*code == 0x1b && code[9] == 0x16 && Read<DWORD>(code + 10) == 0x1b00001c &&
            NameMatches(code + 1, L"GetPlayerStatsManager") && NameMatches(code + 14, L"PlayerMovement")) {
            auto f = Read<BYTE*>(frame + FrameNodeOffset);
            if (ObjectMatches(f, L"PlayerTick") &&
                ObjectMatches(Read<BYTE*>(f + OuterOffset), L"ShockPlayerController") &&
                context && IsType(context, L"ShockPlayerController"))
                Update(context, GetTickCount64());
        } else if (scriptAction && *code == 0x1b && code[9] == 0x16 &&
                   Read<DWORD>(code + 10) == 0x1b00000a && NameMatches(code + 1, L"GetHands")) {
            auto f = Read<BYTE*>(frame + FrameNodeOffset);
            if (f && ObjectMatches(Read<BYTE*>(f + OuterOffset), L"ShockPlayer") &&
                (ObjectMatches(f, L"RemoveFlashlight") || ObjectMatches(f, L"AddFlashlight"))) {
                suspended = ObjectMatches(f, L"RemoveFlashlight");
                state.audit = 0;
                state.lamp = nullptr;
            }
        } else if (*code == 0x2e && !scriptAction) {
            auto f = Read<BYTE*>(frame + FrameNodeOffset);
            action = ObjectMatches(f, L"execute") &&
                ObjectMatches(Read<BYTE*>(f + OuterOffset), L"ActionAddOrRemovePlayerFlashlight");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        beam::Forget();
        visorLamp.store(nullptr);
        disabled = true;
        Log(L"Visor updates disabled after an exception.");
    }
    if (!action) return false;
    // The scenario calls ShockPlayer.AddFlashlight (patched toggle) or RemoveFlashlight.
    // Keep the manual preference separate from the scenario's temporary override.
    scriptAction = true;
    __try {
        original(context, frame, result);
    } __finally {
        scriptAction = false;
    }
    return true;
}

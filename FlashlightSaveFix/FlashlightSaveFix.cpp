#include <windows.h>
#ifdef VISOR_MOD
#include <d3d11.h>
#include <compressapi.h>
#pragma comment(lib, "Cabinet.lib")
#include <cmath>
#endif
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace {
constexpr DWORD ContextSlotRva = 0x2078BF0;
constexpr DWORD ContextThunkRva = 0x3B219;
constexpr DWORD ContextBodyRva = 0xB0C690;
// Read from the live PlayerHands vtable at +0xC relative to the process image.
constexpr DWORD ProcessEventRva = 0x1500F;
constexpr DWORD NamesRva = 0x2070CD8;
constexpr DWORD EngineRva = 0x20730F0;
constexpr size_t EventSystemOffset = 0x1A8;
constexpr size_t ContextSize = 23;
constexpr size_t NameOffset = 0x28;
constexpr size_t ClassOffset = 0x30;
constexpr size_t OuterOffset = 0x1C;
constexpr size_t OwnerOffset = 0xB8;
constexpr size_t BaseOffset = 0xBC;
constexpr size_t LevelOffset = 0x110;
constexpr size_t ActorFlagsOffset = 0xD8;
constexpr DWORD NonRemovable = 0x20 | 0x100 | 0x400;  // bStatic, bNoDelete, bDeleteMe
constexpr size_t HandsOffset = 0x6CC;
constexpr size_t LightOffsets[] = {0x66C, 0x670};
constexpr size_t LightClassOffsets[] = {0x6A4, 0x6A8};
constexpr size_t FrameNodeOffset = 4;
constexpr size_t FrameCodeOffset = 12;

using Context = void (__thiscall *)(BYTE*, BYTE*, void*);
using ProcessEvent = void (__thiscall *)(BYTE*, BYTE*, void*, void*);
BYTE* game;
HMODULE plugin;
Context original;
volatile LONG initializing;

template<typename T>
T Read(const BYTE* address) {
    T value;
    std::memcpy(&value, address, sizeof value);
    return value;
}

#ifdef VISOR_MOD
wchar_t settingsPath[MAX_PATH]{}, logPath[MAX_PATH]{};

void StartLog(const wchar_t* ini, const wchar_t* destination) {
    logPath[0] = 0;
    if (!GetPrivateProfileIntW(L"Visor", L"Logging", 1, ini)) return;
    FILE* file = nullptr;
    if (_wfopen_s(&file, destination, L"w, ccs=UTF-8")) return;
    std::fclose(file);
    wcscpy_s(logPath, destination);
}

void InitPaths() {
    const DWORD n = GetModuleFileNameW(plugin, settingsPath, MAX_PATH);
    if (n < 4 || n >= MAX_PATH) {
        settingsPath[0] = 0;
        return;
    }
    wchar_t destination[MAX_PATH];
    wcscpy_s(destination, settingsPath);
    wcscpy_s(settingsPath+n-4, MAX_PATH-n+4, L".ini");
    wcscpy_s(destination+n-4, MAX_PATH-n+4, L".log");
    StartLog(settingsPath, destination);
}
#endif

void Log(const wchar_t* message, unsigned count = 0) {
#ifdef VISOR_MOD
    if (!logPath[0]) return;
    const auto path = logPath;
#else
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(plugin, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return;
    auto separator = std::wcsrchr(path, L'\\');
    if (!separator) return;
    wcscpy_s(separator + 1, MAX_PATH - (separator + 1 - path), L"FlashlightSaveFix.log");
#endif
    FILE* file = nullptr;
    if (!_wfopen_s(&file, path, L"a, ccs=UTF-8")) {
        std::fwprintf(file, L"%ls", message);
        if (count) std::fwprintf(file, L" %u", count);
        std::fwprintf(file, L"\n");
        std::fclose(file);
    }
}

bool NameMatches(const BYTE* fname, const wchar_t* expected) {
    const int index = Read<int>(fname);
    const int count = Read<int>(game + NamesRva + 4);
    const auto table = Read<BYTE**>(game + NamesRva);
    if (!table || index < 0 || index >= count || Read<int>(fname + 4) != 0) return false;
    const auto entry = table[index];
    return entry && !_wcsicmp(reinterpret_cast<const wchar_t*>(entry + 0x10), expected);
}

bool ObjectMatches(const BYTE* object, const wchar_t* expected) {
    return object && NameMatches(object + NameOffset, expected);
}

BYTE* FindMember(BYTE* object, const wchar_t* declaringClass, const wchar_t* member,
                 const wchar_t* memberType) {
    auto type = Read<BYTE*>(object + ClassOffset);
    for (int depth = 0; type && depth < 32; ++depth, type = Read<BYTE*>(type + 0x40)) {
        if (!ObjectMatches(type, declaringClass)) continue;
        auto field = Read<BYTE*>(type + 0x5C);
        for (int i = 0; field && i < 2048; ++i, field = Read<BYTE*>(field + 0x44)) {
            if (ObjectMatches(field, member) && Read<BYTE*>(field + OuterOffset) == type &&
                ObjectMatches(Read<BYTE*>(field + ClassOffset), memberType)) return field;
        }
        break;
    }
    return nullptr;
}

BYTE* FindRemoveFlashlight(BYTE* hands) {
    return FindMember(hands, L"Hands", L"RemoveFlashlight", L"Function");
}

bool StartHelmetEvent(HMODULE fmod, void* system, const char* path, float gain) {
    using FindEvent = int (WINAPI*)(void*, const char*, unsigned, void**);
    using StartEvent = int (WINAPI*)(void*);
    auto find = reinterpret_cast<FindEvent>(GetProcAddress(fmod, "FMOD_EventSystem_GetEvent"));
    auto start = reinterpret_cast<StartEvent>(GetProcAddress(fmod, "FMOD_Event_Start"));
    if (!find || !start) return false;
    void* event = nullptr;
    if (find(system, path, 0, &event) != 0 || !event) return false;
    if (gain < 1.f) {
        using GetVolume = int (WINAPI*)(void*, float*);
        using SetVolume = int (WINAPI*)(void*, float);
        auto get = reinterpret_cast<GetVolume>(GetProcAddress(fmod, "FMOD_Event_GetVolume"));
        auto set = reinterpret_cast<SetVolume>(GetProcAddress(fmod, "FMOD_Event_SetVolume"));
        float volume = 0;
        if (!get || !set || get(event, &volume) || set(event, volume * gain)) return false;
    }
    struct Vector { float x, y, z; };
    using GetListener = int (WINAPI*)(void*, int, Vector*, Vector*, Vector*, Vector*);
    using SetPosition = int (WINAPI*)(void*, const Vector*, const Vector*, const Vector*);
    const auto listener = reinterpret_cast<GetListener>(GetProcAddress(fmod, "FMOD_EventSystem_Get3DListenerAttributes"));
    const auto position = reinterpret_cast<SetPosition>(GetProcAddress(fmod, "FMOD_Event_Set3DAttributes"));
    Vector at{};
    if (listener && position && listener(system, 0, &at, nullptr, nullptr, nullptr) == 0)
        position(event, &at, nullptr, nullptr);
    return start(event) == 0;
}

constexpr const char* HeadlightOff = "PlayerAndNPC_SFX/Player/Helmet/PLYR_SFX_Headlight_Off";

#ifdef VISOR_MOD
#include "../VisorMod/FilterAudio.inl"
#endif

void PlayHelmetEvent(const char* path, float gain, bool colorChange=false) {
#ifndef VISOR_MOD
    (void)colorChange;
#endif
    __try {
        const auto fmod = GetModuleHandleW(L"fmod_event.dll");
        if (!fmod) return;
        const auto engine = Read<BYTE*>(game + EngineRva);
        if (!engine) return;
        const auto property = FindMember(engine, L"Engine", L"Audio", L"ObjectProperty");
        if (!property) return;
        const auto offset = Read<DWORD>(property + 0x74);
        if (offset >= 0x1000) return;
        const auto audio = Read<BYTE*>(engine + offset);
        if (!audio || !ObjectMatches(Read<BYTE*>(audio + ClassOffset), L"FMODAudioSubsystem")) return;
        const auto system = Read<void*>(audio + EventSystemOffset);
        if (!system) return;
#ifdef VISOR_MOD
        if (colorChange) {
            if (!StartColorSound(fmod,system,filterAudio,gain)) Log(L"Color change sound failed.");
            return;
        }
#endif
        if (!StartHelmetEvent(fmod, system, path, gain)) Log(L"FMOD helmet event failed.");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log(L"Could not play the flashlight switch sound.");
    }
}

void PlaySwitchSound(bool enabled) {
    PlayHelmetEvent(enabled ? "PlayerAndNPC_SFX/Player/Helmet/PLYR_SFX_Headlight_On"
                            : HeadlightOff, 1.f);
}

struct Light {
    BYTE* actor = nullptr;
    size_t field = 0;
};

Light FindAttachedLight(BYTE* player, BYTE* hands, BYTE* level, BYTE* skip = nullptr) {
    const auto actors = Read<BYTE**>(level + 0x44);
    const int count = Read<int>(level + 0x48);
    if (!actors || count < 0 || count > 200000) return {};
    for (int i = 0; i < count; ++i) {
        auto actor = actors[i];
        if (!actor || actor == skip || (Read<DWORD>(actor + ActorFlagsOffset) & NonRemovable)) continue;
        const auto type = Read<BYTE*>(actor + ClassOffset);
        for (size_t j = 0; type && j < ARRAYSIZE(LightOffsets); ++j) {
            if (type != Read<BYTE*>(hands + LightClassOffsets[j]) ||
                Read<BYTE*>(actor + BaseOffset) != hands || Read<BYTE*>(actor + LevelOffset) != level) continue;
            const auto owner = Read<BYTE*>(actor + OwnerOffset);
            if (!owner || owner == player || owner == hands) return {actor, LightOffsets[j]};
        }
    }
    return {};
}

unsigned RemoveLights(BYTE* player, BYTE* hands, BYTE* level, BYTE* function, ProcessEvent remove) {
    // Let the game detach and destroy the referenced lights, then pass each
    // orphan through the same removal code by restoring its missing reference.
    DWORD parameters = 0;
    remove(hands, function, &parameters, nullptr);
    unsigned repaired = 0;
    auto light = FindAttachedLight(player, hands, level);
    while (light.actor && repaired < 1024) {
        *reinterpret_cast<BYTE**>(hands + light.field) = light.actor;
        remove(hands, function, &parameters, nullptr);
        const auto next = FindAttachedLight(player, hands, level);
        if (next.actor == light.actor) {
            Log(L"Stopped flashlight cleanup after the engine retained an attachment.");
            break;
        }
        ++repaired;
        light = next;
    }
    return repaired;
}

bool GetFlashlightContext(BYTE* player, BYTE* frame, BYTE* code, BYTE*& hands, BYTE*& level) {
    __try {
        // GetHands(), the context's 10-byte void invocation, then Add or RemoveFlashlight().
        if (!code || code[0] != 0x1B || code[9] != 0x16 ||
            Read<DWORD>(code + 10) != 0x1B00000A || code[22] != 0x16) return false;
        auto caller = Read<BYTE*>(frame + FrameNodeOffset);
        if (!ObjectMatches(caller, L"AddFlashlight") ||
            !ObjectMatches(Read<BYTE*>(caller + OuterOffset), L"ShockPlayer") ||
            !NameMatches(code + 1, L"GetHands") ||
            !(NameMatches(code + 14, L"AddFlashlight") || NameMatches(code + 14, L"RemoveFlashlight"))) return false;
        hands = Read<BYTE*>(player + HandsOffset);
        level = Read<BYTE*>(player + LevelOffset);
        return hands && level && Read<BYTE*>(hands + OwnerOffset) == player &&
               Read<BYTE*>(hands + LevelOffset) == level;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool HandleFlashlightContext(BYTE* player, BYTE* hands, BYTE* level) {
    bool started = false;
    __try {
        auto function = FindRemoveFlashlight(hands);
        auto dispatch = Read<BYTE*>(Read<BYTE*>(hands) + 0xC);
        if (!function || dispatch != game + ProcessEventRva) return false;
        auto remove = reinterpret_cast<ProcessEvent>(dispatch);
        started = true;
        const auto repaired = RemoveLights(player, hands, level, function, remove);
        if (repaired) Log(L"Removed untracked attached flashlight actors:", repaired);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (started) Log(L"Game stopped flashlight cleanup.");
    }
    return started;
}

bool IsOn(BYTE* player, BYTE* hands, BYTE* level) {
    __try {
        return FindAttachedLight(player, hands, level).actor != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

#ifdef VISOR_MOD
#include "../VisorMod/Visor.inl"
#endif

void __fastcall Hook(BYTE* context, void*, BYTE* frame, void* result) {
    auto code = Read<BYTE*>(frame + FrameCodeOffset);
#ifdef VISOR_MOD
    if (VisorContext(context, frame, code, result)) return;
#endif
    BYTE* hands = nullptr;
    BYTE* level = nullptr;
    if (!GetFlashlightContext(context, frame, code, hands, level)) {
        original(context, frame, result);
        return;
    }
    const bool wasOn = IsOn(context, hands, level);
#ifdef VISOR_MOD
    if (scriptAction && (!power || wasOn)) {
        *reinterpret_cast<BYTE**>(frame + FrameCodeOffset) = code + ContextSize;
        return;
    }
#endif
    if (wasOn && HandleFlashlightContext(context, hands, level)) {
        *reinterpret_cast<BYTE**>(frame + FrameCodeOffset) = code + ContextSize;
    } else {
        original(context, frame, result);
    }
    const bool isOn = IsOn(context, hands, level);
#ifdef VISOR_MOD
    if (scriptAction) return;
    if (wasOn != isOn) {
        NativeSwitch(context, hands, level, isOn);
        Log(isOn ? L"Native on" : L"Native off");
    }
#endif
    if (wasOn != isOn) PlaySwitchSound(isOn);
}

bool InstallOnRegisteredHandler() {
    auto slot = reinterpret_cast<void* volatile*>(game + ContextSlotRva);
    auto target = *slot;
    if ((target != game + ContextThunkRva && target != game + ContextBodyRva) ||
        Read<DWORD>(game + ContextSlotRva + 4) != 0) return false;
    original = reinterpret_cast<Context>(target);
    return InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(&Hook), target) == target;
}

DWORD WINAPI WaitForRegistration(void*) {
    const auto start = GetTickCount64();
    do {
        if (InstallOnRegisteredHandler()) {
            Log(L"Installed flashlight save repair and switch sounds.");
            return 0;
        }
        Sleep(10);
    } while (GetTickCount64() - start < 30000);
    Log(L"Timed out waiting for the engine context handler.");
    return 0;
}
}

extern "C" __declspec(dllexport) void __cdecl InitializeASI() {
    if (InterlockedExchange(&initializing, 1) != 0) return;
#ifdef VISOR_MOD
    InitPaths();
#endif
    game = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(game);
    const auto pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(game + dos->e_lfanew);
    constexpr BYTE prologue[] = {0x55,0x8B,0xEC,0x6A,0xFF,0x68};
    constexpr BYTE processEventThunk[] = {0xE9,0xBC,0x84,0x38,0x00};
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.TimeDateStamp != 0x6B1C6936 ||
        pe->OptionalHeader.SizeOfImage != 0x2663000 ||
        std::memcmp(game + ContextBodyRva, prologue, sizeof prologue) != 0 ||
        std::memcmp(game + ProcessEventRva, processEventThunk, sizeof processEventThunk) != 0) {
        Log(L"Unsupported game build.");
        return;
    }
#ifdef VISOR_MOD
    if (GetModuleHandleW(L"VisorMod.asi") || GetModuleHandleW(L"FlashlightSaveFix.asi")) {
        Log(L"Remove VisorMod.asi and FlashlightSaveFix.asi before using this version.");
        return;
    }
    LoadSettings();
#endif
    if (InstallOnRegisteredHandler()) {
        Log(L"Installed flashlight save repair and switch sounds.");
        return;
    }
    HANDLE worker = CreateThread(nullptr, 0, WaitForRegistration, nullptr, 0, nullptr);
    if (worker) CloseHandle(worker);
    else Log(L"Could not start the context registration check.");
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        plugin = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}

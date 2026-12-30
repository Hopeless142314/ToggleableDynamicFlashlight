// Legacy x86 light eligibility test, used by both light list builders.
// Only the player's tracked lamp may illuminate meshes on other channels.
using LightFilter = int (__cdecl *)(BYTE*, float*, BYTE*, BYTE*);
LightFilter stockFilter;
std::atomic<BYTE*> visorLamp{nullptr};

__declspec(noinline) int FilterSpecialMesh(BYTE* actor, float* bounds, BYTE* source, BYTE* render) {
    // The test reads receiver offsets 0x98, 0xd4 and 0x2fc, and compares
    // identity for base-only lights. Never substitute those or touch the actor.
    if (!Read<BYTE*>(actor + 0xa8) || (source[0x90] & 0x10) ||
        Read<DWORD>(source + 0xd4) != 0 || !ObjectMatches(Read<BYTE*>(source + ClassOffset), L"FlashlightTwo"))
        return stockFilter(actor, bounds, source, render);
    alignas(16) BYTE receiver[0x300];
    std::memcpy(receiver, actor, sizeof receiver);
    std::memset(receiver + 0xd4, 0, sizeof(DWORD));
    return stockFilter(receiver, bounds, source, render);
}

int __cdecl FilterLight(BYTE* actor, float* bounds, BYTE* source, BYTE* render) {
    if (source == visorLamp.load(std::memory_order_relaxed) && source && Read<DWORD>(actor + 0xd4))
        return FilterSpecialMesh(actor, bounds, source, render);
    return stockFilter(actor, bounds, source, render);
}

bool InstallLightFilter() {
    // Both cdecl calls are in .text. Validate before changing either.
    BYTE* first = game + 0x743dcc;
    BYTE* second = game + 0x74405f;
    constexpr BYTE callA[] = {0xe8,0x8f,0xf8,0xff,0xff,0x8b,0x55,0x08,0x83,0xc4,0x10};
    constexpr BYTE callB[] = {0xe8,0xfc,0xf5,0xff,0xff,0x83,0xc4,0x10};
    constexpr BYTE check[] = {0x8b,0x86,0xd4,0,0,0,0x3b,0x87,0xd4,0,0,0,0x0f,0x85};
    if (memcmp(first, callA, sizeof callA) || memcmp(second, callB, sizeof callB) ||
        memcmp(game + 0x74366f, check, sizeof check) || game[0x743660] != 0x55) return false;
    stockFilter = reinterpret_cast<LightFilter>(game + 0x743660);
    auto redirect = [](BYTE* call) {
        DWORD displacement = reinterpret_cast<DWORD>(&FilterLight) - reinterpret_cast<DWORD>(call + 5);
        std::memcpy(call + 1, &displacement, sizeof displacement);
    };
    DWORD previous, unused;
    SIZE_T length = second + 5 - first;
    if (!VirtualProtect(first, length, PAGE_EXECUTE_READWRITE, &previous)) return false;
    redirect(first);
    redirect(second);
    FlushInstructionCache(GetCurrentProcess(), first, length);
    VirtualProtect(first, length, previous, &unused);
    return true;
}

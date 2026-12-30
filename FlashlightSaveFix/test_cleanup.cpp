#include "FlashlightSaveFix.cpp"
#include <cassert>

namespace {
template<typename T>
void Store(BYTE* address, T value) {
    std::memcpy(address, &value, sizeof value);
}

void __fastcall EngineRemove(BYTE* hands, void*, BYTE*, void*, void*) {
    for (const auto offset : LightOffsets) {
        auto field = reinterpret_cast<BYTE**>(hands + offset);
        if (*field) {
            Store(*field + ActorFlagsOffset, DWORD{0x400});
            *field = nullptr;
        }
    }
}

void __fastcall EngineAdd(BYTE* player, void*, BYTE* frame, void*) {
    auto level = Read<BYTE*>(player + LevelOffset);
    auto hands = Read<BYTE*>(player + HandsOffset);
    auto light = *Read<BYTE**>(level + 0x44);
    Store(light + ActorFlagsOffset, DWORD(0));
    Store(hands + LightOffsets[1], light);
    Store(frame + FrameCodeOffset, Read<BYTE*>(frame + FrameCodeOffset) + ContextSize);
}

void TestContextDispatch() {
    game = static_cast<BYTE*>(VirtualAlloc(nullptr, NamesRva + 12, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    assert(game);
    auto thunk = game + ProcessEventRva;
    *thunk = 0xE9;
    Store(thunk + 1, reinterpret_cast<ULONG_PTR>(&EngineRemove) - reinterpret_cast<ULONG_PTR>(thunk + 5));
    DWORD oldProtection;
    assert(VirtualProtect(thunk, 5, PAGE_EXECUTE_READ, &oldProtection));
    FlushInstructionCache(GetCurrentProcess(), thunk, 5);

    struct NameEntry { BYTE header[16]; wchar_t text[32]; };
    NameEntry names[] = {
        {{}, L"AddFlashlight"}, {{}, L"ShockPlayer"}, {{}, L"GetHands"},
        {{}, L"Hands"}, {{}, L"RemoveFlashlight"}, {{}, L"Function"},
    };
    BYTE* entries[ARRAYSIZE(names)]{};
    for (size_t i = 0; i < ARRAYSIZE(names); ++i) entries[i] = reinterpret_cast<BYTE*>(&names[i]);
    Store(game + NamesRva, &entries[0]);
    Store(game + NamesRva + 4, static_cast<int>(ARRAYSIZE(names)));

    BYTE player[0x710]{}, hands[0x710]{}, level[0x120]{}, light[0x120]{};
    BYTE flashClass[0x80]{}, handsClass[0x80]{}, playerClass[0x80]{}, functionClass[0x80]{};
    BYTE remove[0x80]{}, caller[0x80]{}, frame[16]{};
    BYTE* actors[] = {light};
    BYTE* methods[4] = {nullptr, nullptr, nullptr, thunk};
    Store(hands, &methods[0]);
    Store(player + HandsOffset, &hands[0]);
    Store(player + LevelOffset, &level[0]);
    Store(hands + OwnerOffset, &player[0]);
    Store(hands + LevelOffset, &level[0]);
    Store(hands + ClassOffset, &handsClass[0]);
    Store(hands + LightClassOffsets[1], &flashClass[0]);
    Store(handsClass + NameOffset, 3);
    Store(handsClass + 0x5C, &remove[0]);
    Store(remove + NameOffset, 4);
    Store(remove + OuterOffset, &handsClass[0]);
    Store(remove + ClassOffset, &functionClass[0]);
    Store(functionClass + NameOffset, 5);
    Store(caller + OuterOffset, &playerClass[0]);
    Store(playerClass + NameOffset, 1);
    Store(frame + FrameNodeOffset, &caller[0]);
    Store(level + 0x44, &actors[0]);
    Store(level + 0x48, 1);
    Store(light + BaseOffset, &hands[0]);
    Store(light + LevelOffset, &level[0]);
    Store(light + ClassOffset, &flashClass[0]);

    BYTE code[ContextSize] = {0x1B, 2,0,0,0,0,0,0,0, 0x16, 0x0A,0,0,
                              0x1B, 0,0,0,0,0,0,0,0, 0x16};
    Store(frame + FrameCodeOffset, &code[0]);
    Hook(player, nullptr, frame, nullptr);
    assert(Read<DWORD>(light + ActorFlagsOffset) == 0x400);
    assert(Read<BYTE*>(frame + FrameCodeOffset) == code + ContextSize);
    assert(!Read<BYTE*>(hands + LightOffsets[1]));
    original = reinterpret_cast<Context>(&EngineAdd);
    for (int i = 0; i < 4; ++i) {
        Store(frame + FrameCodeOffset, &code[0]);
        Hook(player, nullptr, frame, nullptr);
        assert(Read<BYTE*>(frame + FrameCodeOffset) == code + ContextSize);
        assert(IsOn(player, hands, level) == (i % 2 == 0));
#ifdef VISOR_MOD
        assert(power == (i % 2 == 0));
#endif
    }
    original = nullptr;
    puts("Repeated stock AddFlashlight on/off cycles passed.");
    VirtualFree(game, 0, MEM_RELEASE);
    puts("A loaded orphan was removed through the complete AddFlashlight context hook.");
}
}

int main() {
    BYTE player[0x710]{}, hands[0x710]{}, level[0x120]{}, otherHands[0x120]{};
    BYTE tracked[0x120]{}, orphan[0x120]{}, secondOrphan[0x120]{}, otherLight[0x120]{}, decor[0x120]{};
    BYTE lightClassOne[0x34]{}, lightClassTwo[0x34]{}, otherClass[0x34]{};
    BYTE* actors[] = {tracked, orphan, secondOrphan, otherLight, decor};
    Store(level + 0x44, &actors[0]);
    Store(level + 0x48, static_cast<int>(ARRAYSIZE(actors)));
    Store(hands + LightClassOffsets[0], &lightClassOne[0]);
    Store(hands + LightClassOffsets[1], &lightClassTwo[0]);
    Store(hands + LightOffsets[1], &tracked[0]);
    for (auto actor : actors) {
        Store(actor + BaseOffset, &hands[0]);
        Store(actor + LevelOffset, &level[0]);
        Store(actor + ClassOffset, &lightClassTwo[0]);
    }
    Store(secondOrphan + ClassOffset, &lightClassOne[0]);
    Store(orphan + OwnerOffset, &player[0]);
    Store(otherLight + BaseOffset, &otherHands[0]);
    Store(decor + ClassOffset, &otherClass[0]);

    assert(FindAttachedLight(player, hands, level).actor == tracked);
    const auto remove = reinterpret_cast<ProcessEvent>(&EngineRemove);
    assert(RemoveLights(player, hands, level, nullptr, remove) == 2);
    assert(Read<DWORD>(tracked + ActorFlagsOffset) == 0x400);
    assert(Read<DWORD>(orphan + ActorFlagsOffset) == 0x400);
    assert(Read<DWORD>(secondOrphan + ActorFlagsOffset) == 0x400);
    assert(Read<DWORD>(otherLight + ActorFlagsOffset) == 0);
    assert(Read<DWORD>(decor + ActorFlagsOffset) == 0);
    assert(!Read<BYTE*>(hands + LightOffsets[0]) && !Read<BYTE*>(hands + LightOffsets[1]));
    assert(!FindAttachedLight(player, hands, level).actor);

    // Loaded save with lights still attached and both hands references empty.
    Store(orphan + ActorFlagsOffset, DWORD{0});
    assert(RemoveLights(player, hands, level, nullptr, remove) == 1);
    assert(!FindAttachedLight(player, hands, level).actor);
    puts("Tracked, untracked, duplicate and unrelated actor cases passed.");
    TestContextDispatch();
    return 0;
}

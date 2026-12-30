#include <string>
#include <initializer_list>
#include <atomic>
#define VISOR_MOD
#define main cleanup_tests
#include "../FlashlightSaveFix/test_cleanup.cpp"
#undef main

int __cdecl FakeFilter(BYTE* actor, float*, BYTE* source, BYTE*) {
    return Read<DWORD>(actor+0xd4) == Read<DWORD>(source+0xd4) &&
           Read<BYTE*>(actor+0x98) != source && actor[0x2fc] == 0;
}

void TestLighting(BYTE* lamp) {
    BYTE door[0x300]{}, other[0x300]{};
    Store(door+0xa8, DWORD(1));
    Store(door+0xd4, DWORD(8));
    stockFilter = FakeFilter;
    assert(visorLamp.load() == lamp);
    assert(FilterLight(door, nullptr, lamp, nullptr));
    assert(Read<DWORD>(door+0xd4) == 8);
    assert(!FilterLight(door, nullptr, other, nullptr));
    Store(other+0xd4, DWORD(8));
    assert(FilterLight(door, nullptr, other, nullptr));
    Store(door+0x98, lamp);
    assert(!FilterLight(door, nullptr, lamp, nullptr));
    Store(door+0x98, DWORD(0));
    lamp[0x90] = 0x10;
    assert(!FilterLight(door, nullptr, lamp, nullptr));
    lamp[0x90] = 0;
    Store(door+0xa8, DWORD(0));
    assert(!FilterLight(door, nullptr, lamp, nullptr));
    assert(!InstallLightFilter());
    // Recorded Legacy byte sequences, verified against the loaded game.
    BYTE a[] = {0xe8,0x8f,0xf8,0xff,0xff,0x8b,0x55,8,0x83,0xc4,0x10};
    BYTE b[] = {0xe8,0xfc,0xf5,0xff,0xff,0x83,0xc4,0x10};
    BYTE check[] = {0x8b,0x86,0xd4,0,0,0,0x3b,0x87,0xd4,0,0,0,0x0f,0x85};
    memcpy(game+0x743dcc, a, sizeof a);
    memcpy(game+0x74405f, b, sizeof b);
    memcpy(game+0x74366f, check, sizeof check);
    game[0x743660] = 0x55;
    assert(InstallLightFilter());
    assert(reinterpret_cast<BYTE*>(stockFilter) == game+0x743660);
    auto verify = [](BYTE* call) {
        assert(call[0] == 0xe8);
        assert(reinterpret_cast<DWORD>(call+5) + Read<DWORD>(call+1) == reinterpret_cast<DWORD>(&FilterLight));
    };
    verify(game+0x743dcc);
    verify(game+0x74405f);
    assert(!InstallLightFilter());
    puts("Special mesh channel isolation and unsupported build fallback passed.");
}

void TestTick() {
    game = static_cast<BYTE*>(VirtualAlloc(nullptr, NamesRva + 12, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    assert(game);
    struct Entry { BYTE header[16]; wchar_t text[32]; };
    Entry names[] = {
        {{}, L"PlayerTick"}, {{}, L"ShockPlayerController"}, {{}, L"GetPlayerStatsManager"},
        {{}, L"PlayerMovement"}, {{}, L"ShockPlayer"}, {{}, L"FlashlightTwo"},
        {{}, L"CombatModeManager"}, {{}, L"Gatherer"},
        {{}, L"ShockAI"}, {{}, L"SecurityElement"}, {{}, L"TurretCommanderAction"},
        {{}, L"EcologyFighterCommanderAction"}, {{}, L"BotBaseAction"}, {{}, L"Protector"},
        {{}, L"Controller"}, {{}, L"ByteProperty"}, {{}, L"ArrayProperty"},
        {{}, L"ObjectProperty"}, {{}, L"VisiblePawns"}, {{}, L"CurrentAttackTargetGoal"},
        {{}, L"CurrentAttackGoal"}, {{}, L"CurrentSubGoal"}, {{}, L"BotAttackTargetGoal"},
        {{}, L"bFire"}, {{}, L"bHoldingFireAbility"}
    };
    BYTE* entries[ARRAYSIZE(names)]{};
    BYTE types[ARRAYSIZE(names)][0x80]{};
    for (int i = 0; i < int(ARRAYSIZE(names)); ++i) {
        entries[i] = reinterpret_cast<BYTE*>(&names[i]);
        Store(types[i]+NameOffset, i);
    }
    Store(game+NamesRva, &entries[0]);
    Store(game+NamesRva+4, int(ARRAYSIZE(names)));
    BYTE code[24] = {0x1b,2,0,0,0,0,0,0,0,0x16,0x1c,0,0,0x1b,3};
    BYTE frame[16]{}, pc[0xb00]{}, p[0x1200]{}, hands[0x710]{}, level[0x100]{};
    BYTE lamp[0x4b4]{}, sister[0x600]{}, manager[0x80]{};
    BYTE* actors[] = {lamp, sister};
    Store(frame+4, types[0]);
    Store(types[0]+OuterOffset, types[1]);
    Store(pc+ClassOffset, types[1]);
    Store(pc+0x478, p);
    Store(pc+0x668, p);
    Store(p+ClassOffset, types[4]);
    Store(p+0x478, pc);
    Store(p+0x5dc, 100.f);
    Store(p+LevelOffset, level);
    Store(p+HandsOffset, hands);
    Store(p+0x11c8, manager);
    Store(manager+ClassOffset, types[6]);
    Store(hands+OwnerOffset, p);
    Store(hands+LevelOffset, level);
    Store(hands+0x6a8, types[5]);
    Store(level+0x44, &actors[0]);
    Store(level+0x48, 2);
    Store(lamp+ClassOffset, types[5]);
    Store(lamp+BaseOffset, hands);
    Store(lamp+LevelOffset, level);
    lamp[0x458] = 9;
    Store(lamp+0x48, DWORD(0x80f4efca)); // Stock FlashlightTwo color
    Store(lamp+0x490, DWORD(0x12345678));
    Store(sister+ClassOffset, types[7]);
    Store(sister+0x5dc, 50.f);
    cfg = {};
    cfg.sound = false;
    cfg.duration = 0;
    cfg.releaseMs = 0;
    BYTE enemy[0xb00]{}, second[0x1b00]{};
    BYTE info[0x800]{}, ai[0x500]{}, turret[0x500]{}, goal[0x80]{}, action[0x140]{};
    BYTE properties[8][0x80]{}, attackGoal[0x80]{};
    int used=0;
    auto property=[&](int owner,int kind,int name,DWORD offset) {
        auto field=properties[used++];
        Store(field+NameOffset,name);
        Store(field+OuterOffset,types[owner]);
        Store(field+ClassOffset,types[kind]);
        Store(field+0x74,offset);
        Store(field+0x44,Read<BYTE*>(types[owner]+0x5c));
        Store(types[owner]+0x5c,field);
    };
    Store(types[1]+0x40,types[14]);
    property(14,15,23,0x510);
    property(14,15,24,0x511);
    for(int owner : {10,11,12}) {
        property(owner,16,18,0x100);
        property(owner,17,owner==10 ? 20 : owner==11 ? 19 : 21,0x110);
    }
    Store(attackGoal+ClassOffset,types[22]);
    Store(action+0x110,attackGoal);
    BYTE* visible[]={p};
    Store(action+0x100,&visible[0]);
    Store(action+0x104,1);
    Store(action+0x108,1);
    Store(p+0x10c, info);
    Store(info+0x788, turret);
    Store(turret+0x4a8, ai);
    Store(turret+0x478, second);
    Store(second+0x478, turret);
    Store(ai+0x478, enemy);
    Store(enemy+0x478, ai);
    Store(enemy+ClassOffset, types[8]);
    Store(types[9]+0x40, types[8]);
    Store(second+ClassOffset, types[9]);
    Store(enemy+LevelOffset, level);
    Store(enemy+0x5dc, 25.f);
    Store(p+0x8a8, second);
    BYTE* attackers[] = {nullptr, enemy, second};
    Store(p+0x7e8, &attackers[0]);
    Store(p+0x7ec, 3);
    Store(second+LevelOffset, level);
    Store(second+0x5dc, 250.f);
    Store(second+0x1ec, 1389.f);
    Store(second+0x1954, DWORD(6));
    Store(second+0xa30, goal);
    Store(goal+0x64, action);
    Store(action+ClassOffset, types[10]);
    Store(action+0xfc, p);
    assert(!EnemyCandidate(second, p, level) && !IncomingActor(p, level));
    Store(second+0x1954, DWORD(0));
    assert(IncomingActor(p,level)==second);
    visible[0]=enemy;
    assert(!IncomingActor(p,level)); // Turret knows a target but cannot see it.
    visible[0]=p;
    Store(action+0xfc, enemy);
    assert(!IncomingActor(p, level));
    Store(second+0xa30, DWORD(0));
    Store(second+0x1954, DWORD(6));
    Store(enemy+0xa30, goal);
    Store(action+ClassOffset, types[12]);
    Store(action+0x94, p);
    assert(IncomingActor(p, level));
    Store(attackGoal+ClassOffset,types[13]);
    assert(!IncomingActor(p,level)); // Non-attack bot subgoal.
    Store(attackGoal+ClassOffset,types[22]);
    Store(action+ClassOffset, types[11]);
    Store(action+0xfc, p);
    Store(enemy+ActorFlagsOffset, DWORD(0x40));
    assert(!IncomingActor(p, level));
    Store(enemy+ActorFlagsOffset, DWORD(0));
    Store(types[13]+0x40, types[8]);
    Store(enemy+ClassOffset, types[13]);
    Store(action+0xfc, second);
    assert(!PlayerOpponent(enemy,p,level) && !IncomingActor(p,level));
    state = {};
    assert(Combat(1.f,1.f,false,1000,true));
    assert(!Combat(.9f,1.f,PlayerOpponent(enemy,p,level),1500,IncomingActor(p,level)));
    Store(action+0xfc, p);
    assert(IncomingActor(p,level));
    Store(enemy+ClassOffset, types[8]);
    assert(PlayerOpponent(enemy,p,level));
    puts("Neutral Protector under crosshair, third-party combat and retaliation passed.");
    Store(action+0xfc, DWORD(0));
    Store(sister+0x1ec, 519.f);
    assert(!Nearby(p, level, float(cfg.radius)));
    Store(sister+0x1ec, 91.2f);
    Store(sister+0x1f4, -35.f);
    assert(Nearby(p, level, float(cfg.radius)));
    power = true;
    VisorContext(pc, frame, code, nullptr);
    assert(!disabled && state.hands == hands);
    state.ready = 0;
    VisorContext(pc, frame, code, nullptr);
    assert(Read<DWORD>(lamp+0x48) == cfg.green);
    assert(lamp[0x458] == 1 && Read<DWORD>(lamp+0x428) == 1);
    Store(sister+0x1ec, 130.f);
    Store(sister+0x1f4, 0.f);
    state.scan = 0;
    VisorContext(pc, frame, code, nullptr);
    assert(Read<DWORD>(lamp+0x428) == 1);
    assert(state.nearby);
    Store(manager+0x5c, 1.f);
    Store(manager+0x60, 1.f);
    VisorContext(pc, frame, code, nullptr);
    assert(Read<DWORD>(lamp+0x48) == cfg.green); // Swing with stale attacker history.
    Store(pc+0xa9c,enemy);
    for(int i=0;i<5;i++) {
        Store(pc+0xa9c,i%2 ? nullptr : static_cast<BYTE*>(enemy));
        VisorContext(pc,frame,code,nullptr);
        assert(!state.combat); // An active manager and aim changes alone are not attacks.
    }
    Store(manager+0x5c, 0.f);
    Store(manager+0x60, 0.f);
    Store(action+0xfc, p);
    Store(action+0x104,0);
    assert(!IncomingActor(p,level)); // Unseen fighter.
    Store(p+0x8a8,enemy);
    assert(!ConfirmAttack(p,level,1000)); // Old LastDamager alone is insufficient.
    Store(p+0x5dc,90.f);
    assert(ConfirmAttack(p,level,1050)); // Real hit before vision updates.
    assert(!ConfirmAttack(p,level,1100));
    Store(action+0xfc,second);
    Store(p+0x5dc,85.f);
    assert(!ConfirmAttack(p,level,1150)); // Unrelated damage.
    Store(action+0xfc,p);
    Store(action+0x104,1);
    Store(action+0x110,DWORD(0));
    assert(!IncomingActor(p,level)); // Visible but only investigating.
    Store(action+0x110,attackGoal);
    state.threatScan=0;
    VisorContext(pc,frame,code,nullptr);
    assert(!state.combat); // One brief action sample.
    visible[0]=enemy;
    state.threatScan=0;
    VisorContext(pc,frame,code,nullptr);
    assert(!state.combat);
    visible[0]=p;
    state.threatScan=0;
    VisorContext(pc,frame,code,nullptr);
    assert(!state.combat);
    puts("Aim flicker, invisible targets, investigation and single-sample AI intent rejected.");
    state.threatScan = 0;
    VisorContext(pc, frame, code, nullptr);
    assert(Read<DWORD>(lamp+0x48) == cfg.red);
    assert(Read<DWORD>(lamp+0x428) == 2);
    Store(action+0xfc, DWORD(0));
    Store(pc+0xa9c, enemy);
    Store(manager+0x60, 1.f);
    state.threatScan = 0;
    VisorContext(pc, frame, code, nullptr);
    assert(!state.incoming && !state.combat);
    pc[0x510]=1;
    VisorContext(pc,frame,code,nullptr);
    pc[0x510]=0;
    assert(state.combat && state.signals.engaged==enemy);
    Store(sister+0x1ec, 192.f);
    state.scan = 0;
    VisorContext(pc, frame, code, nullptr);
    assert(!state.nearby);
    Store(sister+0x1ec, 171.f);
    state.scan = 0;
    VisorContext(pc, frame, code, nullptr);
    assert(!state.nearby);
    Store(sister+0x1ec, 100.f);
    Store(enemy+0x5dc, 0.f);
    Store(action+0xfc, p);
    assert(!IncomingActor(p, level));
    puts("Incoming attacks, hidden/dead enemies, hacked turret and stale history passed.");
    Store(sister+ActorFlagsOffset, DWORD(0x40));
    state.scan = 0;
    VisorContext(pc, frame, code, nullptr);
    assert(Read<DWORD>(lamp+0x48) == cfg.amber);
    assert(Read<DWORD>(lamp+0x428) == 5);
    assert(Read<DWORD>(lamp+0x490) == 0x12345678);
    TestLighting(lamp);
    state = {};
    lamp[0x458] = 9;
    Store(lamp+0x48, cfg.red);
    VisorContext(pc, frame, code, nullptr);
    assert(state.ready > GetTickCount64() && Read<DWORD>(lamp+0x48) == cfg.amber);
    assert(lamp[0x458] == 1 && Read<DWORD>(lamp+0x428) == 6);
    lamp[0x458] = 0;
    ApplyColor(lamp, cfg.red);
    assert(!lamp[0x458] && Read<DWORD>(lamp+0x428) == 6);
    assert(Read<DWORD>(lamp+0x48) == cfg.amber);
    puts("Texture loop override, revision updates, projector and disabled lamp passed.");
    // A native T press after PlayerTick must finish before the next tick.
    cfg.duration=175;
    Store(lamp+0x24c,-20.f);
    Store(hands+0x688,-20.f);
    Store(lamp+0x250,-1);
    Store(action+0xfc,DWORD(0));
    Store(enemy+0x5dc,25.f);
    Store(manager+0x60,0.f);
    for (DWORD expected : {cfg.amber,cfg.green,cfg.red}) {
        NativeSwitch(p,hands,level,false);
        Store(sister+ActorFlagsOffset,DWORD(expected==cfg.amber ? 0x40 : 0));
        pc[0x511]=expected==cfg.red;
        Store(manager+0x60, expected==cfg.red ? 1.f : 0.f);
        Store(lamp+0x48,DWORD(0x80f4efca));
        lamp[0x458]=9;
        Store(lamp+0x1f4,0.f);
        NativeSwitch(p,hands,level,true);
        assert(state.lamp==lamp && state.visible==expected);
        assert(lamp[0x458]==1 && Read<DWORD>(lamp+0x48)==expected);
        assert(Read<float>(lamp+0x1f4)==-20.f);
        assert(!FilterEvent(175));
    }
    puts("Native activation before next tick, three colors and rounded angle passed.");
    state.signals={};
    pc[0x511]=0;
    Store(enemy+0x8a8,p);
    assert(!PlayerEngaged(pc,p,level,1.f,1.f,2000));
    Store(enemy+0x5dc,18.f);
    Store(enemy+0x8a8,second);
    assert(!PlayerEngaged(pc,p,level,1.f,1.f,2100));
    Store(enemy+0x5dc,15.f);
    Store(enemy+0x8a8,p);
    assert(PlayerEngaged(pc,p,level,1.f,1.f,2200));
    assert(PlayerEngaged(pc,p,level,0.f,.8f,3000));
    Store(pc+0xa9c,DWORD(0));
    assert(!PlayerEngaged(pc,p,level,1.f,1.f,3100));
    Store(pc+0xa9c,enemy);
    assert(!PlayerEngaged(pc,p,level,1.f,1.f,3200));
    puts("Recent damage attribution, third-party damage and re-aim after combat passed.");
    VirtualFree(game, 0, MEM_RELEASE);
    puts("PlayerTick context, hidden Gatherer and lamp color writes passed.");
}

void TestFilterSound() {
    cfg = {};
    state = {};
    assert(!cfg.sound && cfg.radius == 170);
    cfg.sound = true;
    state.target = cfg.amber;
    assert(!FilterEvent(175));
    state.target = cfg.red;
    assert(!FilterEvent(87));
    state.target = cfg.amber;
    assert(!FilterEvent(88));
    DWORD sequence[] = {cfg.green, cfg.red, cfg.green, cfg.amber, cfg.red, cfg.amber};
    for (auto color : sequence) {
        state.target = color;
        assert(!FilterEvent(87));
        assert(FilterEvent(88) == HeadlightOff);
        assert(!FilterEvent(175));
    }
    cfg.duration = 0;
    state.target = cfg.red;
    assert(FilterEvent(0) == HeadlightOff);
    state.target = cfg.amber;
    assert(FilterEvent(0) == HeadlightOff);
    cfg.gain = 0;
    state.target = cfg.green;
    assert(!FilterEvent(0));
    cfg.gain = .35f;
    cfg.sound = false;
    state.target = cfg.red;
    assert(!FilterEvent(0));
    cfg = {};
    state = {};
    puts("Headlight off event, midpoint, reversal, mute and single trigger passed.");
}

void TestLogging() {
    wchar_t dir[MAX_PATH], ini[MAX_PATH], dest[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,dir) && GetTempFileNameW(dir,L"tdi",0,ini));
    assert(GetTempFileNameW(dir,L"tdl",0,dest) && DeleteFileW(dest));
    auto contents=[&](){
        FILE* file=nullptr;
        assert(!_wfopen_s(&file,dest,L"r, ccs=UTF-8"));
        wchar_t data[256]{};
        while (wcslen(data)<128 && fgetws(data+wcslen(data),128,file)) {}
        fclose(file);
        return std::wstring(data);
    };
    assert(WritePrivateProfileStringW(L"Visor",L"Logging",L"0",ini));
    StartLog(ini,dest); Log(L"disabled");
    assert(GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    assert(WritePrivateProfileStringW(L"Visor",L"Logging",nullptr,ini));
    StartLog(ini,dest); Log(L"first"); Log(L"second");
    assert(contents()==L"first\nsecond\n");
    assert(WritePrivateProfileStringW(L"Visor",L"Logging",L"0",ini));
    StartLog(ini,dest); Log(L"disabled");
    assert(contents()==L"first\nsecond\n");
    assert(WritePrivateProfileStringW(L"Visor",L"Logging",L"1",ini));
    StartLog(ini,dest); Log(L"new");
    assert(contents()==L"new\n");
    logPath[0]=0;
    DeleteFileW(ini); DeleteFileW(dest);
    puts("Logging default, append, restart, disabled and preserved file passed.");
}

void TestHotkey() {
    assert(LetterKey(L"h") == 'H' && LetterKey(L"T") == 'T');
    assert(!LetterKey(L"Off") && !LetterKey(L"") && !LetterKey(L"F1"));
    KeyState k;
    assert(!k.pressed(true,true));
    assert(!k.pressed(true,false));
    assert(k.pressed(true,true));
    assert(!k.pressed(true,true));
    assert(!k.pressed(false,false));
    assert(!k.pressed(true,true));
    assert(!k.pressed(true,false));
    assert(k.pressed(true,true));
    wchar_t dir[MAX_PATH], file[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,dir) && GetTempFileNameW(dir,L"tdf",0,file));
    assert(WritePrivateProfileStringW(L"Default",L"H",L"",file));
    assert(FreeKey('H',file));
    assert(!FreeKey('T',file));
    assert(WritePrivateProfileStringW(L"Default",L"H",L"AddFlashlight",file));
    assert(!FreeKey('H',file));
    assert(WritePrivateProfileStringW(L"Default",L"H",L"ZoomCycle",file));
    assert(!FreeKey('H',file));
    DeleteFileW(file);
    puts("Hotkey edge, focus, existing bindings and invalid keys passed.");
}

void TestAlignment() {
    BYTE hands[0x710]{}, lamp[0x4b4]{};
    Store(hands+0x688,-20.f);
    Store(lamp+0x24c,-20.f);
    Store(hands+0x1f8,8192);
    Store(hands+0x1fc,16384);
    assert(AlignLamp(lamp,hands));
    assert(std::fabs(Read<float>(lamp+0x1f0)-14.14214f)<.001f);
    assert(std::fabs(Read<float>(lamp+0x1f4)+14.14214f)<.001f);
    assert(!AlignLamp(lamp,hands));
    Store(hands+0x1f8,-8192);
    assert(AlignLamp(lamp,hands));
    assert(std::fabs(Read<float>(lamp+0x1f0)+14.14214f)<.001f);
    Store(lamp+0x250,17);
    Store(hands+0x1f8,0);
    assert(!AlignLamp(lamp,hands));
    puts("Initial alignment, pitch, yaw, idempotence and custom offset checks passed.");
}

int main() {
    TestAlignment();
    TestLogging();
    TestHotkey();
    TestFilterSound();
    cleanup_tests();
    assert(SelectColor(false, false) == cfg.amber);
    assert(SelectColor(false, true) == cfg.green);
    assert(SelectColor(true, true) == cfg.red);
    state = {};
    assert(!Combat(1.f, 1.f, false, 1000));
    assert(!Combat(.8f, 0.f, true, 1100));
    assert(Combat(.2f, 1.f, true, 1200));
    assert(Combat(.8f, 0.f, true, 1900));
    assert(Combat(1.f, 1.f, false, 2100));
    assert(Combat(1.f, 1.f, true, 2150));
    assert(Combat(1.f, 1.f, false, 2449));
    assert(!Combat(1.f, 1.f, false, 2450));
    assert(!Combat(.9f, 0.f, false, 3000));
    // RedLight: the same live target remains during a 13-sample request
    // gap. After death the request remains active for another 14 samples.
    state = {};
    for (unsigned sample = 546; sample <= 781; ++sample) {
        bool aliveTarget = sample >= 552 && sample < 708;
        bool request = (sample < 581 || sample >= 594) && sample < 722;
        float value = sample >= 581 && sample < 594 ? .8f : 1.f;
        assert(Combat(value, request ? 1.f : 0.f, aliveTarget, sample * 80ULL)
               == (sample >= 552 && sample < 711));
    }
    puts("Empty attacks, request gaps, target handoff and 300 ms combat exit passed.");
    cfg.three = false;
    assert(SelectColor(0, true) == cfg.amber);
    assert(SelectColor(1, true) == cfg.red);
    assert(Filter(cfg.amber, cfg.red, 0, 175) == cfg.amber);
    assert(Filter(cfg.amber, cfg.red, 175, 175) == cfg.red);
    assert(Filter(cfg.amber, cfg.red, 0, 0) == cfg.red);
    assert(Filter(cfg.red, cfg.red, 75, 175) == cfg.red);
    assert(Filter(cfg.amber, cfg.red, 100, 200) != cfg.red);
    BYTE level[0x120]{}, hands[0x710]{}, lamp[0x120]{}, type[0x80]{}, p[0x710]{};
    BYTE* actors[] = {lamp};
    Store(level + 0x44, &actors[0]);
    Store(level + 0x48, 1);
    Store(hands + LightClassOffsets[1], &type[0]);
    Store(lamp + BaseOffset, &hands[0]);
    Store(lamp + ClassOffset, &type[0]);
    Store(lamp + LevelOffset, &level[0]);
    assert(Reconcile(p, hands, level, true) == lamp);
    assert(Read<BYTE*>(hands + LightOffsets[1]) == lamp);
    puts("Palette, combat priority, filter and saved attachment recovery passed.");
    TestTick();
}

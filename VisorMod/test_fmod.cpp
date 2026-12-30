#include "VisorMod.cpp"
#include <cassert>
#include <initializer_list>

// Run in a separate x86 process with FMOD_OUTPUTTYPE_NOSOUND.
int main(int argc, char** argv) {
    if (argc!=2) { puts("test_fmod <game root>"); return 1; }
    char bank[MAX_PATH],dlls[MAX_PATH];
    sprintf_s(bank,"%s\\ContentBaked\\pc\\Sounds_Windows\\",argv[1]);
    sprintf_s(dlls,"%s\\Build\\Final",argv[1]);
    assert(SetDllDirectoryA(dlls));
    auto ex = LoadLibraryW(L"fmodex.dll");
    auto fm = LoadLibraryW(L"fmod_event.dll");
    assert(ex && fm);
    void *sys = nullptr, *core = nullptr, *project = nullptr;
#define CALL(lib, name, args, values) do { auto fn = reinterpret_cast<int (WINAPI*)args>(GetProcAddress(lib, #name)); assert(fn); int result = fn values; printf("%s %d\n", #name, result); if (result) return 1; } while(0)
    CALL(fm, FMOD_EventSystem_Create, (void**), (&sys));
    CALL(fm, FMOD_EventSystem_GetSystemObject, (void*,void**), (sys,&core));
    CALL(ex, FMOD_System_SetOutput, (void*,int), (core,2));
    CALL(fm, FMOD_EventSystem_Init, (void*,int,unsigned,void*,unsigned), (sys,64,0,nullptr,0));
    CALL(fm, FMOD_EventSystem_SetMediaPath, (void*,const char*), (sys,bank));
    CALL(fm, FMOD_EventSystem_Load, (void*,const char*,void*,void**), (sys,"PlayerAndNPC_SFX.fev",nullptr,&project));
    auto asi = LoadLibraryW(L".\\ToggleableDynamicFlashlight.asi");
    assert(asi && GetProcAddress(asi, "InitializeASI"));
    FreeLibrary(asi);
    assert(!ResolveGameSound(L"missing.wav"));
    for (auto name : {L"PLYR_SFX_headlight_off.wav",L"headlight_on",L"lever_up.wav",
                      L"Protector_Lever_Down.wav",L"lever_stop",L"lever_grab",L"lever_swing"}) {
        FilterAudio audio;
        audio.event=ResolveGameSound(name);
        assert(audio.event && StartColorSound(fm,sys,audio,.5f));
        printf("%s started\n",audio.event);
        CALL(fm, FMOD_EventSystem_Update, (void*), (sys));
    }
    wchar_t temp[MAX_PATH], ini[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,temp) && GetTempFileNameW(temp,L"tdf",0,ini));
    auto leaf=wcsrchr(ini,L'\\')+1;
    wchar_t filename[MAX_PATH];
    swprintf_s(filename,L"%ls click.wav",leaf);
    assert(!CustomPath(ini,L"..\\escape.wav",filterAudio.file));
    assert(!CustomPath(ini,L"bad.mp3",filterAudio.file));
    assert(WritePrivateProfileStringW(L"Visor",L"CustomSound",filename,ini));
    assert(WritePrivateProfileStringW(L"Visor",L"GameSound",L"lever_up.wav",ini));
    LoadFilterAudio(ini);
    assert(strstr(filterAudio.event,"Lever_Up"));
    FILE* wav=nullptr;
    assert(!_wfopen_s(&wav,filterAudio.file,L"wbx"));
    unsigned char header[]={'R','I','F','F',36,2,0,0,'W','A','V','E','f','m','t',' ',
        16,0,0,0,1,0,1,0,0x40,0x1f,0,0,0x80,0x3e,0,0,2,0,16,0,'d','a','t','a',0,2,0,0};
    short pcm[256]={1200,-1200};
    fwrite(header,1,sizeof header,wav); fwrite(pcm,1,sizeof pcm,wav); fclose(wav);
    void* channel=nullptr;
    assert(StartCustomSound(fm,sys,filterAudio,.5f,&channel));
    void* sample=filterAudio.sample;
    float volume=0,pan=1;
    unsigned mode=0;
    CALL(ex,FMOD_Channel_GetVolume,(void*,float*),(channel,&volume));
    CALL(ex,FMOD_Channel_GetPan,(void*,float*),(channel,&pan));
    CALL(ex,FMOD_Channel_GetMode,(void*,unsigned*),(channel,&mode));
    assert(volume==.5f && pan==0 && (mode&31)==9);
    assert(StartColorSound(fm,sys,filterAudio,.25f) && sample==filterAudio.sample);
    assert(DeleteFileW(filterAudio.file));
    FilterAudio missing;
    wcscpy_s(missing.file,filterAudio.file);
    assert(StartColorSound(fm,sys,missing,.5f) && missing.warned && !missing.file[0]);
    assert(DeleteFileW(ini));
    puts("Custom WAV, gain, centered 2D playback, cache and fallback passed.");
    CALL(fm, FMOD_EventSystem_Release, (void*), (sys));
}

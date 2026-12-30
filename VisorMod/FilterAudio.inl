// These are event names in the game's PlayerAndNPC_SFX bank. No game audio
// is shipped with the plugin. Map familiar WAV names to the matching events.
const char* ResolveGameSound(const wchar_t* name) {
    constexpr const char* events[] = {
        HeadlightOff, "PlayerAndNPC_SFX/Player/Helmet/PLYR_SFX_Headlight_On",
        "PlayerAndNPC_SFX/BigDaddies/Protector/Protector_Lever_Up",
        "PlayerAndNPC_SFX/BigDaddies/Protector/Protector_Lever_Down",
        "PlayerAndNPC_SFX/BigDaddies/Protector/Protector_Lever_Stop",
        "PlayerAndNPC_SFX/BigDaddies/Protector/Protector_Lever_Grab",
        "PlayerAndNPC_SFX/BigDaddies/Protector/Protector_Lever_Swing"
    };
    char key[96]{};
    if (!WideCharToMultiByte(CP_UTF8,0,name,-1,key,sizeof key,nullptr,nullptr)) return nullptr;
    auto ext=strrchr(key,'.');
    if (ext && !_stricmp(ext,".wav")) *ext=0;
    for (auto event:events) {
        const auto leaf=strrchr(event,'/')+1;
        if (!_stricmp(key,leaf) || !_stricmp(key,strchr(leaf,'_')+1) ||
            (!_strnicmp(leaf,"PLYR_SFX_",9) && !_stricmp(key,leaf+9))) return event;
    }
    return nullptr;
}

bool CustomPath(const wchar_t* ini, const wchar_t* filename, wchar_t (&out)[MAX_PATH]) {
    const auto slash=wcsrchr(ini,L'\\');
    auto n=wcslen(filename);
    if (!slash || n<=4 || _wcsicmp(filename+n-4,L".wav") ||
        wcspbrk(filename,L"\\/:*?\"<>|") || filename[0]==L'.') return false;
    size_t dir=slash-ini+1;
    if (dir+n>=MAX_PATH) return false;
    wmemcpy(out,ini,dir);
    wmemcpy(out+dir,filename,n+1);
    return true;
}

struct FilterAudio {
    const char* event=HeadlightOff;
    wchar_t file[MAX_PATH]{};
    void *owner=nullptr, *sample=nullptr;
    bool warned=false;
} filterAudio;

void LoadFilterAudio(const wchar_t* ini) {
    wchar_t name[MAX_PATH]{};
    GetPrivateProfileStringW(L"Visor",L"GameSound",L"PLYR_SFX_Headlight_Off.wav",name,MAX_PATH,ini);
    filterAudio.event=ResolveGameSound(name);
    if (!filterAudio.event) {
        Log(L"Unknown GameSound. Using Headlight_Off.");
        filterAudio.event=HeadlightOff;
    }
    DWORD n=GetPrivateProfileStringW(L"Visor",L"CustomSound",L"",name,MAX_PATH,ini);
    if (n && (n>=MAX_PATH-1 || !CustomPath(ini,name,filterAudio.file)))
        Log(L"CustomSound must be a WAV filename beside the ASI. Using GameSound.");
}

// One cached sample per FMOD system, shared by every color transition.
bool StartCustomSound(HMODULE fm, void* system, FilterAudio& audio, float volume, void** started=nullptr) {
    auto ex=GetModuleHandleW(L"fmodex.dll");
    if (!ex || !audio.file[0]) return false;
    using GetCore = int (WINAPI*)(void*,void**);
    using Create = int (WINAPI*)(void*,const wchar_t*,unsigned,void*,void**);
    using Play = int (WINAPI*)(void*,int,void*,int,void**);
    using SetFloat = int (WINAPI*)(void*,float);
    using Pause = int (WINAPI*)(void*,int);
    using Stop = int (WINAPI*)(void*);
    auto get = reinterpret_cast<GetCore>(GetProcAddress(fm,"FMOD_EventSystem_GetSystemObject"));
    auto create = reinterpret_cast<Create>(GetProcAddress(ex,"FMOD_System_CreateSound"));
    auto play = reinterpret_cast<Play>(GetProcAddress(ex,"FMOD_System_PlaySound"));
    auto pan = reinterpret_cast<SetFloat>(GetProcAddress(ex,"FMOD_Channel_SetPan"));
    auto gain = reinterpret_cast<SetFloat>(GetProcAddress(ex,"FMOD_Channel_SetVolume"));
    auto pause = reinterpret_cast<Pause>(GetProcAddress(ex,"FMOD_Channel_SetPaused"));
    auto stop = reinterpret_cast<Stop>(GetProcAddress(ex,"FMOD_Channel_Stop"));
    if (!get || !create || !play || !pan || !gain || !pause || !stop) return false;
    void* core = nullptr;
    if (get(system,&core) || !core) return false;
    if (audio.owner != core) {
        audio.owner=core;
        audio.sample=nullptr;
        audio.warned=false;
    }
    auto& sample=audio.sample;
    if (!sample) {
        auto path=audio.file;
        if (GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES) return false;
        // FMOD_UNICODE | FMOD_CREATESAMPLE | FMOD_2D | FMOD_LOOP_OFF
        if (create(core,path,0x01000109,nullptr,&sample) || !sample) return false;
    }
    void* channel = nullptr;
    if (play(core,-1,sample,1,&channel) || !channel) {
        sample = nullptr;
        return false;
    }
    if (gain(channel,volume) || pan(channel,0.f) || pause(channel,0)) {
        stop(channel);
        return false;
    }
    if (started) *started = channel;
    return true;
}

bool StartColorSound(HMODULE fm, void* system, FilterAudio& audio, float volume) {
    if (audio.file[0]) {
        if (StartCustomSound(fm,system,audio,volume)) return true;
        if (!audio.warned) Log(L"Could not play CustomSound. Using GameSound instead.");
        audio.warned=true;
        audio.file[0]=0;
    }
    return StartHelmetEvent(fm,system,audio.event,volume);
}

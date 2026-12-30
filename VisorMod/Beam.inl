// Legacy 27329463. Follow the active lamp's projector to its shader view.
// Only the render thread uses COM. The game thread publishes an identity.
namespace beam {
using View = ID3D11ShaderResourceView;
using SetView = void (__thiscall*)(void*,UINT,View*);
SetView originalBind;
constexpr UINT bytes = 2796200;
const BYTE* pixels;
std::atomic<View*> target{nullptr};
std::atomic<bool> reported{false}, bound{false}, failed{false};
constexpr GUID cacheKey = {0xce3f1634,0x6459,0x4ab7,{0x8c,0x18,0x26,0xcd,0x29,0x9a,0xf5,0x22}};

const BYTE* LoadPixels(HMODULE module) {
    auto info = FindResourceW(module, MAKEINTRESOURCEW(301), MAKEINTRESOURCEW(10));
    if (!info) return nullptr;
    auto packed=LockResource(LoadResource(module,info));
    if (!packed) return nullptr;
    DECOMPRESSOR_HANDLE decoder=nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_MSZIP,nullptr,&decoder)) return nullptr;
    // Uninitialized storage occupies no space in the ASI on disk.
    static BYTE raw[bytes];
    SIZE_T size=0;
    BOOL ok=Decompress(decoder,packed,SizeofResource(module,info),raw,sizeof raw,&size);
    CloseDecompressor(decoder);
    return ok && size==sizeof raw ? raw : nullptr;
}

void Forget() { target.store(nullptr,std::memory_order_relaxed); }

View* Projector(BYTE* lamp) {
    __try {
        auto tex = Read<BYTE*>(lamp+0x490);
        if (!ObjectMatches(tex,L"GEN_flashlight_projector_Rev") ||
            !ObjectMatches(Read<BYTE*>(tex+OuterOffset),L"GEN_LightFX") ||
            Read<UINT>(tex+0x1c4)!=1024 || Read<UINT>(tex+0x1c8)!=1024) return nullptr;
        auto surface = Read<BYTE*>(tex+0x24c);
        if (!surface || Read<BYTE*>(surface)!=game+0x149e2e0 || Read<BYTE*>(surface+12)!=tex) return nullptr;
        auto bio = Read<BYTE*>(surface+16);
        if (!bio || Read<BYTE*>(bio)!=game+0x158ff90 || Read<BYTE*>(bio+4)!=surface) return nullptr;
        auto handle = Read<BYTE*>(bio+0x38);
        if (!handle || Read<BYTE*>(handle-8)!=game+0x15a91f0 ||
            Read<UINT>(handle+8)!=1024 || Read<UINT>(handle+12)!=1024) return nullptr;
        return Read<View*>(handle+4);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

void Track(BYTE* lamp) {
    if (!pixels) return;
    // Keep file I/O on the game thread, away from the render callback.
    static bool loggedBind=false, loggedFailure=false;
    if (!loggedBind && bound.load()) {
        Log(L"Soft Beam bound 2048");
        loggedBind=true;
    }
    if (!loggedFailure && failed.load()) {
        Log(L"Soft Beam unsupported view or resource creation failed");
        loggedFailure=true;
    }
    auto view = Projector(lamp);
    target.store(view,std::memory_order_relaxed);
    if (view && !reported.exchange(true)) Log(L"Soft Beam tracked projector");
}

// The original view owns its replacement. GetPrivateData returns a reference
// to the stored interface. Release that reference after binding.
View* Replacement(View* view) {
    View* result = nullptr;
    UINT size = sizeof result;
    if (SUCCEEDED(view->GetPrivateData(cacheKey,&size,&result))) return result;
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    view->GetDesc(&srv);
    if (srv.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D ||
        (srv.Format!=DXGI_FORMAT_BC1_UNORM && srv.Format!=DXGI_FORMAT_BC1_UNORM_SRGB)) return nullptr;
    ID3D11Device* dev=nullptr;
    view->GetDevice(&dev);
    if (!dev) return nullptr;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=desc.Height=2048;
    desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=srv.Format;
    desc.Usage=D3D11_USAGE_IMMUTABLE;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data[10]{};
    desc.MipLevels=ARRAYSIZE(data);
    auto src=pixels;
    UINT width=desc.Width;
    for (auto& m:data) {
        m.pSysMem=src;
        // BC1 uses 8 bytes per 4x4 block. D3D expects bytes per block row.
        const UINT blocks=(width+3)/4;
        m.SysMemPitch=blocks*8;
        src+=m.SysMemPitch*blocks;
        width/=2;
    }
    ID3D11Texture2D* tex=nullptr;
    if (SUCCEEDED(dev->CreateTexture2D(&desc,data,&tex))) {
        if (SUCCEEDED(dev->CreateShaderResourceView(tex,nullptr,&result)))
            view->SetPrivateDataInterface(cacheKey,result);
        tex->Release();
    }
    dev->Release();
    return result;
}

void __fastcall Bind(void* device,void*,UINT slot,View* view) {
    if (view && view==target.load(std::memory_order_relaxed)) {
        auto replacement=Replacement(view);
        if (replacement) {
            originalBind(device,slot,replacement);
            replacement->Release();
            bound.store(true,std::memory_order_relaxed);
            return;
        }
        failed.store(true,std::memory_order_relaxed);
    }
    originalBind(device,slot,view);
}

constexpr DWORD site=0xb51e48;
bool Redirect(BYTE* image) {
    constexpr BYTE signature[]={0x75,0x0c,0x8b,0xcf,0xff,0x75,0x08,0xe8,0x6c,0xc3,0x4c,0xff,0x8d,0x87,0x9c,0x0c,0,0};
    auto call=image+site;
    if (memcmp(call-7,signature,sizeof signature)) return false;
    originalBind=reinterpret_cast<SetView>(image+0x1e1b9);
    DWORD old,unused;
    if (!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&old)) return false;
    DWORD delta=reinterpret_cast<DWORD>(&Bind)-reinterpret_cast<DWORD>(call+5);
    memcpy(call+1,&delta,4);
    FlushInstructionCache(GetCurrentProcess(),call,5);
    VirtualProtect(call,5,old,&unused);
    return true;
}
}

bool InstallBeam() {
    beam::pixels=beam::LoadPixels(plugin);
    if (beam::pixels && beam::Redirect(game)) return true;
    beam::pixels=nullptr;
    return false;
}

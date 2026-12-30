#include "VisorMod.cpp"
#include <cassert>
#include <vector>
#pragma comment(lib,"d3d11.lib")

void __fastcall SetView(void* device,void*,UINT slot,beam::View* view) {
    static_cast<ID3D11DeviceContext*>(device)->PSSetShaderResources(slot,1,&view);
}

int main(int argc, char** argv) {
    assert(argc==2);
    auto dll=LoadLibraryW(L".\\ToggleableDynamicFlashlight.asi");
    assert(dll);
    beam::pixels=beam::LoadPixels(dll);
    assert(beam::pixels);
    FILE* reference=nullptr;
    assert(fopen_s(&reference,"SoftBeam.bc1","rb")==0);
    std::vector<BYTE> raw(beam::bytes);
    assert(fread(raw.data(),1,raw.size(),reference)==raw.size());
    assert(fgetc(reference)==EOF);
    fclose(reference);
    assert(!memcmp(raw.data(),beam::pixels,raw.size()));
    auto image=static_cast<BYTE*>(VirtualAlloc(nullptr,0x2663000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    assert(image);
    auto exe=LoadLibraryExA(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
    assert(exe);
    auto call=image+beam::site;
    memcpy(call-7,reinterpret_cast<BYTE*>(exe)+beam::site-7,18);
    call[1]^=1;
    assert(!beam::Redirect(image));
    call[1]^=1;
    assert(beam::Redirect(image));
    assert(reinterpret_cast<DWORD>(call+5)+Read<DWORD>(call+1)==reinterpret_cast<DWORD>(&beam::Bind));
    beam::originalBind=reinterpret_cast<beam::SetView>(&SetView);
    VirtualFree(image,0,MEM_RELEASE);
    ID3D11Device* dev=nullptr;
    ID3D11DeviceContext* ctx=nullptr;
    auto hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
                             D3D11_SDK_VERSION,&dev,nullptr,&ctx);
    printf("WARP device HRESULT %08lx\n",hr);
    assert(SUCCEEDED(hr));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=desc.Height=1024;
    desc.ArraySize=desc.SampleDesc.Count=1;
    desc.MipLevels=9;
    desc.Format=DXGI_FORMAT_BC1_UNORM;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D *tex=nullptr,*stage=nullptr;
    assert(SUCCEEDED(dev->CreateTexture2D(&desc,nullptr,&tex)));
    beam::View* source=nullptr;
    assert(SUCCEEDED(dev->CreateShaderResourceView(tex,nullptr,&source)));
    auto bind=[&](){
        beam::Bind(ctx,nullptr,3,source);
        beam::View* actual=nullptr;
        ctx->PSGetShaderResources(3,1,&actual);
        return actual;
    };
    auto plain=bind();assert(plain==source);plain->Release();
    beam::target.store(source);
    auto actual=bind();assert(actual && actual!=source);
    auto cached=bind();assert(cached==actual);cached->Release();
    ID3D11Resource* resource=nullptr;
    actual->GetResource(&resource);
    auto replacement=static_cast<ID3D11Texture2D*>(resource);
    D3D11_TEXTURE2D_DESC cpu{};
    replacement->GetDesc(&cpu);
    assert(cpu.Width==2048 && cpu.Height==2048 && cpu.MipLevels==10);
    cpu.Usage=D3D11_USAGE_STAGING;
    cpu.BindFlags=0;
    cpu.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    assert(SUCCEEDED(dev->CreateTexture2D(&cpu,nullptr,&stage)));
    ctx->CopyResource(stage,replacement);
    UINT offset=0;
    for(UINT i=0;i<10;i++){
        UINT n=2048>>i;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        assert(SUCCEEDED(ctx->Map(stage,i,D3D11_MAP_READ,0,&mapped)));
        // Independently compute the storage from 4x4 blocks, not texel width.
        const UINT blockRows=n/4, rowBytes=8*(n/4);
        assert(mapped.RowPitch>=rowBytes);
        for(UINT row=0;row<blockRows;++row) {
            if (memcmp(static_cast<BYTE*>(mapped.pData)+mapped.RowPitch*row,
                       raw.data()+offset+rowBytes*row,rowBytes)) {
                printf("Mismatch in %u x %u mip at BC1 row %u (expected %u bytes per row)\n",n,n,row,rowBytes);
                return 1;
            }
        }
        ctx->Unmap(stage,i);
        offset+=blockRows*rowBytes;
    }
    assert(offset==beam::bytes);
    beam::Forget();
    plain=bind();assert(plain==source);plain->Release();
    actual->Release();source->Release();resource->Release();
    ctx->ClearState();
    puts("Verified bind call, identity, fallback, cache and all 10 mips on D3D11.");
    stage->Release();tex->Release();ctx->Release();dev->Release();
    FreeLibrary(dll);
}

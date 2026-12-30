#include "renderer.h"
#include "miniz.h"
#include <algorithm>
#include <shlobj.h>
#include "skin.h"
#include "registry.h"   
#include <wincodec.h>
#include <cmath>
#include <cstring>
#include <cstdarg>
#include <cstdio>
#include <algorithm>

using Microsoft::WRL::ComPtr;


static bool LoadPngRGBA(const wchar_t* path, std::vector<uint8_t>& bgra, int& w, int& h) {
    ComPtr<IWICImagingFactory> f;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&f)))) return false;
    ComPtr<IWICBitmapDecoder> dec;
    if (FAILED(f->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
                                            WICDecodeMetadataCacheOnDemand, &dec))) return false;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(dec->GetFrame(0, &frame))) return false;
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(f->CreateFormatConverter(&conv))) return false;
    if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                                WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) return false;
    UINT pw = 0, ph = 0;
    conv->GetSize(&pw, &ph);
    if (!pw || !ph) return false;
    bgra.resize((size_t)pw * ph * 4);
    if (FAILED(conv->CopyPixels(nullptr, pw * 4, (UINT)bgra.size(), bgra.data()))) return false;
    w = (int)pw; h = (int)ph;
    return true;
}


static bool LoadPngFromMemory(const uint8_t* data, size_t size,
                              std::vector<uint8_t>& bgra, int& w, int& h) {
    ComPtr<IWICImagingFactory> f;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&f)))) return false;
    HGLOBAL gm = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!gm) return false;
    void* mp = GlobalLock(gm);
    if (!mp) { GlobalFree(gm); return false; }
    memcpy(mp, data, size);
    GlobalUnlock(gm);
    ComPtr<IStream> st;
    if (FAILED(CreateStreamOnHGlobal(gm, TRUE, &st))) { GlobalFree(gm); return false; }   
    ComPtr<IWICBitmapDecoder> dec;
    if (FAILED(f->CreateDecoderFromStream(st.Get(), nullptr,
                                          WICDecodeMetadataCacheOnDemand, &dec))) return false;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(dec->GetFrame(0, &frame))) return false;
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(f->CreateFormatConverter(&conv))) return false;
    if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                                WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) return false;
    UINT pw = 0, ph = 0;
    conv->GetSize(&pw, &ph);
    if (!pw || !ph) return false;
    bgra.resize((size_t)pw * ph * 4);
    if (FAILED(conv->CopyPixels(nullptr, pw * 4, (UINT)bgra.size(), bgra.data()))) return false;
    w = (int)pw; h = (int)ph;
    return true;
}


static bool CreateTexSRV(ID3D11Device* dev, const uint8_t* bgra, int w, int h,
                         ComPtr<ID3D11ShaderResourceView>& srvOut) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = (UINT)w; d.Height = (UINT)h;
    d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{ bgra, (UINT)w * 4, 0 };
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(dev->CreateTexture2D(&d, &init, &tex))) return false;
    return SUCCEEDED(dev->CreateShaderResourceView(tex.Get(), nullptr, &srvOut));
}





bool Renderer::Init(HWND h, UINT w, UINT hgt) {
    hwnd = h;
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL flv{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   nullptr, 0, D3D11_SDK_VERSION, &dev, &flv, &ctx);
    if (FAILED(hr))
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               nullptr, 0, D3D11_SDK_VERSION, &dev, &flv, &ctx);
    if (FAILED(hr)) return false;

    ComPtr<IDXGIDevice> dxgiDev;
    dev.As(&dxgiDev);
    ComPtr<IDXGIAdapter> ad;
    dxgiDev->GetAdapter(&ad);
    ComPtr<IDXGIFactory2> fac;
    ad->GetParent(IID_PPV_ARGS(&fac));

    
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = w; sd.Height = hgt;
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (FAILED(fac->CreateSwapChainForComposition(dev.Get(), &sd, nullptr, &swap))) return false;
    swap.As(&swap2);
    swap2->SetMaximumFrameLatency(1);
    waitable = swap2->GetFrameLatencyWaitableObject();

    
    if (FAILED(DCompositionCreateDevice(dxgiDev.Get(), IID_PPV_ARGS(&dcomp)))) return false;
    if (FAILED(dcomp->CreateTargetForHwnd(hwnd, TRUE, &target))) return false;
    dcomp->CreateVisual(&visual);
    visual->SetContent(swap.Get());
    target->SetRoot(visual.Get());
    dcomp->Commit();

    ComPtr<ID3D11Texture2D> bb;
    swap->GetBuffer(0, IID_PPV_ARGS(&bb));
    dev->CreateRenderTargetView(bb.Get(), nullptr, &rtv);
    cw = w; ch = hgt;

    
    
    
    
    const char* vsSrc = R"(
struct VI { float3 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; float pw0 : TEXCOORD1; };
struct VO { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
VO main(VI i) {
    VO o;
    float pw = i.pw0 < 1e-4 ? 1.0f : i.pw0;   
    o.pos = float4(i.pos, pw);
    o.uv = i.uv; o.col = i.col; return o;
};
)";
    const char* psSrc = R"(
Texture2D tex : register(t0);
SamplerState smp : register(s0);
struct VO { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
float4 main(VO i) : SV_Target {
    
    
    
    float alpha = i.col.a;
    bool hurt = alpha < 0.0f;
    float4 col = i.col;
    col.a = hurt ? -alpha : alpha;
    float4 c = tex.Sample(smp, i.uv) * col;
    if (c.a < 0.1f) discard; 
    if (hurt) c.rgb = float3(0.30196f + 0.69804f * c.r, 0.69804f * c.g, 0.69804f * c.b);
    c.rgb *= c.a; 
    return c;
};
)";
    ComPtr<ID3DBlob> code, err;
    if (FAILED(D3DCompile(vsSrc, strlen(vsSrc), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &code, &err)))
        return false;
    if (FAILED(dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &vs))) return false;
    const D3D11_INPUT_ELEMENT_DESC ilDesc[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT,          0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(dev->CreateInputLayout(ilDesc, 4, code->GetBufferPointer(), code->GetBufferSize(), &il))) return false;
    if (FAILED(D3DCompile(psSrc, strlen(psSrc), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &code, &err)))
        return false;
    if (FAILED(dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &ps))) return false;
    
    
    const char* psCrumblingSrc = R"(
Texture2D tex : register(t0);
SamplerState smp : register(s0);
struct VO { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
float4 main(VO i) : SV_Target {
    float4 c = tex.Sample(smp, i.uv) * i.col;
    if (c.a < 0.1f) discard;
    return c;
};
)";
    if (FAILED(D3DCompile(psCrumblingSrc, strlen(psCrumblingSrc), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &code, &err)))
        return false;
    if (FAILED(dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &psCrumbling))) return false;

    D3D11_SAMPLER_DESC sp{};
    sp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT; 
    sp.AddressU = sp.AddressV = sp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sp.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sp.MaxLOD = D3D11_FLOAT32_MAX;
    dev->CreateSamplerState(&sp, &sampler);

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;             
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    dev->CreateBlendState(&bd, &blend);

    
    
    D3D11_BLEND_DESC bdd{};
    bdd.RenderTarget[0].BlendEnable = TRUE;
    bdd.RenderTarget[0].SrcBlend = D3D11_BLEND_ZERO;
    bdd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    bdd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bdd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    bdd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    bdd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bdd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    dev->CreateBlendState(&bdd, &blendDepthOnly);

    
    
    
    D3D11_BLEND_DESC bdc{};
    bdc.RenderTarget[0].BlendEnable = TRUE;
    bdc.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR;
    bdc.RenderTarget[0].DestBlend = D3D11_BLEND_SRC_COLOR;
    bdc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bdc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bdc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bdc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bdc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    dev->CreateBlendState(&bdc, &blendCrumbling);

    
    
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_BACK;
    rd.FrontCounterClockwise = TRUE;
    rd.DepthClipEnable = TRUE;
    dev->CreateRasterizerState(&rd, &rast);

    
    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    dev->CreateDepthStencilState(&ds, &dss);
    
    D3D11_DEPTH_STENCIL_DESC dsoff{};
    dsoff.DepthEnable = FALSE;
    dev->CreateDepthStencilState(&dsoff, &depthDisabled);
    
    
    D3D11_RASTERIZER_DESC rdn{};
    rdn.FillMode = D3D11_FILL_SOLID;
    rdn.CullMode = D3D11_CULL_NONE;
    rdn.DepthClipEnable = TRUE;
    dev->CreateRasterizerState(&rdn, &rastNoCull);
    D3D11_DEPTH_STENCIL_DESC dsn{};
    dsn.DepthEnable = TRUE;
    dsn.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsn.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    dev->CreateDepthStencilState(&dsn, &dssNoWrite);
    CreateDepth(w, hgt);

    
    ComPtr<ID2D1Factory1> d2df;
    if (SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                    __uuidof(ID2D1Factory1), nullptr, (void**)d2df.GetAddressOf()))) {
        ComPtr<ID2D1Device> d2dDev;
        if (SUCCEEDED(d2df->CreateDevice(dxgiDev.Get(), &d2dDev)))
            d2dDev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d);
    }
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf());

    EnsureVB(48);
    BuildWhite();
    return true;
}

bool Renderer::SetCanvasSize(UINT w, UINT h) {
    if (w == cw && h == ch) return true;
    rtv.Reset();
    if (FAILED(swap->ResizeBuffers(2, w, h, DXGI_FORMAT_B8G8R8A8_UNORM,
                                   DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT))) return false;
    ComPtr<ID3D11Texture2D> bb;
    swap->GetBuffer(0, IID_PPV_ARGS(&bb));
    dev->CreateRenderTargetView(bb.Get(), nullptr, &rtv);
    CreateDepth(w, h);
    cw = w; ch = h;
    return true;
}

void Renderer::CreateDepth(UINT w, UINT h) {
    depthTex.Reset(); dsv.Reset();
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w; d.Height = h;
    d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(dev->CreateTexture2D(&d, nullptr, &tex))) return;
    depthTex = tex;
    dev->CreateDepthStencilView(tex.Get(), nullptr, &dsv);
}





bool Renderer::SetSkinSlot(int slot, const Skin& s) {
    if (slot < 0 || slot >= N_SKIN_SLOTS) return false;
    if (s.bgra.empty()) return false;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& dst = (slot == 0) ? skinSrv : skinSlotSrv[slot];
    D3D11_TEXTURE2D_DESC d{};
    d.Width = (UINT)s.w; d.Height = (UINT)s.h;
    d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{ s.bgra.data(), (UINT)s.w * 4, 0 };
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(dev->CreateTexture2D(&d, &init, &tex))) return false;
    dst.Reset();
    if (FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, &dst))) return false;
    if (slot == 0) { skinW = s.w; skinH = s.h; }
    return true;
}
bool Renderer::SetSkin(const Skin& s) { return SetSkinSlot(0, s); }

bool Renderer::SetCapeSlot(int slot, const Skin& s) {
    if (slot < 0 || slot >= N_SKIN_SLOTS) return false;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& dst = (slot == 0) ? capeSrv : capeSlotSrv[slot];
    dst.Reset();
    if (s.capeBgra.empty() || s.capeW <= 0 || s.capeH <= 0) return false;
    return CreateTexSRV(dev.Get(), s.capeBgra.data(), s.capeW, s.capeH, dst);
}
bool Renderer::SetCape(const Skin& s) { return SetCapeSlot(0, s); }

bool Renderer::SetCapeOFSlot(int slot, const Skin& s) {
    if (slot < 0 || slot >= N_SKIN_SLOTS) return false;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& dst = (slot == 0) ? capeOfSrv : capeOfSlotSrv[slot];
    dst.Reset();
    if (s.ofCapeBgra.empty() || s.ofCapeW <= 0 || s.ofCapeH <= 0) return false;
    return CreateTexSRV(dev.Get(), s.ofCapeBgra.data(), s.ofCapeW, s.ofCapeH, dst);
}
bool Renderer::SetCapeOF(const Skin& s) { return SetCapeOFSlot(0, s); }








bool Renderer::BuildWhite() {
    whiteSrv.Reset();
    D3D11_TEXTURE2D_DESC d{};
    d.Width = 1; d.Height = 1;
    d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const uint32_t px = 0xFFFFFFFFu;   
    D3D11_SUBRESOURCE_DATA init{ &px, 4, 0 };
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(dev->CreateTexture2D(&d, &init, &tex))) return false;
    return SUCCEEDED(dev->CreateShaderResourceView(tex.Get(), nullptr, &whiteSrv));
}



static std::wstring g_mcRoot;

void Renderer::SetMcRoot(const std::wstring& root) {
    g_mcRoot = root;
    while (!g_mcRoot.empty() && (g_mcRoot.back() == L'\\' || g_mcRoot.back() == L'/'))
        g_mcRoot.pop_back();   
}




static std::vector<uint8_t> g_jarBytes;
static mz_zip_archive g_jarZip{};
static std::wstring g_jarOpenRoot;

static bool ReadMcJarAsset(const wchar_t* root, const char* rel, std::vector<uint8_t>& out) {
    if (g_jarBytes.empty() || g_jarOpenRoot != root) {
        if (!g_jarBytes.empty()) { mz_zip_reader_end(&g_jarZip); g_jarZip = {}; g_jarBytes.clear(); }
        std::wstring jar = std::wstring(root) + L"\\versions\\26.1\\26.1.jar";
        HANDLE f = CreateFileW(jar.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER sz{};
        if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 0x40000000LL) { CloseHandle(f); return false; }
        g_jarBytes.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        BOOL ok = ReadFile(f, g_jarBytes.data(), (DWORD)g_jarBytes.size(), &got, nullptr);
        CloseHandle(f);
        if (!ok || (size_t)got != g_jarBytes.size()) { g_jarBytes.clear(); return false; }
        if (!mz_zip_reader_init_mem(&g_jarZip, g_jarBytes.data(), g_jarBytes.size(), 0)) {
            g_jarBytes.clear();
            return false;
        }
        g_jarOpenRoot = root;
    }
    int idx = mz_zip_reader_locate_file(&g_jarZip, rel, nullptr, 0);
    bool gotAsset = false;
    if (idx >= 0) {
        size_t asz = 0;
        void* buf = mz_zip_reader_extract_to_heap(&g_jarZip, idx, &asz, 0);
        if (buf && asz) {
            out.assign((uint8_t*)buf, (uint8_t*)buf + asz);
            gotAsset = true;
        }
        mz_free(buf);
    }
    return gotAsset;
}


bool ReadMcJarAssetShared(const wchar_t* root, const char* rel, std::vector<uint8_t>& out) {
    return ReadMcJarAsset(root, rel, out);
}


bool Renderer::LoadJarTexture(const char* rel, std::vector<uint8_t>& bgra, int& w, int& h) {
    if (g_mcRoot.empty() || !rel || !rel[0]) return false;
    std::vector<uint8_t> png;
    if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png)) return false;
    return LoadPngFromMemory(png.data(), png.size(), bgra, w, h);
}

void Renderer::ScanAsciiGlyphs() {
    
    int cell = asciiW / 16;            
    for (int code = 0; code < 256; ++code) {
        int cx = (code % 16) * cell, cy = (code / 16) * cell;
        int gw = 0;
        for (int x = 7; x >= 0 && gw == 0; --x)
            for (int y = 0; y < 8; ++y) {
                uint8_t a = ascii[(size_t)((cy + y) * asciiW + (cx + x)) * 4 + 3];
                if (a > 40) { gw = x + 1; break; }
            }
        glyphAdv[code] = (float)(gw + 1);
    }
    glyphAdv[L' '] = 4.0f;             
}

bool Renderer::LoadFontFromMc() {
    if (!ascii.empty()) return true;   
    if (g_mcRoot.empty()) return false;
    std::vector<uint8_t> png;
    if (!ReadMcJarAsset(g_mcRoot.c_str(), "assets/minecraft/textures/font/ascii.png", png))
        return false;
    std::vector<uint8_t> bgra; int w = 0, h = 0;
    if (!LoadPngFromMemory(png.data(), png.size(), bgra, w, h)) return false;
    ascii = std::move(bgra);
    asciiW = w; asciiH = h;
    ScanAsciiGlyphs();
    return true;
}





static void Rlog(const char* fmt, ...) {
    char path[MAX_PATH];
    GetTempPathA(MAX_PATH, path);
    strcat_s(path, "pet_fetch.log");
    FILE* f = nullptr;
    fopen_s(&f, path, "a");
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fclose(f);
}






static const char* const g_sideNames[Renderer::N_BLOCK_DEF] = {
    
    "grass_block_side", "stone", "dirt", "cobblestone",
    "oak_planks", "spruce_planks", "birch_planks", "jungle_planks",
    "acacia_planks", "dark_oak_planks", "mangrove_planks", "cherry_planks",
    "bamboo_planks", "bricks", "stone_bricks", "granite", "diorite", "andesite",
    "deepslate", "cobbled_deepslate", "deepslate_bricks", "deepslate_tiles",
    "sand", "red_sand", "sandstone", "red_sandstone", "gravel", "clay",
    "mud", "packed_mud", "mud_bricks", "obsidian", "bedrock",
    "netherrack", "nether_bricks", "red_nether_bricks", "blackstone",
    "basalt_side", "end_stone", "end_stone_bricks", "purpur_block",
    "quartz_block_side", "prismarine", "dark_prismarine", "copper_block",
    "coal_block", "iron_block", "gold_block", "diamond_block", "emerald_block",
    "lapis_block", "redstone_block",
    "coal_ore", "iron_ore", "copper_ore", "gold_ore", "redstone_ore",
    "lapis_ore", "diamond_ore", "emerald_ore",
    "tuff", "calcite", "dripstone_block", "smooth_stone",
    
    "moss_block", "hay_block_side", "melon_side", "pumpkin_side", "snow",
    "blue_ice", "packed_ice", "magma", "glowstone", "sea_lantern", "shroomlight",
    
    "white_wool", "orange_wool", "magenta_wool", "light_blue_wool", "yellow_wool",
    "lime_wool", "pink_wool", "gray_wool", "light_gray_wool", "cyan_wool",
    "purple_wool", "blue_wool", "brown_wool", "green_wool", "red_wool", "black_wool",
    "white_concrete", "orange_concrete", "magenta_concrete", "light_blue_concrete",
    "yellow_concrete", "lime_concrete", "pink_concrete", "gray_concrete",
    "light_gray_concrete", "cyan_concrete", "purple_concrete", "blue_concrete",
    "brown_concrete", "green_concrete", "red_concrete", "black_concrete",
    "white_terracotta", "orange_terracotta", "magenta_terracotta", "light_blue_terracotta",
    "yellow_terracotta", "lime_terracotta", "pink_terracotta", "gray_terracotta",
    "light_gray_terracotta", "cyan_terracotta", "purple_terracotta", "blue_terracotta",
    "brown_terracotta", "green_terracotta", "red_terracotta", "black_terracotta",
    
    "crafting_table_side", "furnace_side", "bookshelf", "tnt_side",
    
    "dirt",                        
                                   
    "dirt_path_side",              
    "oak_log",                     
    "stripped_oak_log",            
    
    
    
    "red_wool",                    
    "red_wool",                    
    "torch",                       
    "oak_planks",                  
                                   
};

struct TopEnt { int defId; const char* name; };
static const TopEnt g_topEnts[] = {
    { 0,   "grass_block_top" },   
    { 18,  "deepslate_top" },     { 24, "sandstone_top" },  { 25, "red_sandstone_top" },
    { 37,  "basalt_top" },        { 41, "quartz_block_top" },
    { 65,  "hay_block_top" },     { 66, "melon_top" },      { 67, "pumpkin_top" },
    { 123, "crafting_table_top" },{ 124, "furnace_top" },   { 126, "tnt_top" },
    { 125, "oak_planks" },        
    { 127, "farmland" },          { 128, "dirt_path_top" },
    { 129, "oak_log_top" },       { 130, "stripped_oak_log_top" },
};


struct FrontEnt { int defId; const char* name; };
static const FrontEnt g_frontEnts[] = {
    { 123, "crafting_table_front" },   
    { 124, "furnace_front" },          
};




static const char* const g_itemNames[Renderer::N_ITEM_DEF] = {
    "wooden_shovel", "wooden_pickaxe", "wooden_axe", "wooden_hoe",
    "stone_shovel", "stone_pickaxe", "stone_axe", "stone_hoe",
    "copper_shovel", "copper_pickaxe", "copper_axe", "copper_hoe",
    "iron_shovel", "iron_pickaxe", "iron_axe", "iron_hoe",
    "golden_shovel", "golden_pickaxe", "golden_axe", "golden_hoe",
    "diamond_shovel", "diamond_pickaxe", "diamond_axe", "diamond_hoe",
    "netherite_shovel", "netherite_pickaxe", "netherite_axe", "netherite_hoe",
    "wooden_sword", "stone_sword", "copper_sword", "iron_sword",
    "golden_sword", "diamond_sword", "netherite_sword",
    "wooden_spear", "stone_spear", "copper_spear", "iron_spear",
    "golden_spear", "diamond_spear", "netherite_spear",
    "mace", "trident", "bow", "arrow",
    "pig_spawn_egg", "cow_spawn_egg", "chicken_spawn_egg",
    "creeper_spawn_egg", "zombie_spawn_egg",
};

const char* Renderer::ItemDefName(int id) {
    int i = id - ITEM_BASE;
    if (i < 0 || i >= N_ITEM_DEF) return nullptr;
    return g_itemNames[i];
}
const char* Renderer::BlockDefName(int id) {
    if (id < 0 || id >= N_BLOCK_DEF) return nullptr;
    if (id == 131) return "red_bed";
    if (id == 132) return "red_bed_head";
    static thread_local char out[64];
    lstrcpynA(out, g_sideNames[id], 64);
    size_t n = strlen(out);
    if (n > 5 && strcmp(out + n - 5, "_side") == 0) out[n - 5] = 0;   
    return out;
}

bool Renderer::LoadBlockTextures() {
    if (g_mcRoot.empty()) { Rlog("[btex] skip: mc root empty"); return false; }
    if (nBtex == 0) {   
        for (int i = 0; i < N_BLOCK_DEF; ++i) { defTopIdx[i] = i; defFrontIdx[i] = i; }
        nBtex = N_BLOCK_DEF;
    }
    
    auto loadTex = [&](BlockTex& t, const char* name, bool tint) -> bool {
        if (!t.bgra.empty()) {
            if (dev && !t.srv && !CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv))
                return false;
            return true;
        }
        char rel[160];
        snprintf(rel, sizeof rel, "assets/minecraft/textures/block/%s.png", name);
        std::vector<uint8_t> png;
        if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png) ||
            !LoadPngFromMemory(png.data(), png.size(), t.bgra, t.w, t.h)) {
            Rlog("[btex] fail: %s", rel);
            return false;
        }
        if (tint) {   
            const float tr = 0x91 / 255.0f, tg = 0xBD / 255.0f, tb = 0x59 / 255.0f;
            for (size_t i = 0; i + 3 < t.bgra.size(); i += 4) {
                t.bgra[i + 0] = (uint8_t)(t.bgra[i + 0] * tb);
                t.bgra[i + 1] = (uint8_t)(t.bgra[i + 1] * tg);
                t.bgra[i + 2] = (uint8_t)(t.bgra[i + 2] * tr);
            }
        }
        if (dev && !CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv)) return false;
        t.vSpan = (t.h > t.w) ? (float)t.w / (float)t.h : 1.0f;   
        return true;
    };
    bool all = true;
    for (int i = 0; i < N_BLOCK_DEF; ++i)
        if (!loadTex(btex[i], g_sideNames[i], false)) all = false;
    
    
    
    
    for (const TopEnt& te : g_topEnts) {
        int found = -1;
        for (int i = 0; i < N_BLOCK_DEF; ++i)
            if (!strcmp(g_sideNames[i], te.name)) { found = i; break; }
        if (found >= 0) { defTopIdx[te.defId] = found; continue; }
        int slot = defTopIdx[te.defId];
        if (slot == te.defId) {   
            if (nBtex >= MAX_BLOCK_TEX) continue;
            slot = nBtex++;
        }
        loadTex(btex[slot], te.name, te.defId == 0);
        defTopIdx[te.defId] = slot;
    }
    
    for (const FrontEnt& fe : g_frontEnts) {
        int found = -1;
        for (int i = 0; i < N_BLOCK_DEF; ++i)
            if (!strcmp(g_sideNames[i], fe.name)) { found = i; break; }
        if (found >= 0) { defFrontIdx[fe.defId] = found; continue; }
        int slot = defFrontIdx[fe.defId];
        if (slot == fe.defId) {
            if (nBtex >= MAX_BLOCK_TEX) continue;
            slot = nBtex++;
        }
        loadTex(btex[slot], fe.name, false);
        defFrontIdx[fe.defId] = slot;
    }
    
    if (furnaceFrontLitIdx < 0 && nBtex < MAX_BLOCK_TEX) furnaceFrontLitIdx = nBtex++;
    if (furnaceFrontLitIdx >= 0) loadTex(btex[furnaceFrontLitIdx], "furnace_front_on", false);
    
    {
        char rel[160];
        if (hotbar.bgra.empty()) {
            strcpy_s(rel, "assets/minecraft/textures/gui/sprites/hud/hotbar.png");
            std::vector<uint8_t> png;
            if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png) ||
                !LoadPngFromMemory(png.data(), png.size(), hotbar.bgra, hotbar.w, hotbar.h)) {
                Rlog("[btex] fail: %s", rel); all = false;
            }
        }
        if (!hotbar.bgra.empty() && dev && !hotbar.srv)
            CreateTexSRV(dev.Get(), hotbar.bgra.data(), hotbar.w, hotbar.h, hotbar.srv);
        if (hotbarSel.bgra.empty()) {
            strcpy_s(rel, "assets/minecraft/textures/gui/sprites/hud/hotbar_selection.png");
            std::vector<uint8_t> png;
            if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png) ||
                !LoadPngFromMemory(png.data(), png.size(), hotbarSel.bgra, hotbarSel.w, hotbarSel.h)) {
                Rlog("[btex] fail: %s", rel); all = false;
            }
        }
        if (!hotbarSel.bgra.empty() && dev && !hotbarSel.srv)
            CreateTexSRV(dev.Get(), hotbarSel.bgra.data(), hotbarSel.w, hotbarSel.h, hotbarSel.srv);
    }
    
    {
        auto loadGui = [&](int idx, const char* path) {
            BlockTex& t = guiTex[idx];
            if (t.bgra.empty()) {
                std::vector<uint8_t> png;
                if (!ReadMcJarAsset(g_mcRoot.c_str(), path, png) ||
                    !LoadPngFromMemory(png.data(), png.size(), t.bgra, t.w, t.h)) {
                    Rlog("[btex] fail: %s", path); all = false; return;
                }
            }
            if (!t.bgra.empty() && dev && !t.srv)
                CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv);
        };
        loadGui(GT_ITEMS_BG, "assets/minecraft/textures/gui/container/creative_inventory/tab_items.png");
        loadGui(GT_INV_BG, "assets/minecraft/textures/gui/container/creative_inventory/tab_inventory.png");
        
        
        
        
        char rel[160];
        for (int i = 0; i < 7; ++i) {
            sprintf_s(rel, "assets/minecraft/textures/gui/sprites/container/creative_inventory/tab_top_selected_%d.png", i + 1);
            loadGui(GT_TOP_SEL + i, rel);
            sprintf_s(rel, "assets/minecraft/textures/gui/sprites/container/creative_inventory/tab_top_unselected_%d.png", i + 1);
            loadGui(GT_TOP_UNSEL + i, rel);
            sprintf_s(rel, "assets/minecraft/textures/gui/sprites/container/creative_inventory/tab_bottom_selected_%d.png", i + 1);
            loadGui(GT_BOT_SEL + i, rel);
            sprintf_s(rel, "assets/minecraft/textures/gui/sprites/container/creative_inventory/tab_bottom_unselected_%d.png", i + 1);
            loadGui(GT_BOT_UNSEL + i, rel);
        }
        loadGui(GT_SCROLLER, "assets/minecraft/textures/gui/sprites/container/creative_inventory/scroller.png");
        loadGui(GT_SCROLLER_DIS, "assets/minecraft/textures/gui/sprites/container/creative_inventory/scroller_disabled.png");
        loadGui(GT_TEXT_FIELD, "assets/minecraft/textures/gui/sprites/widget/text_field.png");
        loadGui(GT_TEXT_FIELD_HL, "assets/minecraft/textures/gui/sprites/widget/text_field_highlighted.png");
        
        loadGui(GT_SURV_INV, "assets/minecraft/textures/gui/container/inventory.png");     
        loadGui(GT_HEART_BG, "assets/minecraft/textures/gui/sprites/hud/heart/container.png");
        loadGui(GT_HEART_FULL, "assets/minecraft/textures/gui/sprites/hud/heart/full.png");
        loadGui(GT_HEART_HALF, "assets/minecraft/textures/gui/sprites/hud/heart/half.png");
        
        loadGui(GT_HEART_BG_BLINK, "assets/minecraft/textures/gui/sprites/hud/heart/container_blinking.png");
        loadGui(GT_HEART_FULL_BLINK, "assets/minecraft/textures/gui/sprites/hud/heart/full_blinking.png");
        loadGui(GT_HEART_HALF_BLINK, "assets/minecraft/textures/gui/sprites/hud/heart/half_blinking.png");
        loadGui(GT_FOOD_EMPTY, "assets/minecraft/textures/gui/sprites/hud/food_empty.png");
        loadGui(GT_FOOD_FULL, "assets/minecraft/textures/gui/sprites/hud/food_full.png");
        loadGui(GT_FOOD_HALF, "assets/minecraft/textures/gui/sprites/hud/food_half.png");
        loadGui(GT_ASCII_FONT, "assets/minecraft/textures/font/ascii.png");               
        loadGui(GT_XP_BG, "assets/minecraft/textures/gui/sprites/hud/experience_bar_background.png");
        loadGui(GT_XP_FILL, "assets/minecraft/textures/gui/sprites/hud/experience_bar_progress.png");
        
        loadGui(GT_CRAFTING, "assets/minecraft/textures/gui/container/crafting_table.png");
        loadGui(GT_FURNACE, "assets/minecraft/textures/gui/container/furnace.png");
        loadGui(GT_FURNACE_LIT, "assets/minecraft/textures/gui/sprites/container/furnace/lit_progress.png");
        loadGui(GT_FURNACE_BURN, "assets/minecraft/textures/gui/sprites/container/furnace/burn_progress.png");
        
        loadGui(GT_CHEST, "assets/minecraft/textures/gui/container/generic_54.png");
        
        {
            BlockTex& t = guiTex[GT_WHITE];
            if (t.bgra.empty()) { t.bgra.assign(4, 0xFF); t.w = 1; t.h = 1; }
            if (!t.srv && dev) CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv);
        }
    }
    
    
    
    for (int i = 0; i < 10; ++i) {
        BlockTex& t = destroyTex[i];
        if (t.bgra.empty()) {
            char rel[160];
            snprintf(rel, sizeof rel, "assets/minecraft/textures/block/destroy_stage_%d.png", i);
            std::vector<uint8_t> png;
            if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png) ||
                !LoadPngFromMemory(png.data(), png.size(), t.bgra, t.w, t.h)) {
                Rlog("[btex] fail: %s", rel);
                all = false;
            }
        }
        if (!t.bgra.empty() && dev && !t.srv)
            CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv);
    }
    
    
    {
        auto loadItem = [&](int i, const char* name) {
            BlockTex& t = itemTex[i];
            if (t.bgra.empty()) {
                char rel[160];
                snprintf(rel, sizeof rel, "assets/minecraft/textures/item/%s.png", name);
                std::vector<uint8_t> png;
                if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png) ||
                    !LoadPngFromMemory(png.data(), png.size(), t.bgra, t.w, t.h)) {
                    Rlog("[item] fail: %s", rel);
                    return;
                }
            }
            if (!t.bgra.empty() && dev && !t.srv)
                CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv);
        };
        for (int i = 0; i < N_ITEM_DEF; ++i) loadItem(i, g_itemNames[i]);
        
        for (int i = 0; i < N_NEW_ITEM_DEF; ++i) {
            const mc::ItemProps* ip = mc::ItemById(NEW_ITEM_BASE + i);
            BlockTex& t = newItemTex[i];
            if (!ip) continue;
            if (t.bgra.empty()) {
                char rel[160];
                snprintf(rel, sizeof rel, "assets/minecraft/textures/item/%s.png", ip->vanilla);
                std::vector<uint8_t> png;
                if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png) ||
                    !LoadPngFromMemory(png.data(), png.size(), t.bgra, t.w, t.h)) {
                    Rlog("[newitem] fail: %s", rel);
                    continue;
                }
            }
            if (!t.bgra.empty() && dev && !t.srv)
                CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv);
        }
        
        
        
        
        auto loadHeldTex = [&](BlockTex& t, const char* rel) {
            if (t.bgra.empty()) {
                std::vector<uint8_t> png;
                if (!ReadMcJarAsset(g_mcRoot.c_str(), rel, png) ||
                    !LoadPngFromMemory(png.data(), png.size(), t.bgra, t.w, t.h)) {
                    Rlog("[held] fail: %s", rel);
                    return;
                }
            }
            if (!t.bgra.empty() && dev && !t.srv)
                CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv);
        };
        loadHeldTex(tridentTex, "assets/minecraft/textures/entity/trident/trident.png");
        
        
        loadHeldTex(bedItemTex, "assets/minecraft/textures/entity/bed/red.png");
        
        
        loadHeldTex(bedTex, "assets/minecraft/textures/entity/bed/red.png");
        
        loadHeldTex(chestAtlas, "assets/minecraft/textures/entity/chest/normal.png");
        static const char* const kSpearMat[7] = {
            "wooden", "stone", "copper", "iron", "golden", "diamond", "netherite" };
        for (int m = 0; m < 7; ++m) {
            char rel[160];
            snprintf(rel, sizeof rel, "assets/minecraft/textures/item/%s_spear_in_hand.png", kSpearMat[m]);
            loadHeldTex(spearHeldTex[m], rel);
        }
        
        
        
        loadHeldTex(arrowsTex, "assets/minecraft/textures/entity/projectiles/arrow.png");
        for (int m = 0; m < 3; ++m) {
            char rel[160];
            snprintf(rel, sizeof rel, "assets/minecraft/textures/item/bow_pulling_%d.png", m);
            loadHeldTex(bowPullTex[m], rel);
        }
        
        loadHeldTex(critTex, "assets/minecraft/textures/particle/critical_hit.png");
    }
    Rlog("[btex] done: all=%d defs=%d texs=%d items=%d", all ? 1 : 0, N_BLOCK_DEF, nBtex,
         (int)(N_ITEM_DEF));
    return all;
}




bool Renderer::LoadMobTextures() {
    if (g_mcRoot.empty()) return false;
    static const char* const kPaths[Renderer::N_MOB_TEX] = {
        "assets/minecraft/textures/entity/pig/pig_temperate.png",
        "assets/minecraft/textures/entity/cow/cow_temperate.png",
        "assets/minecraft/textures/entity/chicken/chicken_temperate.png",
        "assets/minecraft/textures/entity/creeper/creeper.png",
        "assets/minecraft/textures/entity/zombie/zombie.png",
    };
    bool all = true;
    for (int i = 0; i < N_MOB_TEX; ++i) {
        BlockTex& t = mobTex[i];
        if (t.bgra.empty()) {
            std::vector<uint8_t> png;
            if (!ReadMcJarAsset(g_mcRoot.c_str(), kPaths[i], png) ||
                !LoadPngFromMemory(png.data(), png.size(), t.bgra, t.w, t.h)) {
                Rlog("[mob] fail: %s", kPaths[i]);
                all = false;
                continue;
            }
        }
        if (!t.bgra.empty() && dev && !t.srv)
            CreateTexSRV(dev.Get(), t.bgra.data(), t.w, t.h, t.srv);
    }
    return all;
}

bool Renderer::BuildNametag(const std::wstring& name, float fontSize) {
    tagW = tagH = 0; tagName.clear();
    if (name.empty()) return false;

    
    
    if (ascii.empty()) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring dir(exe);
        dir = dir.substr(0, dir.find_last_of(L'\\') + 1);
        Skin s;
        bool loaded = LoadFontFromMc();   
        if (!loaded) {   
            const wchar_t* cands[3] = { (dir + L"ascii_font.png").c_str(),
                                        (dir + L"..\\..\\ascii_font.png").c_str(),
                                        L"ascii_font.png" };
            for (const wchar_t* p : cands)
                if (LoadPngRGBA(p, s.bgra, s.w, s.h)) {
                    ascii = std::move(s.bgra);
                    asciiW = s.w; asciiH = s.h;
                    ScanAsciiGlyphs();
                    loaded = true;
                    break;
                }
        }
        if (!loaded) return false;
    }
    
    float fp = fontSize / 8.0f;
    float textW = 0;
    for (wchar_t ch : name) {
        int code = ch < 256 ? ch : L'?';
        textW += glyphAdv[code];
    }
    UINT bw = (UINT)std::ceil((textW + 2.0f) * fp);  
    UINT bh = (UINT)std::ceil(10.0f * fp);           
    tagFp = fp;
    tagName = name;
    if (!dev || !bw || !bh) { tagW = bw; tagH = bh; return false; }   

    
    
    std::vector<uint8_t> bits((size_t)bw * bh * 4, 0);
    const int SS = 3;
    int cell = asciiW / 16;
    for (UINT py = 0; py < bh; ++py)
        for (UINT px = 0; px < bw; ++px) {
            int hit = 0;
            for (int sy = 0; sy < SS; ++sy)
                for (int sx = 0; sx < SS; ++sx) {
                    float fx = (px + (sx + 0.5f) / SS - 0.5f) / fp - 1.0f;   
                    float fy = (py + (sy + 0.5f) / SS - 0.5f) / fp - 1.0f;
                    if (fy < 0.0f || fy >= 8.0f) continue;
                    int iy = (int)fy;
                    float adv = 0.0f;
                    for (wchar_t ch : name) {
                        int code = ch < 256 ? ch : L'?';
                        float a0 = adv, a1 = adv + glyphAdv[code];
                        if (fx >= a0 && fx < a1) {
                            int gw = (int)glyphAdv[code] - 1;
                            int lx = (int)(fx - a0);
                            if (code != L' ' && gw > 0 && lx >= 0 && lx < gw) {
                                int gx = (code % 16) * cell + lx, gy = (code / 16) * cell + iy;
                                if (ascii[((size_t)gy * asciiW + gx) * 4 + 3] > 40) ++hit;
                            }
                            break;
                        }
                        adv = a1;
                    }
                }
            uint8_t a = (uint8_t)(hit * 255 / (SS * SS));
            uint8_t* q = &bits[((size_t)py * bw + px) * 4];
            q[0] = q[1] = q[2] = 255; q[3] = a;
        }
    tagSrv.Reset();
    if (FAILED(CreateTexSRV(dev.Get(), bits.data(), (int)bw, (int)bh, tagSrv))) { tagW = tagH = 0; return false; }
    tagW = bw; tagH = bh;
    return true;
}





bool Renderer::BuildShadow() {
    shadowSrv.Reset();
    if (!d2d) return false;
    const UINT SZ = 64;
    D3D11_TEXTURE2D_DESC d{};
    d.Width = SZ; d.Height = SZ;
    d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(dev->CreateTexture2D(&d, nullptr, &tex))) return false;
    ComPtr<IDXGISurface> surf;
    tex.As(&surf);
    ComPtr<ID2D1Bitmap1> bmp;
    if (FAILED(d2d->CreateBitmapFromDxgiSurface(surf.Get(), nullptr, &bmp))) return false;
    d2d->SetTarget(bmp.Get());
    d2d->BeginDraw();
    d2d->Clear(D2D1_COLOR_F{ 0, 0, 0, 0 });
    D2D1_GRADIENT_STOP stops[2] = {
        { 0.0f, D2D1_COLOR_F{ 1, 1, 1, 0.85f } },
        { 1.0f, D2D1_COLOR_F{ 1, 1, 1, 0.0f } },
    };
    ComPtr<ID2D1GradientStopCollection> coll;
    d2d->CreateGradientStopCollection(stops, 2, &coll);
    D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES rg{ D2D1_POINT_2F{ SZ * 0.5f, SZ * 0.5f }, D2D1_POINT_2F{ SZ * 0.5f, SZ * 0.5f } };
    ComPtr<ID2D1RadialGradientBrush> brush;
    if (FAILED(d2d->CreateRadialGradientBrush(rg, coll.Get(), &brush))) { d2d->EndDraw(); return false; }
    D2D1_ELLIPSE el{ D2D1_POINT_2F{ SZ * 0.5f, SZ * 0.5f }, SZ * 0.5f, SZ * 0.5f };
    d2d->FillEllipse(el, brush.Get());
    if (FAILED(d2d->EndDraw())) return false;
    if (FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, &shadowSrv))) return false;
    return true;
}





void Renderer::BeginFrame() {
    shadowVerts.clear();
    meshVerts.clear();
    capeVerts.clear();
    capeOfThisFrame = false;
    for (int s = 0; s < N_SKIN_SLOTS; ++s) { meshSlotVerts[s].clear(); capeSlotVerts[s].clear(); capeSlotOf[s] = false; }
    tagVerts.clear();
    tagBgVerts.clear();
    for (auto& bv : blockVerts) bv.clear();
    for (auto& pv : partVerts) pv.clear();   
    overlayVerts.clear();
    uiHotVerts.clear();
    uiSelVerts.clear();
    for (auto& gv : guiVerts) gv.clear();
    for (auto& iv : itemVerts) iv.clear();   
    for (auto& iv : newItemVerts) iv.clear();
    bedItemVerts.clear();                    
    bedVerts.clear();                        
    chestVerts.clear();                      
    for (auto& dv : destroyVerts) dv.clear();
    for (auto& hv : heldVerts) hv.clear();   
    for (auto& hv : heldNewVerts) hv.clear(); 
    heldTridentVerts.clear();                
    arrowVerts.clear();                      
    critVerts.clear();                       
    for (auto& mv : mobVerts) mv.clear();    
    wSolidVerts.clear();                     
    wGlassVerts.clear();                     
    wDepthVerts.clear();                     
    speechVerts.clear();                     
    wTexGroups.clear();                      
    for (auto& bv : bowPullVerts) bv.clear();   
}

void Renderer::PushCape(const PartMesh& mesh, const Mat4& m, float zScale, bool of,
                        float r, float g, float b) {
    const int sk = (skinSlotCur >= 0 && skinSlotCur < N_SKIN_SLOTS) ? skinSlotCur : 0;
    if (sk != 0 && (of ? !capeOfSlotSrv[sk] : !capeSlotSrv[sk])) return;
    if (sk == 0 && (of ? !capeOfSrv : !capeSrv)) return;
    if (sk == 0) capeOfThisFrame = of; else capeSlotOf[sk] = of;
    std::vector<Vert>& out = (sk == 0) ? capeVerts : capeSlotVerts[sk];
    out.reserve(out.size() + mesh.verts.size());
    const size_t n = mesh.verts.size();
    for (size_t i = 0; i + 2 < n; i += 3) {   
        Vert tri[3]; bool ok = true;
        for (int k = 0; k < 3; ++k) {
            const MeshVert& mv = mesh.verts[i + k];
            Vec3 p = MatTransformPoint(m, mv.x, mv.y, mv.z);
            Vert v;
            v.u = mv.u; v.v = mv.v;
            v.r = mv.shade * r; v.g = mv.shade * g; v.b = mv.shade * b;
            v.a = hurtOverlay ? -1.0f : 1.0f;   
            ok = MapVert(p, zScale, v) && ok;
            tri[k] = v;
        }
        if (ok) out.insert(out.end(), tri, tri + 3);
    }
}

void Renderer::PushShadow(float cx, float cy, float w, float h, float alpha, float z) {
    if (!shadowSrv) return;
    const float W = (float)cw, H = (float)ch;
    float hx = w * 0.5f, hy = h * 0.5f;
    const float pos[4][2] = { { cx - hx, cy - hy }, { cx + hx, cy - hy },
                              { cx + hx, cy + hy }, { cx - hx, cy + hy } };
    const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };   
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;                            
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = v.g = v.b = 0.0f; v.a = alpha;   
        shadowVerts.push_back(v);
    }
}

void Renderer::PushBox(const PartMesh& mesh, const Mat4& m, float zScale,
                       float r, float g, float b) {
    const int sk = (skinSlotCur >= 0 && skinSlotCur < N_SKIN_SLOTS) ? skinSlotCur : 0;
    std::vector<Vert>& out = (sk == 0) ? meshVerts : meshSlotVerts[sk];
    out.reserve(out.size() + mesh.verts.size());
    const size_t n = mesh.verts.size();
    for (size_t i = 0; i + 2 < n; i += 3) {   
        Vert tri[3]; bool ok = true;
        for (int k = 0; k < 3; ++k) {
            const MeshVert& mv = mesh.verts[i + k];
            Vec3 p = MatTransformPoint(m, mv.x, mv.y, mv.z);
            Vert v;
            v.u = mv.u; v.v = mv.v;
            v.r = mv.shade * r; v.g = mv.shade * g; v.b = mv.shade * b;
            v.a = hurtOverlay ? -1.0f : 1.0f;   
            ok = MapVert(p, zScale, v) && ok;
            tri[k] = v;
        }
        if (ok) out.insert(out.end(), tri, tri + 3);
    }
}


void Renderer::PushMobBox(const PartMesh& mesh, const Mat4& m, float zScale, int texIdx,
                          float r, float g, float b, float zBase) {
    const float W = (float)cw, H = (float)ch;
    std::vector<Vert>& out = mobVerts[texIdx];
    out.reserve(out.size() + mesh.verts.size());
    for (const MeshVert& mv : mesh.verts) {
        Vec3 p = MatTransformPoint(m, mv.x, mv.y, mv.z);
        Vert v;
        v.x = 2.0f * p.x / W - 1.0f;
        v.y = 1.0f - 2.0f * p.y / H;
        v.z = zBase - p.z * zScale;
        v.u = mv.u; v.v = mv.v;
        v.r = mv.shade * r; v.g = mv.shade * g; v.b = mv.shade * b; v.a = 1.0f;
        out.push_back(v);
    }
}

void Renderer::PushWMobBox(const PartMesh& mesh, const Mat4& m, int texIdx,
                           float r, float g, float b) {
    if (!hasWvp) return;
    std::vector<Vert>& out = mobVerts[texIdx];
    out.reserve(out.size() + mesh.verts.size());
    const size_t n = mesh.verts.size();
    for (size_t i = 0; i + 2 < n; i += 3) {
        Vert tri[3]; bool ok = true;
        for (int k = 0; k < 3; ++k) {
            const MeshVert& mv = mesh.verts[i + k];
            Vec3 p = MatTransformPoint(m, mv.x, mv.y, mv.z);
            Vert v;
            v.u = mv.u; v.v = mv.v;
            v.r = mv.shade * r; v.g = mv.shade * g; v.b = mv.shade * b; v.a = 1.0f;
            ok = MapVert(p, 0.0f, v) && ok;
            tri[k] = v;
        }
        if (ok) out.insert(out.end(), tri, tri + 3);
    }
}



void Renderer::PushQuad(float x0, float y0, float x1, float y1, float z,
                        float r, float g, float b, float a) {
    const float W = (float)cw, H = (float)ch;
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = r; v.g = g; v.b = b; v.a = a;
        overlayVerts.push_back(v);
    }
}




void Renderer::PushUiTex(float x0, float y0, float x1, float y1, float z, int tex,
                         float u0, float v0, float u1, float v1, float a) {
    PushUiTexCol(x0, y0, x1, y1, z, tex, u0, v0, u1, v1, a, 1.0f, 1.0f, 1.0f);
}


void Renderer::PushUiTexCol(float x0, float y0, float x1, float y1, float z, int tex,
                            float u0, float v0, float u1, float v1, float a,
                            float r, float g, float b) {
    if (tex < 0 || tex >= N_GUI_TEX || !guiTex[tex].srv) return;
    const float W = (float)cw, H = (float)ch;
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float uv[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = r; v.g = g; v.b = b; v.a = a;
        guiVerts[tex].push_back(v);
    }
}


float Renderer::UiTextWidth(const char* s, float px) const {
    float w = 0.0f;
    if (!s) return 0.0f;
    for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
        float adv = glyphAdv[*p];
        if (adv <= 0.0f) adv = (*p == ' ') ? 4.0f : 6.0f;
        w += adv * px;
    }
    return w;
}



float Renderer::PushUiText(const char* s, float x, float y, float px, float z, float a,
                           float r, float g, float b, bool shadow) {
    if (!s || !*s || !guiTex[GT_ASCII_FONT].srv) return 0.0f;
    auto pass = [&](float ox, float oy, float cr, float cg, float cb) {
        float cx = x + ox;
        for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
            int code = *p;
            float adv = glyphAdv[code];
            if (adv <= 0.0f) adv = (code == ' ') ? 4.0f : 6.0f;
            if (code != ' ') {
                float cell = 1.0f / 16.0f;   
                float u0 = (float)(code % 16) * cell, v0 = (float)(code / 16) * cell;
                PushUiTexCol(cx, y + oy, cx + 8.0f * px, y + oy + 8.0f * px, z, GT_ASCII_FONT,
                             u0, v0, u0 + cell, v0 + cell, a, cr, cg, cb);
            }
            cx += adv * px;
        }
    };
    if (shadow) pass(px, px, r * 0.25f, g * 0.25f, b * 0.25f);
    pass(0.0f, 0.0f, r, g, b);
    return UiTextWidth(s, px);
}



void Renderer::PushNineSlice(float x0, float y0, float x1, float y1, float z, int tex, float gpx, float a) {
    if (tex < 0 || tex >= N_GUI_TEX || !guiTex[tex].srv) return;
    const BlockTex& t = guiTex[tex];
    const float bu = 1.0f / (float)t.w, bv = 1.0f / (float)t.h;   
    const float cx0 = x0 + gpx, cx1 = x1 - gpx, cy0 = y0 + gpx, cy1 = y1 - gpx;
    const float um = 1.0f - bu, vm = 1.0f - bv;
    PushUiTex(x0, y0, cx0, cy0, z, tex, 0, 0, bu, bv, a);      
    PushUiTex(cx1, y0, x1, cy0, z, tex, um, 0, 1, bv, a);      
    PushUiTex(x0, cy1, cx0, y1, z, tex, 0, vm, bu, 1, a);      
    PushUiTex(cx1, cy1, x1, y1, z, tex, um, vm, 1, 1, a);      
    PushUiTex(cx0, y0, cx1, cy0, z, tex, bu, 0, um, bv, a);    
    PushUiTex(cx0, cy1, cx1, y1, z, tex, bu, vm, um, 1, a);    
    PushUiTex(x0, cy0, cx0, cy1, z, tex, 0, bv, bu, vm, a);    
    PushUiTex(cx1, cy0, x1, cy1, z, tex, um, bv, 1, vm, a);    
    PushUiTex(cx0, cy0, cx1, cy1, z, tex, bu, bv, um, vm, a);  
}



void Renderer::PushBlockFace(float x0, float y0, float x1, float y1, float z,
                             float shade, int defId) {
    if (defId < 0 || defId >= N_BLOCK_DEF || !btex[defId].srv) return;
    const float W = (float)cw, H = (float)ch;
    const float vs = btex[defId].vSpan;   
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 * vs }, { 0, 1 * vs } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = v.g = v.b = shade; v.a = 1.0f;
        blockVerts[defId].push_back(v);
    }
}



void Renderer::PushBlockFaceV(float x0, float y0, float x1, float y1, float z,
                              const float v[4][3], int defId) {
    if (defId < 0 || defId >= N_BLOCK_DEF || !btex[defId].srv) return;
    const float W = (float)cw, H = (float)ch;
    const float vs = btex[defId].vSpan;   
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 * vs }, { 0, 1 * vs } };
    
    
    
    const int vmap[4] = { 3, 2, 1, 0 };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        Vert vtx;
        vtx.x = 2.0f * pos[k][0] / W - 1.0f;
        vtx.y = 1.0f - 2.0f * pos[k][1] / H;
        vtx.z = z;
        vtx.u = uv[k][0]; vtx.v = uv[k][1];
        vtx.r = v[vmap[k]][0]; vtx.g = v[vmap[k]][1]; vtx.b = v[vmap[k]][2]; vtx.a = 1.0f;
        blockVerts[defId].push_back(vtx);
    }
}



void Renderer::PushParticle(float x0, float y0, float x1, float y1, float z,
                            float u0, float v0, float u1, float v1, float shade, int defId) {
    if (defId < 0 || defId >= N_BLOCK_DEF || !btex[defId].srv) return;
    const float W = (float)cw, H = (float)ch;
    const float vs = btex[defId].vSpan;   
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float uv[4][2] = { { u0, v0 * vs }, { u1, v0 * vs }, { u1, v1 * vs }, { u0, v1 * vs } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = v.g = v.b = shade; v.a = 1.0f;
        partVerts[defId].push_back(v);
    }
}




void Renderer::PushCritParticle(float x0, float y0, float x1, float y1, float z,
                                float r, float g, float b) {
    if (!critTex.srv) return;
    const float W = (float)cw, H = (float)ch;
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;
        v.u = (k == 0 || k == 3) ? 0.0f : 1.0f;
        v.v = (k < 2) ? 0.0f : 1.0f;
        v.r = r; v.g = g; v.b = b; v.a = 1.0f;
        critVerts.push_back(v);
    }
}





void Renderer::PushLine(float x0, float y0, float x1, float y1, float z,
                        float r, float g, float b, float a) {
    const float W = (float)cw, H = (float)ch;
    float dx = x1 - x0, dy = y1 - y0;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-3f) return;
    float nx = -dy / len, ny = dx / len;             
    
    
    const float pos[4][2] = { { x0 - nx, y0 - ny }, { x1 - nx, y1 - ny },
                              { x1 + nx, y1 + ny }, { x0 + nx, y0 + ny } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;
        v.u = 0.5f; v.v = 0.5f;                      
        v.r = r; v.g = g; v.b = b; v.a = a;
        overlayVerts.push_back(v);
    }
}



void Renderer::PushUiSprite(float x0, float y0, float x1, float y1, float z,
                            float u0, float v0, float u1, float v1, int which, float a) {
    std::vector<Vert>* dst = nullptr;
    if (which == 0) { if (!hotbar.srv) return; dst = &uiHotVerts; }
    else if (which == 1) { if (!hotbarSel.srv) return; dst = &uiSelVerts; }
    else return;
    const float W = (float)cw, H = (float)ch;
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float uv[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };   
    for (int k : idx) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = z;
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = v.g = v.b = 1.0f; v.a = a;
        dst->push_back(v);
    }
}




namespace {
struct ChestQuad {
    float p[4][3];
    float u[4], v[4];
    int face;
};
void ChestEmitBox(std::vector<ChestQuad>& out,
                  float x0, float y0, float z0, float x1, float y1, float z1,
                  int tu, int tv, int w, int h, int d, bool hinged, float ang) {
    const float u0 = (float)tu, u1 = (float)(tu + d), u2 = (float)(tu + d + w);
    const float u22 = (float)(tu + d + 2 * w), u3 = (float)(tu + d + w + d);
    const float u4 = (float)(tu + 2 * d + 2 * w);
    const float v0 = (float)tv, v1 = (float)(tv + d), v2 = (float)(tv + d + h);
    auto add = [&](int face, const float pts[4][3], const float uvs[4][2]) {
        ChestQuad q{};
        q.face = face;
        for (int k = 0; k < 4; ++k) {
            float px = pts[k][0], py = pts[k][1], pz = pts[k][2];
            if (hinged && ang != 0.0f) {
                
                const float cs = std::cos(ang), sn = std::sin(ang);
                const float dy = py - 9.0f / 16.0f;
                const float dz = pz - 1.0f / 16.0f;
                py = 9.0f / 16.0f + dy * cs + dz * sn;
                pz = 1.0f / 16.0f - dy * sn + dz * cs;
            }
            q.p[k][0] = px; q.p[k][1] = py; q.p[k][2] = pz;
            q.u[k] = uvs[k][0] / 64.0f;
            q.v[k] = uvs[k][1] / 64.0f;
        }
        out.push_back(q);
    };
    const float S[4][3] = { { x0,y0,z1 },{ x1,y0,z1 },{ x1,y1,z1 },{ x0,y1,z1 } };
    const float SUV[4][2] = { { u4,v1 },{ u3,v1 },{ u3,v2 },{ u4,v2 } };
    add(0, S, SUV);
    const float N[4][3] = { { x1,y0,z0 },{ x0,y0,z0 },{ x0,y1,z0 },{ x1,y1,z0 } };
    const float NUV[4][2] = { { u2,v1 },{ u1,v1 },{ u1,v2 },{ u2,v2 } };
    add(1, N, NUV);
    const float W[4][3] = { { x0,y0,z0 },{ x0,y0,z1 },{ x0,y1,z1 },{ x0,y1,z0 } };
    const float WUV[4][2] = { { u1,v1 },{ u0,v1 },{ u0,v2 },{ u1,v2 } };
    add(2, W, WUV);
    const float E[4][3] = { { x1,y0,z1 },{ x1,y0,z0 },{ x1,y1,z0 },{ x1,y1,z1 } };
    const float EUV[4][2] = { { u3,v1 },{ u2,v1 },{ u2,v2 },{ u3,v2 } };
    add(3, E, EUV);
    const float U[4][3] = { { x1,y1,z0 },{ x0,y1,z0 },{ x0,y1,z1 },{ x1,y1,z1 } };
    const float UUV[4][2] = { { u22,v1 },{ u2,v1 },{ u2,v0 },{ u22,v0 } };
    add(4, U, UUV);
    const float D[4][3] = { { x1,y0,z1 },{ x0,y0,z1 },{ x0,y0,z0 },{ x1,y0,z0 } };
    const float DUV[4][2] = { { u2,v0 },{ u1,v0 },{ u1,v1 },{ u2,v1 } };
    add(5, D, DUV);
}
void BuildChestModel(std::vector<ChestQuad>& out, float open) {
    const float ang = std::clamp(open, 0.0f, 1.0f) * (3.14159265358979f * 0.5f);
    const float k = 1.0f / 16.0f;
    
    ChestEmitBox(out, 1 * k, 0.0f, 1 * k, 15 * k, 10 * k, 15 * k, 0, 19, 14, 10, 14, false, 0);
    
    ChestEmitBox(out, 1 * k, 9 * k, 1 * k, 15 * k, 14 * k, 15 * k, 0, 0, 14, 5, 14, true, ang);
    
    ChestEmitBox(out, 7 * k, 7 * k, 15 * k, 9 * k, 11 * k, 16 * k, 0, 0, 2, 4, 1, true, ang);
}

const float kChestShade[6] = { 0.8f, 0.8f, 0.6f, 0.6f, 1.0f, 0.5f };
}   





void Renderer::PushBlockIcon(float cx, float cy, float unit, int defId, float a, float z) {
    if (defId < 0 || defId >= N_BLOCK_DEF) return;
    if (defId == 133) {   
        
        std::vector<Vert>& dst = blockVerts[133];
        if (!btex[133].srv) return;
        const float W = (float)cw, H = (float)ch;
        const float hw = unit * 0.8f, hh = unit * 0.8f;
        const float lx[4] = { -hw, hw, hw, -hw };
        const float ly[4] = { -hh, -hh, hh, hh };
        const float uu[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
        const float vv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        static const int ord[6] = { 0, 2, 1, 0, 3, 2 };
        for (int k : ord) {
            Vert v;
            v.x = 2.0f * (cx + lx[k]) / W - 1.0f;
            v.y = 1.0f - 2.0f * (cy + ly[k]) / H;
            v.z = z;
            v.u = uu[k]; v.v = vv[k];
            v.r = v.g = v.b = 1.0f; v.a = a;
            dst.push_back(v);
        }
        return;
    }
    if (defId == 134) {
        
        
        
        
        if (hasWvp || !chestAtlas.srv) return;
        std::vector<ChestQuad> qs; qs.reserve(20);
        BuildChestModel(qs, 0.0f);
        const float W = (float)cw, H = (float)ch;
        const float c45 = 0.70710678f, c30 = 0.86602540f, s30 = 0.5f;
        static const int idx[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
        for (const ChestQuad& q : qs) {
            if (q.face != 4 && q.face != 0 && q.face != 2) continue;
            float px[4], py[4], pd[4];
            for (int k = 0; k < 4; ++k) {
                const float cx0 = q.p[k][0] - 0.5f;
                const float cy0 = q.p[k][1] - 0.5f;
                const float cz0 = q.p[k][2] - 0.5f;
                const float x1 = cx0 * c45 + cz0 * c45;    
                const float z1 = -cx0 * c45 + cz0 * c45;
                const float y2 = cy0 * c30 - z1 * s30;     
                const float z2 = cy0 * s30 + z1 * c30;     
                px[k] = x1 * unit;                         
                py[k] = -y2 * unit;
                pd[k] = z2;
            }
            const float shade = kChestShade[q.face];
            for (int ii : idx) {
                Vert v;
                v.x = 2.0f * (cx + px[ii]) / W - 1.0f;
                v.y = 1.0f - 2.0f * (cy + py[ii]) / H;
                
                
                v.z = z + (1.0f - pd[ii]) * 0.001f;
                v.u = q.u[ii]; v.v = q.v[ii];
                v.r = v.g = v.b = shade; v.a = a;
                chestVerts.push_back(v);
            }
        }
        return;
    }
    struct FC { float x, y, u, v; };   
    
    static const FC top[4] = {
        {  0.0f,     -0.78657f, 0, 1 }, {  0.70711f, -0.43301f, 0, 0 },
        {  0.0f,     -0.07946f, 1, 0 }, { -0.70711f, -0.43301f, 1, 1 } };
    
    static const FC north[4] = {
        {  0.70711f,  0.43301f, 1, 1 }, {  0.0f,      0.78657f, 0, 1 },
        {  0.0f,     -0.07946f, 0, 0 }, {  0.70711f, -0.43301f, 1, 0 } };
    
    static const FC east[4] = {
        {  0.0f,      0.78657f, 0, 1 }, { -0.70711f,  0.43301f, 1, 1 },
        { -0.70711f, -0.43301f, 1, 0 }, {  0.0f,     -0.07946f, 0, 0 } };
    struct Face { const FC* c; float shade; int bucket; };
    
    Face faces[3] = {
        { top,   1.0f, defTopIdx[defId] },
        { north, 0.8f, defFrontIdx[defId] },
        { east,  0.6f, defId } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (auto& f : faces) {
        std::vector<Vert>& dst = blockVerts[f.bucket];
        if (!btex[f.bucket].srv) continue;
        const float vs = btex[f.bucket].vSpan;   
        for (int k : idx) {
            Vert v;
            v.x = 2.0f * (cx + f.c[k].x * unit) / (float)cw - 1.0f;
            v.y = 1.0f - 2.0f * (cy + f.c[k].y * unit) / (float)ch;
            v.z = z;
            v.u = f.c[k].u; v.v = f.c[k].v * vs;
            v.r = v.g = v.b = f.shade; v.a = a;
            dst.push_back(v);
        }
    }
}



void Renderer::PushItemSprite(int id, float cx, float cy, float w, float a, float z, float rot) {
    int i = id - ITEM_BASE;
    bool isNew = (id >= NEW_ITEM_BASE && id < NEW_ITEM_BASE + N_NEW_ITEM_DEF);
    if (!isNew && (i < 0 || i >= N_ITEM_DEF)) return;
    int k = isNew ? (id - NEW_ITEM_BASE) : i;
    const BlockTex& t = isNew ? newItemTex[k] : itemTex[k];
    if (!t.srv) return;
    std::vector<Vert>& dst = isNew ? newItemVerts[k] : itemVerts[k];
    const float W = (float)cw, H = (float)ch;
    
    float uw = (t.w > 16) ? 16.0f / (float)t.w : 1.0f;
    float vh = (t.h > 16) ? 16.0f / (float)t.h : 1.0f;
    float cr = cosf(rot), sr = sinf(rot);
    float h = w * 0.5f;
    const float local[4][2] = { { -h, -h }, { h, -h }, { h, h }, { -h, h } };
    const float uv[4][2] = { { 0, 0 }, { uw, 0 }, { uw, vh }, { 0, vh } };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idx) {
        float lx = local[k][0], ly = local[k][1];
        Vert v;
        v.x = 2.0f * (cx + lx * cr - ly * sr) / W - 1.0f;
        v.y = 1.0f - 2.0f * (cy + lx * sr + ly * cr) / H;
        v.z = z;
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = v.g = v.b = 1.0f; v.a = a;
        dst.push_back(v);
    }
}



void Renderer::PushItemCrumb(int id, float x0, float y0, float x1, float y1, float z, float a,
                             float uoNorm, float voNorm) {
    int i = id - ITEM_BASE;
    bool isNew = (id >= NEW_ITEM_BASE && id < NEW_ITEM_BASE + N_NEW_ITEM_DEF);
    if (!isNew && (i < 0 || i >= N_ITEM_DEF)) return;
    int k = isNew ? (id - NEW_ITEM_BASE) : i;
    const BlockTex& t = isNew ? newItemTex[k] : itemTex[k];
    if (!t.srv) return;
    std::vector<Vert>& dst = isNew ? newItemVerts[k] : itemVerts[k];
    const float W = (float)cw, H = (float)ch;
    const float uw = (t.w > 16) ? 16.0f / (float)t.w : 1.0f;
    const float vh = (t.h > 16) ? 16.0f / (float)t.h : 1.0f;
    const float uL = (uoNorm + 0.25f) * uw;     
    const float uR = uoNorm * uw;               
    const float vT = voNorm * vh;               
    const float vB = (voNorm + 0.25f) * vh;     
    const float X[4] = { x0, x1, x1, x0 };
    const float Y[4] = { y0, y0, y1, y1 };
    const float U[4] = { uL, uR, uR, uL };
    const float V[4] = { vT, vT, vB, vB };
    const int idx[6] = { 0, 2, 1, 0, 3, 2 };
    for (int c : idx) {
        Vert v;
        v.x = 2.0f * X[c] / W - 1.0f;
        v.y = 1.0f - 2.0f * Y[c] / H;
        v.z = z;
        v.u = U[c]; v.v = V[c];
        v.r = v.g = v.b = 1.0f; v.a = a;
        dst.push_back(v);
    }
}







void Renderer::PushItemHeld(int id, const Mat4& m, float zScale, float a, float useSec,
                            float r, float g, float b) {
    int i = id - ITEM_BASE;
    const bool isNew = (id >= NEW_ITEM_BASE && id < NEW_ITEM_BASE + N_NEW_ITEM_DEF);
    const int kNew = isNew ? id - NEW_ITEM_BASE : -1;
    if (isNew) {
        if (!newItemTex[kNew].srv) return;
    } else if (i < 0 || i >= N_ITEM_DEF || !itemTex[i].srv) {
        return;
    }
    
    
    
    bool spearHeld = (!isNew && i >= 35 && i <= 41 && spearHeldTex[i - 35].srv);
    
    
    bool bowPull = (!isNew && i == 44 && useSec >= 0.0f);
    int pull = -1;
    if (bowPull) {
        pull = (useSec >= 0.9f) ? 2 : (useSec >= 0.65f ? 1 : 0);
        if (!bowPullTex[pull].srv) { bowPull = false; pull = -1; }   
    }
    const BlockTex& t = isNew ? newItemTex[kNew]
                      : spearHeld ? spearHeldTex[i - 35]
                      : bowPull ? bowPullTex[pull] : itemTex[i];
    
    std::vector<Vert>& heldDst = isNew ? heldNewVerts[kNew]
                              : (bowPull ? bowPullVerts[pull] : heldVerts[i]);
    
    float uw = spearHeld ? 1.0f : (t.w > 16 ? 16.0f / (float)t.w : 1.0f);
    float vh = spearHeld ? 1.0f : (t.h > 16 ? 16.0f / (float)t.h : 1.0f);
    
    
    const float MS = spearHeld ? 32.0f : 16.0f;
    
    
    const float fP[4][3] = {
        { 0, 1, 0.53125f }, { 0, 0, 0.53125f }, { 1, 0, 0.53125f }, { 1, 1, 0.53125f } };
    const float fUV[4][2] = { { 0, 0 }, { 0, vh }, { uw, vh }, { uw, 0 } };
    
    
    
    const float bP[4][3] = {
        { 1, 1, 0.46875f }, { 1, 0, 0.46875f }, { 0, 0, 0.46875f }, { 0, 1, 0.46875f } };
    const float bUV[4][2] = { { uw, 0 }, { uw, vh }, { 0, vh }, { 0, 0 } };
    
    
    auto emit = [&](const float P[4][3], const float UV[4][2], float shade) {
        static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
        Vec3 p[4];
        for (int k = 0; k < 4; ++k) p[k] = MatTransformPoint(m, P[k][0], P[k][1], P[k][2]);
        for (int t = 0; t < 12; t += 3) {   
            Vert tri[3]; bool ok = true;
            for (int j = 0; j < 3; ++j) {
                int k = ord[t + j];
                Vert v;
                v.u = UV[k][0]; v.v = UV[k][1];
                v.r = shade * r; v.g = shade * g; v.b = shade * b; v.a = a;   
                ok = MapVert(p[k], zScale, v) && ok;
                tri[j] = v;
            }
            if (ok) heldDst.insert(heldDst.end(), tri, tri + 3);
        }
    };
    emit(fP, fUV, 0.8f);   
    emit(bP, bUV, 0.8f);   
    
    
    
    const int ew = t.w < (int)MS ? t.w : (int)MS, eh = t.h < (int)MS ? t.h : (int)MS;
    auto opaque = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= ew || y >= eh) return false;  
        return t.bgra[(size_t)(y * t.w + x) * 4 + 3] != 0;       
    };
    
    
    
    static const int FI[6][4][3] = {
        { {0,0,1},{0,0,0},{1,0,0},{1,0,1} },   
        { {0,1,0},{0,1,1},{1,1,1},{1,1,0} },   
        { {1,1,0},{1,0,0},{0,0,0},{0,1,0} },   
        { {0,1,1},{0,0,1},{1,0,1},{1,1,1} },   
        { {0,1,0},{0,0,0},{0,0,1},{0,1,1} },   
        { {1,1,1},{1,0,1},{1,0,0},{1,1,0} },   
    };
    for (int y = 0; y < eh; ++y) for (int x = 0; x < ew; ++x) {
        if (!opaque(x, y)) continue;
        for (int d = 0; d < 4; ++d) {           
            int nx = x + (d == 3) - (d == 2);   
            int ny = y + (d == 1) - (d == 0);   
            if (opaque(nx, ny)) continue;
            float u0 = x + 0.1f, u1 = x + 0.9f;
            float v0 = (d <= 1) ? y + 0.1f : y + 0.9f;   
            float v1 = (d <= 1) ? y + 0.9f : y + 0.1f;
            float sx = (float)x, sy = (float)y, ex = (float)x, ey = (float)y;
            if (d == 0)      { ex += 1; }                              
            else if (d == 1) { ex += 1; sy += 1; ey += 1; }            
            else if (d == 2) { ey += 1; }                              
            else             { sx += 1; ex += 1; ey += 1; }            
            sy = MS - sy; ey = MS - ey;                                
            float fx, fy, fz, gx, gy, gz;                              
            if (d == 0)      { fx = sx; fy = sy; fz = 7.5f; gx = ex; gy = sy; gz = 8.5f; }
            else if (d == 1) { fx = sx; fy = ey; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            else if (d == 2) { fx = sx; fy = sy; fz = 7.5f; gx = sx; gy = ey; gz = 8.5f; }
            else             { fx = ex; fy = sy; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            const int row = (d == 0) ? 1 : (d == 1) ? 0 : (d == 2) ? 5 : 4; 
            float P[4][3], UV[4][2];
            for (int k = 0; k < 4; ++k) {
                float X = FI[row][k][0] ? gx : fx;
                float Y = FI[row][k][1] ? gy : fy;
                float Z = FI[row][k][2] ? gz : fz;
                P[k][0] = X / MS;                   
                P[k][1] = Y / MS;
                
                
                
                P[k][2] = Z / 16.0f;
                UV[k][0] = ((k < 2) ? u0 : u1) / MS * uw;
                UV[k][1] = ((k == 0 || k == 3) ? v0 : v1) / MS * vh;
            }
            emit(P, UV, (d == 0) ? 1.0f : (d == 1) ? 0.5f : 0.6f);  
        }
    }
}






void Renderer::PushBlockHeld(int defId, const Mat4& m, float zScale, float a,
                             float r, float g, float b) {
    if (defId < 0 || defId >= N_BLOCK_DEF || !btex[defId].srv) return;
    if (defId == 133) {
        
        
        EmitGeneratedHeld(btex[133], blockVerts[133], m, zScale, a, r, g, b);
        return;
    }
    static const int FI[6][4][3] = {
        { {0,0,1},{0,0,0},{1,0,0},{1,0,1} },   
        { {0,1,0},{0,1,1},{1,1,1},{1,1,0} },   
        { {1,1,0},{1,0,0},{0,0,0},{0,1,0} },   
        { {0,1,1},{0,0,1},{1,0,1},{1,1,1} },   
        { {0,1,0},{0,0,0},{0,0,1},{0,1,1} },   
        { {1,1,1},{1,0,1},{1,0,0},{1,1,0} },   
    };
    static const float SH[6] = { 0.5f, 1.0f, 0.8f, 0.8f, 0.6f, 0.6f };
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    for (int f = 0; f < 6; ++f) {
        int bucket = (f == 1) ? defTopIdx[defId] : (f == 2) ? defFrontIdx[defId] : defId;   
        const BlockTex& t = btex[bucket];
        if (!t.srv) continue;
        const float vs = t.vSpan;
        Vec3 p[4];
        for (int k = 0; k < 4; ++k)
            p[k] = MatTransformPoint(m, (float)FI[f][k][0], (float)FI[f][k][1], (float)FI[f][k][2]);
        for (int t2 = 0; t2 < 12; t2 += 3) {   
            Vert tri[3]; bool ok = true;
            for (int j = 0; j < 3; ++j) {
                int k = ord[t2 + j];
                Vert v;
                v.u = (k < 2) ? 0.0f : 1.0f;
                v.v = ((k == 0 || k == 3) ? 0.0f : 1.0f) * vs;
                v.r = SH[f] * r; v.g = SH[f] * g; v.b = SH[f] * b; v.a = a;
                ok = MapVert(p[k], zScale, v) && ok;
                tri[j] = v;
            }
            if (ok) blockVerts[bucket].insert(blockVerts[bucket].end(), tri, tri + 3);
        }
    }
}









void Renderer::PushTridentHeld(const Mat4& m, float zScale, float a,
                               float lr, float lg, float lb) {
    if (!tridentTex.srv) return;
    struct Box { float x, y, z, w, h, d; int u, v; bool mirror; };
    static const Box boxes[5] = {
        { -0.5f,  2.0f, -0.5f, 1.0f, 25.0f, 1.0f, 0, 6, false },   
        { -1.5f,  0.0f, -0.5f, 3.0f,  2.0f, 1.0f, 4, 0, false },   
        { -2.5f, -3.0f, -0.5f, 1.0f,  4.0f, 1.0f, 4, 3, false },   
        { -0.5f, -4.0f, -0.5f, 1.0f,  4.0f, 1.0f, 0, 0, false },   
        {  1.5f, -3.0f, -0.5f, 1.0f,  4.0f, 1.0f, 4, 3, true  },   
    };
    const float TS = 32.0f;   
    const float W = (float)cw, H = (float)ch;
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    for (const Box& b : boxes) {
        float minX = b.x, maxX = b.x + b.w;
        if (b.mirror) { float tmp = minX; minX = maxX; maxX = tmp; }   
        float minY = b.y, maxY = b.y + b.h, minZ = b.z, maxZ = b.z + b.d;
        
        const float C[8][3] = {
            { minX, minY, minZ }, { maxX, minY, minZ }, { maxX, maxY, minZ }, { minX, maxY, minZ },  
            { minX, minY, maxZ }, { maxX, minY, maxZ }, { maxX, maxY, maxZ }, { minX, maxY, maxZ },  
        };
        
        float u0 = (float)b.u,          u1 = (float)b.u + b.d,
              u2 = (float)b.u + b.d + b.w, u22 = u2 + b.w,
              u3 = u2 + b.d,            u4 = u3 + b.w;
        float v0 = (float)b.v, v1 = v0 + b.d, v2 = v1 + b.h;
        
        
        struct Face { int q[4]; float uv[4][2]; float shade; };
        const Face faces[6] = {
            { { 5, 4, 0, 1 }, { { u2, v0 }, { u1, v0 }, { u1, v1 }, { u2, v1 } }, 0.5f },  
            { { 2, 3, 7, 6 }, { { u22, v1 }, { u2, v1 }, { u2, v0 }, { u22, v0 } }, 1.0f },
            { { 0, 4, 7, 3 }, { { u1, v1 }, { u0, v1 }, { u0, v2 }, { u1, v2 } }, 0.6f },  
            { { 1, 0, 3, 2 }, { { u2, v1 }, { u1, v1 }, { u1, v2 }, { u2, v2 } }, 0.8f },  
            { { 5, 1, 2, 6 }, { { u3, v1 }, { u2, v1 }, { u2, v2 }, { u3, v2 } }, 0.6f },  
            { { 4, 5, 6, 7 }, { { u4, v1 }, { u3, v1 }, { u3, v2 }, { u4, v2 } }, 0.8f },  
        };
        for (const Face& f : faces) {
            Vec3 p[4];
            for (int k = 0; k < 4; ++k) {
                p[k] = MatTransformPoint(m, C[f.q[k]][0], C[f.q[k]][1], C[f.q[k]][2]);
            }
            for (int t2 = 0; t2 < 12; t2 += 3) {   
                Vert tri[3]; bool ok = true;
                for (int j = 0; j < 3; ++j) {
                    int k = ord[t2 + j];
                    Vert v;
                    v.u = f.uv[k][0] / TS; v.v = f.uv[k][1] / TS;
                    v.r = f.shade * lr; v.g = f.shade * lg; v.b = f.shade * lb; v.a = a;
                    ok = MapVert(p[k], zScale, v) && ok;
                    tri[j] = v;
                }
                if (ok) heldTridentVerts.insert(heldTridentVerts.end(), tri, tri + 3);
            }
        }
    }
}






bool Renderer::WProject(float x, float y, float z, Vert& v) const {
    float px = wvp.m[0] * x + wvp.m[1] * y + wvp.m[2] * z + wvp.m[3];
    float py = wvp.m[4] * x + wvp.m[5] * y + wvp.m[6] * z + wvp.m[7];
    float pz = wvp.m[8] * x + wvp.m[9] * y + wvp.m[10] * z + wvp.m[11];
    float pw = wvp.m[12] * x + wvp.m[13] * y + wvp.m[14] * z + wvp.m[15];
    if (pw < 0.01f) return false;    
    v.x = px; v.y = py; v.z = pz; v.w = pw;   
    return true;
}



bool Renderer::MapVert(const Vec3& p, float zScale, Vert& v) {
    if (hasWvp && !wFlat) return WProject(p.x, p.y, p.z, v);
    const float W = (float)cw, H = (float)ch;
    v.x = 2.0f * p.x / W - 1.0f;
    v.y = 1.0f - 2.0f * p.y / H;
    v.z = 0.5f - p.z * zScale;
    v.w = 1.0f;
    return true;
}




void Renderer::WClippedPoly(const Vert* in, int n, std::vector<Vert>& out) {
    if (!hasWvp || n < 3 || n > 8) return;
    struct CV { float x, y, z, w, u, v, r, g, b, a; };
    const float EPS = 0.01f;
    CV src[8], dst[8];
    for (int i = 0; i < n; ++i) {
        const Vert& p = in[i];
        src[i].x = wvp.m[0] * p.x + wvp.m[1] * p.y + wvp.m[2] * p.z + wvp.m[3];
        src[i].y = wvp.m[4] * p.x + wvp.m[5] * p.y + wvp.m[6] * p.z + wvp.m[7];
        src[i].z = wvp.m[8] * p.x + wvp.m[9] * p.y + wvp.m[10] * p.z + wvp.m[11];
        src[i].w = wvp.m[12] * p.x + wvp.m[13] * p.y + wvp.m[14] * p.z + wvp.m[15];
        src[i].u = p.u; src[i].v = p.v;
        src[i].r = p.r; src[i].g = p.g; src[i].b = p.b; src[i].a = p.a;
    }
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const CV& A = src[i];
        const CV& B = src[(i + 1) % n];
        bool inA = A.w >= EPS, inB = B.w >= EPS;
        if (inA) dst[m++] = A;
        if (inA != inB) {
            float t = (EPS - A.w) / (B.w - A.w);
            CV I;
            I.x = A.x + (B.x - A.x) * t; I.y = A.y + (B.y - A.y) * t;
            I.z = A.z + (B.z - A.z) * t; I.w = EPS;
            I.u = A.u + (B.u - A.u) * t; I.v = A.v + (B.v - A.v) * t;
            I.r = A.r + (B.r - A.r) * t; I.g = A.g + (B.g - A.g) * t;
            I.b = A.b + (B.b - A.b) * t; I.a = A.a + (B.a - A.a) * t;
            if (m < 8) dst[m++] = I;
        }
    }
    if (m < 3) return;
    auto emit = [&](const CV& c) {
        Vert v;
        v.x = c.x; v.y = c.y; v.z = c.z; v.w = c.w;
        v.u = c.u; v.v = c.v;
        v.r = c.r; v.g = c.g; v.b = c.b; v.a = c.a;
        out.push_back(v);
    };
    for (int i = 1; i + 1 < m; ++i) {   
        emit(dst[0]); emit(dst[i]); emit(dst[i + 1]);
    }
}


void Renderer::WTri(const Vert* tri, std::vector<Vert>& out) {
    WClippedPoly(tri, 3, out);
}




void Renderer::PushWFaces(std::vector<Vert>& out, float x0, float y0, float z0,
                          float x1, float y1, float z1, float r, float g, float b, float a, int defId,
                          float lr, float lg, float lb, const float (*vvc)[4][3],
                          std::vector<Vert>* topOut, std::vector<Vert>* frontOut, unsigned faceMask,
                          int frontBucketOverride) {
    if (!hasWvp) return;
    static const float SH[6] = { 1.0f, 0.5f, 0.8f, 0.8f, 0.6f, 0.6f };  
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    
    
    static const float UVF[6][4][2] = {
        { { 0,0 },{ 1,0 },{ 1,1 },{ 0,1 } },   
        { { 0,0 },{ 1,0 },{ 1,1 },{ 0,1 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
    };
    const float F[6][4][3] = {
        { { x0,y1,z1 },{ x1,y1,z1 },{ x1,y1,z0 },{ x0,y1,z0 } },   
        { { x0,y0,z0 },{ x1,y0,z0 },{ x1,y0,z1 },{ x0,y0,z1 } },   
        { { x0,y0,z1 },{ x1,y0,z1 },{ x1,y1,z1 },{ x0,y1,z1 } },   
        { { x1,y0,z0 },{ x0,y0,z0 },{ x0,y1,z0 },{ x1,y1,z0 } },   
        { { x1,y0,z1 },{ x1,y0,z0 },{ x1,y1,z0 },{ x1,y1,z1 } },   
        { { x0,y0,z0 },{ x0,y0,z1 },{ x0,y1,z1 },{ x0,y1,z0 } },   
    };
    for (int f = 0; f < 6; ++f) {
        if (!(faceMask & (1u << f))) continue;       
        if (vvc && vvc[f][0][0] < -0.5f) continue;   
        float cr, cg, cb, ca, vs = 1.0f;
        if (defId >= 0) {
            int frontB = (frontBucketOverride >= 0) ? frontBucketOverride : defFrontIdx[defId];
            int bucket = (f == 0) ? defTopIdx[defId] : (f == 3) ? frontB : defId;   
            if (!btex[bucket].srv) continue;
            vs = btex[bucket].vSpan;
            cr = SH[f] * lr; cg = SH[f] * lg; cb = SH[f] * lb; ca = 1.0f;
        } else {
            cr = r * SH[f] * lr; cg = g * SH[f] * lg; cb = b * SH[f] * lb; ca = a;
        }
        Vert seq[12]; int n = 0;   
        for (int t2 = 0; t2 < 12; ++t2) {
            int k = ord[t2];
            Vert& v = seq[n++];
            v.x = F[f][k][0]; v.y = F[f][k][1]; v.z = F[f][k][2];
            v.u = UVF[f][k][0]; v.v = UVF[f][k][1] * vs;
            if (vvc) { v.r = vvc[f][k][0] * SH[f] * lr; v.g = vvc[f][k][1] * SH[f] * lg; v.b = vvc[f][k][2] * SH[f] * lb; }
            else     { v.r = cr; v.g = cg; v.b = cb; }
            v.a = ca;
        }
        std::vector<Vert>& dst = (topOut && f == 0 && defId >= 0) ? *topOut :
                                 (frontOut && f == 3 && defId >= 0) ? *frontOut : out;
        WTri(seq, dst); WTri(seq + 3, dst); WTri(seq + 6, dst); WTri(seq + 9, dst);
    }
}



void Renderer::PushWBox(const PartMesh& mesh, const Mat4& m, float lr, float lg, float lb) {
    if (!hasWvp) return;
    PushBox(mesh, m, 0.0f, lr, lg, lb);
}


void Renderer::PushWCape(const PartMesh& mesh, const Mat4& m, bool of) {
    if (!hasWvp) return;
    PushCape(mesh, m, 0.0f, of, 1.0f, 1.0f, 1.0f);
}


void Renderer::PushWSolidBox(float x0, float y0, float z0, float x1, float y1, float z1,
                             float r, float g, float b, float a) {
    if (!hasWvp) return;
    wSolidVerts.reserve(wSolidVerts.size() + 36);
    PushWFaces(wSolidVerts, x0, y0, z0, x1, y1, z1, r, g, b, a, -1);
}


void Renderer::PushWGlassBox(float x0, float y0, float z0, float x1, float y1, float z1,
                             float r, float g, float b, float a, unsigned faceMask) {
    if (!hasWvp) return;
    wGlassVerts.reserve(wGlassVerts.size() + 36);
    PushWFaces(wGlassVerts, x0, y0, z0, x1, y1, z1, r, g, b, a, -1,
               1.0f, 1.0f, 1.0f, nullptr, nullptr, nullptr, faceMask);
}







void Renderer::PushWTorchWorld(std::vector<Vert>& dst, float x0, float y0, float z0,
                               float x1, float y1, float z1, float lr, float lg, float lb,
                               const float (*vvc)[4][3], int torchAttach) {
    if (!hasWvp || !btex[133].srv) return;
    const float vs = btex[133].vSpan;
    const bool wall = (torchAttach == 1 || torchAttach == 2);
    const float u0 = 7.0f / 16.0f, u1 = 9.0f / 16.0f;
    const float vSide0 = 6.0f / 16.0f, vSide1 = 1.0f;
    const float vUp0 = 6.0f / 16.0f, vUp1 = 8.0f / 16.0f;
    const float vDn0 = 13.0f / 16.0f, vDn1 = 15.0f / 16.0f;

    
    auto toW = [&](float lx, float ly, float lz, float& wx, float& wy, float& wz) {
        float X = lx, Y = ly, Z = lz;
        if (wall) {
            const float k = 22.5f * 3.14159265358979323846f / 180.0f;
            const float cs = cosf(k), sn = sinf(k);
            const float dx = X, dy = Y - 3.5f / 16.0f;
            
            const float rx = dx * cs + dy * sn;      
            const float ry = -dx * sn + dy * cs;
            X = rx;
            Y = 3.5f / 16.0f + ry;
            if (torchAttach == 2) X = 1.0f - X;      
        }
        wx = x0 + X * (x1 - x0);
        wy = y0 + Y * (y1 - y0);
        wz = z0 + Z * (z1 - z0);
    };
    auto face = [&](int f,
                    float ax, float ay, float az, float au, float av,
                    float bx, float by, float bz, float bu, float bv,
                    float cx2, float cy2, float cz2, float cu, float cv,
                    float dx, float dy, float dz, float du, float dv) {
        float px[4], py[4], pz[4];
        const float L[4][3] = { {ax,ay,az}, {bx,by,bz}, {cx2,cy2,cz2}, {dx,dy,dz} };
        for (int k = 0; k < 4; ++k) toW(L[k][0], L[k][1], L[k][2], px[k], py[k], pz[k]);
        Vert q[4] = {
            { px[0], py[0], pz[0], au, av * vs, 0, 0, 0, 1.0f },
            { px[1], py[1], pz[1], bu, bv * vs, 0, 0, 0, 1.0f },
            { px[2], py[2], pz[2], cu, cv * vs, 0, 0, 0, 1.0f },
            { px[3], py[3], pz[3], du, dv * vs, 0, 0, 0, 1.0f },
        };
        for (int k = 0; k < 4; ++k) {   
            if (vvc) {
                q[k].r = vvc[f][k][0] * lr;
                q[k].g = vvc[f][k][1] * lg;
                q[k].b = vvc[f][k][2] * lb;
            } else {
                q[k].r = lr; q[k].g = lg; q[k].b = lb;
            }
        }
        static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
        Vert seq[12];
        for (int t = 0; t < 12; ++t) seq[t] = q[ord[t]];
        WTri(seq, dst); WTri(seq + 3, dst); WTri(seq + 6, dst); WTri(seq + 9, dst);
    };

    
    const float lx0 = wall ? (-1.0f / 16.0f) : (7.0f / 16.0f);
    const float lx1 = wall ? (1.0f / 16.0f) : (9.0f / 16.0f);
    const float ly0 = wall ? (3.5f / 16.0f) : 0.0f;
    const float ly1 = wall ? (13.5f / 16.0f) : (10.0f / 16.0f);
    const float lz0 = 7.0f / 16.0f, lz1 = 9.0f / 16.0f;
    
    face(3, lx1, ly0, lz0, u1, vSide1, lx0, ly0, lz0, u0, vSide1,
            lx0, ly1, lz0, u0, vSide0, lx1, ly1, lz0, u1, vSide0);
    
    face(2, lx0, ly0, lz1, u0, vSide1, lx1, ly0, lz1, u1, vSide1,
            lx1, ly1, lz1, u1, vSide0, lx0, ly1, lz1, u0, vSide0);
    
    face(4, lx1, ly0, lz1, u1, vSide1, lx1, ly0, lz0, u0, vSide1,
            lx1, ly1, lz0, u0, vSide0, lx1, ly1, lz1, u1, vSide0);
    
    face(5, lx0, ly0, lz0, u1, vSide1, lx0, ly0, lz1, u0, vSide1,
            lx0, ly1, lz1, u0, vSide0, lx0, ly1, lz0, u1, vSide0);
    
    face(0, lx0, ly1, lz1, u0, vUp0, lx1, ly1, lz1, u1, vUp0,
            lx1, ly1, lz0, u1, vUp1, lx0, ly1, lz0, u0, vUp1);
    face(1, lx0, ly0, lz0, u0, vDn0, lx1, ly0, lz0, u1, vDn0,
            lx1, ly0, lz1, u1, vDn1, lx0, ly0, lz1, u0, vDn1);
}


void Renderer::PushWBlock(float x0, float y0, float z0, float x1, float y1, float z1, int defId,
                          float lr, float lg, float lb, bool furnaceLit, int torchAttach) {
    if (defId < 0 || defId >= N_BLOCK_DEF || !btex[defId].srv) return;
    if (defId == 133) {
        blockVerts[133].reserve(blockVerts[133].size() + 96);
        PushWTorchWorld(blockVerts[133], x0, y0, z0, x1, y1, z1, lr, lg, lb, nullptr, torchAttach);
        return;
    }
    blockVerts[defId].reserve(blockVerts[defId].size() + 30);
    int top = defTopIdx[defId], front = defFrontIdx[defId], frontOverride = -1;
    if (furnaceLit && furnaceFrontLitIdx >= 0 && btex[furnaceFrontLitIdx].srv) {
        front = furnaceFrontLitIdx;
        frontOverride = furnaceFrontLitIdx;
    }
    if (btex[top].srv) blockVerts[top].reserve(blockVerts[top].size() + 6);
    if (front != defId && btex[front].srv) blockVerts[front].reserve(blockVerts[front].size() + 6);
    PushWFaces(blockVerts[defId], x0, y0, z0, x1, y1, z1, 1.0f, 1.0f, 1.0f, 1.0f, defId,
               lr, lg, lb, nullptr, &blockVerts[top], &blockVerts[front], 0x3Fu, frontOverride);
}


void Renderer::PushWBlockV(float x0, float y0, float z0, float x1, float y1, float z1, int defId,
                           const float vc[6][4][3], bool furnaceLit, int torchAttach) {
    if (defId < 0 || defId >= N_BLOCK_DEF || !btex[defId].srv) return;
    if (defId == 133) {
        blockVerts[133].reserve(blockVerts[133].size() + 96);
        PushWTorchWorld(blockVerts[133], x0, y0, z0, x1, y1, z1, 1.0f, 1.0f, 1.0f, vc, torchAttach);
        return;
    }
    blockVerts[defId].reserve(blockVerts[defId].size() + 30);
    int top = defTopIdx[defId], front = defFrontIdx[defId], frontOverride = -1;
    if (furnaceLit && furnaceFrontLitIdx >= 0 && btex[furnaceFrontLitIdx].srv) {
        front = furnaceFrontLitIdx;
        frontOverride = furnaceFrontLitIdx;
    }
    if (btex[top].srv) blockVerts[top].reserve(blockVerts[top].size() + 6);
    if (front != defId && btex[front].srv) blockVerts[front].reserve(blockVerts[front].size() + 6);
    PushWFaces(blockVerts[defId], x0, y0, z0, x1, y1, z1, 1.0f, 1.0f, 1.0f, 1.0f, defId,
               1.0f, 1.0f, 1.0f, vc, &blockVerts[top], &blockVerts[front], 0x3Fu, frontOverride);
}





void Renderer::PushWChest(float x0, float y0, float z0, float x1, float y1, float z1,
                          float open, float lr, float lg, float lb, const float vc[6][4][3]) {
    if (!hasWvp || !chestAtlas.srv) return;
    std::vector<ChestQuad> qs; qs.reserve(20);
    BuildChestModel(qs, open);
    const float ax = x1 - x0, ay = y1 - y0, az = z1 - z0;
    
    static const int vcIdx[6] = { 3, 2, 4, 5, 0, 1 };
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    for (const ChestQuad& q : qs) {
        const float shade = kChestShade[q.face];
        const float (*f)[3] = vc ? vc[vcIdx[q.face]] : nullptr;
        Vert seq[6];
        for (int t = 0; t < 6; ++t) {
            const int k = idx[t];
            Vert& v = seq[t];
            v.x = x0 + (1.0f - q.p[k][0]) * ax;
            v.y = y0 + q.p[k][1] * ay;
            v.z = z0 + (1.0f - q.p[k][2]) * az;
            v.u = q.u[k]; v.v = q.v[k];
            
            
            const float cr = f ? f[k][0] : lr;
            const float cg = f ? f[k][1] : lg;
            const float cb = f ? f[k][2] : lb;
            v.r = cr * shade; v.g = cg * shade; v.b = cb * shade; v.a = 1.0f;
        }
        WTri(seq, chestVerts); WTri(seq + 3, chestVerts);
    }
}



void Renderer::PushChestHeld(const Mat4& m, float zScale, float a, float r, float g, float b) {
    if (!chestAtlas.srv) return;
    std::vector<ChestQuad> qs; qs.reserve(20);
    BuildChestModel(qs, 0.0f);
    static const int idx[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    for (const ChestQuad& q : qs) {
        Vec3 p[4];
        for (int k = 0; k < 4; ++k)
            p[k] = MatTransformPoint(m, q.p[k][0] - 0.5f, q.p[k][1] - 0.5f, q.p[k][2] - 0.5f);
        const float shade = kChestShade[q.face];
        for (int ii : idx) {
            Vert v;
            if (!MapVert(p[ii], zScale, v)) return;
            v.u = q.u[ii]; v.v = q.v[ii];
            v.r = shade * r; v.g = shade * g; v.b = shade * b; v.a = a;
            chestVerts.push_back(v);
        }
    }
}







void Renderer::PushWDestroyStage(float x0, float y0, float x1, float y1, float z, int stage) {
    if (!hasWvp || stage < 0 || stage > 9 || !destroyTex[stage].srv) return;
    
    Vert q[4] = {
        { x1, y0, z, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f },
        { x0, y0, z, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f },
        { x0, y1, z, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
        { x1, y1, z, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
    };
    WClippedPoly(q, 4, destroyVerts[stage]);
}




void Renderer::PushWDestroyStageBox(float x0, float y0, float z0, float x1, float y1, float z1, int stage) {
    if (!hasWvp || stage < 0 || stage > 9 || !destroyTex[stage].srv) return;
    if (x1 <= x0 || y1 <= y0 || z1 <= z0) return;
    static const float UVF[6][4][2] = {
        { { 0,0 },{ 1,0 },{ 1,1 },{ 0,1 } },   
        { { 0,0 },{ 1,0 },{ 1,1 },{ 0,1 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },   
    };
    const float F[6][4][3] = {
        { { x0,y1,z1 },{ x1,y1,z1 },{ x1,y1,z0 },{ x0,y1,z0 } },
        { { x0,y0,z0 },{ x1,y0,z0 },{ x1,y0,z1 },{ x0,y0,z1 } },
        { { x0,y0,z1 },{ x1,y0,z1 },{ x1,y1,z1 },{ x0,y1,z1 } },
        { { x1,y0,z0 },{ x0,y0,z0 },{ x0,y1,z0 },{ x1,y1,z0 } },
        { { x1,y0,z1 },{ x1,y0,z0 },{ x1,y1,z0 },{ x1,y1,z1 } },
        { { x0,y0,z0 },{ x0,y0,z1 },{ x0,y1,z1 },{ x0,y1,z0 } },
    };
    static const float N[6][3] = {
        { 0, 1, 0 }, { 0,-1, 0 }, { 0, 0, 1 }, { 0, 0,-1 }, { 1, 0, 0 }, {-1, 0, 0 },
    };
    const float eps = 0.002f;
    for (int f = 0; f < 6; ++f) {
        Vert q[4];
        for (int k = 0; k < 4; ++k) {
            q[k].x = F[f][k][0] + N[f][0] * eps;
            q[k].y = F[f][k][1] + N[f][1] * eps;
            q[k].z = F[f][k][2] + N[f][2] * eps;
            q[k].u = UVF[f][k][0];
            q[k].v = UVF[f][k][1];
            q[k].r = q[k].g = q[k].b = q[k].a = 1.0f;
        }
        WClippedPoly(q, 4, destroyVerts[stage]);
    }
}




void Renderer::PushWItemBlock(float wx, float wy, float wz, float spin, float size, int defId,
                              float lr, float lg, float lb) {
    if (!hasWvp || defId < 0 || defId >= N_BLOCK_DEF) return;
    if (defId == 133) {   
        PushWItemBlockSprite(133, wx, wy, wz, spin, 0.5f, lr, lg, lb);
        return;
    }
    if (defId == 134) {   
        if (!chestAtlas.srv) return;
        std::vector<ChestQuad> qs; qs.reserve(20);
        BuildChestModel(qs, 0.0f);
        const float cs = cosf(spin), sn = sinf(spin);
        static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
        for (const ChestQuad& q : qs) {
            const float shade = kChestShade[q.face];
            for (int t = 0; t < 6; t += 3) {
                Vert tri[3]; bool ok = true;
                for (int j = 0; j < 3; ++j) {
                    const int k = idx[t + j];
                    const float lx = (q.p[k][0] - 0.5f) * size;
                    const float ly = (q.p[k][1] - 0.5f) * size;
                    const float lz = (q.p[k][2] - 0.5f) * size;
                    const float rx = lx * cs + lz * sn;
                    const float rz = -lx * sn + lz * cs;
                    if (!WProject(wx + rx, wy + ly, wz + rz, tri[j])) { ok = false; break; }
                    tri[j].u = q.u[k]; tri[j].v = q.v[k];
                    tri[j].r = shade * lr; tri[j].g = shade * lg; tri[j].b = shade * lb;
                    tri[j].a = 1.0f;
                }
                if (ok) { chestVerts.push_back(tri[0]); chestVerts.push_back(tri[1]); chestVerts.push_back(tri[2]); }
            }
        }
        return;
    }
    static const float SH[6] = { 1.0f, 0.5f, 0.8f, 0.8f, 0.6f, 0.6f };
    
    static const float F[6][4][3] = {
        { {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f} },
        { {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f} },
        { {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f} },
        { { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f} },
        { { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f} },
        { {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f} },
    };
    static const float UVF[6][4][2] = {
        { { 0,0 },{ 1,0 },{ 1,1 },{ 0,1 } },
        { { 0,0 },{ 1,0 },{ 1,1 },{ 0,1 } },
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },
        { { 1,1 },{ 0,1 },{ 0,0 },{ 1,0 } },
    };
    static const int ord[6] = { 0, 1, 2, 0, 2, 3 };
    float cs = cosf(spin), sn = sinf(spin);
    for (int f = 0; f < 6; ++f) {
        int bucket = (f == 0) ? defTopIdx[defId] : (f == 3) ? defFrontIdx[defId] : defId;
        if (!btex[bucket].srv) continue;
        float vs = btex[bucket].vSpan;
        std::vector<Vert>& dst = blockVerts[bucket];
        for (int t = 0; t < 6; t += 3) {
            Vert tri[3]; bool ok = true;
            for (int j = 0; j < 3; ++j) {
                int k = ord[t + j];
                float lx = F[f][k][0] * size, ly = F[f][k][1] * size, lz = F[f][k][2] * size;
                float rx = lx * cs + lz * sn;    
                float rz = -lx * sn + lz * cs;
                if (!WProject(wx + rx, wy + ly, wz + rz, tri[j])) { ok = false; break; }
                tri[j].u = UVF[f][k][0]; tri[j].v = UVF[f][k][1] * vs;
                tri[j].r = SH[f] * lr; tri[j].g = SH[f] * lg; tri[j].b = SH[f] * lb;
                tri[j].a = 1.0f;
            }
            if (ok) { dst.push_back(tri[0]); dst.push_back(tri[1]); dst.push_back(tri[2]); }
        }
    }
}







void Renderer::PushWItemSprite(int id, float wx, float wy, float wz, float spin, float size,
                               float lr, float lg, float lb) {
    int i = id - ITEM_BASE;
    bool isNew = (id >= NEW_ITEM_BASE && id < NEW_ITEM_BASE + N_NEW_ITEM_DEF);
    if (!hasWvp || (!isNew && (i < 0 || i >= N_ITEM_DEF))) return;
    int k = isNew ? (id - NEW_ITEM_BASE) : i;
    const BlockTex& t = isNew ? newItemTex[k] : itemTex[k];
    if (!t.srv) return;
    float uw = (t.w > 16) ? 16.0f / (float)t.w : 1.0f;
    float vh = (t.h > 16) ? 16.0f / (float)t.h : 1.0f;
    const float cs = cosf(spin), sn = sinf(spin);
    std::vector<Vert>& dst = isNew ? newItemVerts[k] : itemVerts[k];
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    
    
    auto emit = [&](const float P[4][3], const float UV[4][2], float shade) {
        for (int q = 0; q < 12; q += 3) {
            Vert tri[3]; bool ok = true;
            for (int j = 0; j < 3; ++j) {
                int k = ord[q + j];
                float lx = (P[k][0] - 0.5f) * size;
                float ly = (P[k][1] - 0.5f) * size;
                float lz = (P[k][2] - 0.5f) * size;
                float rx = lx * cs + lz * sn;
                float rz = -lx * sn + lz * cs;
                if (!WProject(wx + rx, wy + ly, wz + rz, tri[j])) { ok = false; break; }
                tri[j].u = UV[k][0]; tri[j].v = UV[k][1];
                tri[j].r = shade * lr; tri[j].g = shade * lg; tri[j].b = shade * lb;
                tri[j].a = 1.0f;
            }
            if (ok) { dst.push_back(tri[0]); dst.push_back(tri[1]); dst.push_back(tri[2]); }
        }
    };
    
    const float fP[4][3] = {
        { 0, 1, 0.53125f }, { 0, 0, 0.53125f }, { 1, 0, 0.53125f }, { 1, 1, 0.53125f } };
    const float fUV[4][2] = { { 0, 0 }, { 0, vh }, { uw, vh }, { uw, 0 } };
    const float bP[4][3] = {
        { 1, 1, 0.46875f }, { 1, 0, 0.46875f }, { 0, 0, 0.46875f }, { 0, 1, 0.46875f } };
    const float bUV[4][2] = { { uw, 0 }, { uw, vh }, { 0, vh }, { 0, 0 } };
    emit(fP, fUV, 0.8f);   
    emit(bP, bUV, 0.8f);   
    
    
    const int ew = t.w < 16 ? t.w : 16, eh = t.h < 16 ? t.h : 16;
    auto opaque = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= ew || y >= eh) return false;   
        return t.bgra[(size_t)(y * t.w + x) * 4 + 3] != 0;
    };
    static const int FI[6][4][3] = {
        { {0,0,1},{0,0,0},{1,0,0},{1,0,1} },   
        { {0,1,0},{0,1,1},{1,1,1},{1,1,0} },   
        { {1,1,0},{1,0,0},{0,0,0},{0,1,0} },   
        { {0,1,1},{0,0,1},{1,0,1},{1,1,1} },   
        { {0,1,0},{0,0,0},{0,0,1},{0,1,1} },   
        { {1,1,1},{1,0,1},{1,0,0},{1,1,0} },   
    };
    for (int y = 0; y < eh; ++y) for (int x = 0; x < ew; ++x) {
        if (!opaque(x, y)) continue;
        for (int d = 0; d < 4; ++d) {           
            int nx = x + (d == 3) - (d == 2);
            int ny = y + (d == 1) - (d == 0);
            if (opaque(nx, ny)) continue;
            float u0 = x + 0.1f, u1 = x + 0.9f;
            float v0 = (d <= 1) ? y + 0.1f : y + 0.9f;
            float v1 = (d <= 1) ? y + 0.9f : y + 0.1f;
            float sx = (float)x, sy = (float)y, ex = (float)x, ey = (float)y;
            if (d == 0)      { ex += 1; }
            else if (d == 1) { ex += 1; sy += 1; ey += 1; }
            else if (d == 2) { ey += 1; }
            else             { sx += 1; ex += 1; ey += 1; }
            sy = 16.0f - sy; ey = 16.0f - ey;    
            float fx, fy, fz, gx, gy, gz;        
            if (d == 0)      { fx = sx; fy = sy; fz = 7.5f; gx = ex; gy = sy; gz = 8.5f; }
            else if (d == 1) { fx = sx; fy = ey; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            else if (d == 2) { fx = sx; fy = sy; fz = 7.5f; gx = sx; gy = ey; gz = 8.5f; }
            else             { fx = ex; fy = sy; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            const int row = (d == 0) ? 1 : (d == 1) ? 0 : (d == 2) ? 5 : 4;   
            float P[4][3], UV[4][2];
            for (int k = 0; k < 4; ++k) {
                P[k][0] = (FI[row][k][0] ? gx : fx) / 16.0f;
                P[k][1] = (FI[row][k][1] ? gy : fy) / 16.0f;
                P[k][2] = (FI[row][k][2] ? gz : fz) / 16.0f;
                UV[k][0] = ((k < 2) ? u0 : u1) / 16.0f * uw;
                UV[k][1] = ((k == 0 || k == 3) ? v0 : v1) / 16.0f * vh;
            }
            emit(P, UV, (d == 0) ? 1.0f : (d == 1) ? 0.5f : 0.6f);
        }
    }
}


void Renderer::EmitWGeneratedSprite(const BlockTex& t, std::vector<Vert>& dst,
                                    float wx, float wy, float wz, float spin, float size,
                                    float lr, float lg, float lb) {
    if (!hasWvp || !t.srv) return;
    const float uw = (t.w > 16) ? 16.0f / (float)t.w : 1.0f;
    const float vh = (t.h > 16) ? 16.0f / (float)t.h : 1.0f;
    const float cs = cosf(spin), sn = sinf(spin);
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    auto emit = [&](const float P[4][3], const float UV[4][2], float shade) {
        for (int q = 0; q < 12; q += 3) {
            Vert tri[3]; bool ok = true;
            for (int j = 0; j < 3; ++j) {
                const int k = ord[q + j];
                const float lx = (P[k][0] - 0.5f) * size;
                const float ly = (P[k][1] - 0.5f) * size;
                const float lz = (P[k][2] - 0.5f) * size;
                const float rx = lx * cs + lz * sn;
                const float rz = -lx * sn + lz * cs;
                if (!WProject(wx + rx, wy + ly, wz + rz, tri[j])) { ok = false; break; }
                tri[j].u = UV[k][0]; tri[j].v = UV[k][1];
                tri[j].r = shade * lr; tri[j].g = shade * lg; tri[j].b = shade * lb;
                tri[j].a = 1.0f;
            }
            if (ok) { dst.push_back(tri[0]); dst.push_back(tri[1]); dst.push_back(tri[2]); }
        }
    };
    const float fP[4][3] = {
        { 0, 1, 0.53125f }, { 0, 0, 0.53125f }, { 1, 0, 0.53125f }, { 1, 1, 0.53125f } };
    const float fUV[4][2] = { { 0, 0 }, { 0, vh }, { uw, vh }, { uw, 0 } };
    const float bP[4][3] = {
        { 1, 1, 0.46875f }, { 1, 0, 0.46875f }, { 0, 0, 0.46875f }, { 0, 1, 0.46875f } };
    const float bUV[4][2] = { { uw, 0 }, { uw, vh }, { 0, vh }, { 0, 0 } };
    emit(fP, fUV, 0.8f);
    emit(bP, bUV, 0.8f);
    const int ew = t.w < 16 ? t.w : 16, eh = t.h < 16 ? t.h : 16;
    auto opaque = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= ew || y >= eh) return false;
        return t.bgra[(size_t)(y * t.w + x) * 4 + 3] != 0;
    };
    static const int FI[6][4][3] = {
        { {0,0,1},{0,0,0},{1,0,0},{1,0,1} }, { {0,1,0},{0,1,1},{1,1,1},{1,1,0} },
        { {1,1,0},{1,0,0},{0,0,0},{0,1,0} }, { {0,1,1},{0,0,1},{1,0,1},{1,1,1} },
        { {0,1,0},{0,0,0},{0,0,1},{0,1,1} }, { {1,1,1},{1,0,1},{1,0,0},{1,1,0} },
    };
    for (int y = 0; y < eh; ++y) for (int x = 0; x < ew; ++x) {
        if (!opaque(x, y)) continue;
        for (int d = 0; d < 4; ++d) {
            const int nx = x + (d == 3) - (d == 2);
            const int ny = y + (d == 1) - (d == 0);
            if (opaque(nx, ny)) continue;
            const float u0 = x + 0.1f, u1 = x + 0.9f;
            const float v0 = (d <= 1) ? y + 0.1f : y + 0.9f;
            const float v1 = (d <= 1) ? y + 0.9f : y + 0.1f;
            float sx = (float)x, sy = (float)y, ex = (float)x, ey = (float)y;
            if (d == 0) { ex += 1; }
            else if (d == 1) { ex += 1; sy += 1; ey += 1; }
            else if (d == 2) { ey += 1; }
            else { sx += 1; ex += 1; ey += 1; }
            sy = 16.0f - sy; ey = 16.0f - ey;
            float fx, fy, fz, gx, gy, gz;
            if (d == 0) { fx = sx; fy = sy; fz = 7.5f; gx = ex; gy = sy; gz = 8.5f; }
            else if (d == 1) { fx = sx; fy = ey; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            else if (d == 2) { fx = sx; fy = sy; fz = 7.5f; gx = sx; gy = ey; gz = 8.5f; }
            else { fx = ex; fy = sy; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            const int row = (d == 0) ? 1 : (d == 1) ? 0 : (d == 2) ? 5 : 4;
            float P[4][3], UV[4][2];
            for (int k = 0; k < 4; ++k) {
                P[k][0] = (FI[row][k][0] ? gx : fx) / 16.0f;
                P[k][1] = (FI[row][k][1] ? gy : fy) / 16.0f;
                P[k][2] = (FI[row][k][2] ? gz : fz) / 16.0f;
                UV[k][0] = ((k < 2) ? u0 : u1) / 16.0f * uw;
                UV[k][1] = ((k == 0 || k == 3) ? v0 : v1) / 16.0f * vh;
            }
            emit(P, UV, (d == 0) ? 1.0f : (d == 1) ? 0.5f : 0.6f);
        }
    }
}

void Renderer::PushWItemBlockSprite(int defId, float wx, float wy, float wz, float spin,
                                    float size, float lr, float lg, float lb) {
    if (defId < 0 || defId >= N_BLOCK_DEF) return;
    EmitWGeneratedSprite(btex[defId], blockVerts[defId], wx, wy, wz, spin, size, lr, lg, lb);
}


void Renderer::EmitGeneratedHeld(const BlockTex& t, std::vector<Vert>& dst, const Mat4& m,
                                 float zScale, float a, float r, float g, float b) {
    if (!t.srv) return;
    const float fP[4][3] = {
        { 0, 1, 0.53125f }, { 0, 0, 0.53125f }, { 1, 0, 0.53125f }, { 1, 1, 0.53125f } };
    const float fUV[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
    const float bP[4][3] = {
        { 1, 1, 0.46875f }, { 1, 0, 0.46875f }, { 0, 0, 0.46875f }, { 0, 1, 0.46875f } };
    const float bUV[4][2] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { 0, 0 } };
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    auto emit = [&](const float P[4][3], const float UV[4][2], float shade) {
        Vec3 pw[4];
        for (int k = 0; k < 4; ++k) pw[k] = MatTransformPoint(m, P[k][0], P[k][1], P[k][2]);
        for (int q = 0; q < 12; q += 3) {
            Vert tri[3]; bool ok = true;
            for (int j = 0; j < 3; ++j) {
                const int k = ord[q + j];
                Vert v;
                v.u = UV[k][0]; v.v = UV[k][1];
                v.r = shade * r; v.g = shade * g; v.b = shade * b; v.a = a;
                ok = MapVert(pw[k], zScale, v) && ok;
                tri[j] = v;
            }
            if (ok) dst.insert(dst.end(), tri, tri + 3);
        }
    };
    emit(fP, fUV, 0.8f);
    emit(bP, bUV, 0.8f);
    const int ew = t.w < 16 ? t.w : 16, eh = t.h < 16 ? t.h : 16;
    auto opaque = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= ew || y >= eh) return false;
        return t.bgra[(size_t)(y * t.w + x) * 4 + 3] != 0;
    };
    static const int FI[6][4][3] = {
        { {0,0,1},{0,0,0},{1,0,0},{1,0,1} }, { {0,1,0},{0,1,1},{1,1,1},{1,1,0} },
        { {1,1,0},{1,0,0},{0,0,0},{0,1,0} }, { {0,1,1},{0,0,1},{1,0,1},{1,1,1} },
        { {0,1,0},{0,0,0},{0,0,1},{0,1,1} }, { {1,1,1},{1,0,1},{1,0,0},{1,1,0} },
    };
    for (int y = 0; y < eh; ++y) for (int x = 0; x < ew; ++x) {
        if (!opaque(x, y)) continue;
        for (int d = 0; d < 4; ++d) {
            const int nx = x + (d == 3) - (d == 2);
            const int ny = y + (d == 1) - (d == 0);
            if (opaque(nx, ny)) continue;
            const float u0 = x + 0.1f, u1 = x + 0.9f;
            const float v0 = (d <= 1) ? y + 0.1f : y + 0.9f;
            const float v1 = (d <= 1) ? y + 0.9f : y + 0.1f;
            float sx = (float)x, sy = (float)y, ex = (float)x, ey = (float)y;
            if (d == 0) { ex += 1; }
            else if (d == 1) { ex += 1; sy += 1; ey += 1; }
            else if (d == 2) { ey += 1; }
            else { sx += 1; ex += 1; ey += 1; }
            sy = 16.0f - sy; ey = 16.0f - ey;
            float fx, fy, fz, gx, gy, gz;
            if (d == 0) { fx = sx; fy = sy; fz = 7.5f; gx = ex; gy = sy; gz = 8.5f; }
            else if (d == 1) { fx = sx; fy = ey; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            else if (d == 2) { fx = sx; fy = sy; fz = 7.5f; gx = sx; gy = ey; gz = 8.5f; }
            else { fx = ex; fy = sy; fz = 7.5f; gx = ex; gy = ey; gz = 8.5f; }
            const int row = (d == 0) ? 1 : (d == 1) ? 0 : (d == 2) ? 5 : 4;
            float P[4][3], UV[4][2];
            for (int k = 0; k < 4; ++k) {
                P[k][0] = (FI[row][k][0] ? gx : fx) / 16.0f;
                P[k][1] = (FI[row][k][1] ? gy : fy) / 16.0f;
                P[k][2] = (FI[row][k][2] ? gz : fz) / 16.0f;
                UV[k][0] = ((k < 2) ? u0 : u1) / 16.0f;
                UV[k][1] = ((k == 0 || k == 3) ? v0 : v1) / 16.0f;
            }
            emit(P, UV, (d == 0) ? 1.0f : (d == 1) ? 0.5f : 0.6f);
        }
    }
}










void Renderer::PushWBedPiece(float x0, float y0, float z0, float z1, int facing, bool head,
                             const float vc[6][4][3]) {
    if (!hasWvp || !bedTex.srv) return;
    static const float SH[6] = { 1.0f, 0.5f, 0.8f, 0.8f, 0.6f, 0.6f };  
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    bedVerts.reserve(bedVerts.size() + (6 + 2 * 6) * 12);

    
    auto W = [&](float& wx, float& wy, float& wz, float lx, float ly, float lz) {
        wx = x0 + lx; wy = y0 + ly; wz = z0 + lz * (z1 - z0);
    };
    
    auto UV = [](float& uu, float& vv, float pu, float pv) { uu = pu / 64.0f; vv = pv / 64.0f; };
    
    auto face = [&](const float pv[4][3], const float pu[4], const float pw[4], int li) {
        Vert seq[12]; int n = 0;
        for (int t2 = 0; t2 < 12; ++t2) {
            int k = ord[t2];
            Vert& v = seq[n++];
            W(v.x, v.y, v.z, pv[k][0], pv[k][1], pv[k][2]);
            UV(v.u, v.v, pu[k], pw[k]);
            float sh = SH[li];
            if (vc) { v.r = vc[li][k][0] * sh; v.g = vc[li][k][1] * sh; v.b = vc[li][k][2] * sh; }
            else    { v.r = v.g = v.b = sh; }
            v.a = 1.0f;
        }
        WTri(seq, bedVerts); WTri(seq + 3, bedVerts); WTri(seq + 6, bedVerts); WTri(seq + 9, bedVerts);
    };

    
    
    
    
    static const float E_TOP[4][3] = { {1,0.5625f,1},{1,0.5625f,0},{0,0.5625f,0},{0,0.5625f,1} };
    static const float E_BOT[4][3] = { {1,0.1875f,0},{1,0.1875f,1},{0,0.1875f,1},{0,0.1875f,0} };
    static const float E_ENDP[4][3] = { {1,0.1875f,1},{1,0.1875f,0},{1,0.5625f,0},{1,0.5625f,1} };  
    static const float E_ENDN[4][3] = { {0,0.5625f,1},{0,0.5625f,0},{0,0.1875f,0},{0,0.1875f,1} };  
    static const float E_S[4][3]   = { {1,0.1875f,1},{1,0.5625f,1},{0,0.5625f,1},{0,0.1875f,1} };   
    static const float E_N[4][3]   = { {1,0.5625f,0},{1,0.1875f,0},{0,0.1875f,0},{0,0.5625f,0} };   
    static const float W_TOP[4][3] = { {0,0.5625f,0},{0,0.5625f,1},{1,0.5625f,1},{1,0.5625f,0} };
    static const float W_BOT[4][3] = { {0,0.1875f,1},{0,0.1875f,0},{1,0.1875f,0},{1,0.1875f,1} };
    static const float W_ENDP[4][3] = { {0,0.1875f,0},{0,0.1875f,1},{0,0.5625f,1},{0,0.5625f,0} };  
    static const float W_ENDN[4][3] = { {1,0.5625f,0},{1,0.5625f,1},{1,0.1875f,1},{1,0.1875f,0} };  
    static const float W_S[4][3]   = { {0,0.5625f,1},{0,0.1875f,1},{1,0.1875f,1},{1,0.5625f,1} };   
    static const float W_N[4][3]   = { {0,0.1875f,0},{0,0.5625f,0},{1,0.5625f,0},{1,0.1875f,0} };   
    
    
    static const float UV_TOP[4][2]  = { {22,6},{6,6},{6,22},{22,22} };
    static const float UV_BOT[4][2]  = { {44,6},{28,6},{28,22},{44,22} };
    static const float UV_SDE[4][2]  = { {28,6},{22,6},{22,22},{28,22} };   
    static const float UV_SDW[4][2]  = { {6,6},{0,6},{0,22},{6,22} };       
    static const float UV_ENDH[4][2] = { {22,0},{6,0},{6,6},{22,6} };       
    static const float UV_ENDF[4][2] = { {38,28},{22,28},{22,22},{38,22} }; 
    const bool east = (facing >= 0);
    const float vOfs = head ? 0.0f : 22.0f;   
    const float (*TOP)[3] = east ? E_TOP : W_TOP;
    const float (*BOT)[3] = east ? E_BOT : W_BOT;
    const float (*ENP)[3] = east ? E_ENDP : W_ENDP;
    const float (*ENN)[3] = east ? E_ENDN : W_ENDN;
    const float (*SDP)[3] = east ? E_S : W_S;   
    const float (*SDN)[3] = east ? E_N : W_N;   
    auto drawUV = [&](const float (*pv)[3], const float (*uvb)[2], int li) {
        float u[4], w[4];
        for (int k = 0; k < 4; ++k) { u[k] = uvb[k][0]; w[k] = uvb[k][1] + vOfs; }
        face(pv, u, w, li);
    };
    drawUV(TOP, UV_TOP, 0);            
    drawUV(BOT, UV_BOT, 1);            
    drawUV(SDP, east ? UV_SDE : UV_SDW, 2);   
    drawUV(SDN, east ? UV_SDW : UV_SDE, 3);   
                                              
    
    
    if (head) drawUV(ENP, UV_ENDH, east ? 4 : 5);
    else {
        float u[4], w[4];
        for (int k = 0; k < 4; ++k) { u[k] = UV_ENDF[k][0]; w[k] = UV_ENDF[k][1]; }
        face(ENN, u, w, east ? 5 : 4);
    }

    
    
    struct LegDef { const float (*c)[3]; int v0; int liUp, liW, liN, liE, liS; };
    
    static const float E_HL[8][3] = {
        {1.000f,0.1875f,0.1875f},{0.8125f,0.1875f,0.1875f},{0.8125f,0.0f,0.1875f},{1.000f,0.0f,0.1875f},
        {1.000f,0.1875f,0.0f},{0.8125f,0.1875f,0.0f},{0.8125f,0.0f,0.0f},{1.000f,0.0f,0.0f} };
    static const float E_HR[8][3] = {
        {0.8125f,0.1875f,1.0f},{0.8125f,0.1875f,0.8125f},{0.8125f,0.0f,0.8125f},{0.8125f,0.0f,1.0f},
        {1.0f,0.1875f,1.0f},{1.0f,0.1875f,0.8125f},{1.0f,0.0f,0.8125f},{1.0f,0.0f,1.0f} };
    static const float E_FL[8][3] = {
        {0.1875f,0.1875f,0.0f},{0.1875f,0.1875f,0.1875f},{0.1875f,0.0f,0.1875f},{0.1875f,0.0f,0.0f},
        {0.0f,0.1875f,0.0f},{0.0f,0.1875f,0.1875f},{0.0f,0.0f,0.1875f},{0.0f,0.0f,0.0f} };
    static const float E_FR[8][3] = {
        {0.0f,0.1875f,0.8125f},{0.1875f,0.1875f,0.8125f},{0.1875f,0.0f,0.8125f},{0.0f,0.0f,0.8125f},
        {0.0f,0.1875f,1.0f},{0.1875f,0.1875f,1.0f},{0.1875f,0.0f,1.0f},{0.0f,0.0f,1.0f} };
    
    static const float W_HL[8][3] = {
        {0.0f,0.1875f,0.8125f},{0.1875f,0.1875f,0.8125f},{0.1875f,0.0f,0.8125f},{0.0f,0.0f,0.8125f},
        {0.0f,0.1875f,1.0f},{0.1875f,0.1875f,1.0f},{0.1875f,0.0f,1.0f},{0.0f,0.0f,1.0f} };
    static const float W_HR[8][3] = {
        {0.1875f,0.1875f,0.0f},{0.1875f,0.1875f,0.1875f},{0.1875f,0.0f,0.1875f},{0.1875f,0.0f,0.0f},
        {0.0f,0.1875f,0.0f},{0.0f,0.1875f,0.1875f},{0.0f,0.0f,0.1875f},{0.0f,0.0f,0.0f} };
    static const float W_FL[8][3] = {
        {0.8125f,0.1875f,1.0f},{0.8125f,0.1875f,0.8125f},{0.8125f,0.0f,0.8125f},{0.8125f,0.0f,1.0f},
        {1.0f,0.1875f,1.0f},{1.0f,0.1875f,0.8125f},{1.0f,0.0f,0.8125f},{1.0f,0.0f,1.0f} };
    static const float W_FR[8][3] = {
        {1.0f,0.1875f,0.1875f},{0.8125f,0.1875f,0.1875f},{0.8125f,0.0f,0.1875f},{1.0f,0.0f,0.1875f},
        {1.0f,0.1875f,0.0f},{0.8125f,0.1875f,0.0f},{0.8125f,0.0f,0.0f},{1.0f,0.0f,0.0f} };
    
    static const float LG_UP[4][2]  = { {59,3},{56,3},{56,0},{59,0} };   
    static const float LG_W[4][2]   = { {53,3},{50,3},{50,6},{53,6} };   
    static const float LG_N[4][2]   = { {56,3},{53,3},{53,6},{56,6} };   
    static const float LG_E[4][2]   = { {59,3},{56,3},{56,6},{59,6} };   
    static const float LG_S[4][2]   = { {62,3},{59,3},{59,6},{62,6} };   
    
    
    
    static const int LIG[2][4][5] = {
        { {1,4,3,5,2}, {1,2,4,3,5}, {1,3,5,2,4}, {1,5,2,4,3} },   
        { {1,5,2,4,3}, {1,3,5,2,4}, {1,2,4,3,5}, {1,4,3,5,2} },   
    };
    const float* legTab[4] = { nullptr, nullptr, nullptr, nullptr };
    if (east) { legTab[0] = &E_HL[0][0]; legTab[1] = &E_HR[0][0]; legTab[2] = &E_FL[0][0]; legTab[3] = &E_FR[0][0]; }
    else      { legTab[0] = &W_HL[0][0]; legTab[1] = &W_HR[0][0]; legTab[2] = &W_FL[0][0]; legTab[3] = &W_FR[0][0]; }
    
    const int* lig  = LIG[east ? 0 : 1][head ? 0 : 2];
    const int* lig2 = LIG[east ? 0 : 1][head ? 1 : 3];
    for (int li2 = 0; li2 < 2; ++li2) {
        const float* c = legTab[head ? li2 : 2 + li2];
        const int* L = (li2 == 0) ? lig : lig2;
        int v0 = head ? (li2 == 0 ? 6 : 18) : (li2 == 0 ? 0 : 12);   
        
        { float pv[4][3], u[4], w[4];
          static const int KP[4] = { 6,7,3,2 };   
          for (int k = 0; k < 4; ++k) { pv[k][0]=c[KP[k]*3]; pv[k][1]=c[KP[k]*3+1]; pv[k][2]=c[KP[k]*3+2];
              u[k]=LG_UP[k][0]; w[k]=LG_UP[k][1]+v0; }
          face(pv, u, w, L[0]); }
        { float pv[4][3], u[4], w[4];
          static const int KP[4] = { 4,0,3,7 };   
          for (int k = 0; k < 4; ++k) { pv[k][0]=c[KP[k]*3]; pv[k][1]=c[KP[k]*3+1]; pv[k][2]=c[KP[k]*3+2];
              u[k]=LG_W[k][0]; w[k]=LG_W[k][1]+v0; }
          face(pv, u, w, L[1]); }
        { float pv[4][3], u[4], w[4];
          static const int KP[4] = { 5,4,7,6 };   
          for (int k = 0; k < 4; ++k) { pv[k][0]=c[KP[k]*3]; pv[k][1]=c[KP[k]*3+1]; pv[k][2]=c[KP[k]*3+2];
              u[k]=LG_N[k][0]; w[k]=LG_N[k][1]+v0; }
          face(pv, u, w, L[2]); }
        { float pv[4][3], u[4], w[4];
          static const int KP[4] = { 1,5,6,2 };   
          for (int k = 0; k < 4; ++k) { pv[k][0]=c[KP[k]*3]; pv[k][1]=c[KP[k]*3+1]; pv[k][2]=c[KP[k]*3+2];
              u[k]=LG_E[k][0]; w[k]=LG_E[k][1]+v0; }
          face(pv, u, w, L[3]); }
        { float pv[4][3], u[4], w[4];
          static const int KP[4] = { 0,1,2,3 };   
          for (int k = 0; k < 4; ++k) { pv[k][0]=c[KP[k]*3]; pv[k][1]=c[KP[k]*3+1]; pv[k][2]=c[KP[k]*3+2];
              u[k]=LG_S[k][0]; w[k]=LG_S[k][1]+v0; }
          face(pv, u, w, L[4]); }
    }
}


bool Renderer::UpdateDynamicTex(int idx, const uint8_t* bgra, int w, int h) {
    if (!dev || !bgra || w <= 0 || h <= 0) return false;
    if (idx >= (int)dynSrv.size()) dynSrv.resize(idx + 1);
    
    
    
    std::vector<uint8_t> opq(bgra, bgra + (size_t)w * h * 4);
    for (size_t p = 3; p < opq.size(); p += 4) opq[p] = 255;
    ComPtr<ID3D11ShaderResourceView> srv;
    if (!CreateTexSRV(dev.Get(), opq.data(), w, h, srv)) return false;
    dynSrv[idx] = srv;
    return true;
}

bool Renderer::LoadDynamicTex(int idx, const wchar_t* path) {
    std::vector<uint8_t> bgra; int w, h;
    if (!LoadPngRGBA(path, bgra, w, h)) return false;   
    return UpdateDynamicTex(idx, bgra.data(), w, h);
}




void Renderer::PushWTexQuad(float x0, float y0, float z, float x1, float y1,
                            int idx, float alpha, float light) {
    if (!hasWvp) return;
    if (idx >= (int)dynSrv.size() || !dynSrv[idx]) return;
    const float lr = light, lg = light, lb = light, la = alpha;
    
    
    Vert q[4] = {
        { x0, y0, z, 0, 1, lr, lg, lb, la },
        { x1, y0, z, 1, 1, lr, lg, lb, la },
        { x1, y1, z, 1, 0, lr, lg, lb, la },
        { x0, y1, z, 0, 0, lr, lg, lb, la },
    };
    std::vector<Vert> o;
    o.reserve(12);
    WClippedPoly(q, 4, o);
    if (o.empty()) return;
    std::vector<Vert>* v = nullptr;
    for (auto& g : wTexGroups)
        if (g.first == idx) { v = &g.second; break; }
    if (!v) { wTexGroups.push_back({ idx, {} }); v = &wTexGroups.back().second; }
    v->insert(v->end(), o.begin(), o.end());
}





void Renderer::PushWDepthQuad(float x0, float y0, float z, float x1, float y1) {
    if (!hasWvp) return;
    Vert q[4] = {
        { x0, y0, z, 0, 0, 1, 1, 1, 1 },
        { x1, y0, z, 0, 0, 1, 1, 1, 1 },
        { x1, y1, z, 0, 0, 1, 1, 1, 1 },
        { x0, y1, z, 0, 0, 1, 1, 1, 1 },
    };
    WClippedPoly(q, 4, wDepthVerts);
}


void Renderer::PushWLine(float x0, float y0, float z0, float x1, float y1, float z1,
                         float r, float g, float b, float a, float w, bool noDepth) {
    if (!hasWvp) return;
    float hx = 0, hy = 0, hz = 0, hw = w * 0.5f;
    
    
    if (x1 == x0) hx = hw;
    if (y1 == y0) hy = hw;
    if (z1 == z0) hz = hw;
    if (!hx && !hy && !hz) { hx = hy = hz = hw; }   
    PushWFaces(noDepth ? overlayVerts : wSolidVerts,
               (std::min)(x0, x1) - hx, (std::min)(y0, y1) - hy, (std::min)(z0, z1) - hz,
               (std::max)(x0, x1) + hx, (std::max)(y0, y1) + hy, (std::max)(z0, z1) + hz,
               r, g, b, a, -1);
}





void Renderer::PushWDebugLine(float x0, float y0, float z0, float x1, float y1, float z1,
                              float r, float g, float b, float a, float wpx, bool noDepth) {
    if (!hasWvp) return;
    Vert c0, c1;
    if (!WProject(x0, y0, z0, c0) || !WProject(x1, y1, z1, c1)) return;
    float ax = c0.x / c0.w, ay = c0.y / c0.w, az = c0.z / c0.w;
    float bx = c1.x / c1.w, by = c1.y / c1.w, bz = c1.z / c1.w;
    float dx = bx - ax, dy = by - ay;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-9f) return;
    float nx = -dy / len, ny = dx / len;                 
    float hx = wpx / (float)cw, hy = wpx / (float)ch;    
    Vert q[6] = {
        { ax - nx * hx, ay - ny * hy, az, 0, 0, r, g, b, a, 1.0f },
        { bx - nx * hx, by - ny * hy, bz, 0, 0, r, g, b, a, 1.0f },
        { bx + nx * hx, by + ny * hy, bz, 0, 0, r, g, b, a, 1.0f },
        { ax - nx * hx, ay - ny * hy, az, 0, 0, r, g, b, a, 1.0f },
        { bx + nx * hx, by + ny * hy, bz, 0, 0, r, g, b, a, 1.0f },
        { ax + nx * hx, ay + ny * hy, az, 0, 0, r, g, b, a, 1.0f },
    };
    (noDepth ? overlayVerts : wSolidVerts).insert(
        (noDepth ? overlayVerts : wSolidVerts).end(), q, q + 6);
}





void Renderer::PushWArrowView(float wx, float wy, float wz, float d3x, float d3y, float d3z) {
    if (!arrowsTex.srv) return;
    struct Part { float x, y, z, w, h, d, rot, sc, ox, oy, oz; };
    static const Part parts[3] = {
        {   0.0f, -2.5f, -2.5f,  0.0f, 5.0f, 5.0f, 0.7853982f,  0.8f, -11.0f, 0, 0 },  
        { -12.0f, -2.0f,  0.0f, 16.0f, 4.0f, 0.0f, 0.7853982f,  1.0f,    0, 0, 0 },    
        { -12.0f, -2.0f,  0.0f, 16.0f, 4.0f, 0.0f, 2.3561945f,  1.0f,    0, 0, 0 },    
    };
    
    const float PI = 3.14159265f;
    float phi = std::asin(std::clamp(d3y, -1.0f, 1.0f));
    float psi = std::atan2(-d3z, d3x);
    Mat4 base = MatTranslation(wx, wy, wz);
    base = MatMul(base, MatRotationY(psi));
    base = MatMul(base, MatRotationZ(phi));
    base = MatMul(base, MatScale(1.0f / 16.0f, -1.0f / 16.0f, 1.0f / 16.0f));   
    auto xfm = [&base](float x, float y, float z, Vert& v) {
        Vec3 p = MatTransformPoint(base, x, y, z);   
        v.x = p.x; v.y = p.y; v.z = p.z;
    };
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    for (const Part& b : parts) {
        float minX = b.x, maxX = b.x + b.w;
        float minY = b.y, maxY = b.y + b.h, minZ = b.z, maxZ = b.z + b.d;
        const float C[8][3] = {
            { minX, minY, minZ }, { maxX, minY, minZ }, { maxX, maxY, minZ }, { minX, maxY, minZ },
            { minX, minY, maxZ }, { maxX, minY, maxZ }, { maxX, maxY, maxZ }, { minX, maxY, maxZ },
        };
        float u0 = 0.0f, u1 = u0 + b.d, u2 = u1 + b.w, u22 = u2 + b.w,
              u3 = u2 + b.d, u4 = u3 + b.w;
        float v0 = 0.0f, v1 = v0 + b.d, v2 = v1 + b.h;
        struct Face { int q[4]; float uv[4][2]; float shade; };
        const Face faces[6] = {
            { { 5, 4, 0, 1 }, { { u2, v0 }, { u1, v0 }, { u1, v1 }, { u2, v1 } }, 0.5f },
            { { 2, 3, 7, 6 }, { { u22, v1 }, { u2, v1 }, { u2, v0 }, { u22, v0 } }, 1.0f },
            { { 0, 4, 7, 3 }, { { u1, v1 }, { u0, v1 }, { u0, v2 }, { u1, v2 } }, 0.6f },
            { { 1, 0, 3, 2 }, { { u2, v1 }, { u1, v1 }, { u1, v2 }, { u2, v2 } }, 0.8f },
            { { 5, 1, 2, 6 }, { { u3, v1 }, { u2, v1 }, { u2, v2 }, { u3, v2 } }, 0.6f },
            { { 4, 5, 6, 7 }, { { u4, v1 }, { u3, v1 }, { u3, v2 }, { u4, v2 } }, 0.8f },
        };
        const float cr = std::cos(b.rot), sr = std::sin(b.rot);
        for (const Face& f : faces) {
            Vert tri[3];
            for (int t2 = 0; t2 < 12; t2 += 3) {
                int n = 0;
                bool ok = true;
                for (int t3 = 0; t3 < 3 && ok; ++t3) {
                    int k = ord[t2 + t3];
                    float x = C[f.q[k]][0], y = C[f.q[k]][1], z = C[f.q[k]][2];
                    float yr = y * cr - z * sr, zr = y * sr + z * cr;
                    x = x * b.sc + b.ox; y = yr * b.sc + b.oy; z = zr * b.sc + b.oz;
                    if (x > 4.0f) x = 4.0f + (x - 4.0f) * 0.55f;   
                    x *= 0.9f; y *= 0.9f; z *= 0.9f;
                    Vert vv; xfm(x, y, z, vv);
                    if (!WProject(vv.x, vv.y, vv.z, tri[n])) { ok = false; break; }
                    tri[n].u = f.uv[k][0] / 32.0f; tri[n].v = f.uv[k][1] / 32.0f;
                    tri[n].r = f.shade; tri[n].g = f.shade; tri[n].b = f.shade; tri[n].a = 1.0f;
                    ++n;
                }
                if (ok) arrowVerts.insert(arrowVerts.end(), tri, tri + 3);
            }
        }
    }
}


void Renderer::PushWBoxFrame(float x0, float y0, float z0, float x1, float y1, float z1,
                             float r, float g, float b, float a, float w, bool noDepth,
                             bool thin) {
    if (!hasWvp) return;
    if (thin) {   
                  
        PushWDebugLine(x0, y0, z0, x1, y0, z0, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x1, y0, z0, x1, y1, z0, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x1, y1, z0, x0, y1, z0, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x0, y1, z0, x0, y0, z0, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x0, y0, z1, x1, y0, z1, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x1, y0, z1, x1, y1, z1, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x1, y1, z1, x0, y1, z1, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x0, y1, z1, x0, y0, z1, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x0, y0, z0, x0, y0, z1, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x1, y0, z0, x1, y0, z1, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x1, y1, z0, x1, y1, z1, r, g, b, a, 1.5f, noDepth);
        PushWDebugLine(x0, y1, z0, x0, y1, z1, r, g, b, a, 1.5f, noDepth);
        return;
    }
    PushWLine(x0, y0, z0, x1, y0, z0, r, g, b, a, w, noDepth);
    PushWLine(x1, y0, z0, x1, y1, z0, r, g, b, a, w, noDepth);
    PushWLine(x1, y1, z0, x0, y1, z0, r, g, b, a, w, noDepth);
    PushWLine(x0, y1, z0, x0, y0, z0, r, g, b, a, w, noDepth);
    PushWLine(x0, y0, z1, x1, y0, z1, r, g, b, a, w, noDepth);
    PushWLine(x1, y0, z1, x1, y1, z1, r, g, b, a, w, noDepth);
    PushWLine(x1, y1, z1, x0, y1, z1, r, g, b, a, w, noDepth);
    PushWLine(x0, y1, z1, x0, y0, z1, r, g, b, a, w, noDepth);
    PushWLine(x0, y0, z0, x0, y0, z1, r, g, b, a, w, noDepth);
    PushWLine(x1, y0, z0, x1, y0, z1, r, g, b, a, w, noDepth);
    PushWLine(x1, y1, z0, x1, y1, z1, r, g, b, a, w, noDepth);
    PushWLine(x0, y1, z0, x0, y1, z1, r, g, b, a, w, noDepth);
}











void Renderer::PushArrow(float cx, float cy, float ang, float unit, float zBase, float zScale, float a, float axScale) {
    if (!arrowsTex.srv) return;
    struct Part { float x, y, z, w, h, d; float rot, sc, ox, oy, oz; };
    static const Part parts[3] = {
        {   0.0f, -2.5f, -2.5f,  0.0f, 5.0f, 5.0f, 0.7853982f,  0.8f, -11.0f, 0, 0 },  
        { -12.0f, -2.0f,  0.0f, 16.0f, 4.0f, 0.0f, 0.7853982f,  1.0f,    0, 0, 0 },    
        { -12.0f, -2.0f,  0.0f, 16.0f, 4.0f, 0.0f, 2.3561945f,  1.0f,    0, 0, 0 },    
    };
    const float TS = 32.0f;
    const float W = (float)cw, H = (float)ch;
    const float ca = std::cos(ang), sa = std::sin(ang);
    static const int ord[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };
    for (const Part& b : parts) {
        float minX = b.x, maxX = b.x + b.w;
        float minY = b.y, maxY = b.y + b.h, minZ = b.z, maxZ = b.z + b.d;
        
        const float C[8][3] = {
            { minX, minY, minZ }, { maxX, minY, minZ }, { maxX, maxY, minZ }, { minX, maxY, minZ },  
            { minX, minY, maxZ }, { maxX, minY, maxZ }, { maxX, maxY, maxZ }, { minX, maxY, maxZ },  
        };
        
        float u0 = 0.0f, u1 = u0 + b.d, u2 = u1 + b.w, u22 = u2 + b.w,
              u3 = u2 + b.d, u4 = u3 + b.w;
        float v0 = 0.0f, v1 = v0 + b.d, v2 = v1 + b.h;
        struct Face { int q[4]; float uv[4][2]; float shade; };
        const Face faces[6] = {
            { { 5, 4, 0, 1 }, { { u2, v0 }, { u1, v0 }, { u1, v1 }, { u2, v1 } }, 0.5f },  
            { { 2, 3, 7, 6 }, { { u22, v1 }, { u2, v1 }, { u2, v0 }, { u22, v0 } }, 1.0f },
            { { 0, 4, 7, 3 }, { { u1, v1 }, { u0, v1 }, { u0, v2 }, { u1, v2 } }, 0.6f },  
            { { 1, 0, 3, 2 }, { { u2, v1 }, { u1, v1 }, { u1, v2 }, { u2, v2 } }, 0.8f },  
            { { 5, 1, 2, 6 }, { { u3, v1 }, { u2, v1 }, { u2, v2 }, { u3, v2 } }, 0.6f },  
            { { 4, 5, 6, 7 }, { { u4, v1 }, { u3, v1 }, { u3, v2 }, { u4, v2 } }, 0.8f },  
        };
        
        
        const float cr = std::cos(b.rot), sr = std::sin(b.rot);
        for (const Face& f : faces) {
            for (int t2 = 0; t2 < 12; ++t2) {
                int k = ord[t2];
                float x = C[f.q[k]][0], y = C[f.q[k]][1], z = C[f.q[k]][2];
                float yr = y * cr - z * sr;                     
                float zr = y * sr + z * cr;
                x = x * b.sc + b.ox; y = yr * b.sc + b.oy; z = zr * b.sc + b.oz;
                
                
                
                if (axScale < 1.0f) x = 4.0f + (x - 4.0f) * axScale;
                x *= 0.9f; y *= 0.9f; z *= 0.9f;                
                
                
                
                
                
                
                float axs = axScale;
                float h = (axs < 1.0f) ? std::sqrt(1.0f - axs * axs) : 0.0f;
                float sx = (x * (ca * axs) + y * sa + z * (h * ca)) * unit;
                float sy = (x * (sa * axs) + y * (-ca) + z * (h * sa)) * unit;
                float z3d = x * h - z * axs;                    
                Vert v;
                v.x = 2.0f * (cx + sx) / W - 1.0f;
                v.y = 1.0f - 2.0f * (cy + sy) / H;
                v.z = zBase - z3d * unit * zScale;
                v.u = f.uv[k][0] / TS; v.v = f.uv[k][1] / TS;
                v.r = v.g = v.b = f.shade; v.a = a;
                arrowVerts.push_back(v);
            }
        }
    }
}



void Renderer::PushItemIcon(int id, float cx, float cy, float unit, float a, float z) {
    if (id == 131 || id == 132) { PushBedIcon(cx, cy, unit * 1.6f, a, z); return; }
    if (IsItem(id)) PushItemSprite(id, cx, cy, unit * 1.6f, a, z);
    else PushBlockIcon(cx, cy, unit, id, a, z);
}









namespace {


struct BedC { float x, y, z, u, v; };
struct BedQ { BedC p[4]; float sh; };
static void BuildBedComposite(std::vector<BedQ>& qs) {
    
    auto finish = [](BedC& p, int head) {
        const float x = -p.x, y = -p.z, z = -p.y;   
        p.x = x + 1.0f;
        p.y = y + 0.5625f;
        p.z = z + (head ? 1.0f : 0.0f);
    };
    
    static const float PC[8][3] = {
        {0,0,0},{1,0,0},{1,1,0},{0,1,0},
        {0,0,0.375f},{1,0,0.375f},{1,1,0.375f},{0,1,0.375f} };
    
    
    static const int   PF[6][4] = { {5,4,0,1},{2,3,7,6},{0,4,7,3},{1,0,3,2},{5,1,2,6},{4,5,6,7} };
    static const float PUV[6][4][2] = {
        { {22,0},{6,0},{6,6},{22,6} },     
        { {38,6},{22,6},{22,0},{38,0} },   
        { {6,6},{0,6},{0,22},{6,22} },     
        { {22,6},{6,6},{6,22},{22,22} },   
        { {28,6},{22,6},{22,22},{28,22} }, 
        { {44,6},{28,6},{28,22},{44,22} }  
    };
    static const float PSH[6] = { 0.5f, 1.0f, 0.6f, 0.8f, 0.6f, 0.8f };   
    for (int piece = 0; piece < 2; ++piece) {           
        const float vOfs = piece ? 0.0f : 22.0f;
        for (int f = 0; f < 6; ++f) {
            BedQ q;
            for (int k = 0; k < 4; ++k) {
                const int ci = PF[f][k];
                q.p[k].x = PC[ci][0]; q.p[k].y = PC[ci][1]; q.p[k].z = PC[ci][2];
                q.p[k].u = PUV[f][k][0] / 64.0f;
                q.p[k].v = (PUV[f][k][1] + vOfs) / 64.0f;
                finish(q.p[k], piece);
            }
            q.sh = PSH[f];
            qs.push_back(q);
        }
    }
    
    struct Leg { float b[2][3]; int v0; int t; };
    static const Leg LEGS[4] = {
        { { {0,0.375f,0},        {0.1875f,0.5625f,0.1875f} },    6, 0 },   
        { { {-1,0.375f,0},       {-0.8125f,0.5625f,0.1875f} },  18, 1 },   
        { { {0,0.375f,-1},       {0.1875f,0.5625f,-0.8125f} },   0, 2 },   
        { { {-1,0.375f,-1},      {-0.8125f,0.5625f,-0.8125f} }, 12, 3 },   
    };
    static const int CX[8] = { 0,1,0,1, 0,1,0,1 };   
    static const int CY[8] = { 0,0,1,1, 0,0,1,1 };
    static const int CZ[8] = { 0,0,0,0, 1,1,1,1 };
    
    auto legNet = [](int t, BedC& p) {
        const float x = p.x, y = p.y, z = p.z;
        switch (t) {
        case 0: p.x = z;  p.y = x;  p.z = y; break;   
        case 1: p.x = -x; p.y = z;  p.z = y; break;   
        case 2: p.x = x;  p.y = -z; p.z = y; break;   
        case 3: p.x = -z; p.y = -x; p.z = y; break;   
        }
    };
    static const int   LF[5][4] = { {2,3,7,6},{0,4,7,3},{1,0,3,2},{5,1,2,6},{4,5,6,7} };
    static const float LUV[5][4][2] = {
        { {59,3},{56,3},{56,0},{59,0} },   
        { {53,3},{50,3},{50,6},{53,6} },   
        { {56,3},{53,3},{53,6},{56,6} },   
        { {59,3},{56,3},{56,6},{59,6} },   
        { {62,3},{59,3},{59,6},{62,6} }    
    };
    static const float LSH[5] = { 1.0f, 0.6f, 0.8f, 0.6f, 0.8f };
    for (int L = 0; L < 4; ++L) {
        const Leg& lg = LEGS[L];
        const int head = (L < 2) ? 1 : 0;
        for (int f = 0; f < 5; ++f) {
            BedQ q;
            for (int k = 0; k < 4; ++k) {
                const int ci = LF[f][k];
                q.p[k].x = lg.b[CX[ci]][0]; q.p[k].y = lg.b[CY[ci]][1]; q.p[k].z = lg.b[CZ[ci]][2];
                legNet(lg.t, q.p[k]);
                q.p[k].u = LUV[f][k][0] / 64.0f;
                q.p[k].v = (LUV[f][k][1] + lg.v0) / 64.0f;
                finish(q.p[k], head);
            }
            q.sh = LSH[f];
            qs.push_back(q);
        }
    }
}
} 








void Renderer::PushWItemBed(float wx, float wyOrigin, float wz, float spin,
                            float lr, float lg, float lb) {
    if (!hasWvp || !bedItemTex.srv) return;
    std::vector<BedQ> qs; qs.reserve(32);
    BuildBedComposite(qs);
    static const int idx[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };   
    float cs = cosf(spin), sn = sinf(spin);
    for (auto& q : qs) {
        Vert seq[12]; bool ok = true;
        for (int ii = 0; ii < 12; ++ii) {
            const BedC& p = q.p[idx[ii]];
            float lx = (p.x - 0.5f) * 0.25f;                     
            float ly = (p.y - 0.5f) * 0.25f + 0.0625f;
            float lz = (p.z - 0.5f) * 0.25f + 0.125f;
            float rx = lx * cs + lz * sn;                        
            float rz = -lx * sn + lz * cs;
            if (!WProject(wx + rx, wyOrigin + ly, wz + rz, seq[ii])) { ok = false; break; }
            seq[ii].u = p.u; seq[ii].v = p.v;
            seq[ii].r = q.sh * lr; seq[ii].g = q.sh * lg; seq[ii].b = q.sh * lb;
            seq[ii].a = 1.0f;
        }
        if (!ok) continue;
        for (int ii = 0; ii < 12; ++ii) bedItemVerts.push_back(seq[ii]);
    }
}





void Renderer::PushBedIcon(float cx, float cy, float w, float a, float z) {
    if (!bedTex.srv) { PushBlockIcon(cx, cy, w / 1.6f, 131, a, z); return; }
    std::vector<BedQ> qs; qs.reserve(32);
    BuildBedComposite(qs);
    auto rotY = [](BedC& p, float ang) { float c = cosf(ang), s = sinf(ang);
        float x = p.x * c + p.z * s, zz = -p.x * s + p.z * c; p.x = x; p.z = zz; };
    auto rotX = [](BedC& p, float ang) { float c = cosf(ang), s = sinf(ang);
        float y = p.y * c - p.z * s, zz = p.y * s + p.z * c; p.y = y; p.z = zz; };
    float depth[32]; int n = 0;
    for (auto& q : qs) {   
        for (auto& p : q.p) { rotY(p, 2.7925268f); rotX(p, 0.5235988f); }
        depth[n++] = (q.p[0].z + q.p[1].z + q.p[2].z + q.p[3].z) * 0.25f;
    }
    
    std::vector<int> order(n); for (int i = 0; i < n; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&](int A, int B) { return depth[A] < depth[B]; });
    float mnX = 1e9f, mxX = -1e9f, mnY = 1e9f, mxY = -1e9f;
    for (auto& q : qs) for (auto& p : q.p) {
        if (p.x < mnX) mnX = p.x; if (p.x > mxX) mxX = p.x;
        if (p.y < mnY) mnY = p.y; if (p.y > mxY) mxY = p.y;
    }
    const float bw = std::max(mxX - mnX, 1e-4f), bh = std::max(mxY - mnY, 1e-4f);
    const float S = std::min(w / bw, w * 0.8f / bh);
    const float midX = (mnX + mxX) * 0.5f, midY = (mnY + mxY) * 0.5f;
    const float W2 = (float)cw, H2 = (float)ch;
    const int idx[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };   
    for (int oi : order) {
        const BedQ& q = qs[oi];
        for (int ii = 0; ii < 12; ++ii) {
            const BedC& p = q.p[idx[ii]];
            Vert v;
            v.x = 2.0f * (cx + (p.x - midX) * S) / W2 - 1.0f;
            v.y = 1.0f - 2.0f * (cy - (p.y - midY) * S) / H2;
            v.z = z;
            v.u = p.u; v.v = p.v;
            v.r = v.g = v.b = q.sh; v.a = a;
            bedItemVerts.push_back(v);
        }
    }
}




void Renderer::PushBedHeld(const Mat4& m, float zScale, float a, float r, float g, float b) {
    if (!bedTex.srv) return;
    std::vector<BedQ> qs; qs.reserve(32);
    BuildBedComposite(qs);
    const int idx[12] = { 0,1,2, 0,2,3, 0,2,1, 0,3,2 };   
    for (auto& q : qs) {
        Vec3 p[4];
        for (int k = 0; k < 4; ++k)
            p[k] = MatTransformPoint(m, q.p[k].x - 0.5f, q.p[k].y - 0.375f, q.p[k].z - 0.0f);
        for (int ii = 0; ii < 12; ++ii) {
            Vert v;
            if (!MapVert(p[idx[ii]], zScale, v)) return;
            v.u = q.p[idx[ii]].u; v.v = q.p[idx[ii]].v;
            v.r = q.sh * r; v.g = q.sh * g; v.b = q.sh * b; v.a = a;
            bedItemVerts.push_back(v);
        }
    }
}



bool Renderer::UpdateSpeechTex(int idx, const uint8_t* bgra, int w, int h) {
    if (!dev || !ctx || !bgra || w <= 0 || h <= 0) return false;
    if (idx >= (int)dynSrv.size()) dynSrv.resize(idx + 1);
    if (idx >= (int)dynTex.size()) {
        dynTex.resize(idx + 1);
        dynTexW.resize(idx + 1, 0);
        dynTexH.resize(idx + 1, 0);
    }
    if (!dynTex[idx] || dynTexW[idx] != w || dynTexH[idx] != h) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = (UINT)w; d.Height = (UINT)h;
        d.MipLevels = 1; d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(dev->CreateTexture2D(&d, nullptr, &tex))) return false;
        ComPtr<ID3D11ShaderResourceView> srv;
        if (FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return false;
        dynTex[idx] = tex;
        dynSrv[idx] = srv;
        dynTexW[idx] = w; dynTexH[idx] = h;
    }
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(ctx->Map(dynTex[idx].Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) return false;
    for (int y = 0; y < h; ++y) {
        const uint8_t* src = bgra + (size_t)y * w * 4;
        uint8_t* dst = (uint8_t*)map.pData + (size_t)y * map.RowPitch;
        for (int x = 0; x < w; ++x) {
            uint8_t b = src[x * 4 + 0], g = src[x * 4 + 1], r = src[x * 4 + 2], a = src[x * 4 + 3];
            dst[x * 4 + 0] = (uint8_t)(b * a / 255);   
            dst[x * 4 + 1] = (uint8_t)(g * a / 255);   
            dst[x * 4 + 2] = (uint8_t)(r * a / 255);   
            dst[x * 4 + 3] = a;
        }
    }
    ctx->Unmap(dynTex[idx].Get(), 0);
    return true;
}


void Renderer::PushSpeechQuad(float cx, float cyTop, float w, float h, int idx, float alpha,
                              float uvU, float uvV) {
    if (idx >= (int)dynSrv.size() || !dynSrv[idx]) return;
    const float W = (float)cw, H = (float)ch;
    float x0 = cx - w * 0.5f, y0 = cyTop, x1 = x0 + w, y1 = y0 + h;
    const float pos[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float uv[4][2] = { { 0, 0 }, { uvU, 0 }, { uvU, uvV }, { 0, uvV } };   
    const int idxs[6] = { 0, 2, 1, 0, 3, 2 };
    for (int k : idxs) {
        Vert v;
        v.x = 2.0f * pos[k][0] / W - 1.0f;
        v.y = 1.0f - 2.0f * pos[k][1] / H;
        v.z = 0.04f;
        v.u = uv[k][0]; v.v = uv[k][1];
        v.r = v.g = v.b = 1.0f; v.a = alpha;
        speechVerts.push_back(v);
    }
}

void Renderer::PushTag(float cx, float cy, float w, float h, float alpha) {
    if (!tagSrv || tagName.empty()) return;
    const float W = (float)cw, H = (float)ch;
    float x0 = cx - w * 0.5f, y0 = cy - h * 0.5f;

    
    {
        const float pos[4][2] = { { x0, y0 }, { x0 + w, y0 }, { x0 + w, y0 + h }, { x0, y0 + h } };
        const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        const int idx[6] = { 0, 2, 1, 0, 3, 2 };   
        for (int k : idx) {
            Vert v;
            v.x = 2.0f * pos[k][0] / W - 1.0f;
            v.y = 1.0f - 2.0f * pos[k][1] / H;
            v.z = 0.05f;
            v.u = uv[k][0]; v.v = uv[k][1];
            v.r = v.g = v.b = 0.0f; v.a = 0.25f * alpha;
            tagBgVerts.push_back(v);
        }
    }

    
    {
        const float pos[4][2] = { { x0, y0 }, { x0 + w, y0 }, { x0 + w, y0 + h }, { x0, y0 + h } };
        const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        const int idx[6] = { 0, 2, 1, 0, 3, 2 };   
        for (int k : idx) {
            Vert v;
            v.x = 2.0f * pos[k][0] / W - 1.0f;
            v.y = 1.0f - 2.0f * pos[k][1] / H;
            v.z = 0.05f;
            v.u = uv[k][0]; v.v = uv[k][1];
            v.r = v.g = v.b = 1.0f; v.a = alpha;
            tagVerts.push_back(v);
        }
    }
}

void Renderer::EnsureVB(size_t vertCount) {
    UINT need = (UINT)vertCount;
    if (need <= vbCap) return;
    UINT cap = std::max<UINT>(512, (UINT)(need * 2));
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = cap * sizeof(Vert);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &vb))) vbCap = cap;
}

void Renderer::EndFrame() {
    size_t total = shadowVerts.size() + tagBgVerts.size() + meshVerts.size()
                 + capeVerts.size() + tagVerts.size();
    for (int s = 1; s < N_SKIN_SLOTS; ++s) total += meshSlotVerts[s].size() + capeSlotVerts[s].size();
    total += 0
                 + overlayVerts.size() + uiHotVerts.size() + uiSelVerts.size()
                 + wSolidVerts.size() + wGlassVerts.size() + wDepthVerts.size() + speechVerts.size();   
    for (const auto& tg : wTexGroups) total += tg.second.size();   
    for (const auto& gv : guiVerts) total += gv.size();
    for (int i = 0; i < nBtex; ++i) total += blockVerts[i].size() + partVerts[i].size();
    total += bedVerts.size();                                            
    total += chestVerts.size();                                          
    for (int i = 0; i < 10; ++i) total += destroyVerts[i].size();        
    for (int i = 0; i < N_ITEM_DEF; ++i) total += itemVerts[i].size();
    for (int i = 0; i < N_NEW_ITEM_DEF; ++i) total += newItemVerts[i].size();   
    total += bedItemVerts.size();                                        
    for (int i = 0; i < N_ITEM_DEF; ++i) total += heldVerts[i].size();   
    for (int i = 0; i < N_NEW_ITEM_DEF; ++i) total += heldNewVerts[i].size(); 
    for (int b = 0; b < 3; ++b) total += bowPullVerts[b].size();         
    total += heldTridentVerts.size();                                    
    total += arrowVerts.size();                                          
    total += critVerts.size();                                           
    for (int i = 0; i < N_MOB_TEX; ++i) total += mobVerts[i].size();     
    EnsureVB(total);
    if (vb) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ctx->Map(vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            Vert* v = (Vert*)m.pData;
            UINT n = 0;
            
            if (!wDepthVerts.empty())   
                { memcpy(v + n, wDepthVerts.data(), wDepthVerts.size() * sizeof(Vert)); n += (UINT)wDepthVerts.size(); }
            for (int i = 0; i < nBtex; ++i) {
                for (const auto* src : { &blockVerts[i], &partVerts[i] })
                    if (!src->empty()) { memcpy(v + n, src->data(), src->size() * sizeof(Vert)); n += (UINT)src->size(); }
            }
            if (!bedVerts.empty())     
                { memcpy(v + n, bedVerts.data(), bedVerts.size() * sizeof(Vert)); n += (UINT)bedVerts.size(); }
            if (!chestVerts.empty())   
                { memcpy(v + n, chestVerts.data(), chestVerts.size() * sizeof(Vert)); n += (UINT)chestVerts.size(); }
            for (int i = 0; i < 10; ++i)   
                if (!destroyVerts[i].empty())
                    { memcpy(v + n, destroyVerts[i].data(), destroyVerts[i].size() * sizeof(Vert)); n += (UINT)destroyVerts[i].size(); }
            if (!wSolidVerts.empty())   
                { memcpy(v + n, wSolidVerts.data(), wSolidVerts.size() * sizeof(Vert)); n += (UINT)wSolidVerts.size(); }
            
            for (int i = 0; i < N_ITEM_DEF; ++i)
                if (!itemVerts[i].empty()) { memcpy(v + n, itemVerts[i].data(), itemVerts[i].size() * sizeof(Vert)); n += (UINT)itemVerts[i].size(); }
            for (int i = 0; i < N_NEW_ITEM_DEF; ++i)   
                if (!newItemVerts[i].empty()) { memcpy(v + n, newItemVerts[i].data(), newItemVerts[i].size() * sizeof(Vert)); n += (UINT)newItemVerts[i].size(); }
            if (!bedItemVerts.empty())  
                { memcpy(v + n, bedItemVerts.data(), bedItemVerts.size() * sizeof(Vert)); n += (UINT)bedItemVerts.size(); }
            for (const auto* src : { &shadowVerts, &tagBgVerts, &meshVerts })
                if (!src->empty()) { memcpy(v + n, src->data(), src->size() * sizeof(Vert)); n += (UINT)src->size(); }
            for (int s = 1; s < N_SKIN_SLOTS; ++s)
                if (!meshSlotVerts[s].empty()) { memcpy(v + n, meshSlotVerts[s].data(), meshSlotVerts[s].size() * sizeof(Vert)); n += (UINT)meshSlotVerts[s].size(); }
            
            for (int i = 0; i < N_ITEM_DEF; ++i)
                if (!heldVerts[i].empty()) { memcpy(v + n, heldVerts[i].data(), heldVerts[i].size() * sizeof(Vert)); n += (UINT)heldVerts[i].size(); }
            for (int i = 0; i < N_NEW_ITEM_DEF; ++i)
                if (!heldNewVerts[i].empty()) { memcpy(v + n, heldNewVerts[i].data(), heldNewVerts[i].size() * sizeof(Vert)); n += (UINT)heldNewVerts[i].size(); }
            for (int b = 0; b < 3; ++b)
                if (!bowPullVerts[b].empty()) { memcpy(v + n, bowPullVerts[b].data(), bowPullVerts[b].size() * sizeof(Vert)); n += (UINT)bowPullVerts[b].size(); }
            if (!heldTridentVerts.empty()) { memcpy(v + n, heldTridentVerts.data(), heldTridentVerts.size() * sizeof(Vert)); n += (UINT)heldTridentVerts.size(); }
            if (!arrowVerts.empty()) { memcpy(v + n, arrowVerts.data(), arrowVerts.size() * sizeof(Vert)); n += (UINT)arrowVerts.size(); }
            if (!critVerts.empty()) { memcpy(v + n, critVerts.data(), critVerts.size() * sizeof(Vert)); n += (UINT)critVerts.size(); }
            for (int i = 0; i < N_MOB_TEX; ++i)
                if (!mobVerts[i].empty()) { memcpy(v + n, mobVerts[i].data(), mobVerts[i].size() * sizeof(Vert)); n += (UINT)mobVerts[i].size(); }
            if (!wGlassVerts.empty())   
                { memcpy(v + n, wGlassVerts.data(), wGlassVerts.size() * sizeof(Vert)); n += (UINT)wGlassVerts.size(); }
            for (const auto& tg : wTexGroups)   
                if (!tg.second.empty()) { memcpy(v + n, tg.second.data(), tg.second.size() * sizeof(Vert)); n += (UINT)tg.second.size(); }
            if (!capeVerts.empty()) { memcpy(v + n, capeVerts.data(), capeVerts.size() * sizeof(Vert)); n += (UINT)capeVerts.size(); }
            for (int s = 1; s < N_SKIN_SLOTS; ++s)
                if (!capeSlotVerts[s].empty()) { memcpy(v + n, capeSlotVerts[s].data(), capeSlotVerts[s].size() * sizeof(Vert)); n += (UINT)capeSlotVerts[s].size(); }
            if (!tagVerts.empty()) { memcpy(v + n, tagVerts.data(), tagVerts.size() * sizeof(Vert)); n += (UINT)tagVerts.size(); }
            if (!speechVerts.empty())   
                { memcpy(v + n, speechVerts.data(), speechVerts.size() * sizeof(Vert)); n += (UINT)speechVerts.size(); }
            for (const auto* src : { &uiHotVerts, &uiSelVerts })
                if (!src->empty()) { memcpy(v + n, src->data(), src->size() * sizeof(Vert)); n += (UINT)src->size(); }
            
            
            
            for (const auto& gv : guiVerts)
                if (!gv.empty()) { memcpy(v + n, gv.data(), gv.size() * sizeof(Vert)); n += (UINT)gv.size(); }
            if (!overlayVerts.empty())
                { memcpy(v + n, overlayVerts.data(), overlayVerts.size() * sizeof(Vert)); n += (UINT)overlayVerts.size(); }
            ctx->Unmap(vb.Get(), 0);
        }
    }

    if (rtv && dsv) {
        ctx->ClearRenderTargetView(rtv.Get(), clearCol);
        ctx->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        ID3D11RenderTargetView* rt[] = { rtv.Get() };
        ctx->OMSetRenderTargets(1, rt, dsv.Get());
        ctx->OMSetDepthStencilState(dss.Get(), 0);
        D3D11_VIEWPORT vp{ 0, 0, (FLOAT)cw, (FLOAT)ch, 0, 1 };
        ctx->RSSetViewports(1, &vp);
        ctx->RSSetState(hasWvp ? rastNoCull.Get() : rast.Get());   
        ctx->OMSetBlendState(blend.Get(), nullptr, ~0u);
        ctx->IASetInputLayout(il.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        UINT stride = sizeof(Vert), offset = 0;
        ID3D11Buffer* vbs[] = { vb.Get() };
        ctx->IASetVertexBuffers(0, 1, vbs, &stride, &offset);
        ctx->VSSetShader(vs.Get(), nullptr, 0);
        ctx->PSSetShader(ps.Get(), nullptr, 0);
        ctx->PSSetSamplers(0, 1, sampler.GetAddressOf());
        UINT start = 0;
        auto draw = [&](const std::vector<Vert>& verts, ID3D11ShaderResourceView* srv) {
            if (verts.empty() || !srv) return;
            ID3D11ShaderResourceView* srvs[] = { srv };
            ctx->PSSetShaderResources(0, 1, srvs);
            ctx->Draw((UINT)verts.size(), start);
            start += (UINT)verts.size();
        };
        
        
        
        if (!wDepthVerts.empty()) {              
                                                 
            ctx->OMSetBlendState(blendDepthOnly.Get(), nullptr, ~0u);
            draw(wDepthVerts, whiteSrv.Get());
            ctx->OMSetBlendState(blend.Get(), nullptr, ~0u);
        }
        for (int i = 0; i < nBtex; ++i) {
            draw(blockVerts[i], btex[i].srv.Get());
            draw(partVerts[i], btex[i].srv.Get());
        }
        draw(bedVerts, bedTex.srv.Get());   
        draw(chestVerts, chestAtlas.srv.Get());   
        
        
        
        
        if (psCrumbling && blendCrumbling) {
            ctx->PSSetShader(psCrumbling.Get(), nullptr, 0);
            ctx->OMSetBlendState(blendCrumbling.Get(), nullptr, ~0u);
            ctx->OMSetDepthStencilState(dssNoWrite.Get(), 0);
            for (int i = 0; i < 10; ++i)
                draw(destroyVerts[i], destroyTex[i].srv.Get());
            ctx->PSSetShader(ps.Get(), nullptr, 0);
            ctx->OMSetBlendState(blend.Get(), nullptr, ~0u);
            ctx->OMSetDepthStencilState(dss.Get(), 0);
        }
        draw(wSolidVerts, whiteSrv.Get());   
        
        for (int i = 0; i < N_ITEM_DEF; ++i)
            draw(itemVerts[i], itemTex[i].srv.Get());
        for (int i = 0; i < N_NEW_ITEM_DEF; ++i)   
            draw(newItemVerts[i], newItemTex[i].srv.Get());
        draw(bedItemVerts, bedItemTex.srv.Get());   
        draw(shadowVerts, shadowSrv.Get());
        draw(tagBgVerts, whiteSrv.Get());
        draw(meshVerts, skinSrv.Get());
        for (int s = 1; s < N_SKIN_SLOTS; ++s) draw(meshSlotVerts[s], skinSlotSrv[s].Get());
        
        
        
        for (int i = 0; i < N_ITEM_DEF; ++i) {
            if (i >= 35 && i <= 41 && spearHeldTex[i - 35].srv)
                draw(heldVerts[i], spearHeldTex[i - 35].srv.Get());
            else
                draw(heldVerts[i], itemTex[i].srv.Get());
        }
        for (int i = 0; i < N_NEW_ITEM_DEF; ++i)
            draw(heldNewVerts[i], newItemTex[i].srv.Get());
        for (int b = 0; b < 3; ++b)
            if (bowPullTex[b].srv) draw(bowPullVerts[b], bowPullTex[b].srv.Get());
        draw(heldTridentVerts, tridentTex.srv.Get());   
        draw(arrowVerts, arrowsTex.srv.Get());   
        draw(critVerts, critTex.srv.Get());      
        for (int i = 0; i < N_MOB_TEX; ++i)      
            draw(mobVerts[i], mobTex[i].srv.Get());
        if (!wGlassVerts.empty()) {              
            ctx->OMSetDepthStencilState(dssNoWrite.Get(), 0);
            draw(wGlassVerts, whiteSrv.Get());
            ctx->OMSetDepthStencilState(dss.Get(), 0);
        }
        if (!wTexGroups.empty()) {               
                                                 
                                                 
                                                 
            for (const auto& tg : wTexGroups)
                if (tg.first < (int)dynSrv.size() && dynSrv[tg.first])
                    draw(tg.second, dynSrv[tg.first].Get());
        }
        draw(capeVerts, capeOfThisFrame ? capeOfSrv.Get() : capeSrv.Get());
        for (int s = 1; s < N_SKIN_SLOTS; ++s)
            draw(capeSlotVerts[s], capeSlotOf[s] ? capeOfSlotSrv[s].Get() : capeSlotSrv[s].Get());
        draw(tagVerts, tagSrv.Get());
        if (!speechVerts.empty())                
            draw(speechVerts, dynSrv[SpeechTexSlot()].Get());
        
        
        draw(uiHotVerts, hotbar.srv.Get());
        draw(uiSelVerts, hotbarSel.srv.Get());
        
        for (int i = 0; i < N_GUI_TEX; ++i)
            draw(guiVerts[i], guiTex[i].srv.Get());
        
        if (!overlayVerts.empty()) {
            {   
                
                static int olg = 0;
                if (cw > 800 && !hasWvp && olg++ < 300) {
                    char pp[MAX_PATH]; GetTempPathA(MAX_PATH, pp); strcat_s(pp, "pet_overlay.log");
                    FILE* ff = nullptr;
                    if (!fopen_s(&ff, pp, "a") && ff) {
                        fprintf(ff, "[overlay] draw n=%zu v0=(%.3f,%.3f,%.3f) rgba=(%.2f,%.2f,%.2f,%.2f) cw=%u ch=%u\n",
                                overlayVerts.size(), overlayVerts[0].x, overlayVerts[0].y, overlayVerts[0].z,
                                overlayVerts[0].r, overlayVerts[0].g, overlayVerts[0].b, overlayVerts[0].a, cw, ch);
                        fclose(ff);
                    }
                }
            }
            ctx->OMSetDepthStencilState(depthDisabled.Get(), 0);
            draw(overlayVerts, whiteSrv.Get());
            ctx->OMSetDepthStencilState(dss.Get(), 0);
        }
    }
    swap->Present(0, 0);
}

#include "skin.h"
#include <wincodec.h>
#include <winhttp.h>
#include <wrl/client.h>
#include <thread>
#include <mutex>
#include <algorithm>
#include <cstdio>
#include <cstdarg>

#pragma comment(lib, "winhttp.lib")

using Microsoft::WRL::ComPtr;


static void Flog(const char* fmt, ...) {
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
    fprintf(f, "\n");
    fclose(f);
}





static constexpr uint32_t BGRA(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (uint32_t)a << 24 | (uint32_t)b << 16 | (uint32_t)g << 8 | r;
}

static void Fill(Skin& s, int x, int y, int w, int h, uint32_t c) {
    for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; ++i) {
            if (i < 0 || j < 0 || i >= s.w || j >= s.h) continue;
            ((uint32_t*)s.bgra.data())[j * s.w + i] = c;
        }
}

static bool DecodePngData(const uint8_t* d, size_t n, Skin& out);   
static std::wstring g_skinMcRoot;   
void SetSkinMcRoot(const std::wstring& root) { g_skinMcRoot = root; }

Skin MakeDefaultSkin() {
    
    {
        std::wstring root = g_skinMcRoot;
        if (root.empty()) {
            wchar_t ad[MAX_PATH]{};
            if (GetEnvironmentVariableW(L"APPDATA", ad, MAX_PATH))
                root = std::wstring(ad) + L"\\.minecraft";
        }
        static const char* kStevePaths[] = {
            "assets/minecraft/textures/entity/player/wide/steve.png",
            "assets/minecraft/textures/entity/player/slim/steve.png",
            "assets/minecraft/textures/entity/steve.png",
        };
        if (!root.empty()) {
            for (const char* rel : kStevePaths) {
                std::vector<uint8_t> bytes;
                if (!ReadMcJarAssetShared(root.c_str(), rel, bytes) || bytes.empty()) continue;
                Skin png;
                if (DecodePngData(bytes.data(), bytes.size(), png)) return png;
            }
        }
    }
    
    {
        Skin png;
        if (LoadSkinFromPngFile(L"assets/minecraft/textures/entity/steve.png", png))
            return png;
        if (LoadSkinFromPngFile(L"assets/minecraft/textures/entity/player/wide/steve.png", png))
            return png;
    }

    Skin s;
    s.w = 64; s.h = 64;
    s.bgra.assign(64 * 64 * 4, 0);

    
    const uint32_t skin  = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t hair  = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t shirt = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t pants = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t shoes = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t white = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t iris  = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t nose  = BGRA(0xFF, 0xFF, 0xFF);
    const uint32_t mouth = BGRA(0xFF, 0xFF, 0xFF);

    
    Fill(s, 0, 0, 32, 16, hair);
    Fill(s, 0, 10, 8, 6, skin);    
    Fill(s, 16, 10, 8, 6, skin);   
    Fill(s, 8, 10, 8, 6, skin);    
    Fill(s, 8, 10, 1, 1, hair);    
    Fill(s, 15, 10, 1, 1, hair);
    Fill(s, 9, 11, 1, 1, white);   
    Fill(s, 10, 11, 1, 1, iris);
    Fill(s, 13, 11, 1, 1, iris);
    Fill(s, 14, 11, 1, 1, white);
    Fill(s, 11, 12, 2, 1, nose);
    Fill(s, 10, 14, 4, 1, mouth);

    
    Fill(s, 40, 0, 8, 8, hair);    
    Fill(s, 40, 8, 8, 2, hair);    
    Fill(s, 32, 8, 8, 2, hair);    
    Fill(s, 48, 8, 8, 2, hair);    
    Fill(s, 56, 8, 8, 4, hair);    

    
    Fill(s, 16, 16, 24, 16, shirt);
    Fill(s, 28, 16, 8, 4, pants);  

    
    Fill(s, 40, 16, 16, 16, skin);

    
    Fill(s, 0, 16, 16, 16, pants);
    Fill(s, 0, 29, 16, 3, shoes);
    Fill(s, 8, 16, 8, 4, shoes);   

    
    Fill(s, 32, 48, 16, 16, skin);
    Fill(s, 16, 48, 16, 16, pants);
    Fill(s, 16, 61, 16, 3, shoes);
    Fill(s, 24, 48, 8, 4, shoes);
    return s;
}





static bool DecodePngData(const uint8_t* d, size_t n, Skin& out) {
    ComPtr<IWICImagingFactory> f;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&f)))) return false;
    ComPtr<IWICStream> stream;
    if (FAILED(f->CreateStream(&stream))) return false;
    if (FAILED(stream->InitializeFromMemory(const_cast<uint8_t*>(d), (DWORD)n))) return false;
    ComPtr<IWICBitmapDecoder> dec;
    if (FAILED(f->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &dec))) return false;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(dec->GetFrame(0, &frame))) return false;
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(f->CreateFormatConverter(&conv))) return false;
    if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                                WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) return false;
    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    
    bool okSkin = w == 64 && (h == 64 || h == 32);
    bool okCape = (w == 46 && h == 22) || (w == 92 && h == 44);
    if (!okSkin && !okCape) return false;
    out.w = (int)w; out.h = (int)h;
    out.bgra.resize(w * h * 4);
    return SUCCEEDED(conv->CopyPixels(nullptr, w * 4, (UINT)out.bgra.size(), out.bgra.data()));
}

bool LoadSkinFromPngFile(const wchar_t* path, Skin& out) {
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
    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    if (!((w == 64 && (h == 64 || h == 32)))) return false;
    out.w = (int)w; out.h = (int)h;
    out.bgra.resize(w * h * 4);
    return SUCCEEDED(conv->CopyPixels(nullptr, w * 4, (UINT)out.bgra.size(), out.bgra.data()));
}





static std::wstring Utf8ToWide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

static bool HttpGetBytes(const wchar_t* host, const wchar_t* path, bool secure, std::vector<uint8_t>& out) {
    bool ok = false;
    HINTERNET ses = WinHttpOpen(L"PET/0.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(L"PET/0.1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return false;
    WinHttpSetTimeouts(ses, 5000, 5000, 5000, 8000);
    HINTERNET con = WinHttpConnect(ses, host,
                                   secure ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
    if (con) {
        HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           secure ? WINHTTP_FLAG_SECURE : 0);
        if (req) {
            if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                   WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(req, nullptr)) {
                DWORD status = 0, sz = sizeof(status);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
                if (status == 200) {
                    ok = true;
                    for (;;) {
                        DWORD avail = 0;
                        if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0) break;
                        size_t o = out.size();
                        out.resize(o + avail);
                        DWORD rd = 0;
                        if (!WinHttpReadData(req, out.data() + o, avail, &rd) || rd == 0) {
                            out.resize(o);
                            break;
                        }
                        out.resize(o + rd);
                    }
                } else {
                    Flog("http status=%lu host=%ls path=%ls", status, host, path);
                }
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    }
    WinHttpCloseHandle(ses);
    return ok;
}

static bool HttpGetString(const wchar_t* host, const wchar_t* path, std::string& out) {
    std::vector<uint8_t> bytes;
    if (!HttpGetBytes(host, path, true, bytes)) return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}

static bool ExtractQuoted(const std::string& s, const char* key, std::string& val) {
    
    auto isWs = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    std::string pat = std::string("\"") + key + "\"";
    auto p = s.find(pat);
    if (p == std::string::npos) return false;
    p += pat.size();
    while (p < s.size() && isWs(s[p])) ++p;
    if (p >= s.size() || s[p] != ':') return false;
    ++p;
    while (p < s.size() && isWs(s[p])) ++p;
    if (p >= s.size() || s[p] != '"') return false;
    auto q = s.find('"', p + 1);
    if (q == std::string::npos) return false;
    val = s.substr(p + 1, q - (p + 1));
    return true;
}

static bool B64Decode(const std::string& in, std::string& out) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int val = 0, bits = 0;
    out.clear();
    for (char c : in) {
        if (c == '=' || c == '\n' || c == '\r') continue;
        const char* p = strchr(T, c);
        if (!p) return false;
        val = (val << 6) | (int)(p - T);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((char)((val >> bits) & 0xFF));
        }
    }
    return true;
}

static bool FetchSkin(const std::wstring& wname, Skin& out) {
    
    int n = WideCharToMultiByte(CP_UTF8, 0, wname.data(), (int)wname.size(), nullptr, 0, nullptr, nullptr);
    std::string name(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, wname.data(), (int)wname.size(), name.data(), n, nullptr, nullptr);

    std::string body;
    std::string p1 = "/users/profiles/minecraft/" + name;
    if (!HttpGetString(L"api.mojang.com", Utf8ToWide(p1).c_str(), body)) {
        Flog("stage1 uuid: http fail name=%s", name.c_str());
        return false;
    }
    std::string id;
    if (!ExtractQuoted(body, "id", id) || id.size() != 32) {
        Flog("stage1 uuid: no id, body=%.120s", body.c_str());
        return false;
    }
    Flog("stage1 uuid ok: id=%s", id.c_str());

    
    std::string p2 = "/session/minecraft/profile/" + id;
    body.clear();
    if (!HttpGetString(L"sessionserver.mojang.com", Utf8ToWide(p2).c_str(), body)) {
        Flog("stage2 session: http fail");
        return false;
    }
    std::string b64;
    if (!ExtractQuoted(body, "value", b64)) {
        Flog("stage2 session: no value, body=%.120s", body.c_str());
        return false;
    }
    Flog("stage2 session ok: b64=%d bytes", (int)b64.size());
    std::string texJson;
    if (!B64Decode(b64, texJson)) {
        Flog("stage3 b64 decode fail");
        return false;
    }
    Flog("stage3 tex: %.400s", texJson.c_str());

    
    auto sk = texJson.find("\"SKIN\"");
    if (sk == std::string::npos) {
        Flog("stage3: no SKIN key");
        return false;
    }
    std::string url;
    if (!ExtractQuoted(texJson.substr(sk), "url", url)) {
        Flog("stage3: no url after SKIN");
        return false;
    }
    Flog("stage3 skin url: %s", url.c_str());

    bool secure = url.rfind("https://", 0) == 0;
    std::string rest = secure ? url.substr(8) : url.substr(7);
    auto slash = rest.find('/');
    if (slash == std::string::npos) return false;
    std::string host = rest.substr(0, slash), path = rest.substr(slash);

    
    std::vector<uint8_t> png;
    if (!HttpGetBytes(Utf8ToWide(host).c_str(), Utf8ToWide(path).c_str(), secure, png)) {
        Flog("stage4 png download fail: %s", url.c_str());
        return false;
    }
    Flog("stage4 png bytes=%d", (int)png.size());
    if (!DecodePngData(png.data(), png.size(), out)) {
        Flog("stage4 png decode fail (w x h not 64x64/64x32?)");
        return false;
    }
    out.slim = texJson.find("\"slim\"") != std::string::npos;
    Flog("skin decoded: %dx%d slim=%d", out.w, out.h, (int)out.slim);

    
    auto ck = texJson.find("\"CAPE\"");
    if (ck != std::string::npos) {
        std::string curl;
        if (ExtractQuoted(texJson.substr(ck), "url", curl)) {
            Flog("stage5 cape url: %s", curl.c_str());
            bool csec = curl.rfind("https://", 0) == 0;
            std::string crest = csec ? curl.substr(8) : curl.substr(7);
            auto cslash = crest.find('/');
            if (cslash != std::string::npos) {
                std::vector<uint8_t> cpng;
                if (HttpGetBytes(Utf8ToWide(crest.substr(0, cslash)).c_str(),
                                 Utf8ToWide(crest.substr(cslash)).c_str(), csec, cpng)) {
                    Skin c;
                    if (DecodePngData(cpng.data(), cpng.size(), c)) {
                        out.capeBgra = std::move(c.bgra);
                        out.capeW = c.w; out.capeH = c.h;
                        Flog("cape decoded: %dx%d", c.w, c.h);
                    } else {
                        Flog("cape decode fail");
                    }
                } else {
                    Flog("cape download fail");
                }
            }
        }
    }

    
    {
        std::string p = "/capes/" + name + ".png";
        std::vector<uint8_t> opng;
        if (HttpGetBytes(L"s.optifine.net", Utf8ToWide(p).c_str(), false, opng)) {
            Skin c;
            if (DecodePngData(opng.data(), opng.size(), c)) {
                out.ofCapeBgra = std::move(c.bgra);
                out.ofCapeW = c.w; out.ofCapeH = c.h;
                Flog("optifine cape decoded: %dx%d", c.w, c.h);
            }
        } else {
            Flog("no optifine cape");
        }
    }
    return true;
}


static const int SKIN_FETCH_SLOTS = 8;
static struct {
    std::mutex m;
    Skin result;
    bool ready = false;
} g_fetch[SKIN_FETCH_SLOTS];
static int FetchSlot(int slot) { return (slot >= 0 && slot < SKIN_FETCH_SLOTS) ? slot : 0; }







#include <shlobj.h>

static std::wstring CacheDir() {
    wchar_t* ad = _wgetenv(L"APPDATA");
    std::wstring root = std::wstring(ad ? ad : L".") + L"\\WinCraft";
    CreateDirectoryW(root.c_str(), nullptr);
    std::wstring dir = root + L"\\cache";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

static std::wstring CachePath(const std::wstring& name) {
    std::wstring id = name;
    std::transform(id.begin(), id.end(), id.begin(), ::towlower);
    return CacheDir() + L"\\skin_" + id + L".bin";
}


static void SaveSkinCache(const std::wstring& name, const Skin& s) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, CachePath(name).c_str(), L"wb") || !f) return;
    auto wi = [&](int v) { fwrite(&v, 4, 1, f); };
    auto wv = [&](const std::vector<uint8_t>& v) {
        wi((int)v.size());
        if (!v.empty()) fwrite(v.data(), 1, v.size(), f);
    };
    wi(s.slim ? 1 : 0);
    wi(s.w); wi(s.h); wv(s.bgra);
    wi(s.capeW); wi(s.capeH); wv(s.capeBgra);
    wi(s.ofCapeW); wi(s.ofCapeH); wv(s.ofCapeBgra);
    fclose(f);
    Flog("skin cache saved: %ls", name.c_str());
}

static bool TryLoadCachedSkin(const std::wstring& name, Skin& out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, CachePath(name).c_str(), L"rb") || !f) return false;
    auto ri = [&](int& v) { return fread(&v, 4, 1, f) == 1; };
    auto rv = [&](std::vector<uint8_t>& v) {
        int n = 0;
        if (!ri(n) || n < 0 || n > 16 * 1024 * 1024) return false;
        v.resize(n);
        return n == 0 || fread(v.data(), 1, n, f) == (size_t)n;
    };
    Skin s;
    int slim = 0;
    bool ok = ri(slim) && ri(s.w) && ri(s.h) && rv(s.bgra) &&
              ri(s.capeW) && ri(s.capeH) && rv(s.capeBgra) &&
              ri(s.ofCapeW) && ri(s.ofCapeH) && rv(s.ofCapeBgra);
    fclose(f);
    if (!ok || s.bgra.empty()) return false;
    s.slim = slim != 0;
    out = std::move(s);
    Flog("skin cache hit: %ls", name.c_str());
    return true;
}

void StartSkinFetchFor(int slot, const std::wstring& name) {
    if (name.empty()) return;   
    slot = FetchSlot(slot);
    
    {
        Skin c;
        if (TryLoadCachedSkin(name, c)) {
            std::lock_guard<std::mutex> lk(g_fetch[slot].m);
            g_fetch[slot].result = std::move(c);
            g_fetch[slot].ready = true;
            return;
        }
    }
    std::thread([slot, name] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        Skin s;
        bool ok = false;
        for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
            ok = FetchSkin(name, s);
            if (!ok) Sleep(1500); 
        }
        if (ok) {
            SaveSkinCache(name, s);
            std::lock_guard<std::mutex> lk(g_fetch[slot].m);
            g_fetch[slot].result = std::move(s);
            g_fetch[slot].ready = true;
        }
        CoUninitialize();
    }).detach();
}
void StartSkinFetch(const std::wstring& name) { StartSkinFetchFor(0, name); }

bool TryTakeFetchedSkinFor(int slot, Skin& out) {
    slot = FetchSlot(slot);
    std::lock_guard<std::mutex> lk(g_fetch[slot].m);
    if (!g_fetch[slot].ready) return false;
    out = std::move(g_fetch[slot].result);
    g_fetch[slot].result = Skin{};
    g_fetch[slot].ready = false;
    return true;
}
bool TryTakeFetchedSkin(Skin& out) { return TryTakeFetchedSkinFor(0, out); }

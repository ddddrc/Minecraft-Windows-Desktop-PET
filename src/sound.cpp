



#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "sound.h"

#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <random>
#include <fstream>


static void Slog(const char* fmt, ...) {
    char path[MAX_PATH];
    GetTempPathA(MAX_PATH, path);
    strcat_s(path, "pet_fetch.log");
    FILE* f = nullptr;
    if (fopen_s(&f, path, "a") != 0 || !f) return;
    SYSTEMTIME st; GetLocalTime(&st);
    fprintf(f, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap; va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}




namespace {

struct JVal {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<JVal> arr;
    std::vector<std::pair<std::string, JVal>> obj;
    const JVal* find(const char* key) const {
        if (type != OBJ) return nullptr;
        for (auto& kv : obj) if (kv.first == key) return &kv.second;
        return nullptr;
    }
};

struct JParser {
    const char* p;
    const char* end;
    bool err = false;
    JParser(const char* s, size_t n) : p(s), end(s + n) {}
    void skipWs() {
        while (p < end) {
            char c = *p;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++p;
            else break;
        }
    }
    JVal parse() { skipWs(); return parseValue(); }
    JVal parseValue() {
        skipWs();
        if (p >= end) { err = true; return {}; }
        char c = *p;
        if (c == '{') return parseObj();
        if (c == '[') return parseArr();
        if (c == '"') return parseStr();
        if (c == 't' || c == 'f') return parseBool();
        if (c == 'n') { parseNull(); return {}; }
        return parseNum();
    }
    JVal parseObj() {
        JVal v; v.type = JVal::OBJ;
        ++p; 
        skipWs();
        if (p < end && *p == '}') { ++p; return v; }
        while (p < end) {
            skipWs();
            JVal key = parseStr();
            if (err) return v;
            skipWs();
            if (p < end && *p == ':') ++p; else { err = true; return v; }
            JVal val = parseValue();
            if (err) return v;
            v.obj.emplace_back(std::move(key.s), std::move(val));
            skipWs();
            if (p < end && *p == ',') { ++p; continue; }
            if (p < end && *p == '}') { ++p; return v; }
            err = true; return v;
        }
        err = true; return v;
    }
    JVal parseArr() {
        JVal v; v.type = JVal::ARR;
        ++p; 
        skipWs();
        if (p < end && *p == ']') { ++p; return v; }
        while (p < end) {
            JVal val = parseValue();
            if (err) return v;
            v.arr.push_back(std::move(val));
            skipWs();
            if (p < end && *p == ',') { ++p; continue; }
            if (p < end && *p == ']') { ++p; return v; }
            err = true; return v;
        }
        err = true; return v;
    }
    JVal parseStr() {
        JVal v; v.type = JVal::STR;
        ++p; 
        std::string out;
        while (p < end) {
            char c = *p++;
            if (c == '"') { v.s = std::move(out); return v; }
            if (c == '\\' && p < end) {
                char e = *p++;
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        if (p + 4 > end) { err = true; return v; }
                        unsigned code = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = *p++;
                            code <<= 4;
                            if (h >= '0' && h <= '9') code |= h - '0';
                            else if (h >= 'a' && h <= 'f') code |= h - 'a' + 10;
                            else if (h >= 'A' && h <= 'F') code |= h - 'A' + 10;
                            else { err = true; return v; }
                        }
                        if (code < 0x80) out += (char)code;
                        else if (code < 0x800) {
                            out += (char)(0xC0 | (code >> 6));
                            out += (char)(0x80 | (code & 0x3F));
                        } else {
                            out += (char)(0xE0 | (code >> 12));
                            out += (char)(0x80 | ((code >> 6) & 0x3F));
                            out += (char)(0x80 | (code & 0x3F));
                        }
                        break;
                    }
                    default: out += e; break;
                }
            } else {
                out += c;
            }
        }
        err = true; return v;
    }
    JVal parseBool() {
        JVal v; v.type = JVal::BOOL;
        if (end - p >= 4 && !strncmp(p, "true", 4)) { p += 4; v.b = true; }
        else if (end - p >= 5 && !strncmp(p, "false", 5)) { p += 5; v.b = false; }
        else err = true;
        return v;
    }
    void parseNull() {
        if (end - p >= 4 && !strncmp(p, "null", 4)) p += 4;
        else err = true;
    }
    JVal parseNum() {
        JVal v; v.type = JVal::NUM;
        const char* start = p;
        while (p < end) {
            char c = *p;
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') ++p;
            else break;
        }
        v.n = atof(start);
        return v;
    }
};

bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return true;
}

} 





namespace {

struct BlockSoundInfo {
    float volume;       
    float pitch;        
    const char* evBreak;
    const char* evPlace;
    const char* evHit;  
};

#define BS(v, p, name) { (v), (p), "block." name ".break", "block." name ".place", "block." name ".hit" }

static const BlockSoundInfo g_blockSound[135] = {
    
    BS(1.0f, 1.0f, "grass"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "gravel"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "wood"), BS(1.0f, 1.0f, "wood"), BS(1.0f, 1.0f, "wood"),
    BS(1.0f, 1.0f, "wood"), BS(1.0f, 1.0f, "wood"), BS(1.0f, 1.0f, "wood"),
    
    BS(1.0f, 1.0f, "wood"),
    
    BS(1.0f, 1.0f, "cherry_wood"),
    
    BS(1.0f, 1.0f, "bamboo_wood"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "deepslate"), BS(1.0f, 1.0f, "deepslate"),
    
    BS(1.0f, 1.0f, "deepslate_bricks"),
    
    BS(1.0f, 1.0f, "deepslate_tiles"),
    
    BS(1.0f, 1.0f, "sand"), BS(1.0f, 1.0f, "sand"),
    
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "gravel"),
    
    BS(1.0f, 1.0f, "gravel"),
    
    BS(1.0f, 1.0f, "mud"),
    
    BS(1.0f, 1.0f, "packed_mud"),
    
    BS(1.0f, 1.0f, "mud_bricks"),
    
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "netherrack"),
    
    BS(1.0f, 1.0f, "nether_bricks"), BS(1.0f, 1.0f, "nether_bricks"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "basalt"),
    
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "copper"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "iron"),
    
    BS(1.0f, 1.5f, "metal"),
    
    BS(1.0f, 1.5f, "metal"),
    
    BS(1.0f, 1.5f, "metal"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.5f, "metal"),
    
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    BS(1.0f, 1.0f, "stone"), BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "tuff"),
    
    BS(1.0f, 1.0f, "calcite"),
    
    BS(1.0f, 1.0f, "dripstone_block"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "moss"),
    
    BS(1.0f, 1.0f, "grass"),
    
    BS(1.0f, 1.0f, "wood"), BS(1.0f, 1.0f, "wood"),
    
    BS(1.0f, 1.0f, "snow"),
    
    BS(1.0f, 1.0f, "glass"), BS(1.0f, 1.0f, "glass"),
    
    BS(1.0f, 1.0f, "stone"),
    
    BS(1.0f, 1.0f, "glass"), BS(1.0f, 1.0f, "glass"),
    
    BS(1.0f, 1.0f, "shroomlight"),
    
    BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),
    BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),
    BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),
    BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),BS(1.0f,1.0f,"wool"),
    
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),BS(1.0f,1.0f,"stone"),
    
    BS(1.0f, 1.0f, "wood"),
    BS(1.0f, 1.0f, "stone"),
    BS(1.0f, 1.0f, "wood"),
    BS(1.0f, 1.0f, "grass"),
    
    
    
    BS(1.0f, 1.0f, "grass"),
    BS(1.0f, 1.0f, "grass"),
    BS(1.0f, 1.0f, "wood"),
    BS(1.0f, 1.0f, "wood"),
    
    BS(1.0f, 1.0f, "wood"),
    BS(1.0f, 1.0f, "wood"),
    
    BS(1.0f, 1.0f, "wood"),
    
    BS(1.0f, 1.0f, "wood"),
};

#undef BS

} 




namespace {

static ma_engine g_engine;
static bool g_ready = false;
static std::unordered_map<std::string, std::vector<std::wstring>> g_eventVariants;
static std::mt19937 g_rng{(unsigned)std::random_device{}()};
static int g_playDbg = 0;   



struct PlayRes {
    ma_sound snd;
    ma_audio_buffer buf;
    float* pcm;
};
static std::vector<PlayRes*> g_active;


static std::wstring VariantToObjectPath(const std::wstring& objectsDir,
                                         const std::string& variant,
                                         const std::unordered_map<std::string, std::string>& hashMap) {
    
    std::string key = "minecraft/sounds/" + variant + ".ogg";
    auto it = hashMap.find(key);
    if (it == hashMap.end()) return {};
    const std::string& h = it->second;
    if (h.size() < 2) return {};
    std::wstring path = objectsDir;
    path += L'\\';
    path += (wchar_t)h[0];
    path += (wchar_t)h[1];
    path += L'\\';
    for (char c : h) path += (wchar_t)c;
    return path;
}

} 

namespace Sound {

bool Init(const std::wstring& mcRoot) {
    if (g_ready) return true;
    if (mcRoot.empty()) return false;

    
    std::wstring indexPath = mcRoot + L"\\assets\\indexes\\30.json";
    std::string idxText;
    if (!ReadFileUtf8(indexPath, idxText)) return false;
    JParser jp(idxText.data(), idxText.size());
    JVal root = jp.parse();
    if (jp.err || root.type != JVal::OBJ) return false;
    const JVal* objects = root.find("objects");
    if (!objects || objects->type != JVal::OBJ) return false;

    std::unordered_map<std::string, std::string> hashMap;
    hashMap.reserve(objects->obj.size());
    for (auto& kv : objects->obj) {
        const JVal* h = kv.second.find("hash");
        if (h && h->type == JVal::STR) hashMap[kv.first] = h->s;
    }

    
    auto soundsIt = hashMap.find("minecraft/sounds.json");
    if (soundsIt == hashMap.end()) return false;
    const std::string& sh = soundsIt->second;
    std::wstring soundsPath = mcRoot + L"\\assets\\objects\\" +
                              std::wstring(sh.begin(), sh.begin() + 2) + L'\\' +
                              std::wstring(sh.begin(), sh.end());
    std::string soundsText;
    if (!ReadFileUtf8(soundsPath, soundsText)) return false;
    JParser sp(soundsText.data(), soundsText.size());
    JVal sroot = sp.parse();
    if (sp.err || sroot.type != JVal::OBJ) return false;

    
    
    
    
    
    static const char* kEntityEvents[] = {
        "entity.arrow.shoot", "entity.arrow.hit",
        "item.trident.throw", "item.trident.hit_ground", "item.trident.hit",
        "entity.item.pickup",
        
        
        "entity.pig.ambient", "entity.pig.hurt", "entity.pig.death",
        "entity.cow.ambient", "entity.cow.hurt", "entity.cow.death",
        "entity.chicken.ambient", "entity.chicken.hurt", "entity.chicken.death",
        "entity.creeper.hurt", "entity.creeper.death", "entity.creeper.primed",
        "entity.zombie.ambient", "entity.zombie.hurt", "entity.zombie.death",
        "entity.generic.explode",   
        
        "entity.generic.eat", "entity.player.burp",
        "entity.player.hurt", "entity.player.death",
        "entity.player.big_fall", "entity.player.small_fall",
        
        "block.chest.open", "block.chest.close",
    };
    std::wstring objectsDir = mcRoot + L"\\assets\\objects";
    int nEvents = 0, nVariants = 0;
    for (auto& kv : sroot.obj) {
        const std::string& name = kv.first;
        bool isBreak = name.size() > 6 && name.compare(name.size() - 6, 6, ".break") == 0;
        bool isPlace = name.size() > 6 && name.compare(name.size() - 6, 6, ".place") == 0;
        bool isHit = name.size() > 4 && name.compare(name.size() - 4, 4, ".hit") == 0;   
        bool isEntity = false;
        for (const char* e : kEntityEvents)
            if (name == e) { isEntity = true; break; }
        if (!isBreak && !isPlace && !isHit && !isEntity) continue;
        if ((isBreak || isPlace || isHit) && name.compare(0, 6, "block.") != 0) continue;
        const JVal* sounds = kv.second.find("sounds");
        if (!sounds || sounds->type != JVal::ARR) continue;
        std::vector<std::wstring>& variants = g_eventVariants[name];
        for (const JVal& sv : sounds->arr) {
            std::string vpath;
            if (sv.type == JVal::STR) vpath = sv.s;
            else if (sv.type == JVal::OBJ) {
                const JVal* nm = sv.find("name");
                if (nm && nm->type == JVal::STR) vpath = nm->s;
            }
            if (vpath.empty()) continue;
            std::wstring op = VariantToObjectPath(objectsDir, vpath, hashMap);
            if (!op.empty()) variants.push_back(std::move(op));
        }
        if (!variants.empty()) { ++nEvents; nVariants += (int)variants.size(); }
    }

    
    ma_result r = ma_engine_init(NULL, &g_engine);
    if (r != MA_SUCCESS) return false;
    g_ready = true;
    Slog("[sound] loaded %d events (%d variants) from .minecraft", nEvents, nVariants);
    
    {
        ma_device* dev = ma_engine_get_device(&g_engine);
        if (dev) {
            Slog("[sound] engine: backend=%d device='%s' out ch=%u rate=%u fmt=%d share=%d",
                 dev->pContext ? (int)dev->pContext->backend : -1, dev->playback.name,
                 dev->playback.internalChannels, dev->playback.internalSampleRate,
                 (int)dev->playback.internalFormat, (int)dev->playback.shareMode);
        } else {
            Slog("[sound] engine: no device!");
        }
    }
    return true;
}

void Shutdown() {
    if (!g_ready) return;
    for (PlayRes* r : g_active) {
        ma_sound_uninit(&r->snd);
        ma_audio_buffer_uninit(&r->buf);
        free(r->pcm);
        free(r);
    }
    g_active.clear();
    ma_engine_uninit(&g_engine);
    g_eventVariants.clear();
    g_ready = false;
}

bool IsReady() { return g_ready; }




static void PlayVariant(const char* ev, float volume, float pitch) {
    auto it = g_eventVariants.find(ev);
    if (it == g_eventVariants.end() || it->second.empty()) {
        if (++g_playDbg <= 48) Slog("[sound] play skipped: no variants for '%s'", ev);
        return;
    }
    const auto& vars = it->second;
    const std::wstring& path = vars[g_rng() % vars.size()];
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (++g_playDbg <= 48) {
            std::wstring tail = path.size() > 40 ? path.substr(path.size() - 40) : path;
            char tb[128] = {0};
            WideCharToMultiByte(CP_ACP, 0, tail.c_str(), -1, tb, sizeof(tb), NULL, NULL);
            Slog("[sound] read FAILED ev='%s' file=...%s", ev, tb);
        }
        return;
    }
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    if (data.size() < 32) {
        if (++g_playDbg <= 48) Slog("[sound] empty ogg ev='%s'", ev);
        return;
    }

    ma_decoder_config dcfg = ma_decoder_config_init(ma_format_f32, 0, 0);
    ma_decoder dec;
    ma_result r = ma_decoder_init_memory(data.data(), data.size(), &dcfg, &dec);
    if (r != MA_SUCCESS) {
        if (++g_playDbg <= 48) Slog("[sound] decmem FAILED ev='%s' r=%d", ev, (int)r);
        return;
    }
    ma_uint64 frames = 0;
    ma_decoder_get_length_in_pcm_frames(&dec, &frames);
    ma_uint32 ch = dec.outputChannels;
    if (frames == 0 || ch == 0) {
        if (++g_playDbg <= 48) Slog("[sound] bad length ev='%s' frames=%llu ch=%u", ev, frames, ch);
        ma_decoder_uninit(&dec);
        return;
    }
    float* pcm = (float*)malloc((size_t)frames * ch * sizeof(float));
    if (!pcm) { ma_decoder_uninit(&dec); return; }
    ma_uint64 framesRead = 0;
    ma_decoder_read_pcm_frames(&dec, pcm, frames, &framesRead);
    ma_decoder_uninit(&dec);

    PlayRes* res = (PlayRes*)malloc(sizeof(PlayRes));
    if (!res) { free(pcm); return; }
    memset(res, 0, sizeof(*res));
    res->pcm = pcm;
    ma_audio_buffer_config bcfg = ma_audio_buffer_config_init(ma_format_f32, ch, framesRead, pcm, NULL);
    ma_result rb = ma_audio_buffer_init(&bcfg, &res->buf);
    if (rb != MA_SUCCESS) {
        if (++g_playDbg <= 48) Slog("[sound] bufinit FAILED ev='%s' r=%d", ev, (int)rb);
        free(pcm); free(res);
        return;
    }
    ma_result rs2 = ma_sound_init_from_data_source(&g_engine, (ma_data_source*)&res->buf, 0, NULL, &res->snd);
    if (rs2 != MA_SUCCESS) {
        if (++g_playDbg <= 48) Slog("[sound] sndinit FAILED ev='%s' r=%d", ev, (int)rs2);
        ma_audio_buffer_uninit(&res->buf);
        free(pcm); free(res);
        return;
    }
    ma_sound_set_volume(&res->snd, volume);
    ma_sound_set_pitch(&res->snd, pitch);
    ma_sound_start(&res->snd);
    g_active.push_back(res);
}

void PlayBlockSound(int defId, bool isBreak) {
    if (!g_ready) { if (++g_playDbg <= 48) Slog("[sound] play skipped: not ready"); return; }
    if (defId < 0 || defId >= 135) { if (++g_playDbg <= 48) Slog("[sound] play skipped: bad defId=%d", defId); return; }
    const BlockSoundInfo& info = g_blockSound[defId];
    const char* ev = isBreak ? info.evBreak : info.evPlace;

    
    float volume = (info.volume + 1.0f) * 0.5f;
    float pitch = info.pitch * 0.8f;
    PlayVariant(ev, volume, pitch);
}

void PlayBlockHitSound(int defId) {
    
    
    
    
    if (!g_ready) { if (++g_playDbg <= 48) Slog("[sound] hit skipped: not ready"); return; }
    if (defId < 0 || defId >= 135) { if (++g_playDbg <= 48) Slog("[sound] hit skipped: bad defId=%d", defId); return; }
    const BlockSoundInfo& info = g_blockSound[defId];
    float volume = (info.volume + 1.0f) / 8.0f;
    float pitch = info.pitch * 0.5f;
    PlayVariant(info.evHit, volume, pitch);
}

void PlayEvent(const char* ev, float volume, float pitch) {
    if (!g_ready) return;
    PlayVariant(ev, volume, pitch);
}

void Update() {
    if (!g_ready || g_active.empty()) return;
    for (size_t i = 0; i < g_active.size();) {
        PlayRes* r = g_active[i];
        if (ma_sound_at_end(&r->snd)) {
            ma_sound_uninit(&r->snd);
            ma_audio_buffer_uninit(&r->buf);
            free(r->pcm);
            free(r);
            g_active[i] = g_active.back();
            g_active.pop_back();
        } else {
            ++i;
        }
    }
}

} 

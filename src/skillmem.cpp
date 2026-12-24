


#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <string>
#include <vector>
#include "skillmem.h"

namespace skillmem {

struct Note {
    std::wstring app;    
    std::wstring elem;   
    std::wstring act;    
    int count = 1;       
    std::wstring note;   
};

static std::vector<Note> g_notes;
static bool g_loaded = false;

static std::wstring MemPath() {
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"skill_memory.txt";
    return std::wstring(buf) + L"\\WinCraft\\skill_memory.txt";
}

static std::wstring U8ToW(const std::string& s) {
    if (s.empty()) return L"";
    int need = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (need <= 0) return L"";
    std::wstring w((size_t)need, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), need);
    return w;
}
static std::string WToU8(const std::wstring& w) {
    if (w.empty()) return "";
    int need = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return "";
    std::string s((size_t)need, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), need, nullptr, nullptr);
    return s;
}


static std::string ReadAll() {
    HANDLE h = CreateFileW(MemPath().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    std::string s;
    char buf[8192];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) s.append(buf, got);
    CloseHandle(h);
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB &&
        (unsigned char)s[2] == 0xBF) s.erase(0, 3);
    return s;
}

static void WriteAll(const std::string& s) {
    std::wstring p = MemPath();
    size_t slash = p.find_last_of(L'\\');
    if (slash != std::wstring::npos) {
        std::wstring dir = p.substr(0, slash);
        CreateDirectoryW(dir.c_str(), nullptr);   
    }
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    WriteFile(h, s.data(), (DWORD)s.size(), &wr, nullptr);
    CloseHandle(h);
}

static void Save() {
    std::string out;
    for (const Note& n : g_notes) {
        out += WToU8(n.app);
        out += '\t';
        out += WToU8(n.elem);
        out += '\t';
        out += WToU8(n.act);
        out += '\t';
        out += std::to_string(n.count);
        out += '\t';
        out += WToU8(n.note);
        out += '\n';
    }
    WriteAll(out);
}

void Load() {
    if (g_loaded) return;
    g_loaded = true;
    std::string raw = ReadAll();
    
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t eol = raw.find('\n', pos);
        if (eol == std::string::npos) eol = raw.size();
        std::string line = raw.substr(pos, eol - pos);
        pos = eol + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::string f[5];
        int fi = 0;
        size_t p = 0;
        while (fi < 5 && p <= line.size()) {
            size_t t = line.find('\t', p);
            if (t == std::string::npos) t = line.size();
            f[fi++] = line.substr(p, t - p);
            p = t + 1;
        }
        if (fi < 3 || f[0].empty() || f[1].empty()) continue;
        Note n;
        n.app = U8ToW(f[0]);
        n.elem = U8ToW(f[1]);
        n.act = U8ToW(f[2]);
        n.count = (fi >= 4 && !f[3].empty()) ? std::max(1, atoi(f[3].c_str())) : 1;
        if (fi >= 5) n.note = U8ToW(f[4]);
        g_notes.push_back(std::move(n));
    }
}


static void Trim() {
    if (g_notes.size() > 200) {
        std::stable_sort(g_notes.begin(), g_notes.end(),
                         [](const Note& a, const Note& b) { return a.count > b.count; });
        g_notes.resize(200);
    }
    std::vector<std::wstring> apps;
    for (const Note& n : g_notes) {
        bool hit = false;
        for (const auto& a : apps) if (a == n.app) { hit = true; break; }
        if (!hit) apps.push_back(n.app);
    }
    for (const auto& app : apps) {
        std::vector<size_t> idx;   
        for (size_t i = 0; i < g_notes.size(); ++i)
            if (g_notes[i].app == app) idx.push_back(i);
        if (idx.size() <= 30) continue;
        std::stable_sort(idx.begin(), idx.end(),
                         [](size_t a, size_t b) { return g_notes[a].count > g_notes[b].count; });
        idx.resize(30);
        std::vector<Note> keep;
        for (const Note& n : g_notes) if (n.app != app) keep.push_back(n);
        for (size_t i : idx) keep.push_back(g_notes[i]);
        g_notes.swap(keep);
    }
}

void Add(const std::wstring& app, const std::wstring& elem, const std::wstring& act,
         const std::wstring& note) {
    Load();
    if (app.empty() || elem.empty() || act.empty()) return;
    for (Note& n : g_notes) {
        if (n.app == app && n.elem == elem && n.act == act) {
            ++n.count;
            if (!note.empty()) n.note = note;
            Trim();
            Save();
            return;
        }
    }
    Note n;
    n.app = app; n.elem = elem; n.act = act; n.note = note;
    g_notes.push_back(std::move(n));
    Trim();
    Save();
}

std::wstring ForApp(const std::wstring& app, size_t maxLines) {
    Load();
    if (app.empty() || maxLines == 0) return L"";
    std::vector<const Note*> hits;
    for (const Note& n : g_notes)
        if (n.app == app) hits.push_back(&n);
    if (hits.empty()) return L"";
    std::stable_sort(hits.begin(), hits.end(),
                     [](const Note* a, const Note* b) { return a->count > b->count; });
    std::wstring out = L"📝 经验（本应用历史成功操作，优先尝试这些控件）：\n";
    size_t cnt = 0;
    for (const Note* n : hits) {
        if (cnt++ >= maxLines) break;
        out += L"  ";
        out += n->elem;
        out += L" → ";
        out += n->act;
        out += L" ×";
        out += std::to_wstring(n->count);
        if (!n->note.empty()) { out += L"（"; out += n->note; out += L"）"; }
        out += L'\n';
    }
    return out;
}

}  

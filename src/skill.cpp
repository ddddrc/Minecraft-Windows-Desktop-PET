
#include <vector>
#include <cstring>
#include <cctype>
#include <algorithm>
#include "skill.h"
#include "globals.h"    
#include "log.h"

static std::vector<const SkillDef*>& Skills() {   
    static std::vector<const SkillDef*> v;
    return v;
}
bool SkillAdd(const SkillDef* d) { Skills().push_back(d); return true; }

const SkillDef* SkillFind(const char* name) {
    for (const SkillDef* d : Skills())
        if (_stricmp(d->name, name) == 0) return d;
    return nullptr;
}

bool SkillDispatch(const char* name, const wchar_t* arg) {
    const SkillDef* d = SkillFind(name);
    if (!d) { Glog("[skill] unknown '%s'\n", name); return false; }
    Goal* g = d->make(arg ? arg : L"");
    if (!g) return false;              
    g_brain.enqueue(g);
    return true;
}


std::string SkillPromptUtf8(const char* wantTags) {
    std::vector<const SkillDef*> v = Skills();
    std::sort(v.begin(), v.end(), [](const SkillDef* a, const SkillDef* b) {
        return strcmp(a->name, b->name) < 0;
    });
    std::string out;
    for (const SkillDef* d : v) {
        if (wantTags && *wantTags) {
            bool hit = false;
            const char* w = wantTags;
            const char* t = d->tags ? d->tags : "";
            
            while (*t && !hit) {
                const char* te = strchr(t, ',');
                size_t tn = te ? (size_t)(te - t) : strlen(t);
                for (const char* p = w; *p && !hit; ) {
                    const char* we = strchr(p, ',');
                    size_t wn = we ? (size_t)(we - p) : strlen(p);
                    if (wn == tn && _strnicmp(t, p, wn) == 0) hit = true;
                    p += we ? (we - p) + 1 : strlen(p);
                }
                t += te ? (te - t) + 1 : strlen(t);
            }
            if (!hit) continue;
        }
        std::string up = d->name;
        for (auto& c : up) c = (char)toupper((unsigned char)c);
        out += up;
        if (d->args && d->args[0]) { out += " <"; out += d->args; out += ">"; }
        out += "  ";
        out += d->desc;
        out += "\n";
    }
    return out;
}

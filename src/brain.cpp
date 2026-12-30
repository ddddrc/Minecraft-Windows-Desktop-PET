
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstring>
#include <algorithm>
#include "brain.h"
#include "globals.h"
#include "log.h"
#include "mcchat.h"



static float SayAutoDur(const std::wstring& text) {
    size_t n = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        wchar_t c = text[i];
        if (c == L'\r' || c == L'\n' || c == L'\t' || c == L' ') continue;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.size()) ++i;   
        ++n;
    }
    float dur = 2.0f + 0.10f * (float)n;
    if (dur < 2.5f) dur = 2.5f;
    if (dur > 5.5f) dur = 5.5f;
    return dur;
}



static bool ParseSayTarget(const std::wstring& raw, int& target, std::wstring& clean) {
    target = 0;
    clean = raw;
    size_t i = 0;
    while (i < raw.size() && (raw[i] == L' ' || raw[i] == L'\t')) ++i;
    if (i >= raw.size() || (raw[i] != L'@' && raw[i] != L'＠')) return false;
    size_t j = i + 1;
    while (j < raw.size() && raw[j] != L' ' && raw[j] != L'\t' &&
           raw[j] != L':' && raw[j] != L'：') ++j;
    if (j == i + 1) return false;
    std::wstring tok = raw.substr(i + 1, j - i - 1);
    int tgt = 0;
    bool valid = false;
    if (!_wcsicmp(tok.c_str(), L"all") || tok == L"全部" || tok == L"所有人" || tok == L"大家") {
        tgt = -1; valid = true;
    } else {
        bool digits = !tok.empty();
        for (size_t k = 0; k < tok.size(); ++k)
            if (tok[k] < L'0' || tok[k] > L'9') { digits = false; break; }
        if (digits) {
            int v = _wtoi(tok.c_str());
            if (v >= 1 && v <= PET_MAX) { tgt = v; valid = true; }
        }
    }
    if (!valid) return false;
    size_t k = j;
    if (k < raw.size() && (raw[k] == L':' || raw[k] == L'：')) ++k;
    while (k < raw.size() && (raw[k] == L' ' || raw[k] == L'\t')) ++k;
    if (k >= raw.size()) return false;       
    target = tgt;
    clean = raw.substr(k);
    return true;
}



void BrainSay(const std::wstring& text, float dur, int depth) {
    int target = 0;
    std::wstring clean;
    if (!ParseSayTarget(text, target, clean)) { target = 0; clean = text; }
    if (clean.empty()) clean = text;
    if (!clean.empty()) mcchat::PushChat(g_cur ? g_cur->name : L"", clean);   
    int heard = 0;
    if (g_cur) {
        
        if (g_cur->socialEnable) {
        if (target > 0) {          
            bool found = false;
            for (int i = 0; i < PET_MAX; ++i)
                if (g_pets[i].alive && &g_pets[i] != g_cur && g_pets[i].id == target &&
                    g_pets[i].socialEnable) { found = true; break; }
            if (!found) target = 0;
        }
        g_cur->sayTarget = target;
        g_cur->sayDepth = depth;
        g_cur->saySeq++;           
        
        auto pushLog = [](std::vector<PetHeardMsg>& log, const PetHeardMsg& src) {
            log.push_back(src);
            if ((int)log.size() > PET_SOCIAL_LOG_MAX)
                log.erase(log.begin(), log.begin() + ((int)log.size() - PET_SOCIAL_LOG_MAX));
        };
        {
            PetHeardMsg selfRec;
            selfRec.fromId = g_cur->id;
            selfRec.fromName = g_cur->name;
            selfRec.text = clean;
            selfRec.seq = g_cur->saySeq;
            selfRec.targeted = (target != 0);
            selfRec.toAll = (target == -1);
            selfRec.depth = depth;
            selfRec.age = 0.0f;
            selfRec.handled = true;
            pushLog(g_cur->socialLog, selfRec);
        }
        const float bs = BLOCK_PX * std::max(0.1f, g_cur->p.pixelScale);
        const float range = (float)std::clamp(g_cur->socialRange, 4, 64);   
        for (int i = 0; i < PET_MAX; ++i) {
            Pet& o = g_pets[i];
            if (!o.alive || &o == g_cur || !o.socialEnable) continue;
            bool named = (target > 0 && o.id == target);
            bool all = (target == -1);
            if (target == 0) {     
                float dx = std::fabs(o.p.x - g_cur->p.x) / bs;
                float dy = std::fabs(o.p.y - g_cur->p.y) / bs;
                float dz = std::fabs(o.p.z - g_cur->p.z);
                if (dx > range || dy > range || dz > range) continue;
            } else if (!named && !all) {
                continue;          
            }
            PetHeardMsg m;
            m.fromId = g_cur->id;
            m.fromName = g_cur->name;
            m.text = clean;
            m.seq = g_cur->saySeq;
            m.targeted = named || all;
            m.toAll = all;
            m.depth = depth;
            m.age = 0.0f;
            m.handled = false;
            pushLog(o.socialLog, m);   
            o.heardMsgs.push_back(std::move(m));
            if ((int)o.heardMsgs.size() > PET_SOCIAL_MAX_MSGS)
                o.heardMsgs.erase(o.heardMsgs.begin(),
                                  o.heardMsgs.begin() + ((int)o.heardMsgs.size() - PET_SOCIAL_MAX_MSGS));
            ++heard;
        }
        }   
    }
    
    if (g_cur && g_cur->socialEnable && target > 0 && target != g_cur->id)
        PetRelAdd(g_cur->id, target, depth > 0 ? 2 : 3, "talk");
    if (dur <= 0.0f) dur = SayAutoDur(clean);
    g_sayText = clean; g_sayT = dur; g_sayDur = dur;
    
    int n = WideCharToMultiByte(CP_UTF8, 0, clean.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string u((size_t)std::max(n, 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, clean.c_str(), -1, u.data(), n, nullptr, nullptr);
    if (depth > 0 || target != 0)
        Glog("[social] say pet%d seq=%u target=%d depth=%d heard=%d: %s\n",
             g_cur ? g_cur->id : 0, g_cur ? g_cur->saySeq : 0, target, depth, heard, u.c_str());
    else
        Glog("[say] %s\n", u.c_str());
    if (depth == 0 && target == 0) return;
    
    Glog("[say] %s\n", u.c_str());
}


void Brain::enqueue(Goal* g) {
    queue_.emplace_back(g);
    Glog("[brain] enqueue %s (queue=%d)\n", g->name(), (int)queue_.size());
}
void Brain::clear() {
    if (cur_) { cur_->stop(); cur_.reset(); }
    queue_.clear();
}
void Brain::next() {
    if (queue_.empty()) { cur_.reset(); return; }
    cur_ = std::move(queue_.front());
    queue_.pop_front();
    cur_->start();
    Glog("[brain] start %s\n", cur_->name());
}
void Brain::tick(float dt) {
    if (!cur_) next();
    if (!cur_) { OpenIconIdleTick(dt); return; }   
    if (!cur_->tick(dt)) {
        cur_->stop();
        Glog("[brain] done %s\n", cur_->name());
        next();
    }
}
void Brain::applyInput(ManualInput& in) const {
    
    in.left = in.right = in.moveIn = in.moveOut = in.jump = in.sneak = in.sit = false;
    if (cur_) cur_->input(in);
}

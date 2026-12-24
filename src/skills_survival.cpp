




#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cwchar>
#include <string>
#include <algorithm>
#include "skill.h"
#include "skills_common.h"
#include "survival.h"

namespace {

std::wstring TrimArg(const std::wstring& in) {
    size_t a = 0, b = in.size();
    auto isTrim = [](wchar_t c) {
        return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' ||
               c == L'"' || c == L'\'' || c == L'「' || c == L'」' || c == L'『' || c == L'』';
    };
    while (a < b && isTrim(in[a])) ++a;
    while (b > a && isTrim(in[b - 1])) --b;
    return in.substr(a, b - a);
}

bool AllDigits(const std::wstring& s) {
    if (s.empty()) return false;
    for (wchar_t c : s) if (c < L'0' || c > L'9') return false;
    return true;
}


bool SplitNameCount(const wchar_t* arg, std::wstring& name, int& count) {
    std::wstring s = TrimArg(arg ? arg : L"");
    count = 1;
    if (s.empty()) return false;
    
    size_t p = s.find_last_of(L" ,，\t");
    if (p != std::wstring::npos) {
        std::wstring tail = TrimArg(s.substr(p + 1));
        if (AllDigits(tail)) {
            count = _wtoi(tail.c_str());
            s = TrimArg(s.substr(0, p));
            if (count <= 0 || s.empty()) return false;
            name = s;
            return true;
        }
    }
    
    size_t i = 0;
    while (i < s.size() && (s[i] == L' ' || s[i] == L'\t')) ++i;
    size_t d0 = i;
    while (i < s.size() && s[i] >= L'0' && s[i] <= L'9') ++i;
    if (i > d0 && i < s.size() && (s[i] == L' ' || s[i] == L'\t')) {
        std::wstring head = s.substr(d0, i - d0);
        std::wstring rest = TrimArg(s.substr(i));
        if (!rest.empty() && AllDigits(head)) {
            count = _wtoi(head.c_str());
            if (count <= 0) return false;
            name = rest;
            return true;
        }
    }
    name = s;
    return true;
}


class CraftGoal : public Goal {
public:
    CraftGoal(std::wstring name, int count) : name_(std::move(name)), count_(count) {}
    const char* name() const override { return "craft"; }
    void start() override {
        int itemId = g_caps.resolveItem ? g_caps.resolveItem(name_.c_str()) : -1;
        if (itemId < 0) {
            Glog("[ai][craft] unknown item name\n");
            BrainSay(L"没听过这个物品…");
            return;
        }
        int crafted = 0, crafts = 0;
        int got = g_caps.aiCraft ? g_caps.aiCraft(itemId, count_, &crafted, &crafts) : 0;
        if (got > 0) {
            wchar_t msg[64];
            swprintf_s(msg, L"合成好了 %d 个", got);
            BrainSay(msg);
        } else {
            BrainSay(L"合成失败：材料或工作台不够…");
        }
    }
    bool tick(float) override { return false; }   
private:
    std::wstring name_;
    int count_;
};


class SmeltGoal : public Goal {
public:
    SmeltGoal(std::wstring name, int count) : name_(std::move(name)), count_(count) {}
    const char* name() const override { return "smelt"; }
    void start() override {
        int itemId = g_caps.resolveItem ? g_caps.resolveItem(name_.c_str()) : -1;
        if (itemId < 0) {
            Glog("[ai][smelt] unknown item name\n");
            BrainSay(L"没听过这个物品…");
            return;
        }
        int r = g_caps.smeltBegin ? g_caps.smeltBegin(itemId, count_) : -1;
        if (r != 1) {
            if (r == -1) BrainSay(L"附近 4.5 格内没有熔炉…");
            else if (r == -2) BrainSay(L"背包里没有要烧的物品…");
            else if (r == -3) BrainSay(L"这个物品不能烧炼…");
            else if (r == -4) BrainSay(L"燃料不够…");
            else BrainSay(L"烧炼失败…");
            return;
        }
        active_ = true;
        t_ = 0.0f;
        BrainSay(L"开始烧炼啦…");
    }
    bool tick(float dt) override {
        if (!active_) return false;
        t_ += dt;
        int r = g_caps.smeltPoll ? g_caps.smeltPoll() : -1;
        if (r == 1) {
            active_ = false;
            BrainSay(L"烧好啦！");
            return false;
        }
        if (r < 0) {
            active_ = false;
            BrainSay(L"烧炼失败了…");
            return false;
        }
        if (t_ > 120.0f) {
            if (g_caps.smeltCancel) g_caps.smeltCancel();
            active_ = false;
            BrainSay(L"等太久啦，先不烧了…");
            return false;
        }
        return true;
    }
    void stop() override {
        if (active_) {
            if (g_caps.smeltCancel) g_caps.smeltCancel();   
            active_ = false;
        }
    }
private:
    std::wstring name_;
    int count_;
    bool active_ = false;
    float t_ = 0.0f;
};


class EatGoal : public Goal {
public:
    explicit EatGoal(int itemId) : itemId_(itemId) {}
    const char* name() const override { return "eat"; }
    void start() override {
        int r = g_caps.aiEat ? g_caps.aiEat(itemId_) : -1;
        if (r == 1) {
            active_ = true;
            t_ = 0.0f;
            return;
        }
        if (r == -2) BrainSay(L"背包里没有能吃的食物…");
        else if (r == -3) BrainSay(L"现在还不饿呢");
        else BrainSay(L"吃不了东西…");
    }
    bool tick(float dt) override {
        if (!active_) return false;
        t_ += dt;
        if (g_cur && g_cur->surv.eating && t_ < 10.0f) return true;
        active_ = false;
        if (t_ >= 10.0f) {
            if (g_cur && g_cur->surv.eating) survival::StopEating(*g_cur);
            BrainSay(L"吃得有点慢…");
        } else {
            BrainSay(L"吃饱啦！");
        }
        return false;
    }
    void stop() override {
        if (active_) {
            if (g_cur && g_cur->surv.eating) survival::StopEating(*g_cur);
            active_ = false;
        }
    }
private:
    int itemId_;
    bool active_ = false;
    float t_ = 0.0f;
};


class UseGoal : public Goal {
public:
    explicit UseGoal(int kind) : kind_(kind) {}
    const char* name() const override { return "use"; }
    void start() override {
        int r = g_caps.aiUseBlock ? g_caps.aiUseBlock(kind_) : 0;
        if (r == 1) BrainSay(kind_ == 1 ? L"熔炉就在手边，可以烧东西了" : L"工作台就在手边，可以合成啦");
        else BrainSay(kind_ == 1 ? L"附近够不到熔炉…" : L"附近够不到工作台…");
    }
    bool tick(float) override { return false; }
private:
    int kind_;
};

int ParseUseKind(const wchar_t* arg) {
    std::wstring s = TrimArg(arg ? arg : L"");
    for (wchar_t& c : s) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
    if (s.find(L"熔炉") != std::wstring::npos || s.find(L"furnace") != std::wstring::npos ||
        s.find(L"furnace") != std::wstring::npos) return 1;
    if (s.find(L"工作台") != std::wstring::npos || s.find(L"craft") != std::wstring::npos ||
        s.find(L"table") != std::wstring::npos) return 0;
    return -1;
}

Goal* CraftMake(const wchar_t* arg) {
    std::wstring name; int cnt = 1;
    if (!SplitNameCount(arg, name, cnt)) return nullptr;
    return new CraftGoal(name, cnt);
}
Goal* SmeltMake(const wchar_t* arg) {
    std::wstring name; int cnt = 1;
    if (!SplitNameCount(arg, name, cnt)) return nullptr;
    return new SmeltGoal(name, cnt);
}
Goal* EatMake(const wchar_t* arg) {
    std::wstring name = TrimArg(arg ? arg : L"");
    int itemId = -1;
    if (!name.empty()) {
        itemId = g_caps.resolveItem ? g_caps.resolveItem(name.c_str()) : -1;
        if (itemId < 0) {
            BrainSay(L"没听过这种食物…");
            return nullptr;
        }
    }
    return new EatGoal(itemId);
}
Goal* UseMake(const wchar_t* arg) {
    int kind = ParseUseKind(arg);
    if (kind < 0) {
        BrainSay(L"要用工作台还是熔炉呀？");
        return nullptr;
    }
    return new UseGoal(kind);
}

} 

PET_SKILL(craft, "craft", "静默合成物品（消耗真实背包材料；3x3 需4.5格内有工作台；例：craft 铁锭 2）", "物品名 [数量]", "survival", CraftMake)
PET_SKILL(smelt, "smelt", "静默用4.5格内最近熔炉烧炼（自动投料/燃料，等烧好取回；例：smelt 生铁 1）", "物品名 [数量]", "survival", SmeltMake)
PET_SKILL(eat,   "eat",   "从背包选食物吃下恢复饱食（不写食物名自动挑一份能吃的）", "[食物名]", "survival", EatMake)
PET_SKILL(use,   "use",   "静默使用4.5格内最近工作台/熔炉（不弹界面；合成用craft、烧炼用smelt）", "工作台|熔炉", "survival", UseMake)
